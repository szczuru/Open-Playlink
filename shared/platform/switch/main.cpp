// Nintendo Switch front end of the ports: the picture is put together by three cores, with touch, buttons, the system keyboard,
// BSD sockets and audout.
#include "../../../apps/knowledge-is-power/port/platform/common/bsd_udp.hpp"
#include "../common/mixer.hpp"
#include "../common/raster.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include <malloc.h>
#include <switch.h>

using namespace playlink;

static constexpr int kWidth = 1280, kHeight = 720;

static double seconds() { return armTicksToNs(armGetSystemTick()) * 1e-9; }

// --- cores ------------------------------------------------------------------

struct CoreJob { const std::function<void(int)>* work; int part; };

static void onAllCores(int parts, const std::function<void(int)>& work) {
    Thread threads[2];
    CoreJob jobs[2];
    bool running[2] = {};
    for (int i = 0; i < 2 && i + 1 < parts; ++i) {
        jobs[i] = {&work, i + 1};
        auto entry = [](void* p) { auto* j = static_cast<CoreJob*>(p); (*j->work)(j->part); };
        if (R_FAILED(threadCreate(&threads[i], entry, &jobs[i], nullptr, 0x10000, 0x2C, i + 1))) continue;
        running[i] = R_SUCCEEDED(threadStart(&threads[i]));
        if (!running[i]) threadClose(&threads[i]);
    }
    work(0);        // the strips are shared out by a counter, so this finishes everything by itself if need be
    for (int i = 0; i < 2; ++i) if (running[i]) { threadWaitForExit(&threads[i]); threadClose(&threads[i]); }
}

// --- sound ------------------------------------------------------------------

class AudioOutput {
public:
    explicit AudioOutput(Mixer& mixer) : mixer_(mixer) {}
    void start() {
        if (R_FAILED(audoutInitialize())) return;
        open_ = true;
        for (auto& b : buffers_) {
            void* p = memalign(0x1000, kBytes);
            if (!p) return;
            memset(p, 0, kBytes);
            b = AudioOutBuffer{};
            b.buffer = p;
            b.buffer_size = b.data_size = kBytes;
        }
        if (R_FAILED(audoutStartAudioOut())) return;
        run_ = true;
        // Music is unpacked here, for which the small stack of a plain mixer is not enough.
        if (R_FAILED(threadCreate(&thread_, &AudioOutput::entry, this, nullptr, 0x20000, 0x2B, -2))) { run_ = false; return; }
        if (R_FAILED(threadStart(&thread_))) { threadClose(&thread_); run_ = false; }
    }
    void stop() {
        if (run_.exchange(false)) { threadWaitForExit(&thread_); threadClose(&thread_); }
        if (!open_) return;
        audoutStopAudioOut();
        audoutExit();
        for (auto& b : buffers_) free(b.buffer);
        open_ = false;
    }
private:
    static constexpr int kFrames = 1024, kBytes = kFrames * 4;      // 21 ms, page-sized
    static void entry(void* self) { static_cast<AudioOutput*>(self)->loop(); }
    void loop() {
        for (auto& b : buffers_) audoutAppendAudioOutBuffer(&b);
        while (run_) {
            AudioOutBuffer* done = nullptr;
            u32 count = 0;
            if (R_FAILED(audoutWaitPlayFinish(&done, &count, 100000000ULL)) || !done) continue;
            mixer_.mix((int16_t*)done->buffer, kFrames);
            armDCacheFlush(done->buffer, kBytes);
            audoutAppendAudioOutBuffer(done);
        }
    }
    Mixer& mixer_;
    Thread thread_{};
    std::atomic<bool> run_{false};
    bool open_ = false;
    AudioOutBuffer buffers_[3]{};
};

// --- system services --------------------------------------------------------

static std::string systemLanguage() {
    std::string name = "en";
    if (R_SUCCEEDED(setInitialize())) {
        u64 code = 0;
        if (R_SUCCEEDED(setGetSystemLanguage(&code))) {
            char s[9] = {};
            memcpy(s, &code, 8);
            name = s;
            for (char& c : name) c = (char)tolower((unsigned char)c);
        }
        setExit();
    }
    return name;
}

static void network(System& s) {
    u32 address = 0, mask = 0, gateway, dns1, dns2;
    if (R_FAILED(nifmInitialize(NifmServiceType_User))) return;
    if (R_SUCCEEDED(nifmGetCurrentIpConfigInfo(&address, &mask, &gateway, &dns1, &dns2))) { s.ip = __builtin_bswap32(address); s.mask = __builtin_bswap32(mask); }
    nifmExit();
}

struct Pump { Program& program; std::atomic<bool> run; };

static void pump(void* p) {
    auto* w = static_cast<Pump*>(p);
    while (w->run) { w->program.network(seconds()); svcSleepThread(16000000); }
}

