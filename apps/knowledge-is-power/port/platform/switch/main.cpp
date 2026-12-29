// Nintendo Switch front end: software canvas in the framebuffer, touch or stick-driven cursor,
// system keyboard, BSD sockets and audout.
#include "../common/app.hpp"
#include "../platform.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <malloc.h>
#include <switch.h>

using namespace kip;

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
        if (R_FAILED(threadCreate(&thread_, &AudioOutput::entry, this, nullptr, 0x8000, 0x2B, -2))) { run_ = false; return; }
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
    // Languages of the game that the system names differently.
    if (name == "es-419") name = "es-mx";
    if (name == "en-gb") name = "en";
    return name;
}

static uint32_t subnetBroadcast() {
    u32 address = 0, mask = 0, gateway, dns1, dns2;
    if (R_FAILED(nifmInitialize(NifmServiceType_User))) return 0;
    bool ok = R_SUCCEEDED(nifmGetCurrentIpConfigInfo(&address, &mask, &gateway, &dns1, &dns2));
    nifmExit();
    return ok && address ? __builtin_bswap32(address | ~mask) : 0;
}

struct Pump { Client& client; std::atomic<bool> run; };

static void pump(void* p) {
    auto* w = static_cast<Pump*>(p);
    while (w->run) { w->client.tick(seconds()); svcSleepThread(16000000); }
}

// The keyboard blocks the main thread for as long as the player types. Meanwhile a worker keeps
// the session ticking; without heartbeats the PS4 would drop the player after 17 seconds.
static void askText(App& app, const App::TextRequest& request) {
    Pump worker{app.client, {true}};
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
    app.ui.entered(ok ? out : "");
}

// While a game is on, the console must not go to sleep, which would switch Wi-Fi off, and Wi-Fi
// goes before Bluetooth. In the menus the usual sleep settings apply.
static void keepAwake(bool playing) {
    appletSetAutoSleepDisabled(playing);
    appletSetMediaPlaybackState(playing);       // no screen dimming between questions
    appletSetWirelessPriorityMode(playing ? AppletWirelessPriorityMode_OptimizedForWlan : AppletWirelessPriorityMode_Default);
}

// --- input ------------------------------------------------------------------

class Input {
public:
    Input() {
        padConfigureInput(1, HidNpadStyleSet_NpadStandard);
        padInitializeDefault(&pad_);
        hidInitializeTouchScreen();
    }
    void poll(App& app, float dt) {
        const float k = 1080.f / kHeight;
        HidTouchScreenState touch{};
        hidGetTouchScreenStates(&touch, 1);
        Pointer::Touches now;
        for (int i = 0; i < touch.count; ++i) now[(int)touch.touches[i].finger_id] = {touch.touches[i].x * k, touch.touches[i].y * k};
        app.pointer.touch(app.ui, now);

        padUpdate(&pad_);
        u64 down = padGetButtonsDown(&pad_), up = padGetButtonsUp(&pad_), held = padGetButtons(&pad_);
        float sx = 0, sy = 0;
        for (int i = 0; i < 2; ++i) {
            HidAnalogStickState s = padGetStickPos(&pad_, i);
            float x = s.x / 32767.f, y = -s.y / 32767.f, len = std::hypot(x, y);
            if (len > 0.15f) { sx += x * len; sy += y * len; }
        }
        if (held & HidNpadButton_Left) sx -= 0.6f;
        if (held & HidNpadButton_Right) sx += 0.6f;
        if (held & HidNpadButton_Up) sy -= 0.6f;
        if (held & HidNpadButton_Down) sy += 0.6f;
        app.pointer.cursor(app.ui, sx, sy, dt, down & HidNpadButton_A, held & HidNpadButton_A, up & HidNpadButton_A);
        if (down & HidNpadButton_B) app.ui.back();
        if (down & HidNpadButton_Plus) app.ui.menu();
    }
    void refresh() { padUpdate(&pad_); }        // buttons released while the keyboard was open are not reported
private:
    PadState pad_;
};

// ----------------------------------------------------------------------------

int main(int, char**) {
    appletSetFocusHandlingMode(AppletFocusHandlingMode_NoSuspend);     // stay connected in the HOME menu
    bool sockets = R_SUCCEEDED(socketInitializeDefault());
    bool fonts = R_SUCCEEDED(plInitialize(PlServiceType_User));

    {
        App app({kSwitchRoot, kSwitchRoot, kWidth, kHeight, "Nintendo Switch", "Horizon", systemLanguage(), subnetBroadcast(),
                 seconds, [](void* to, size_t size) { randomGet(to, size); }, onAllCores});
        app.canvas.preload();
        if (fonts)
            for (int type : {PlSharedFontType_Standard, PlSharedFontType_NintendoExt, PlSharedFontType_KO}) {
                PlFontData data;
                if (R_SUCCEEDED(plGetSharedFontByType(&data, (PlSharedFontType)type)))
                    app.canvas.addFallbackFont((const uint8_t*)data.address, data.size);
            }
        app.mixer.preload();
        AudioOutput audio(app.mixer);
        audio.start();
        Input input;

        Framebuffer fb;
        framebufferCreate(&fb, nwindowGetDefault(), kWidth, kHeight, PIXEL_FORMAT_RGBA_8888, 2);
        framebufferMakeLinear(&fb);

        double last = seconds();
        bool awake = false;
        while (appletMainLoop() && !app.quitting()) {
            double now = seconds();
            input.poll(app, (float)std::min(now - last, 0.1));
            last = now;
            app.update(now);
            if (app.playing() != awake) keepAwake(awake = app.playing());
            u32 stride;
            auto* pixels = (uint32_t*)framebufferBegin(&fb, &stride);
            app.draw(pixels, (int)(stride / 4));
            framebufferEnd(&fb);
            App::TextRequest request;
            if (app.textWanted(request)) {
                app.pointer.reset(app.ui);
                askText(app, request);
                input.refresh();
                last = seconds();
            }
        }
        // Tell the console that this player is gone before closing the sockets.
        app.client.leave();
        for (double end = seconds() + 0.6; seconds() < end;) { app.client.tick(seconds()); svcSleepThread(10000000); }
        framebufferClose(&fb);
        audio.stop();
        keepAwake(false);
    }

    if (fonts) plExit();
    if (sockets) socketExit();
    return 0;
}
