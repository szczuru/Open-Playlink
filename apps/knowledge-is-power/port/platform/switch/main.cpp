// Nintendo Switch front end: software canvas in the framebuffer, touch or stick-driven cursor,
// system keyboard, BSD sockets and audout.
#include "../common/bsd_udp.hpp"
#include "../common/mixer.hpp"
#include "../common/soft_canvas.hpp"
#include "../common/stdio_files.hpp"
#include "../platform.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <malloc.h>
#include <switch.h>
#include <sys/stat.h>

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

// The console knows a player by this id, so it has to survive restarts. It is random, not a hardware id.
static std::string deviceUid() {
    const char* path = "sdmc:/switch/kip/device_id.txt";
    char id[33] = {};
    if (FILE* f = fopen(path, "rb")) {
        size_t n = fread(id, 1, 32, f);
        fclose(f);
        if (n == 32 && strspn(id, "0123456789abcdef") == 32) return id;
    }
    u8 r[16];
    randomGet(r, sizeof r);
    for (int i = 0; i < 16; ++i) snprintf(id + i * 2, 3, "%02x", r[i]);
    mkdir("sdmc:/switch", 0777);
    mkdir("sdmc:/switch/kip", 0777);
    if (FILE* f = fopen(path, "wb")) { fwrite(id, 1, 32, f); fclose(f); }
    return id;
}

static const char* kLanguageFile = "sdmc:/switch/kip/language.txt";

static std::string loadLanguage() {
    char s[9] = {};
    if (FILE* f = fopen(kLanguageFile, "rb")) { fread(s, 1, 8, f); fclose(f); }
    s[strspn(s, "abcdefghijklmnopqrstuvwxyz-")] = 0;
    return s;
}

static const char* kAddressFile = "sdmc:/switch/kip/last_ip.txt";

static std::string loadAddress() {
    char s[17] = {};
    if (FILE* f = fopen(kAddressFile, "rb")) { fread(s, 1, 15, f); fclose(f); }
    s[strspn(s, "0123456789.")] = 0;
    return s;
}

static uint32_t subnetBroadcast() {
    u32 address = 0, mask = 0, gateway, dns1, dns2;
    if (R_FAILED(nifmInitialize(NifmServiceType_User))) return 0;
    bool ok = R_SUCCEEDED(nifmGetCurrentIpConfigInfo(&address, &mask, &gateway, &dns1, &dns2));
    nifmExit();
    return ok && address ? __builtin_bswap32(address | ~mask) : 0;
}

class SwitchHost : public IHost {
public:
    void requestText(const std::string& title, const std::string& initial, int maxLength, bool address) override {
        title_ = title;
        initial_ = initial;
        max_ = maxLength;
        address_ = address;
        pending_ = true;
    }
    void quit() override { quit_ = true; }
    void setLanguage(const std::string& code) override { language(code); }
    std::function<void(const std::string&)> language;
    bool quitting() const { return quit_; }
    bool keyboardWanted() const { return pending_; }

    // The keyboard blocks the main thread for as long as the player types. Meanwhile a worker keeps
    // the session ticking; without heartbeats the PS4 would drop the player after 17 seconds.
    void serveKeyboard(Client& client, Ui& ui) {
        if (!pending_) return;
        pending_ = false;
        Worker worker{client, {true}};
        Thread thread;
        bool threaded = R_SUCCEEDED(threadCreate(&thread, &SwitchHost::pump, &worker, nullptr, 0x20000, 0x2C, -2));
        if (threaded && R_FAILED(threadStart(&thread))) { threadClose(&thread); threaded = false; }

        SwkbdConfig k;
        char out[256] = {};
        bool ok = false;
        if (R_SUCCEEDED(swkbdCreate(&k, 0))) {
            swkbdConfigMakePresetDefault(&k);
            if (address_) {
                swkbdConfigSetType(&k, SwkbdType_NumPad);
                swkbdConfigSetLeftOptionalSymbolKey(&k, ".");
            }
            swkbdConfigSetHeaderText(&k, title_.c_str());
            swkbdConfigSetInitialText(&k, initial_.c_str());
            swkbdConfigSetStringLenMax(&k, max_);
            ok = R_SUCCEEDED(swkbdShow(&k, out, sizeof out));
            swkbdClose(&k);
        }
        if (threaded) {
            worker.run = false;
            threadWaitForExit(&thread);
            threadClose(&thread);
        }
        ui.entered(ok ? out : "");
    }

private:
    struct Worker { Client& client; std::atomic<bool> run; };
    static void pump(void* p) {
        auto* w = static_cast<Worker*>(p);
        while (w->run) { w->client.tick(seconds()); svcSleepThread(16000000); }
    }
    std::string title_, initial_;
    int max_ = 0;
    bool address_ = false, pending_ = false, quit_ = false;
};