// The keyboard blocks the main thread for as long as the player types. Meanwhile a worker keeps the connection alive.
static void askText(Program& program, const TextRequest& request) {
    Pump worker{program, {true}};
    Thread thread;
    bool threaded = R_SUCCEEDED(threadCreate(&thread, pump, &worker, nullptr, 0x20000, 0x2C, -2));
    if (threaded && R_FAILED(threadStart(&thread))) { threadClose(&thread); threaded = false; }

    SwkbdConfig k;
    char out[256] = {};
    bool ok = false;
    if (R_SUCCEEDED(swkbdCreate(&k, 0))) {
        swkbdConfigMakePresetDefault(&k);
        if (request.address) {
            swkbdConfigSetType(&k, SwkbdType_NumPad);
            swkbdConfigSetLeftOptionalSymbolKey(&k, ".");
        }
        swkbdConfigSetHeaderText(&k, request.title.c_str());
        swkbdConfigSetInitialText(&k, request.initial.c_str());
        swkbdConfigSetStringLenMax(&k, request.maxLength);
        ok = R_SUCCEEDED(swkbdShow(&k, out, sizeof out));
        swkbdClose(&k);
    }
    if (threaded) {
        worker.run = false;
        threadWaitForExit(&thread);
        threadClose(&thread);
    }
    program.entered(ok ? out : "", ok);
}

// While a game is on, the console must not go to sleep, which would switch Wi-Fi off, and Wi-Fi goes before Bluetooth.
// In the menus the usual sleep settings apply.
static void keepAwake(bool playing) {
    appletSetAutoSleepDisabled(playing);
    appletSetMediaPlaybackState(playing);       // no dimming of the screen
    appletSetWirelessPriorityMode(playing ? AppletWirelessPriorityMode_OptimizedForWlan : AppletWirelessPriorityMode_Default);
}

// --- input ------------------------------------------------------------------

class Input {
public:
    Input() {
        padConfigureInput(1, HidNpadStyleSet_NpadStandard);
        padInitializeDefault(&pad_);
        hidInitializeTouchScreen();
        if (!kAbout.motion) return;
        hidGetSixAxisSensorHandles(&sensors_[0], 1, HidNpadIdType_Handheld, HidNpadStyleTag_NpadHandheld);
        hidGetSixAxisSensorHandles(&sensors_[1], 1, HidNpadIdType_No1, HidNpadStyleTag_NpadFullKey);
        hidGetSixAxisSensorHandles(&sensors_[2], 2, HidNpadIdType_No1, HidNpadStyleTag_NpadJoyDual);
        for (auto& s : sensors_) hidStartSixAxisSensor(s);
    }
    void poll(Program& program, float dt) {
        HidTouchScreenState touch{};
        hidGetTouchScreenStates(&touch, 1);
        std::map<int, int> now;             // number of the system -> ours
        for (int i = 0; i < touch.count; ++i) {
            const int id = (int)touch.touches[i].finger_id;
            auto old = fingers_.find(id);
            int number = old == fingers_.end() ? -1 : old->second;
            for (int n = 0; number < 0; ++n)
                if (std::none_of(fingers_.begin(), fingers_.end(), [&](auto& f) { return f.second == n; }) &&
                    std::none_of(now.begin(), now.end(), [&](auto& f) { return f.second == n; })) number = n;
            now[id] = number;
            program.touch(number, true, (float)touch.touches[i].x, (float)touch.touches[i].y);
        }
        for (auto& f : fingers_) if (!now.count(f.first)) program.touch(f.second, false, 0, 0);
        fingers_ = now;

        padUpdate(&pad_);
        const u64 down = padGetButtonsDown(&pad_), up = padGetButtonsUp(&pad_);
        static const std::pair<u64, Button> buttons[] = {
            {HidNpadButton_A, Button::Accept}, {HidNpadButton_B, Button::Back}, {HidNpadButton_Plus, Button::Menu}, {HidNpadButton_X, Button::Extra},
            {HidNpadButton_Y, Button::View}, {HidNpadButton_Minus, Button::Address}, {HidNpadButton_L | HidNpadButton_ZL, Button::LeftShoulder},
            {HidNpadButton_R | HidNpadButton_ZR, Button::RightShoulder}, {HidNpadButton_Up, Button::Up}, {HidNpadButton_Down, Button::Down},
            {HidNpadButton_Left, Button::Left}, {HidNpadButton_Right, Button::Right}};
        for (auto& b : buttons) {
            if (down & b.first) program.button(b.second, true);
            if (up & b.first) program.button(b.second, false);
        }
        if (kAbout.motion) tilt(program);
        float sx = 0, sy = 0, one[4] = {};
        for (int i = 0; i < 2; ++i) {
            const HidAnalogStickState s = padGetStickPos(&pad_, i);
            const float x = s.x / 32767.f, y = -s.y / 32767.f, len = std::hypot(x, y);
            if (len > 0.15f) { sx += one[i * 2] = x * len; sy += one[i * 2 + 1] = y * len; }
        }
        program.sticks(one[0], one[1], one[2], one[3]);
        program.stick(std::clamp(sx, -1.f, 1.f), std::clamp(sy, -1.f, 1.f), dt);
    }
    void refresh() { padUpdate(&pad_); }        // buttons released while the keyboard was open are not reported
private:
    // The console itself, a Pro Controller or the right Joy-Con of a pair.
    void tilt(Program& program) {
        const u32 style = padGetStyleSet(&pad_), attributes = padGetAttributes(&pad_);
        const int which = style & HidNpadStyleTag_NpadHandheld ? 0 : style & HidNpadStyleTag_NpadFullKey ? 1 : attributes & HidNpadAttribute_IsRightConnected ? 3 : 2;
        HidSixAxisSensorState s{};
        if (!hidGetSixAxisSensorStates(sensors_[which], &s, 1) || !s.sampling_number) return;
        const HidVector& a = s.acceleration;
        const HidVector& w = s.angular_velocity;            // in full turns
        constexpr float turn = 6.2831853f;
        program.motion({{a.x, a.y, a.z}, {a.x, a.y, a.z}, {w.x * turn, w.y * turn, w.z * turn}});
    }

