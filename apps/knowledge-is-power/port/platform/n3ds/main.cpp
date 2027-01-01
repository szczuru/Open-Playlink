// New Nintendo 3DS front end: two screens put together by the graphics chip (n3ds_gpu.cpp), the touch screen or a
// cursor moved with the Circle Pad, the system keyboard, BSD sockets and the DSP.
#include "../common/app.hpp"
#include "../common/pak_files.hpp"
#include "../platform.hpp"
#include "n3ds_camera.hpp"
#include "n3ds_gpu.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <malloc.h>

#include <3ds.h>
#include <arpa/inet.h>
#include <netinet/in.h>

#ifdef KIP_ROBOT      // a build for tests, which plays by itself
#include "../../tests/n3ds_robot.hpp"
#endif

using namespace kip;

// Memory that the graphics chip can read: pictures, corners and the camera. The rest is for everything else.
u32 __ctru_linear_heap_size = 22u << 20;
#ifdef KIP_ROBOT        // as little memory as the program may ever get
u32 __ctru_heap_size = 36u << 20;
#endif
extern "C" u32 __stacksize__;
u32 __stacksize__ = 512 * 1024;

static double seconds() { return (double)svcGetSystemTick() / SYSCLOCK_ARM11; }

static void randomBytes(void* to, size_t size) {
    static const bool ready = R_SUCCEEDED(psInit());
    if (ready && R_SUCCEEDED(PS_GenerateRandomBytes(to, size))) return;
    uint64_t s = svcGetSystemTick() ^ osGetTime() << 20;        // good enough to tell two players apart
    for (size_t i = 0; i < size; ++i) {
        s += 0x9E3779B97F4A7C15ull;
        uint64_t z = (s ^ s >> 30) * 0xBF58476D1CE4E5B9ull;
        static_cast<uint8_t*>(to)[i] = (uint8_t)((z ^ z >> 27) >> 24);
    }
}

// --- cores ------------------------------------------------------------------

struct CoreJob { const std::function<void(int)>* work; int part; };

static void onAllCores(int parts, const std::function<void(int)>& work) {
    Thread helper = nullptr;
    CoreJob job{&work, 1};
    if (parts > 1) helper = threadCreate([](void* p) { auto* j = static_cast<CoreJob*>(p); (*j->work)(j->part); }, &job, 192 * 1024, 0x30, 2, false);
    work(0);        // the strips are shared out by a counter, so this finishes everything by itself if need be
    if (helper) { threadJoin(helper, U64_MAX); threadFree(helper); }
}

// --- sound ------------------------------------------------------------------

// The DSP needs a file with its program, which the player gets from the console once (see the instructions).
class AudioOutput {
public:
    explicit AudioOutput(Mixer& mixer) : mixer_(mixer) {}
    bool start() {
        if (R_FAILED(ndspInit())) return false;
        data_ = (int16_t*)linearAlloc(2 * kFrames * sizeof(int16_t));
        if (!data_) { ndspExit(); return false; }
        memset(data_, 0, 2 * kFrames * sizeof(int16_t));
        ndspSetOutputMode(NDSP_OUTPUT_STEREO);
        ndspChnReset(0);
        ndspChnSetInterp(0, NDSP_INTERP_LINEAR);
        ndspChnSetRate(0, (float)mixer_.rate);
        ndspChnSetFormat(0, NDSP_FORMAT_MONO_PCM16);
        float mix[12] = {0.8f, 0.8f};
        ndspChnSetMix(0, mix);
        for (int i = 0; i < 2; ++i) {
            buffers_[i].data_vaddr = data_ + i * kFrames;
            buffers_[i].nsamples = kFrames;
            DSP_FlushDataCache(data_ + i * kFrames, kFrames * sizeof(int16_t));
            ndspChnWaveBufAdd(0, &buffers_[i]);
        }
        run_ = true;
        ndspSetCallback([](void* p) { static_cast<AudioOutput*>(p)->fill(); }, this);
        return true;
    }
    void stop() {
        if (!run_.exchange(false)) return;
        ndspSetCallback(nullptr, nullptr);
        ndspChnReset(0);
        ndspExit();
        linearFree(data_);
    }
private:
    static constexpr int kFrames = 512;
    void fill() {       // on the thread of the sound library, every 5 ms
        if (!run_) return;
        for (ndspWaveBuf& b : buffers_) {
            if (b.status != NDSP_WBUF_DONE) continue;
            mixer_.mix(b.data_pcm16, kFrames);
            DSP_FlushDataCache(b.data_pcm16, kFrames * sizeof(int16_t));
            ndspChnWaveBufAdd(0, &b);
        }
    }
    Mixer& mixer_;
    std::atomic<bool> run_{false};
    int16_t* data_ = nullptr;
    ndspWaveBuf buffers_[2] = {};
};

