// Steam Deck front end of the ports: SDL2, which SteamOS brings along, with touch, a gamepad, a mouse and OpenGL.
// It runs on other computers with Linux just as well.
//   --picture FILE SECONDS   saves what is shown after that time and quits (for tests)
//   --keyboard               opens the keyboard (for tests)
//   --do "1 tap 640 400; 2 key Return; 3 text Ola"      presses things after so many seconds; places are those of the window (for tests)
#include "front.hpp"
#include "gl_gpu.hpp"
#include "keyboard.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <random>
#include <set>
#include <sstream>

#ifdef __linux__
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

using namespace playlink;

static double seconds() { return SDL_GetPerformanceCounter() / (double)SDL_GetPerformanceFrequency(); }
static double wallClock() { return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count(); }

// --- system services --------------------------------------------------------

// "pl_PL.UTF-8" -> "pl", "en_US" -> "en-us"
static std::string systemLanguage() {
    const char* found = nullptr;
    for (const char* name : {"LC_ALL", "LC_MESSAGES", "LANG"}) if ((found = getenv(name)) && *found) break;
    std::string s = found ? found : "";
    s = s.substr(0, s.find_first_of(".@"));
    for (char& c : s) c = c == '_' ? '-' : (char)tolower((unsigned char)c);
    if (s.size() < 2 || s == "posix") return "en";
    if (s == "zh-tw" || s == "zh-hk") return "zh-hant";
    if (s.compare(0, 2, "zh") == 0) return "zh-hans";
    if (s.compare(0, 2, "nb") == 0 || s.compare(0, 2, "nn") == 0) return "no";
    if (s == "en-us" || s == "pt-br" || s == "es-mx") return s;
    return s.substr(0, 2);
}

// The network that leads outside: a computer often has others too, of containers or a VPN.
static bool network(System& s) {
    const uint32_t before = s.ip;
#ifdef __linux__
    uint32_t mine = 0;
    if (const int fd = socket(AF_INET, SOCK_DGRAM, 0); fd >= 0) {
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_port = htons(9);
        a.sin_addr.s_addr = htonl(0x08080808);          // nothing is sent, this only picks a route
        socklen_t n = sizeof a;
        if (connect(fd, (sockaddr*)&a, sizeof a) == 0 && getsockname(fd, (sockaddr*)&a, &n) == 0) mine = ntohl(a.sin_addr.s_addr);
        close(fd);
    }
    ifaddrs* all = nullptr;
    if (getifaddrs(&all) == 0) {
        s.ip = s.mask = 0;
        for (ifaddrs* i = all; i; i = i->ifa_next) {
            if (!i->ifa_addr || !i->ifa_netmask || i->ifa_addr->sa_family != AF_INET || !(i->ifa_flags & IFF_UP) || (i->ifa_flags & IFF_LOOPBACK)) continue;
            const uint32_t ip = ntohl(((sockaddr_in*)i->ifa_addr)->sin_addr.s_addr);
            if (s.ip && ip != mine) continue;
            s.ip = ip;
            s.mask = ntohl(((sockaddr_in*)i->ifa_netmask)->sin_addr.s_addr);
        }
        freeifaddrs(all);
    }
#endif
    return s.ip != before;
}

// --- sound ------------------------------------------------------------------

struct Speaker {
    std::function<void(int16_t*, int)> mix;
    SDL_AudioDeviceID device = 0;
    void start() {
        SDL_AudioSpec want{};
        want.freq = 48000;
        want.format = AUDIO_S16SYS;
        want.channels = 2;
        want.samples = 1024;
        want.userdata = this;
        want.callback = [](void* self, Uint8* out, int size) { static_cast<Speaker*>(self)->mix((int16_t*)out, size / 4); };
        device = SDL_OpenAudioDevice(nullptr, 0, &want, nullptr, 0);
        if (device) SDL_PauseAudioDevice(device, 0);
    }
    void stop() { if (device) SDL_CloseAudioDevice(device); device = 0; }
};

// --- input ------------------------------------------------------------------

class Input {
public:
    Input(Program& program, Keyboard& keyboard, const GlGpu& gpu, SDL_Window* window) : program_(program), keyboard_(keyboard), gpu_(gpu), window_(window) {}

