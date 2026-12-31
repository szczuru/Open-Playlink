// PS Vita front end of the ports: the graphics chip puts the screens together (vita_gpu.hpp of Knowledge is Power), with touch,
// buttons, the system keyboard dialog, BSD sockets and sceAudioOut.
#include "../../../apps/knowledge-is-power/port/core/text.hpp"
#include "../../../apps/knowledge-is-power/port/platform/common/bsd_udp.hpp"
#include "../common/mixer.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>

#include <arpa/inet.h>
#include <psp2/apputil.h>
#include <psp2/audioout.h>
#include <psp2/common_dialog.h>
#include <psp2/ctrl.h>
#include <psp2/ime_dialog.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/rng.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/motion.h>
#include <psp2/net/net.h>
#include <psp2/net/netctl.h>
#include <psp2/power.h>
#include <psp2/sysmodule.h>
#include <psp2/system_param.h>
#include <psp2/touch.h>
#include <vita2d.h>

#include "../../../apps/knowledge-is-power/port/platform/vita/vita_camera.hpp"
#include "../../../apps/knowledge-is-power/port/platform/vita/vita_gpu.hpp"

using namespace playlink;

// Read by the C runtime. The heap needs the extended memory mode that the Makefile puts into param.sfo.
extern "C" {
int _newlib_heap_size_user = 224 * 1024 * 1024;
unsigned int sceUserMainThreadStackSize = 1024 * 1024;
}

static constexpr int kWidth = 960, kHeight = 544;

static double seconds() { return sceKernelGetProcessTimeWide() * 1e-6; }

// --- sound ------------------------------------------------------------------

class AudioOutput {
public:
    explicit AudioOutput(Mixer& mixer) : mixer_(mixer) {}
    void start() {
        port_ = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_MAIN, kFrames, 48000, SCE_AUDIO_OUT_MODE_STEREO);
        if (port_ < 0) return;
        run_ = true;
        thread_ = sceKernelCreateThread("playlink_audio", entry, 0x10000100 - 32, 0x20000, 0, 0, nullptr);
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
    case SCE_SYSTEM_PARAM_LANG_JAPANESE: return "ja";
    case SCE_SYSTEM_PARAM_LANG_ENGLISH_US: return "en-us";
    case SCE_SYSTEM_PARAM_LANG_FRENCH: return "fr";
    case SCE_SYSTEM_PARAM_LANG_SPANISH: return "es";
    case SCE_SYSTEM_PARAM_LANG_GERMAN: return "de";
    case SCE_SYSTEM_PARAM_LANG_ITALIAN: return "it";
    case SCE_SYSTEM_PARAM_LANG_DUTCH: return "nl";
    case SCE_SYSTEM_PARAM_LANG_PORTUGUESE_PT: return "pt";
    case SCE_SYSTEM_PARAM_LANG_PORTUGUESE_BR: return "pt-br";
    case SCE_SYSTEM_PARAM_LANG_RUSSIAN: return "ru";
    case SCE_SYSTEM_PARAM_LANG_KOREAN: return "ko";
    case SCE_SYSTEM_PARAM_LANG_CHINESE_T: return "zh-hant";
    case SCE_SYSTEM_PARAM_LANG_CHINESE_S: return "zh-hans";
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

static void network(System& s) {
    SceNetCtlInfo address{}, mask{};
    in_addr a, m;
    if (sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_IP_ADDRESS, &address) < 0 || sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_NETMASK, &mask) < 0 ||
        inet_pton(AF_INET, address.ip_address, &a) != 1 || inet_pton(AF_INET, mask.netmask, &m) != 1) return;
    s.ip = ntohl(a.s_addr);
    s.mask = ntohl(m.s_addr);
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