// --- input ------------------------------------------------------------------

class Input {
public:
    Input() {
        padConfigureInput(1, HidNpadStyleSet_NpadStandard);
        padInitializeDefault(&pad_);
        hidInitializeTouchScreen();
    }
    void poll(Ui& ui, float dt) {
        const float k = 1080.f / kHeight;
        HidTouchScreenState touch{};
        hidGetTouchScreenStates(&touch, 1);
        std::map<int, std::pair<float, float>> now;
        for (int i = 0; i < touch.count; ++i) now[(int)touch.touches[i].finger_id] = {touch.touches[i].x * k, touch.touches[i].y * k};
        for (auto& f : fingers_) if (!now.count(f.first)) ui.up(f.first, f.second.first, f.second.second);
        for (auto& f : now) {
            if (fingers_.count(f.first)) ui.move(f.first, f.second.first, f.second.second);
            else ui.down(f.first, f.second.first, f.second.second);
        }
        fingers_ = now;
        if (!now.empty()) visible_ = false;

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
        bool moved = sx != 0 || sy != 0;
        if (moved || (down & HidNpadButton_A)) visible_ = true;
        x_ = std::clamp(x_ + sx * 1700 * dt, 0.f, 1919.f);
        y_ = std::clamp(y_ + sy * 1700 * dt, 0.f, 1079.f);
        if (down & HidNpadButton_A) ui.down(kPadFinger, x_, y_);
        else if (moved && (held & HidNpadButton_A)) ui.move(kPadFinger, x_, y_);
        if (up & HidNpadButton_A) ui.up(kPadFinger, x_, y_);
        if (down & HidNpadButton_B) ui.back();
        if (down & HidNpadButton_Plus) ui.menu();
    }
    void drawCursor(ICanvas& c) const {
        if (!visible_) return;
        c.round({x_ - 24, y_ - 24, 48, 48}, 24, {0, 0, 0, 0.8f});
        c.round({x_ - 17, y_ - 17, 34, 34}, 17, {1, 1, 1, 1});
    }
    // Buttons released while the keyboard was open are not reported.
    void reset(Ui& ui) {
        for (auto& f : fingers_) ui.up(f.first, -1, -1);
        fingers_.clear();
        ui.up(kPadFinger, -1, -1);
        padUpdate(&pad_);
    }
private:
    static constexpr int kPadFinger = 1000;
    PadState pad_;
    std::map<int, std::pair<float, float>> fingers_;
    float x_ = 960, y_ = 540;
    bool visible_ = false;
};

// ----------------------------------------------------------------------------