    // False when the window is being closed.
    bool poll(float dt) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) switch (e.type) {
            case SDL_QUIT: return false;
            case SDL_CONTROLLERDEVICEADDED: if (auto* c = SDL_GameControllerOpen(e.cdevice.which)) { pads_.insert(c); if (kMotion) for (auto s : {SDL_SENSOR_ACCEL, SDL_SENSOR_GYRO}) SDL_GameControllerSetSensorEnabled(c, s, SDL_TRUE); } break;
            case SDL_CONTROLLERDEVICEREMOVED:
                if (auto* c = SDL_GameControllerFromInstanceID(e.cdevice.which)) { SDL_GameControllerClose(c); pads_.erase(c); }
                letGo();
                break;
            case SDL_CONTROLLERBUTTONDOWN: case SDL_CONTROLLERBUTTONUP: pad(e.cbutton.button, e.type == SDL_CONTROLLERBUTTONDOWN); break;
            case SDL_CONTROLLERAXISMOTION:              // the triggers do the same as the shoulders
                if (e.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT) button(Button::LeftShoulder, 1, e.caxis.value > 12000);
                if (e.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT) button(Button::RightShoulder, 1, e.caxis.value > 12000);
                break;
            case SDL_FINGERDOWN: case SDL_FINGERMOTION: case SDL_FINGERUP: {
                int w, h;
                SDL_GetWindowSize(window_, &w, &h);
                finger(e.tfinger.fingerId, e.type != SDL_FINGERUP, e.type == SDL_FINGERDOWN, e.tfinger.x * w, e.tfinger.y * h);
                break;
            }
            case SDL_MOUSEBUTTONDOWN: case SDL_MOUSEBUTTONUP:
                if (e.button.button == SDL_BUTTON_LEFT) finger(kMouse, e.type == SDL_MOUSEBUTTONDOWN, e.type == SDL_MOUSEBUTTONDOWN, (float)e.button.x, (float)e.button.y);
                if (e.button.button == SDL_BUTTON_RIGHT) button(Button::Back, 2, e.type == SDL_MOUSEBUTTONDOWN);
                break;
            case SDL_MOUSEMOTION: if (e.motion.state & SDL_BUTTON_LMASK) finger(kMouse, true, false, (float)e.motion.x, (float)e.motion.y); break;
            case SDL_TEXTINPUT: if (keyboard_.open()) keyboard_.type(e.text.text); break;
            case SDL_KEYDOWN: case SDL_KEYUP: key(e.key.keysym.sym, e.type == SDL_KEYDOWN, e.key.repeat); break;
            default: break;
        }
        float x = 0, y = 0, one[4] = {};
        for (auto* c : pads_) {
            float a[3];             // points up, with y out of the front of the controller and z towards the player
            if (kMotion && !keyboard_.open() && SDL_GameControllerIsSensorEnabled(c, SDL_SENSOR_ACCEL) && SDL_GameControllerGetSensorData(c, SDL_SENSOR_ACCEL, a, 3) == 0 && (a[0] != 0 || a[1] != 0 || a[2] != 0)) {
                Motion m{{-a[0] / SDL_STANDARD_GRAVITY, a[2] / SDL_STANDARD_GRAVITY, -a[1] / SDL_STANDARD_GRAVITY}, {}};
                std::copy_n(m.gravity, 3, m.acceleration);
                float w[3];
                if (SDL_GameControllerIsSensorEnabled(c, SDL_SENSOR_GYRO) && SDL_GameControllerGetSensorData(c, SDL_SENSOR_GYRO, w, 3) == 0) { m.turn[0] = w[0]; m.turn[1] = -w[2]; m.turn[2] = w[1]; }
                program_.motion(m);
            }
            int i = 0;
            for (auto s : {std::make_pair(SDL_CONTROLLER_AXIS_LEFTX, SDL_CONTROLLER_AXIS_LEFTY), std::make_pair(SDL_CONTROLLER_AXIS_RIGHTX, SDL_CONTROLLER_AXIS_RIGHTY)}) {
                const float sx = SDL_GameControllerGetAxis(c, s.first) / 32767.f, sy = SDL_GameControllerGetAxis(c, s.second) / 32767.f, len = std::hypot(sx, sy);
                if (len > 0.2f) { x += sx * len; y += sy * len; one[i] = sx * len; one[i + 1] = sy * len; }
                i += 2;
            }
        }
        if (!keyboard_.open()) program_.sticks(one[0], one[1], one[2], one[3]);
        if (keyboard_.open()) flick(x, y); else program_.stick(std::clamp(x, -1.f, 1.f), std::clamp(y, -1.f, 1.f), dt);
        return true;
    }

    // Before the keyboard opens: nothing may stay pressed below it.
    void letGo() {
        for (auto& f : fingers_) program_.touch(f.second, false, 0, 0);
        fingers_.clear();
        for (auto& h : held_) if (h.second) program_.button(h.first, false);
        held_.clear();
    }