// The dialog is drawn over the picture while the main loop, and with it the connection, goes on.
class Keyboard {
public:
    bool open() const { return open_; }
    void start(const TextRequest& r, Program& program) {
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
        if (!open_) program.entered("", false);
    }
    // True when it has just been closed.
    bool poll(Program& program) {
        if (!open_ || sceImeDialogGetStatus() != SCE_COMMON_DIALOG_STATUS_FINISHED) return false;
        SceImeDialogResult result{};
        sceImeDialogGetResult(&result);
        sceImeDialogTerm();
        open_ = false;
        std::u16string s;
        for (auto* c = typed_; *c; ++c) s += (char16_t)*c;
        const bool ok = result.button == SCE_IME_DIALOG_BUTTON_ENTER;
        program.entered(ok ? kip::toUtf8(s) : "", ok);
        return true;
    }
private:
    static void copy(SceWChar16* to, size_t room, const std::string& text) {
        const std::u16string s = kip::toUtf16(text);
        const size_t n = std::min(s.size(), room - 1);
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
    void poll(Program& program, float dt) {
        SceTouchData touch{};
        sceTouchPeek(SCE_TOUCH_PORT_FRONT, &touch, 1);
        std::map<int, int> now;             // number of the system -> ours
        for (unsigned i = 0; i < touch.reportNum; ++i) {
            const int id = touch.report[i].id;
            auto old = fingers_.find(id);
            int number = old == fingers_.end() ? -1 : old->second;
            for (int n = 0; number < 0; ++n)
                if (std::none_of(fingers_.begin(), fingers_.end(), [&](auto& f) { return f.second == n; }) &&
                    std::none_of(now.begin(), now.end(), [&](auto& f) { return f.second == n; })) number = n;
            now[id] = number;
            program.touch(number, true, touch.report[i].x / 2.f, touch.report[i].y / 2.f);      // the panel reports 1920x1088
        }
        for (auto& f : fingers_) if (!now.count(f.first)) program.touch(f.second, false, 0, 0);
        fingers_ = now;

        SceCtrlData pad{};
        sceCtrlPeekBufferPositive(0, &pad, 1);
        const unsigned held = pad.buttons, down = held & ~held_, up = held_ & ~held;
        held_ = held;
        static const std::pair<unsigned, Button> buttons[] = {
            {SCE_CTRL_CROSS, Button::Accept}, {SCE_CTRL_CIRCLE, Button::Back}, {SCE_CTRL_START, Button::Menu}, {SCE_CTRL_SQUARE, Button::Extra},
            {SCE_CTRL_TRIANGLE, Button::View}, {SCE_CTRL_SELECT, Button::Address}, {SCE_CTRL_LTRIGGER, Button::LeftShoulder},
            {SCE_CTRL_RTRIGGER, Button::RightShoulder}, {SCE_CTRL_UP, Button::Up}, {SCE_CTRL_DOWN, Button::Down}, {SCE_CTRL_LEFT, Button::Left},
            {SCE_CTRL_RIGHT, Button::Right}};
        for (auto& b : buttons) {
            if (down & b.first) program.button(b.second, true);
            if (up & b.first) program.button(b.second, false);
        }
        float sx = 0, sy = 0, one[4] = {};
        int i = 0;
        for (auto s : {std::make_pair(pad.lx, pad.ly), std::make_pair(pad.rx, pad.ry)}) {
            const float x = (s.first - 127.5f) / 127.5f, y = (s.second - 127.5f) / 127.5f, len = std::hypot(x, y);
            if (len > 0.25f) { sx += one[i] = x * len; sy += one[i + 1] = y * len; }
            i += 2;
        }
        if (kAbout.motion) {
            SceMotionState m{};
            SceMotionSensorState raw[4]{};
            if (sceMotionGetState(&m) >= 0 && sceMotionGetSensorState(raw, 1) >= 0) {
                Motion now{{m.acceleration.x, m.acceleration.y, m.acceleration.z}, {raw[0].accelerometer.x, raw[0].accelerometer.y, raw[0].accelerometer.z},
                           {m.angularVelocity.x, m.angularVelocity.y, m.angularVelocity.z}};
                program.motion(now);
            }
        }
        program.sticks(one[0], one[1], one[2], one[3]);
        program.stick(std::clamp(sx, -1.f, 1.f), std::clamp(sy, -1.f, 1.f), dt);
    }
    void refresh() { SceCtrlData pad{}; sceCtrlPeekBufferPositive(0, &pad, 1); held_ = pad.buttons; }
private:
    unsigned held_ = 0;
    std::map<int, int> fingers_;
};

// ----------------------------------------------------------------------------

// Text in the font of the system, for when there is no picture to show yet.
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

static bool exists(const std::string& path) {
    FILE* f = fopen(path.c_str(), "rb");
    if (f) fclose(f);
    return f;
}

static void run(vita2d_pgf* font, VitaGpu& gpu) {
    System system;
    system.data = std::string("app0:") + kAbout.folder + "/";       // inside the VPK, as the web page packs them
    system.saves = std::string("ux0:data/") + kAbout.folder + "/";
    if (!exists(system.data + "manifest.json")) system.data = system.saves;
    if (!exists(system.data + "manifest.json")) {
        while (true) {
            showText(font, "Brak zasobów gry / No game assets", "https://szczuru.github.io/Open-Playlink/    (O = koniec / exit)");
            SceCtrlData pad{};
            sceCtrlPeekBufferPositive(0, &pad, 1);
            if (pad.buttons & SCE_CTRL_CIRCLE) return;
        }
    }
    showText(font, kAbout.title, "...");
    system.width = kWidth;
    system.height = kHeight;
    system.device = "PlayStation Vita";
    system.language = systemLanguage();
    system.random = [](void* to, size_t size) { sceKernelGetRandomNumber(to, size); };
    system.pictureMemory = gpu.size() - (10u << 20);                // the rest is for letters and for gaps
    network(system);
    std::unique_ptr<VitaCamera> camera;
    if (kAbout.camera) { camera = std::make_unique<VitaCamera>(); system.camera = camera.get(); }
    if (kAbout.motion) sceMotionStartSampling();
    Mixer mixer;
    mixer.load(soundFiles(system));
    auto program = createProgram({system, gpu, mixer, [] { return std::make_unique<kip::BsdUdp>(); }});
    AudioOutput audio(mixer);
    audio.start();
    Input input;
    Keyboard keyboard;

    double last = seconds();
    while (!program->quitting()) {
        const double now = seconds();
        if (!keyboard.open()) input.poll(*program, (float)std::min(now - last, 0.1));
        last = now;
        if (keyboard.poll(*program)) input.refresh();
        program->update(now);
        keepAwake(program->playing(), now);

        gpu.settle();                       // the last picture still reads its corners, which are written anew
        vita2d_start_drawing();
        vita2d_clear_screen();
        program->draw();
        vita2d_end_drawing();
        gpu.drawn();
        vita2d_common_dialog_update();
        vita2d_swap_buffers();

        TextRequest request;
        if (program->textWanted(request)) keyboard.start(request, *program);
    }
    // Lets the console know before the sockets are closed.
    program->leave();
    for (const double end = seconds() + 0.6; seconds() < end;) { program->network(seconds()); sceKernelDelayThread(10000); }
    audio.stop();
    vita2d_wait_rendering_done();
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
    vita2d_init_advanced(4 * 1024 * 1024);      // room for the corners of the triangles
    vita2d_set_clear_color(0xFF000000);
    vita2d_pgf* font = vita2d_load_default_pgf();
    static VitaGpu gpu;
    if (gpu.start(48u << 20)) run(font, gpu);

    sceNetCtlTerm();
    sceNetTerm();
    sceKernelExitProcess(0);
    return 0;
}