// --- system services --------------------------------------------------------

static std::string systemLanguage() {
    u8 id = CFG_LANGUAGE_EN;
    if (R_SUCCEEDED(cfguInit())) { CFGU_GetSystemLanguage(&id); cfguExit(); }
    switch (id) {
    case CFG_LANGUAGE_FR: return "fr";
    case CFG_LANGUAGE_DE: return "de";
    case CFG_LANGUAGE_IT: return "it";
    case CFG_LANGUAGE_ES: return "es";
    case CFG_LANGUAGE_NL: return "nl";
    case CFG_LANGUAGE_PT: return "pt";
    case CFG_LANGUAGE_RU: return "ru";
    default: return "en";
    }
}

struct Network {
    uint32_t own = 0, mask = 0;
    bool start() {
        constexpr u32 kSize = 0x100000;
        memory = memalign(0x1000, kSize);
        if (!memory || R_FAILED(socInit((u32*)memory, kSize))) { free(memory); memory = nullptr; return false; }
        in_addr a{}, m{}, b{};
        if (SOCU_GetIPInfo(&a, &m, &b) >= 0) { own = ntohl(a.s_addr); mask = ntohl(m.s_addr); }
        // StreetPass and downloads of the system would take the radio away from the game for moments.
        quiet = R_SUCCEEDED(ndmuInit());
        if (quiet) { NDMU_EnterExclusiveState(NDM_EXCLUSIVE_STATE_INFRASTRUCTURE); NDMU_LockState(); }
        return true;
    }
    void stop() {
        if (quiet) { NDMU_UnlockState(); NDMU_LeaveExclusiveState(); ndmuExit(); }
        if (memory) { socExit(); free(memory); }
    }
    uint32_t broadcast() const { return own && mask ? own | ~mask : 0; }
private:
    void* memory = nullptr;
    bool quiet = false;
};

// The letters that the fonts of the game lack, e.g. Greek ones, come from the font of the system.
static bool systemGlyph(unsigned cp, SoftCanvas::SystemGlyph& out) {
    static const bool mapped = R_SUCCEEDED(fontEnsureMapped());
    if (!mapped) return false;
    CFNT_s* font = fontGetSystemFont();
    const int index = fontGlyphIndexFromCodePoint(font, cp);
    const TGLP_s* sheets = fontGetGlyphInfo(font);
    if (index < 0 || index == fontGetInfo(font)->alterCharIndex || sheets->sheetFmt != GPU_A4) return false;
    const charWidthInfo_s* width = fontGetCharWidthInfo(font, index);
    const int perSheet = sheets->nRows * sheets->nLines, cell = index % perSheet;
    const int x0 = cell % sheets->nRows * (sheets->cellWidth + 1) + 1, y0 = cell / sheets->nRows * (sheets->cellHeight + 1) + 1;
    const uint8_t* data = (const uint8_t*)fontGetGlyphSheetTex(font, index / perSheet);
    out.w = width->glyphWidth;
    out.h = sheets->cellHeight;
    out.left = width->left;
    out.top = -sheets->baselinePos;
    out.advance = width->charWidth;
    out.line = fontGetInfo(font)->lineFeed * 0.92f;
    out.a.resize((size_t)out.w * out.h);
    for (int y = 0; y < out.h; ++y)
        for (int x = 0; x < out.w; ++x) {
            const int X = x0 + x, Y = y0 + y, i = X & 7, j = Y & 7;
            const int in = (i & 1) | (j & 1) << 1 | (i & 2) << 1 | (j & 2) << 2 | (i & 4) << 2 | (j & 4) << 3;
            const size_t at = (size_t)(Y / 8 * (sheets->sheetWidth / 8) + X / 8) * 64 + in;
            out.a[(size_t)y * out.w + x] = (uint8_t)((data[at / 2] >> (at & 1) * 4 & 15) * 17);
        }
    return true;
}