private:
    static constexpr SDL_FingerID kMouse = -77;

    void finger(SDL_FingerID id, bool down, bool first, float x, float y) {
        int w, h;
        SDL_GetWindowSize(window_, &w, &h);
        const SDL_Rect r = gpu_.place(w, h);
        x = (x - r.x) * gpu_.width() / r.w;
        y = (y - r.y) * gpu_.height() / r.h;
        if (keyboard_.open()) {
            const float k = gpu_.height() / 720.f;
            if (first) keyboard_.touch(x / k, y / k);
            return;
        }
        auto old = fingers_.find(id);
        if (!down) {
            if (old != fingers_.end()) { program_.touch(old->second, false, 0, 0); fingers_.erase(old); }
            return;
        }
        if (old == fingers_.end()) {
            if (!first || x < 0 || y < 0 || x >= gpu_.width() || y >= gpu_.height()) return;         // beside the picture
            int n = 0;
            while (std::any_of(fingers_.begin(), fingers_.end(), [&](auto& f) { return f.second == n; })) ++n;
            old = fingers_.emplace(id, n).first;
        }
        program_.touch(old->second, true, std::clamp(x, 0.f, gpu_.width() - 1.f), std::clamp(y, 0.f, gpu_.height() - 1.f));
    }

    // The same button can be held in several ways (`by` is a bit for each); only the first and the last count.
    void button(Button b, int by, bool down) {
        int& h = by == 1 ? axes_[b] : ways_[b];
        const int now = down ? h | by : h & ~by;
        if (now == h) return;
        h = now;
        if (keyboard_.open()) { if (down) keyboard_.button(b); return; }
        const bool on = axes_[b] || ways_[b];
        if (on == held_[b]) return;
        held_[b] = on;
        program_.button(b, on);
    }

    void pad(int which, bool down) {
        static const std::pair<int, Button> buttons[] = {
            {SDL_CONTROLLER_BUTTON_A, Button::Accept}, {SDL_CONTROLLER_BUTTON_B, Button::Back}, {SDL_CONTROLLER_BUTTON_START, Button::Menu},
            {SDL_CONTROLLER_BUTTON_X, Button::Extra}, {SDL_CONTROLLER_BUTTON_Y, Button::View}, {SDL_CONTROLLER_BUTTON_BACK, Button::Address},
            {SDL_CONTROLLER_BUTTON_LEFTSHOULDER, Button::LeftShoulder}, {SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, Button::RightShoulder},
            {SDL_CONTROLLER_BUTTON_DPAD_UP, Button::Up}, {SDL_CONTROLLER_BUTTON_DPAD_DOWN, Button::Down}, {SDL_CONTROLLER_BUTTON_DPAD_LEFT, Button::Left},
            {SDL_CONTROLLER_BUTTON_DPAD_RIGHT, Button::Right}};
        for (auto& b : buttons) if (b.first == which) button(b.second, 4, down);
    }

    void key(SDL_Keycode code, bool down, bool repeat) {
        if (down && code == SDLK_F11) {
            if (!repeat) SDL_SetWindowFullscreen(window_, SDL_GetWindowFlags(window_) & SDL_WINDOW_FULLSCREEN_DESKTOP ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
            return;
        }
        if (keyboard_.open()) {
            if (!down) return;
            if (code == SDLK_RETURN || code == SDLK_KP_ENTER) keyboard_.close(true);
            else if (code == SDLK_ESCAPE) keyboard_.close(false);
            else if (code == SDLK_BACKSPACE) keyboard_.erase();
            return;
        }
        static const std::pair<SDL_Keycode, Button> keys[] = {
            {SDLK_RETURN, Button::Accept}, {SDLK_ESCAPE, Button::Back}, {SDLK_F10, Button::Menu}, {SDLK_x, Button::Extra}, {SDLK_v, Button::View},
            {SDLK_TAB, Button::Address}, {SDLK_PAGEUP, Button::LeftShoulder}, {SDLK_PAGEDOWN, Button::RightShoulder},
            {SDLK_UP, Button::Up}, {SDLK_DOWN, Button::Down}, {SDLK_LEFT, Button::Left}, {SDLK_RIGHT, Button::Right}};
        if (!repeat) for (auto& k : keys) if (k.first == code) button(k.second, 8, down);
    }

    // The stick goes from key to key, and on while it is held.
    void flick(float x, float y) {
        const bool out = std::max(std::fabs(x), std::fabs(y)) > 0.5f;
        const double now = seconds();
        if (!out) { flicked_ = 0; return; }
        if (flicked_ && now < flicked_) return;
        flicked_ = now + (flicked_ ? 0.12 : 0.35);
        keyboard_.button(std::fabs(x) > std::fabs(y) ? (x < 0 ? Button::Left : Button::Right) : y < 0 ? Button::Up : Button::Down);
    }

    Program& program_;
    Keyboard& keyboard_;
    const GlGpu& gpu_;
    SDL_Window* window_;
    std::set<SDL_GameController*> pads_;
    std::map<SDL_FingerID, int> fingers_;       // number of the system -> ours
    std::map<Button, int> axes_, ways_;
    std::map<Button, bool> held_;
    double flicked_ = 0;
};

