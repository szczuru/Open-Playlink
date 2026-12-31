// The screens of the pad and the fingers of a player who has only buttons.
#pragma once
#include "link.hpp"
#include "../../../../shared/core/painter.hpp"
#include "../../../knowledge-is-power/port/core/discovery.hpp"

#include <algorithm>
#include <map>

namespace erica {

using playlink::Button;
using playlink::Painter;
using playlink::Rect;
using playlink::Vec;

// What the screens want from the program around them.
struct Device {
    virtual ~Device() = default;
    virtual void askAddress() = 0;
    virtual void quit() = 0;
    virtual void joined(uint32_t ip) = 0;
};

// One or two fingers moved with buttons and sticks.
class Hand {
public:
    explicit Hand(Link& link) : link_(link) {}
    void size(float w, float h);
    void sticks(const float s[4]) { std::copy_n(s, 4, stick_); }
    void press(bool down) { pressed_ = down; }
    void second(bool down) { second_ = down; }              // another finger beside the first
    void pinch(bool down) { pinch_ = down; }                // or one that does the opposite
    void flick(float dx, float dy, bool two);               // a whole movement
    void tick(float dt);
    void letGo();                                           // everything up, e.g. for a real finger
    bool busy() const { return mode_ != None; }
    int count() const { return down_; }
    Vec at(int i) const { return shown_[i]; }
    Vec pointer() const { return pointer_; }

private:
    enum Mode { None, Held, Swept };
    struct Move { Vec from[2], to[2]; int count = 0; };
    void show(int count, const Vec* at);
    void sweep(float dx, float dy, float far);
    Link& link_;
    Mode mode_ = None;
    float w_ = 0, h_ = 0, stick_[4] = {};
    Vec pointer_, shown_[2];
    int down_ = 0;
    bool pressed_ = false, second_ = false, pinch_ = false, ready_ = true, follows_ = false, two_ = false, opposite_ = false;
    float peak_ = 0;
    Move move_;
};

class Front {
public:
    enum Screen { Logos, Begin, Search, List, Join, Play };
    using Texts = std::map<std::string, std::string>;
    Front(Painter& p, Link& link, kip::Discovery& finder, Device& device, Texts texts, const int fonts[2]);

    void resize(float w, float h);
    void tick(double now, float dt);                        // the picture
    void network(double now);
    void draw();
    void touch(int finger, bool down, float x, float y);
    void button(Button b, bool down);
    void sticks(const float s[4]);
    void motion(const playlink::Motion& m) { motion_ = m; moves_ = true; }
    void address(uint32_t ip);
    void wake();
    Screen screen() const { return screen_; }
    bool padUsed = false;
    const char* touchAddress = nullptr;                     // what is written on the button for the address, if there is one

private:
    enum Font { Title, Blurry, Body, Small, Legal };
    struct Target { Rect r; int what; };                    // the number of a console or one of these
    enum { kGo = -1, kAddress = -2, kPause = -3 };
    struct Shown { Prompt p; float alpha = 0; bool wanted = true; };
    struct Fade { float alpha = 0; int what = 0; };

    void go(Screen s);
    void choose(uint32_t ip, const std::string& name);
    void act(int what);
    float size(Font f) const;
    float paragraph(Font f, const std::string& text, float y, float width, uint32_t colour, float room = 0);
    std::string say(const char* key) const { auto t = texts_.find(key); return t == texts_.end() ? key : t->second; }
    void centred(const char* picture, float x, float y, float w, uint32_t tint);
    void dust();
    void drawLogos(); void drawBegin(); void drawSearch(); void drawJoin(); void drawPlay();
    void target(const Rect& r, int what) { targets_.push_back({r, what}); }
    static void near(float& v, float to, float dt) { v = v < to ? std::min(to, v + dt * 0.7f) : std::max(to, v - dt * 0.7f); }

    Painter& p_;
    Link& link_;
    kip::Discovery& finder_;
    Device& device_;
    Texts texts_;
    int fonts_[2];
    Hand hand_;
    Compass compass_;
    playlink::Motion motion_;
    bool moves_ = false;
    Screen screen_ = Logos;
    float w_ = 0, h_ = 0, m_ = 0;
    double now_ = 0, since_ = 0;
    bool picked_ = false, resume_ = false, finding_ = false;
    int chosen_ = 0;
    std::vector<kip::Console> consoles_;
    std::vector<Target> targets_;
    std::map<int, Vec> fingers_;                            // of the player, as far as they are the game's
    int pauseFinger_ = -1;
    std::vector<Shown> prompts_;
    Fade wipe_, choice_, tap_;
    struct Speck { float x, y, size, speed; };
    std::vector<Speck> specks_;
};

} // namespace erica