// While the keyboard or the HOME Menu holds up the main loop, this answers the console, which would drop the player otherwise.
class Stand {
public:
    explicit Stand(App& app) : app_(app) {}
    void begin() {
        if (thread_) return;
        run_ = true;
        thread_ = threadCreate([](void* p) {
            Stand& s = *static_cast<Stand*>(p);
            while (s.run_) { s.app_.client.tick(seconds()); svcSleepThread(15000000LL); }
        }, this, 192 * 1024, 0x2F, -2, false);
    }
    void end() {
        run_ = false;
        if (!thread_) return;
        threadJoin(thread_, U64_MAX);
        threadFree(thread_);
        thread_ = nullptr;
    }
private:
    App& app_;
    std::atomic<bool> run_{false};
    Thread thread_ = nullptr;
};

static void askText(App& app, Stand& stand, const App::TextRequest& r) {
    static SwkbdState keyboard;
    char typed[256] = {};
    swkbdInit(&keyboard, r.address ? SWKBD_TYPE_NUMPAD : SWKBD_TYPE_NORMAL, 2, std::min(r.maxLength, 60));
    if (r.address) swkbdSetNumpadKeys(&keyboard, '.', 0);
    swkbdSetHintText(&keyboard, r.title.c_str());
    swkbdSetInitialText(&keyboard, r.initial.c_str());
    swkbdSetValidation(&keyboard, SWKBD_NOTEMPTY_NOTBLANK, 0, 0);
    swkbdSetFeatures(&keyboard, SWKBD_DARKEN_TOP_SCREEN);
    stand.begin();
    const SwkbdButton button = swkbdInputText(&keyboard, typed, sizeof typed);
    stand.end();
    app.ui.entered(button == SWKBD_BUTTON_CONFIRM ? typed : "");
}

// --- input ------------------------------------------------------------------

static void readInput(App& app, float dt) {
    hidScanInput();
    const u32 down = hidKeysDown(), held = hidKeysHeld(), up = hidKeysUp();
    Pointer::Touches fingers;
    if (held & KEY_TOUCH) {
        touchPosition at;
        hidTouchRead(&at);
        fingers[0] = {(at.px + 0.5f) * Ui::kBottomWidth / N3dsGpu::kBottom, (at.py + 0.5f) * 1080 / N3dsGpu::kHigh};
    }
    app.pointer.touch(app.ui, fingers);

    const bool guess = app.client.state().screen == Screen::Guesstimate;
    circlePosition pad;
    hidCircleRead(&pad);
    float x = pad.dx / 150.f, y = -pad.dy / 150.f;
    const float length = std::hypot(x, y);
    if (length < 0.2f) x = y = 0; else { x *= std::min(1.f, length); y *= std::min(1.f, length); }
    static float repeat = 0;
    if (guess) {        // the keys move the slider by one step
        const int way = (held & KEY_DRIGHT ? 1 : 0) - (held & KEY_DLEFT ? 1 : 0);
        if (down & (KEY_DRIGHT | KEY_DLEFT)) { app.ui.nudge(way); repeat = 0.35f; }
        else if (way && (repeat -= dt) < 0) { app.ui.nudge(way); repeat = 0.04f; }
    } else {
        if (held & KEY_DLEFT) x -= 0.55f;
        if (held & KEY_DRIGHT) x += 0.55f;
    }
    if (held & KEY_DUP) y -= 0.55f;
    if (held & KEY_DDOWN) y += 0.55f;
    app.pointer.cursor(app.ui, x, y, dt, down & KEY_A, held & KEY_A, up & KEY_A);
    if (down & KEY_B) app.ui.back();
    if (down & KEY_START) app.ui.menu();
    if (down & (KEY_L | KEY_R)) app.ui.shoot();
}

// ----------------------------------------------------------------------------

static void explain(const char* text) {
    consoleInit(GFX_TOP, nullptr);
    printf("\n\n%s\n\n  START = koniec / exit\n", text);
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) break;
        gfxFlushBuffers();
        gfxSwapBuffers();
        gspWaitForVBlank();
    }
}

static size_t heapLeft() { return envGetHeapSize() - mallinfo().uordblks; }