// ----------------------------------------------------------------------------

// Plays what --do says through the queue of the system, so that a test goes the way of real fingers and keys.
class Script {
public:
    explicit Script(const std::string& all) {
        std::istringstream lines(all);
        for (std::string line; std::getline(lines, line, ';');) {
            std::istringstream words(line);
            Step s;
            if (words >> s.at >> s.what && std::getline(words >> std::ws, s.with)) steps_.push_back(s);
        }
    }
    void play(double time, SDL_Window* window) {
        if (release_) {
            if (time >= release_) { SDL_PushEvent(&late_); release_ = 0; }
            return;
        }
        if (next_ < steps_.size() && steps_[next_].at <= time) {
            const Step& s = steps_[next_++];
            SDL_Event down{}, up{};
            if (s.what == "tap") {
                int x = 0, y = 0;
                std::istringstream(s.with) >> x >> y;
                down.type = SDL_MOUSEBUTTONDOWN;
                down.button.windowID = SDL_GetWindowID(window);
                down.button.button = SDL_BUTTON_LEFT;
                down.button.x = x;
                down.button.y = y;
                up = down;
                up.type = SDL_MOUSEBUTTONUP;
            } else if (s.what == "key") {
                down.type = SDL_KEYDOWN;
                down.key.keysym.sym = SDL_GetKeyFromName(s.with.c_str());
                up = down;
                up.type = SDL_KEYUP;
            } else if (s.what == "text") {
                down.type = SDL_TEXTINPUT;
                snprintf(down.text.text, sizeof down.text.text, "%s", s.with.c_str());
            }
            SDL_PushEvent(&down);
            late_ = up;
            if (up.type) release_ = time + 0.1;
        }
    }
private:
    struct Step { double at = 0; std::string what, with; };
    std::vector<Step> steps_;
    size_t next_ = 0;
    SDL_Event late_{};
    double release_ = 0;
};

static bool savePicture(const char* path, int w, int h) {
    std::vector<uint8_t> px((size_t)w * h * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    FILE* f = fopen(path, "wb");
    if (!f) return false;
    fprintf(f, "P6 %d %d 255\n", w, h);
    for (int y = h; y-- > 0;) fwrite(&px[(size_t)y * w * 3], 1, (size_t)w * 3, f);
    return fclose(f) == 0;
}

static int fail(const std::string& what) {
    fprintf(stderr, "%s\n", what.c_str());
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, kTitle, what.c_str(), nullptr);
    SDL_Quit();
    return 1;
}