    HidSixAxisSensorHandle sensors_[4]{};
    PadState pad_;
    std::map<int, int> fingers_;
};

// --- vibration --------------------------------------------------------------

class Vibration {
public:
    void begin(int ms) { until_ = seconds() + std::max(ms, 40) * 0.001; if (!on_) send(on_ = true); }       // a shorter one is not felt
    void tick() { if (on_ && seconds() >= until_) send(on_ = false); }
    void end() { if (on_) send(on_ = false); }
private:
    void send(bool on) {
        static const std::pair<HidNpadIdType, HidNpadStyleTag> kinds[] = {{HidNpadIdType_Handheld, HidNpadStyleTag_NpadHandheld}, {HidNpadIdType_No1, HidNpadStyleTag_NpadJoyDual},
                                                                          {HidNpadIdType_No1, HidNpadStyleTag_NpadFullKey}};
        HidVibrationValue v[2];
        for (auto& x : v) { x.amp_low = x.amp_high = on ? 0.35f : 0; x.freq_low = 160; x.freq_high = 320; }
        for (int i = 0; i < 3; ++i) {
            if (!(hidGetNpadStyleSet(kinds[i].first) & kinds[i].second)) continue;
            if (!ready_[i]) ready_[i] = R_SUCCEEDED(hidInitializeVibrationDevices(devices_[i], 2, kinds[i].first, kinds[i].second));
            if (ready_[i]) hidSendVibrationValues(devices_[i], v, 2);
        }
    }
    HidVibrationDeviceHandle devices_[3][2]{};
    bool ready_[3] = {}, on_ = false;
    double until_ = 0;
};

// ----------------------------------------------------------------------------

int main(int, char**) {
    appletSetFocusHandlingMode(AppletFocusHandlingMode_NoSuspend);     // stay connected in the HOME menu
    SocketInitConfig config = *socketGetDefaultInitConfig();
    config.udp_rx_buf_size = 0x20000;                                  // for the largest packets
    const bool sockets = R_SUCCEEDED(socketInitialize(&config));
    {
        System system;
        system.data = system.saves = std::string("sdmc:/switch/") + kAbout.folder + "/";
        system.width = kWidth;
        system.height = kHeight;
        system.nintendo = true;
        system.device = "Nintendo Switch";
        system.language = systemLanguage();
        system.random = [](void* to, size_t size) { randomGet(to, size); };
        Vibration vibration;
        system.vibrate = [&vibration](int ms) { vibration.begin(ms); };
        // As an applet in the album there is far less memory.
        system.pictureMemory = appletGetAppletType() == AppletType_Application ? 512u << 20 : 128u << 20;
        network(system);
        Raster gpu(onAllCores);
        Mixer mixer;
        mixer.load(soundFiles(system));
        auto program = createProgram({system, gpu, mixer, [] { return std::make_unique<kip::BsdUdp>(); }});
        AudioOutput audio(mixer);
        audio.start();
        Input input;

        Framebuffer fb;
        framebufferCreate(&fb, nwindowGetDefault(), kWidth, kHeight, PIXEL_FORMAT_RGBA_8888, 2);
        framebufferMakeLinear(&fb);

        double last = seconds();
        bool awake = false;
        while (appletMainLoop() && !program->quitting()) {
            const double now = seconds();
            input.poll(*program, (float)std::min(now - last, 0.1));
            last = now;
            program->update(now);
            vibration.tick();
            if (program->playing() != awake) keepAwake(awake = program->playing());
            u32 stride;
            auto* pixels = (uint32_t*)framebufferBegin(&fb, &stride);
            program->draw();
            gpu.finish(pixels, kWidth, kHeight, (int)(stride / 4));     // the same memory every time, so nothing to do when nothing moves
            framebufferEnd(&fb);
            TextRequest request;
            if (program->textWanted(request)) {
                vibration.end();
                askText(*program, request);
                input.refresh();
                last = seconds();
            }
        }
        vibration.end();
        // Lets the console know before the sockets are closed.
        program->leave();
        for (const double end = seconds() + 0.6; seconds() < end;) { program->network(seconds()); svcSleepThread(10000000); }
        framebufferClose(&fb);
        audio.stop();
        keepAwake(false);
    }
    if (sockets) socketExit();
    return 0;
}
