// PS Vita front end: the graphics chip puts the screens together (vita_gpu.hpp), touch or stick-driven cursor,
// the system keyboard dialog, BSD sockets and sceAudioOut.
#include "../../core/text.hpp"
#include "../common/app.hpp"
#include "../platform.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include <arpa/inet.h>
#include <psp2/apputil.h>
#include <psp2/audioout.h>
#include <psp2/common_dialog.h>
#include <psp2/ctrl.h>
#include <psp2/ime_dialog.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/rng.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/net/net.h>
#include <psp2/net/netctl.h>
#include <psp2/power.h>
#include <psp2/sysmodule.h>
#include <psp2/system_param.h>
#include <psp2/touch.h>
#include <vita2d.h>

#include "vita_camera.hpp"
#include "vita_gpu.hpp"

using namespace kip;

// Read by the C runtime. The heap needs the extended memory mode that the Makefile puts into param.sfo.
extern "C" {
int _newlib_heap_size_user = 224 * 1024 * 1024;
unsigned int sceUserMainThreadStackSize = 1024 * 1024;
}

// The screen is 960x544; the 16:9 picture leaves two rows free at the top and at the bottom.
static constexpr int kWidth = 960, kHeight = 540, kTop = 2;

static double seconds() { return sceKernelGetProcessTimeWide() * 1e-6; }

// --- cores ------------------------------------------------------------------

struct CoreJob { const std::function<void(int)>* work; int part; };

static int coreEntry(SceSize, void* p) {
    auto* j = static_cast<CoreJob*>(p);      // a copy on the stack of this thread
    (*j->work)(j->part);
    return 0;
}

static void onAllCores(int parts, const std::function<void(int)>& work) {
    static const int cores[2] = {SCE_KERNEL_CPU_MASK_USER_1, SCE_KERNEL_CPU_MASK_USER_2};
    SceUID threads[2] = {-1, -1};
    for (int i = 0; i < 2 && i + 1 < parts; ++i) {
        CoreJob job{&work, i + 1};
        SceUID t = sceKernelCreateThread("kip_core", coreEntry, 0x10000100, 0x20000, 0, cores[i], nullptr);
        if (t < 0) continue;
        if (sceKernelStartThread(t, sizeof job, &job) < 0) sceKernelDeleteThread(t);
        else threads[i] = t;
    }
    work(0);        // the strips are shared out by a counter, so this finishes everything by itself if need be
    for (SceUID t : threads) if (t >= 0) { sceKernelWaitThreadEnd(t, nullptr, nullptr); sceKernelDeleteThread(t); }
}

// --- sound ------------------------------------------------------------------

class AudioOutput {
public:
    explicit AudioOutput(Mixer& mixer) : mixer_(mixer) {}
    void start() {
        port_ = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_MAIN, kFrames, 48000, SCE_AUDIO_OUT_MODE_STEREO);
        if (port_ < 0) return;
        run_ = true;
        thread_ = sceKernelCreateThread("kip_audio", entry, 0x10000100 - 32, 0x10000, 0, 0, nullptr);
        AudioOutput* self = this;
        if (thread_ < 0 || sceKernelStartThread(thread_, sizeof self, &self) < 0) run_ = false;
    }
    void stop() {
        if (run_.exchange(false)) sceKernelWaitThreadEnd(thread_, nullptr, nullptr);
        if (thread_ >= 0) sceKernelDeleteThread(thread_);
        if (port_ >= 0) sceAudioOutReleasePort(port_);
        thread_ = port_ = -1;
    }
private:
    static constexpr int kFrames = 1024;
    static int entry(SceSize, void* p) {
        AudioOutput& o = **static_cast<AudioOutput**>(p);
        for (int i = 0; o.run_; i ^= 1) {        // one buffer plays while the other one is filled
            o.mixer_.mix(o.buffers_[i], kFrames);
            sceAudioOutOutput(o.port_, o.buffers_[i]);
        }
        sceAudioOutOutput(o.port_, nullptr);     // waits for the end
        return 0;
    }
    Mixer& mixer_;
    std::atomic<bool> run_{false};
    int port_ = -1;
    SceUID thread_ = -1;
    alignas(64) int16_t buffers_[2][kFrames * 2] = {};
};

// --- system services --------------------------------------------------------

static std::string systemLanguage() {
    int id = SCE_SYSTEM_PARAM_LANG_ENGLISH_GB;
    sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_LANG, &id);
    switch (id) {
    case SCE_SYSTEM_PARAM_LANG_ENGLISH_US: return "en-us";
    case SCE_SYSTEM_PARAM_LANG_FRENCH: return "fr";
    case SCE_SYSTEM_PARAM_LANG_SPANISH: return "es";
    case SCE_SYSTEM_PARAM_LANG_GERMAN: return "de";
    case SCE_SYSTEM_PARAM_LANG_ITALIAN: return "it";
    case SCE_SYSTEM_PARAM_LANG_DUTCH: return "nl";
    case SCE_SYSTEM_PARAM_LANG_PORTUGUESE_PT: return "pt";
    case SCE_SYSTEM_PARAM_LANG_PORTUGUESE_BR: return "pt-br";
    case SCE_SYSTEM_PARAM_LANG_RUSSIAN: return "ru";
    case SCE_SYSTEM_PARAM_LANG_FINNISH: return "fi";
    case SCE_SYSTEM_PARAM_LANG_SWEDISH: return "sv";
    case SCE_SYSTEM_PARAM_LANG_DANISH: return "da";
    case SCE_SYSTEM_PARAM_LANG_NORWEGIAN: return "no";
    case SCE_SYSTEM_PARAM_LANG_POLISH: return "pl";
    case SCE_SYSTEM_PARAM_LANG_TURKISH: return "tr";
    default: return "en";
    }
}

