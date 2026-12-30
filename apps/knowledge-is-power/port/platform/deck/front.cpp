// Both editions of Knowledge is Power as a playlink::Program.
#include "../../../../../shared/platform/deck/front.hpp"
#include "../../../../../shared/platform/deck/keyboard.hpp"
#include "../common/app.hpp"

#include <algorithm>
#include <chrono>
#include <random>
#include <thread>

using namespace playlink;

const char* const kFolder = KIP_DATA;
const char* const kTitle = kip::kGameName;
const bool kMotion = false;

static double seconds() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

static void noise(void* to, size_t size) {
    static std::random_device source;
    for (size_t i = 0; i < size; ++i) ((uint8_t*)to)[i] = (uint8_t)source();
}

static void onAllCores(int parts, const std::function<void(int)>& work) {
    std::vector<std::thread> threads;
    for (int i = 1; i < parts; ++i) threads.emplace_back(work, i);
    work(0);
    for (auto& t : threads) t.join();
}

namespace {

class KipProgram : public Program {
public:
    KipProgram(const System& s, Gpu& gpu)
        : app({s.data, s.saves, s.width, s.height, "Steam Deck", "SteamOS", s.language, s.ip ? s.ip | ~s.mask : 0, seconds, noise, onAllCores, &gpu}),
          scale_(1080.f / s.height) {
        app.canvas.imageBudget = 256u << 20;
        static_cast<kip::GpuCanvas&>(app.canvas).textureBudget = s.pictureMemory;
        app.canvas.addFallbackFont(deck_font, (size_t)(deck_font_end - deck_font));        // the names of some languages
        app.preload();
    }
    void update(double now) override { app.update(now); }
    void network(double now) override { app.client.tick(now); }
    void draw() override { app.draw(nullptr, 0); }
    void touch(int finger, bool down, float x, float y) override {
        if (down) fingers_[finger] = {x * scale_, y * scale_}; else fingers_.erase(finger);
        app.pointer.touch(app.ui, fingers_);
    }
    void stick(float x, float y, float dt) override {           // comes after the buttons, once per picture
        for (int i = 0; i < 4; ++i) if (arrows_[i]) (i < 2 ? y : x) += i % 2 ? 0.6f : -0.6f;
        app.pointer.cursor(app.ui, x, y, dt, held_ && !was_, held_, was_ && !held_);
        was_ = held_;
    }
    void button(Button b, bool down) override {
        switch (b) {
            case Button::Accept: held_ = down; break;
            case Button::Up: arrows_[0] = down; break;
            case Button::Down: arrows_[1] = down; break;
            case Button::Left: arrows_[2] = down; break;
            case Button::Right: arrows_[3] = down; break;
            case Button::Back: if (down) app.ui.back(); break;
            case Button::Menu: if (down) app.ui.menu(); break;
            default: break;
        }
    }
    bool textWanted(TextRequest& r) override {
        kip::App::TextRequest q;
        if (!app.textWanted(q)) return false;
        app.pointer.reset(app.ui);
        fingers_.clear();
        held_ = was_ = false;
        std::fill(arrows_, arrows_ + 4, false);
        r = {q.title, q.initial, q.maxLength, q.address};
        return true;
    }
    void entered(const std::string& text, bool ok) override { app.ui.entered(ok ? text : ""); }
    void wake() override { app.wake(); }
    bool playing() const override { return app.playing(); }
    bool quitting() const override { return app.quitting(); }
    void leave() override { app.client.leave(); }

    kip::App app;
private:
    kip::Pointer::Touches fingers_;
    float scale_;
    bool held_ = false, was_ = false, arrows_[4] = {};
};

} // namespace

Front createFront(System& system, Gpu& gpu) {
    auto program = std::make_unique<KipProgram>(system, gpu);
    kip::Mixer& mixer = program->app.mixer;
    return {std::move(program), [&mixer](int16_t* out, int frames) { mixer.mix(out, frames); }};
}