int main(int, char**) {
    appletSetFocusHandlingMode(AppletFocusHandlingMode_NoSuspend);     // stay connected in the HOME menu
    appletSetMediaPlaybackState(true);                                 // no screen dimming between questions
    bool sockets = R_SUCCEEDED(socketInitializeDefault());
    bool fonts = R_SUCCEEDED(plInitialize(PlServiceType_User));
    srand((unsigned)randomGet64());

    {
        StdioFiles files(kSwitchRoot);
        Assets assets(files);
        std::string language = loadLanguage();
        const bool chosen = !language.empty();
        if (!chosen) language = systemLanguage();
        assets.load(language);

        SoftCanvas canvas(assets, kWidth, kHeight);
        canvas.parallel = onAllCores;
        canvas.loadFonts();
        canvas.preload();
        if (fonts)
            for (int type : {PlSharedFontType_Standard, PlSharedFontType_NintendoExt, PlSharedFontType_KO}) {
                PlFontData data;
                if (R_SUCCEEDED(plGetSharedFontByType(&data, (PlSharedFontType)type)))
                    canvas.addFallbackFont((const uint8_t*)data.address, data.size);
            }

        Mixer mixer(assets);
        mixer.preload();
        AudioOutput audio(mixer);
        audio.start();

        BsdUdp sender, receiver, search;
        Transport link(sender, receiver);
        // Message names and sizes only: no player names, ids or addresses.
        FILE* logFile = fopen("sdmc:/switch/kip/log.txt", "wb");
        double started = seconds();
        link.log = [&](const std::string& s) {
            if (!logFile) return;
            fprintf(logFile, "%8.2f %s\n", seconds() - started, s.c_str());
            fflush(logFile);
        };
        DeviceInfo device;
        device.uid = deviceUid();
        device.model = "Nintendo Switch";
        device.type = "Handheld";
        device.os = "Horizon";
        device.culture = language;
        Client client(link, device);
        client.factCount = (int)assets.facts().size();
        client.onImage = [&](const std::string& guid, const wire::Bytes& data) { canvas.putImage("player:" + guid, data); };
        Discovery discovery(search);
        uint32_t broadcast = subnetBroadcast();
        discovery.addTarget(broadcast);
        link.log(broadcast ? "subnet broadcast known" : "subnet broadcast unknown");
        SwitchHost host;
        Ui ui(client, assets, discovery, host);
        client.sound = [&](const char* e) { if (!ui.muted) mixer.play(e); };
        client.portrait = [&] { return canvas.jpeg(512, [&](ICanvas& c) { ui.drawOwnPortrait(c, 512); }); };
        host.language = [&](const std::string& code) {
            assets.load(code);
            client.setCulture(code);
            client.factCount = (int)assets.facts().size();
            if (FILE* f = fopen(kLanguageFile, "wb")) { fwrite(code.data(), 1, code.size(), f); fclose(f); }
        };
        if (!chosen) ui.askLanguage();
        ui.lastAddress = loadAddress();
        std::string savedAddress = ui.lastAddress;
        size_t found = 0;
        Input input;

        Framebuffer fb;
        framebufferCreate(&fb, nwindowGetDefault(), kWidth, kHeight, PIXEL_FORMAT_RGBA_8888, 2);
        framebufferMakeLinear(&fb);

        double last = seconds();
        double drawSum = 0, drawMax = 0;
        int drawn = 0;
        while (appletMainLoop() && !host.quitting()) {
            double now = seconds();
            input.poll(ui, (float)std::min(now - last, 0.1));
            last = now;
            client.tick(now);
            ui.update(now);
            if (discovery.consoles().size() != found) {
                found = discovery.consoles().size();
                link.log("consoles found: " + std::to_string(found));
            }
            if (link.status() == ConnectionStatus::Connected && ui.lastAddress != savedAddress) {
                savedAddress = ui.lastAddress;
                if (FILE* f = fopen(kAddressFile, "wb")) { fwrite(savedAddress.data(), 1, savedAddress.size(), f); fclose(f); }
            }
            u32 stride;
            auto* pixels = (uint32_t*)framebufferBegin(&fb, &stride);
            canvas.setTarget(pixels, (int)(stride / 4));
            const double drawStart = seconds();
            ui.draw(canvas);
            input.drawCursor(canvas);
            const double took = (seconds() - drawStart) * 1000;
            drawSum += took;
            drawMax = std::max(drawMax, took);
            if (++drawn == 600) {
                link.log("draw ms: average " + std::to_string((int)(drawSum / drawn)) + ", slowest " + std::to_string((int)drawMax));
                drawSum = drawMax = 0;
                drawn = 0;
            }
            framebufferEnd(&fb);
            if (host.keyboardWanted()) {
                input.reset(ui);
                host.serveKeyboard(client, ui);
                last = seconds();
            }
        }
        // Tell the console that this player is gone before closing the sockets.
        client.leave();
        for (double end = seconds() + 0.6; seconds() < end;) { client.tick(seconds()); svcSleepThread(10000000); }
        link.log = nullptr;
        if (logFile) fclose(logFile);
        framebufferClose(&fb);
        audio.stop();
    }

    if (fonts) plExit();
    if (sockets) socketExit();
    appletSetMediaPlaybackState(false);
    return 0;
}