static void startNetwork() {
    static char memory[1024 * 1024];
    sceSysmoduleLoadModule(SCE_SYSMODULE_NET);
    SceNetInitParam p{};
    p.memory = memory;
    p.size = sizeof memory;
    sceNetInit(&p);
    sceNetCtlInit();
    scePowerSetUsingWireless(SCE_TRUE);
}

static uint32_t subnetBroadcast() {
    SceNetCtlInfo address{}, mask{};
    in_addr a, m;
    if (sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_IP_ADDRESS, &address) < 0 || sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_NETMASK, &mask) < 0 ||
        inet_pton(AF_INET, address.ip_address, &a) != 1 || inet_pton(AF_INET, mask.netmask, &m) != 1 || !a.s_addr) return 0;
    return ntohl(a.s_addr | ~m.s_addr);
}

// Without this the Vita dims the screen and then suspends, which switches Wi-Fi off and drops the player.
// Only while connected to a game: in the menus the usual power settings apply.
static void keepAwake(bool playing, double now) {
    static double last = -10;
    if (!playing || now - last < 1) return;
    last = now;
    sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DEFAULT);      // restarts the timers for suspend, dimming and screen off
}

// --- keyboard ---------------------------------------------------------------

// The dialog is drawn over the picture while the main loop, and with it the session, goes on.
class Keyboard {
public:
    bool open() const { return open_; }
    void start(const App::TextRequest& r) {
        copy(title_, sizeof title_ / 2, r.title);
        copy(initial_, sizeof initial_ / 2, r.initial);
        memset(typed_, 0, sizeof typed_);
        SceImeDialogParam p;
        sceImeDialogParamInit(&p);
        p.type = r.address ? SCE_IME_TYPE_EXTENDED_NUMBER : SCE_IME_TYPE_DEFAULT;
        p.option = SCE_IME_OPTION_NO_ASSISTANCE;
        p.textBoxMode = SCE_IME_DIALOG_TEXTBOX_MODE_WITH_CLEAR;
        p.title = title_;
        p.maxTextLength = std::min(r.maxLength, 60);
        p.initialText = initial_;
        p.inputTextBuffer = typed_;
        open_ = sceImeDialogInit(&p) >= 0;
    }
    void poll(Ui& ui) {
        if (!open_ || sceImeDialogGetStatus() != SCE_COMMON_DIALOG_STATUS_FINISHED) return;
        SceImeDialogResult result{};
        sceImeDialogGetResult(&result);
        sceImeDialogTerm();
        open_ = false;
        std::u16string s;
        for (auto* c = typed_; *c; ++c) s += (char16_t)*c;
        ui.entered(result.button == SCE_IME_DIALOG_BUTTON_ENTER ? toUtf8(s) : "");
    }
private:
    static void copy(SceWChar16* to, size_t room, const std::string& text) {
        const std::u16string s = toUtf16(text);
        size_t n = std::min(s.size(), room - 1);
        for (size_t i = 0; i < n; ++i) to[i] = s[i];
        to[n] = 0;
    }
    bool open_ = false;
    SceWChar16 title_[SCE_IME_DIALOG_MAX_TITLE_LENGTH] = {}, initial_[64] = {}, typed_[64] = {};
};

// --- input ------------------------------------------------------------------

class Input {
public:
    Input() {
        sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);
        sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START);
    }
    void poll(App& app, float dt) {
        SceTouchData touch{};
        sceTouchPeek(SCE_TOUCH_PORT_FRONT, &touch, 1);
        Pointer::Touches now;
        // The panel reports 1920x1088, which is the canvas plus the free rows.
        for (unsigned i = 0; i < touch.reportNum; ++i)
            now[touch.report[i].id] = {(float)touch.report[i].x, std::clamp(touch.report[i].y - 2.f * kTop, 0.f, 1079.f)};
        app.pointer.touch(app.ui, now);

        SceCtrlData pad{};
        sceCtrlPeekBufferPositive(0, &pad, 1);
        const unsigned held = pad.buttons, down = held & ~held_, up = held_ & ~held;
        held_ = held;
        float sx = 0, sy = 0;
        for (auto s : {std::make_pair(pad.lx, pad.ly), std::make_pair(pad.rx, pad.ry)}) {
            float x = (s.first - 127.5f) / 127.5f, y = (s.second - 127.5f) / 127.5f, len = std::hypot(x, y);
            if (len > 0.25f) { sx += x * len; sy += y * len; }
        }
        if (held & SCE_CTRL_LEFT) sx -= 0.6f;
        if (held & SCE_CTRL_RIGHT) sx += 0.6f;
        if (held & SCE_CTRL_UP) sy -= 0.6f;
        if (held & SCE_CTRL_DOWN) sy += 0.6f;
        app.pointer.cursor(app.ui, sx, sy, dt, down & SCE_CTRL_CROSS, held & SCE_CTRL_CROSS, up & SCE_CTRL_CROSS);
        if (down & SCE_CTRL_CIRCLE) app.ui.back();
        if (down & SCE_CTRL_START) app.ui.menu();
    }