static void run(IFiles& files, Network& network) {
    consoleInit(GFX_TOP, nullptr);
    printf("\x1b[14;12H%s\x1b[16;17HLadowanie... / Loading...", kGameName);
    gfxFlushBuffers();
    gfxSwapBuffers();

    static N3dsGpu gpu;
    const size_t pictures = std::min<size_t>(18u << 20, linearSpaceFree() > (10u << 20) ? linearSpaceFree() - (4u << 20) : 4u << 20);
    N3dsCamera camera;
    {
    App app({kN3dsRoot, kN3dsRoot, N3dsGpu::kTop, N3dsGpu::kHigh, "New Nintendo 3DS", "3DS", systemLanguage(), network.broadcast(), seconds, randomBytes, onAllCores,
             &gpu, &camera, &files, N3dsGpu::kBottom});
    auto& canvas = static_cast<GpuCanvas&>(app.canvas);
    canvas.systemGlyph = systemGlyph;
    // How much there is depends on the title that the Homebrew Launcher has taken over: 64 MB in all, or nearly twice as much.
    const bool roomy = heapLeft() > (50u << 20);
    canvas.imageBudget = roomy ? 32u << 20 : 13u << 20;
    canvas.sheetBudget = 1u << 20;
    canvas.textureBudget = pictures;
    canvas.largestSide = N3dsGpu::kLargest;
    canvas.makeBudget = 0.008;          // a new screen fills up over a few frames, and nothing stops
    app.mixer.rate = 24000;             // the speakers do not play more
    app.mixer.channels = 1;
    app.preload();
    app.link.log("memory, MB: " + std::to_string(envGetHeapSize() >> 20) + ", left: " + std::to_string(heapLeft() >> 20) + ", for pictures: " + std::to_string(pictures >> 20));
    if (network.own) app.discovery.sweep(network.own, network.mask);
    AudioOutput audio(app.mixer);
    if (!audio.start()) app.link.log("no sound: sdmc:/3ds/dspfirm.cdc is missing");
    Stand stand(app);
    aptHookCookie hook;
    struct Held { Stand& stand; App& app; } held{stand, app};
    aptHook(&hook, [](APT_HookType what, void* p) {
        Held& h = *static_cast<Held*>(p);
        if (what == APTHOOK_ONSUSPEND) h.stand.begin();
        else if (what == APTHOOK_ONRESTORE || what == APTHOOK_ONEXIT) h.stand.end();
        else if (what == APTHOOK_ONWAKEUP) h.app.wake();
    }, &held);

    if (gpu.start(pictures)) {
        double last = seconds();
        for (unsigned tick = 0; aptMainLoop() && !app.quitting(); ++tick) {
            const double now = seconds();
            readInput(app, (float)std::min(now - last, 0.1));
            last = now;
#ifdef KIP_ROBOT
            robot(app, now);
#endif
            if (!roomy) {       // the camera and the search for the face take some 10 MB
                const Screen at = app.client.state().screen;
                canvas.imageBudget = (at == Screen::NameEntry || at == Screen::Avatar || at == Screen::Portrait || at == Screen::ConfirmProfile ? 7u : 13u) << 20;
            }
            app.update(now);
            aptSetSleepAllowed(!app.playing());     // with the lid closed the console would drop the player
            const bool deep = osGet3DSliderState() > 0.02f;
            const bool other = deep != gpu.deep;
            if (other) { gpu.deep = deep; gfxSet3D(deep); }
            app.drawBoth(tick % 2 == 0 || other);            // the upper screen 30 times a second, the one under the finger 60
            gpu.finish();
            App::TextRequest request;
            if (app.textWanted(request)) {
                app.pointer.reset(app.ui);
                askText(app, stand, request);
            }
        }
    }
    stand.end();
    aptUnhook(&hook);
    aptSetSleepAllowed(true);
    app.link.log("memory left, MB: " + std::to_string(heapLeft() >> 20));
    // Tell the console that this player is gone before closing the sockets.
    app.client.leave();
    for (double end = seconds() + 0.6; seconds() < end;) { app.client.tick(seconds()); svcSleepThread(10000000LL); }
    audio.stop();
    }       // the canvas gives its pictures back here
    gpu.stop();
}

int main(int, char**) {
    gfxInitDefault();
    bool fast = false;
    APT_CheckNew3DS(&fast);
    PakFiles files;
    Network network;
    if (!fast) explain("  Ta gra potrzebuje konsoli New Nintendo 3DS.\n\n  This game needs a New Nintendo 3DS.");
    else if (!files.open(std::string(kN3dsRoot) + "assets.pak"))
        explain("  Brak zasobow gry / No game assets:\n  sdmc:/3ds/" KIP_DATA "/assets.pak\n\n  https://szczuru.github.io/Open-Playlink/");
    else if (!network.start()) explain("  Brak sieci Wi-Fi / No Wi-Fi");
    else {
        osSetSpeedupEnable(true);       // 804 MHz and the second cache
        run(files, network);
    }
    network.stop();
    gfxExit();
    return 0;
}