int main(int argc, char** argv) {
    const char* picture = nullptr;
    double until = 0;
    bool typing = false;
    std::string doing;
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--picture") && i + 2 < argc) { picture = argv[i + 1]; until = atof(argv[i + 2]); i += 2; }
        else if (!strcmp(argv[i], "--keyboard")) typing = true;
        else if (!strcmp(argv[i], "--do") && i + 1 < argc) doing = argv[++i];
    }
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");              // a finger must not come twice
    SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");
    SDL_SetHint("SDL_ENABLE_SCREEN_KEYBOARD", "0");             // there is one of our own
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "0");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) < 0) return fail(std::string("SDL: ") + SDL_GetError());
    SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER);
    SDL_InitSubSystem(SDL_INIT_AUDIO);

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 1);
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 4);
    const Uint32 flags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | (picture ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
    auto open = [&] { return SDL_CreateWindow(kTitle, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1280, 800, flags); };
    SDL_Window* window = open();
    SDL_GLContext context = window ? SDL_GL_CreateContext(window) : nullptr;
    if (!context) {                                             // without smooth edges
        if (window) SDL_DestroyWindow(window);
        SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 0);
        SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 0);
        window = open();
        context = window ? SDL_GL_CreateContext(window) : nullptr;
    }
    if (!context) return fail(std::string("OpenGL: ") + SDL_GetError());
    SDL_GL_SetSwapInterval(1);

    // The screens are 16:9 and as fine as the display: 720 lines on the Deck itself, more on a television.
    int w, h;
    SDL_GL_GetDrawableSize(window, &w, &h);
    int lines = std::clamp(std::min(h, w * 9 / 16), 720, 1080);
    lines -= lines % 9;
    GlGpu gpu;
    if (!gpu.start(lines * 16 / 9, lines)) return fail("OpenGL 2.1?");

    System system;
    if (char* base = SDL_GetBasePath()) { system.data = std::string(base) + "data/"; SDL_free(base); }
    if (char* own = SDL_GetPrefPath("Open-Playlink", kFolder)) { system.saves = own; SDL_free(own); }
    system.width = gpu.width();
    system.height = gpu.height();
    system.nintendo = true;                                     // the letters on the buttons, though not their places
    system.device = "Steam Deck";
    system.language = systemLanguage();
    system.random = [](void* to, size_t size) {
        static std::random_device source;
        for (size_t i = 0; i < size; ++i) ((uint8_t*)to)[i] = (uint8_t)source();
    };
    system.vibrate = [](int ms) {
        for (int i = 0; i < SDL_NumJoysticks(); ++i)
            if (auto* c = SDL_GameControllerFromInstanceID(SDL_JoystickGetDeviceInstanceID(i))) SDL_GameControllerRumble(c, 0x6000, 0x6000, (Uint32)std::max(ms, 40));    // a shorter one is not felt
    };
    system.pictureMemory = 512u << 20;
    network(system);

    Letters letters(gpu, gpu.height() / 720.f);
    const float wide = 1280;
    FILE* list = fopen((system.data + "manifest.json").c_str(), "rb");
    if (list) fclose(list);
    else {
        const double start = seconds();
        for (bool run = true; run;) {
            SDL_Event e;
            while (SDL_PollEvent(&e)) if (e.type == SDL_QUIT || e.type == SDL_KEYDOWN || e.type == SDL_CONTROLLERBUTTONDOWN || e.type == SDL_FINGERDOWN) run = false;
                else if (e.type == SDL_CONTROLLERDEVICEADDED) SDL_GameControllerOpen(e.cdevice.which);
            SDL_GL_GetDrawableSize(window, &w, &h);
            gpu.begin(w, h);
            float y = 320;
            for (const char* line : {"Brak zasobów gry / No game assets", "https://szczuru.github.io/Open-Playlink/"}) {
                letters.draw(line, (wide - letters.width(line, 36)) / 2, y, 36, 0xFFFFFFFF);
                y += 60;
            }
            if (picture && seconds() - start > until) return savePicture(picture, w, h) ? 0 : 1;
            SDL_GL_SwapWindow(window);
            SDL_Delay(5);
        }
        SDL_Quit();
        return 0;
    }

    int code = 0;
    {
        Front front = createFront(system, gpu);
        Program& program = *front.program;
        Speaker speaker{front.mix};
        speaker.start();
        Keyboard keyboard(letters, wide, system.language.compare(0, 2, "pl") == 0);
        Input input(program, keyboard, gpu, window);
        if (typing) keyboard.start({"Imię / Name", "Zażółć", 16, false});

        Script script(doing);
        const double start = seconds();
        double last = start, clock = wallClock(), looked = start;
        bool awake = false;
        while (!program.quitting()) {
            const double now = seconds(), wall = wallClock();
            script.play(now - start, window);
            if (!input.poll((float)std::min(now - last, 0.1))) break;
            if (wall - clock > 5) { network(system); program.resized(system); program.wake(); }        // the Deck has slept
            else if (now - looked > 5 && !program.playing()) { looked = now; if (network(system)) program.resized(system); }
            last = now;
            clock = wall;
            std::string text;
            bool ok = false;
            if (keyboard.take(text, ok)) { SDL_StopTextInput(); program.entered(text, ok); }
            program.update(now);
            if (program.playing() != awake) { awake = program.playing(); if (awake) SDL_DisableScreenSaver(); else SDL_EnableScreenSaver(); }

            SDL_GL_GetDrawableSize(window, &w, &h);
            gpu.begin(w, h);
            program.draw();
            keyboard.draw();
            if (picture && now - start > until) { code = savePicture(picture, w, h) ? 0 : 1; break; }
            SDL_GL_SwapWindow(window);
            if (const double took = seconds() - now; took < 0.004) SDL_Delay((Uint32)(8 - took * 1000));       // no picture is waited for: hidden, or another driver

            TextRequest request;
            if (program.textWanted(request)) {
                input.letGo();
                keyboard.start(request);
                SDL_StartTextInput();
            }
        }
        // Lets the console know before the sockets are closed.
        program.leave();
        for (const double end = seconds() + 0.6; seconds() < end;) { program.network(seconds()); SDL_Delay(10); }
        speaker.stop();
    }
    SDL_GL_DeleteContext(context);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return code;
}