private:
    unsigned held_ = ~0u;       // buttons held when the app starts do not count
};

// ----------------------------------------------------------------------------

// One line of text in the font of the system, for when there is no picture to show yet.
static void showText(vita2d_pgf* font, const char* a, const char* b) {
    vita2d_start_drawing();
    vita2d_clear_screen();
    if (font) {
        vita2d_pgf_draw_text(font, 60, 250, 0xFFFFFFFF, 1.2f, a);
        vita2d_pgf_draw_text(font, 60, 300, 0xFFFFFFFF, 1.f, b);
    }
    vita2d_end_drawing();
    vita2d_swap_buffers();
}

static bool exists(const char* path) {
    FILE* f = fopen(path, "rb");
    if (f) fclose(f);
    return f;
}

static void run(vita2d_pgf* font, VitaGpu& gpu) {
    const bool packed = exists("app0:" KIP_DATA "/manifest.json");
    VitaCamera camera;
    App app({packed ? kVitaPackageRoot : kVitaRoot, kVitaRoot, kWidth, kHeight, "PlayStation Vita", "Vita", systemLanguage(), subnetBroadcast(),
             seconds, [](void* to, size_t size) { sceKernelGetRandomNumber(to, size); }, onAllCores, &gpu, &camera});
    app.canvas.imageBudget = 160u << 20;
    app.canvas.sheetBudget = 8u << 20;       // only for the portrait that goes to the console
    static_cast<GpuCanvas&>(app.canvas).textureBudget = gpu.size() - (4u << 20);
    static_cast<GpuCanvas&>(app.canvas).makeBudget = 0.02;      // a new screen fills up over a few frames, and nothing stops
    if (!app.assets.present()) {     // the port has no font of its own, so its screens would be empty
        while (true) {
            showText(font, "Brak zasobów gry / No game assets", "https://szczuru.github.io/Open-Playlink/    (O = koniec / exit)");
            SceCtrlData pad{};
            sceCtrlPeekBufferPositive(0, &pad, 1);
            if (pad.buttons & SCE_CTRL_CIRCLE) return;
        }
    }
    showText(font, kGameName, "...");
    app.preload();
    AudioOutput audio(app.mixer);
    audio.start();
    Input input;
    Keyboard keyboard;

    double last = seconds();
    while (!app.quitting()) {
        const double now = seconds();
        if (!keyboard.open()) input.poll(app, (float)std::min(now - last, 0.1));
        last = now;
        keyboard.poll(app.ui);
        app.update(now);
        keepAwake(app.playing(), now);

        vita2d_wait_rendering_done();       // the last frame still reads its pictures and corners, which may change now
        vita2d_start_drawing();
        vita2d_clear_screen();
        app.draw(nullptr, 0);
        vita2d_end_drawing();
        vita2d_common_dialog_update();
        vita2d_swap_buffers();

        App::TextRequest request;
        if (app.textWanted(request)) {
            app.pointer.reset(app.ui);
            keyboard.start(request);
        }
    }
    // Tell the console that this player is gone before closing the sockets.
    app.client.leave();
    for (double end = seconds() + 0.6; seconds() < end;) { app.client.tick(seconds()); sceKernelDelayThread(10000); }
    audio.stop();
}

int main() {
    scePowerSetArmClockFrequency(444);
    scePowerSetBusClockFrequency(222);
    scePowerSetGpuClockFrequency(222);
    scePowerSetGpuXbarClockFrequency(166);

    SceAppUtilInitParam init{};
    SceAppUtilBootParam boot{};
    sceAppUtilInit(&init, &boot);
    SceCommonDialogConfigParam dialogs;
    sceCommonDialogConfigParamInit(&dialogs);
    sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_LANG, (int*)&dialogs.language);
    sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_ENTER_BUTTON, (int*)&dialogs.enterButtonAssign);
    sceCommonDialogSetConfigParam(&dialogs);

    startNetwork();
    vita2d_init_advanced(4 * 1024 * 1024);      // room for the corners of the triangles; spirals need many
    vita2d_set_clear_color(0xFF000000);
    vita2d_pgf* font = vita2d_load_default_pgf();
    static VitaGpu gpu;
    gpu.top = kTop;
    if (gpu.start()) run(font, gpu);

    sceNetCtlTerm();
    sceNetTerm();
    sceKernelExitProcess(0);
    return 0;
}
