#include "front.hpp"

#include <algorithm>
#include <cmath>

namespace erica {

using playlink::Align;
using playlink::Matrix;
using playlink::Picture;
using playlink::faded;

static constexpr uint32_t kInk = 0xFFFFC4BC, kText = 0xC8FFC4BC, kNight = 0xFF2D1E18;      // alpha, blue, green, red
static uint32_t ink(float alpha) { return faded(kInk, alpha); }

// --- fingers made of buttons ------------------------------------------------

void Hand::size(float w, float h) {
    if (w == w_ && h == h_) return;
    letGo();
    w_ = w; h_ = h;
    pointer_ = {w / 2, h / 2};
}

// Tells the game about fingers that are there now, were moved or have gone.
void Hand::show(int count, const Vec* at) {
    for (int i = count; i < down_; ++i) link_.finger(i, Link::Up, shown_[i].x, shown_[i].y, w_, h_);
    for (int i = 0; i < count; ++i) {
        link_.finger(i, i < down_ ? Link::Move : Link::Down, at[i].x, at[i].y, w_, h_);
        shown_[i] = at[i];
    }
    down_ = count;
}

void Hand::letGo() {
    show(0, nullptr);
    mode_ = None;
    pressed_ = false;
}

void Hand::sweep(float dx, float dy, float far) {
    const float m = std::min(w_, h_), n = std::hypot(dx, dy);
    if (opposite_) {                                        // up and right move them apart, down and left together
        const bool apart = std::fabs(dx) > std::fabs(dy) ? dx > 0 : dy < 0;
        const float a = m * (apart ? 0.06f : 0.36f), b = m * (apart ? 0.36f : 0.06f);
        move_ = {{{w_ / 2 + a, h_ / 2}, {w_ / 2 - a, h_ / 2}}, {{w_ / 2 + b, h_ / 2}, {w_ / 2 - b, h_ / 2}}, 2};
        return;
    }
    const Vec by{dx / n * far * m * 0.42f, dy / n * far * m * 0.42f};
    const float side = two_ ? m * 0.14f : 0;
    move_.count = two_ ? 2 : 1;
    for (int i = 0; i < 2; ++i) {
        move_.from[i] = {pointer_.x + side * ((float)i - 0.5f), pointer_.y};
        move_.to[i] = {move_.from[i].x + by.x, move_.from[i].y + by.y};
    }
}

void Hand::flick(float dx, float dy, bool two) {
    if (mode_ != None) return;
    two_ = two || second_;
    opposite_ = pinch_ && !two;
    follows_ = false;
    sweep(dx, dy, 1);
    mode_ = Swept;
    show(move_.count, move_.from);
}

void Hand::tick(float dt) {
    const float m = std::min(w_, h_);
    if (m <= 0) return;
    pointer_.x = std::clamp(pointer_.x + stick_[0] * m * 1.3f * dt, 0.f, w_ - 1);
    pointer_.y = std::clamp(pointer_.y + stick_[1] * m * 1.3f * dt, 0.f, h_ - 1);
    const float dx = stick_[2], dy = stick_[3], n = std::hypot(dx, dy);
    if (n < 0.1f) ready_ = true;

    if (mode_ == None && pressed_) mode_ = Held;
    if (mode_ == Held) {
        const Vec both[2] = {pointer_, {std::min(pointer_.x + m * 0.14f, w_ - 1), pointer_.y}};
        if (pressed_) return show(second_ ? 2 : 1, both);
        show(0, nullptr);
        mode_ = None;
        return;
    }
    if (mode_ == None && ready_ && n > 0.3f) {
        flick(dx, dy, false);
        follows_ = true;
        ready_ = false;
        peak_ = n;
        return;
    }
    if (mode_ != Swept) return;
    if (follows_) {                                         // the finger is where the stick is, until the stick is let go
        peak_ = std::max(peak_, n);
        if (n < peak_ * 0.6f) follows_ = false;
        else sweep(dx, dy, std::min(1.f, n));
    }
    // At most as fast as a quick finger: the whole way takes a sixth of a second.
    Vec at[2];
    float left = 0;
    for (int i = 0; i < move_.count; ++i) {
        const float x = move_.to[i].x - shown_[i].x, y = move_.to[i].y - shown_[i].y, d = std::hypot(x, y), step = m * 2.5f * dt;
        const float k = d <= step ? 1 : step / d;
        at[i] = {shown_[i].x + x * k, shown_[i].y + y * k};
        left = std::max(left, d - step);
    }
    show(move_.count, at);
    if (left <= 0 && !follows_) { show(0, nullptr); mode_ = None; }
}

// --- screens ----------------------------------------------------------------

Front::Front(Painter& p, Link& link, kip::Discovery& finder, Device& device, Texts texts, const int fonts[2])
    : p_(p), link_(link), finder_(finder), device_(device), texts_(std::move(texts)), hand_(link) {
    std::copy_n(fonts, 2, fonts_);
    unsigned seed = 7;
    auto random = [&](float from, float to) { seed = seed * 1103515245 + 12345; return from + (to - from) * (float)(seed >> 16 & 32767) / 32767.f; };
    for (int i = 0; i < 500; ++i) {
        const float size = i < 100 ? random(4, 10) : random(2, 4);
        specks_.push_back({random(0, 1), random(0, 1), size, random(0.5f, 3)});
    }
    // A soft dot, as the shader of the original makes it.
    std::vector<uint32_t> px(32 * 32);
    for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
        const float d = std::hypot((float)x - 15.5f, (float)y - 15.5f) / 32, t = std::clamp((d - 0.1f) / 0.4f, 0.f, 1.f);
        px[(size_t)(y * 32 + x)] = playlink::rgba(1, 1, 1, 1 - t * t * (3 - 2 * t));
    }
    p_.keep("dot", 32, 32, px.data());
}

void Front::resize(float w, float h) {
    w_ = w; h_ = h; m_ = std::min(w, h);
    hand_.size(w, h);
}

void Front::go(Screen s) {
    if (s == screen_) return;
    hand_.letGo();
    fingers_.clear();
    pauseFinger_ = -1;
    screen_ = s;
    since_ = now_;
    chosen_ = 0;
    if (s == Play) { prompts_.clear(); wipe_ = choice_ = tap_ = {}; }
    const bool find = s == Search || s == List;
    if (find && !finding_) finder_.start();
    if (!find && finding_) finder_.stop();
    finding_ = find;
}

void Front::choose(uint32_t ip, const std::string& name) {
    if (link_.log) link_.log("chosen: " + name);
    picked_ = true;
    link_.connect(ip);
    go(Join);
}

void Front::address(uint32_t ip) { choose(ip, "by its address"); }

void Front::wake() {
    if (finding_) { finder_.stop(); finder_.start(); }
    if (screen_ != Play && screen_ != Join) return;
    resume_ = true;                                         // back to the same console
    link_.lost();
}

void Front::network(double now) {
    if (finding_) finder_.tick(now);
    link_.tick(now);
}

void Front::tick(double now, float dt) {
    now_ = now;
    if (finding_) consoles_ = finder_.consoles();
    const double here = now - since_;
    switch (screen_) {
        case Logos: if (here >= 8) go(Begin); break;
        case Begin: break;
        case Search:                                        // the original looks around for five seconds before it shows what it has found
            if (here < 5 || consoles_.empty()) break;
            if (consoles_.size() == 1 && !picked_) choose(consoles_[0].ip, consoles_[0].name); else go(List);
            break;
        case List:
            if (consoles_.empty()) go(Search);
            chosen_ = std::clamp(chosen_, 0, std::max(0, (int)consoles_.size() - 1));
            break;
        case Join: case Play:
            if (link_.state() == Link::Playing && screen_ == Join) { device_.joined(link_.ip()); go(Play); }
            else if (link_.state() == Link::Idle) {
                if (resume_) { resume_ = false; link_.connect(link_.ip()); go(Join); }
                else go(Search);
            }
            break;
    }
    if (moves_) { compass_.feel(motion_, dt); moves_ = false; }
    if (screen_ != Play) return;

    if (compass_.known) link_.rotation(compass_.azimuth, compass_.pitch, compass_.roll);
    if (fingers_.empty() && pauseFinger_ < 0) hand_.tick(dt);
    link_.flush();

    const Wanted& w = link_.wanted();
    for (auto& s : prompts_) s.wanted = false;
    auto want = [&](const Prompt& p) {
        for (auto& s : prompts_) if (s.p.kind == p.kind && s.p.id == p.id) { s.p = p; s.wanted = true; return; }
        prompts_.push_back({p});
    };
    for (auto& p : w.swipes) want(p);
    for (auto& p : w.scrubs) want(p);
    for (auto& s : prompts_) near(s.alpha, s.wanted ? 1 : 0, dt);
    prompts_.erase(std::remove_if(prompts_.begin(), prompts_.end(), [](const Shown& s) { return !s.wanted && s.alpha <= 0; }), prompts_.end());
    near(wipe_.alpha, w.wipe ? 1 : 0, dt);
    near(choice_.alpha, w.choices > 0 ? 1 : 0, dt);
    const int tap = w.choices > 0 || w.swipes.size() + w.scrubs.size() > 0 ? 0 : w.tap >= kTap && w.tap <= kExit ? w.tap : 0;
    if (tap && tap != tap_.what) { if (tap_.alpha <= 0) tap_.what = tap; }
    near(tap_.alpha, tap && tap == tap_.what ? 1 : 0, dt);
}

// --- input ------------------------------------------------------------------

void Front::act(int what) {
    if (what == kAddress) device_.askAddress();
    else if (what == kGo) go(Search);
    else if (what >= 0 && what < (int)consoles_.size()) choose(consoles_[(size_t)what].ip, consoles_[(size_t)what].name);
}

void Front::touch(int finger, bool down, float x, float y) {
    padUsed = false;
    const bool fresh = down && !fingers_.count(finger) && finger != pauseFinger_;
    int hit = 0;
    bool on = false;
    if (fresh) for (auto& t : targets_) if (x >= t.r.x && y >= t.r.y && x < t.r.right() && y < t.r.bottom()) { hit = t.what; on = true; }
    if (screen_ != Play) {
        // These buttons listen to the first touch; the big one of the start to the end of it, like the original.
        if (screen_ == Begin) { if (fresh && on) fingers_[finger] = {x, y}; else if (!down && fingers_.erase(finger)) act(kGo); return; }
        if (fresh) { fingers_[finger] = {x, y}; if (on) act(hit); }
        else if (!down) fingers_.erase(finger);
        return;
    }
    if (finger == pauseFinger_) { if (!down) { pauseFinger_ = -1; link_.muted = false; } return; }
    if (fresh) {
        hand_.letGo();
        if (on && hit == kPause) { pauseFinger_ = finger; link_.pause(); link_.muted = true; return; }
        fingers_[finger] = {x, y};
        link_.finger(finger, Link::Down, x, y, w_, h_);
        return;
    }
    auto f = fingers_.find(finger);
    if (f == fingers_.end()) return;
    if (down) { f->second = {x, y}; link_.finger(finger, Link::Move, x, y, w_, h_); }
    else { link_.finger(finger, Link::Up, f->second.x, f->second.y, w_, h_); fingers_.erase(f); }
}

void Front::sticks(const float s[4]) {
    if (s[0] != 0 || s[1] != 0 || s[2] != 0 || s[3] != 0) padUsed = true;
    hand_.sticks(s);
}

void Front::button(Button b, bool down) {
    if (down) padUsed = true;
    if (screen_ == Play) {
        const bool free = down && fingers_.empty() && pauseFinger_ < 0;      // no real finger is there
        const bool leaves = link_.wanted().tap == kExit && link_.wanted().choices == 0;
        switch (b) {
            case Button::Accept:
                if (free && leaves) hand_.flick(0, 1, true); else hand_.press(down);
                break;
            case Button::LeftShoulder: hand_.pinch(down); break;
            case Button::RightShoulder: hand_.second(down); break;
            case Button::Menu: if (down) link_.pause(); break;
            case Button::Back: if (free) hand_.flick(0, 1, true); break;
            case Button::Left: if (free) hand_.flick(-1, 0, false); break;
            case Button::Right: if (free) hand_.flick(1, 0, false); break;
            case Button::Up: if (free) hand_.flick(0, -1, false); break;
            case Button::Down: if (free) hand_.flick(0, 1, false); break;
            default: break;
        }
        return;
    }
    if (b == Button::Accept) hand_.press(false);
    if (b == Button::LeftShoulder) hand_.pinch(down);
    if (b == Button::RightShoulder) hand_.second(down);
    if (!down) return;
    if ((b == Button::Address || b == Button::View) && (screen_ == Begin || screen_ == Search || screen_ == List)) return device_.askAddress();
    switch (b) {
        case Button::Accept: case Button::Menu:
            if (screen_ == Begin) act(kGo);
            else if (screen_ == List && b == Button::Accept) act(chosen_);
            break;
        case Button::Back:
            if (screen_ == Join) { link_.disconnect(); go(Search); }
            else if (screen_ != Logos) device_.quit();
            break;
        case Button::Up: if (chosen_ > 0) --chosen_; break;
        case Button::Down: if (chosen_ + 1 < (int)consoles_.size()) ++chosen_; break;
        default: break;
    }
}

// --- the picture ------------------------------------------------------------

// Points of the original at the 96 dots per inch of openFrameworks.
float Front::size(Font f) const {
    static const float points[] = {73, 51, 38.5f, 28, 20};
    return points[f] * m_ / 750 * 0.8f * 96 / 72;
}

// Lines in the middle, from y down; returns where they end. With `room` they are made smaller until they fit in that height.
float Front::paragraph(Font f, const std::string& text, float y, float width, uint32_t colour, float room) {
    const int font = fonts_[f == Title ? 0 : 1];
    float s = size(f), high = p_.measure(font, s, text, width).y;
    for (int i = 0; i < 12 && room > 0 && high > room; ++i) high = p_.measure(font, s *= 0.92f, text, width).y;
    p_.text(font, s, text, {}, {w_ / 2 - width / 2, y, width, high + s}, colour, Align::Centre);
    return y + high;
}

void Front::centred(const char* picture, float x, float y, float w, uint32_t tint) {
    const Picture p = p_.picture(picture);
    if (!p.w) return;
    const float h = w * (float)p.h / (float)p.w;
    p_.image(p, {}, {x - w / 2, y - h / 2, w, h}, tint);
}

// Soft dots in the background: half of them sink, the others tremble where they are.
void Front::dust() {
    const Picture dot = p_.picture("dot");
    const float scale = m_ / 1080, w = w_ + 200 * scale, h = h_ + 200 * scale;
    const uint32_t tint = ink(0.5f);
    for (size_t i = 0; i < specks_.size(); ++i) {
        const Speck& s = specks_[i];
        float x = s.x * w, y = s.y * h;
        if (i % 2) y = std::fmod(y + (float)std::fmod(now_, 36000.0) * s.speed * 10 * scale, h);
        else { x += std::sin(s.speed + (float)std::fmod(now_, 6283.1853)) * 12 / s.speed * scale; }
        const float r = std::max(1.f, s.size * 1.414f * scale);
        p_.image(dot, {}, {x - 100 * scale - r / 2, y - 100 * scale - r / 2, r, r}, tint, {0, 0, 1, 1}, true);
    }
}

void Front::draw() {
    targets_.clear();
    if (screen_ == Logos) return drawLogos();
    p_.fill({}, {0, 0, w_, h_}, kNight);
    dust();
    if (screen_ == Begin) drawBegin();
    else if (screen_ == Join) drawJoin();
    else if (screen_ == Play) drawPlay();
    else drawSearch();
}

void Front::drawLogos() {
    p_.fill({}, {0, 0, w_, h_}, 0xFF000000);
    const float scale = m_ / 1080;
    if (now_ - since_ < 4) centred("presents", w_ / 2, h_ / 2, std::min(w_, 1080 * scale), 0xFFFFFFFF);
    else centred("developer", w_ / 2, h_ / 2, std::min(w_ / 1.5f, 1902 * scale), 0xFFFFFFFF);
    const std::string legal = say("legal");
    const float high = p_.measure(fonts_[1], size(Legal), legal, w_ * 0.9f).y;
    paragraph(Legal, legal, h_ - high - 10 * scale, w_ * 0.9f, kText);
}

void Front::drawBegin() {
    const Picture p = p_.picture("play");
    const float s = std::min((float)p.w * m_ / 1080, w_ / 2), x = w_ / 2 - s / 2, y = h_ / 2 - h_ / 8 - s / 2;
    p_.image(p, {}, {x, y, s, s}, 0xFFFFFFFF);
    target({x, y, s, s}, kGo);
}

void Front::drawSearch() {
    if (screen_ == Search && now_ - since_ > 15 && consoles_.empty()) {
        float y = paragraph(Blurry, say("no-ps4-detected"), h_ * 0.1f, w_ * (w_ > h_ ? 0.7f : 0.8f), kText, h_ * 0.25f) + h_ * 0.06f;
        y = paragraph(Body, say("make-sure-wifi"), y, w_ * 0.8f, kText, h_ * 0.25f) + h_ * 0.03f;
        paragraph(Body, say("use-hotspot"), y, w_ * 0.8f, kText, h_ * 0.2f);
    } else {
        float y = paragraph(Title, say("choose-your-ps4"), h_ * 0.1f, w_ * 0.85f, kText, h_ * 0.32f) + h_ * 0.05f;
        const float s = size(Body), step = p_.lineHeight(fonts_[1], s) * (consoles_.size() > 4 && w_ > h_ ? 1.15f : 1.7f);
        if (screen_ == List) for (size_t i = 0; i < consoles_.size() && y + step < h_ * 0.94f; ++i, y += step) {
            const bool on = padUsed && (int)i == chosen_;
            const std::string name = consoles_[i].name.empty() ? say("connect-start") : consoles_[i].name;
            const Rect r{w_ * 0.15f, y, w_ * 0.7f, step};
            if (on) p_.fill({}, {r.x, r.y + step * 0.06f, r.w, step * 0.88f}, ink(0.16f));
            p_.text(fonts_[1], s, name, {}, {r.x, y + (step - p_.lineHeight(fonts_[1], s)) / 2, r.w, step}, on ? kInk : kText, Align::Centre, false);
            target(r, (int)i);
        }
    }
    if (touchAddress && !padUsed) {
        const float s = size(Small), high = p_.lineHeight(fonts_[1], s) * 1.8f;
        const Rect r{w_ * 0.2f, h_ - high * 1.4f, w_ * 0.6f, high};
        p_.text(fonts_[1], s, touchAddress, {}, {r.x, r.y + high * 0.22f, r.w, high}, kText, Align::Centre, false);
        target(r, kAddress);
    }
}

void Front::drawJoin() {
    if (link_.trying() < 5) return;                         // it may take a moment
    const float y = paragraph(Title, say("start-erica"), h_ * 0.2f, w_ * 0.9f, kText, h_ * 0.3f);
    paragraph(Body, say("start-ps4"), std::max(h_ * 0.5f, y + h_ * 0.04f), w_ * 0.7f, kText, h_ * 0.4f);
}

void Front::drawPlay() {
    const Wanted& w = link_.wanted();
    for (auto& s : prompts_) {
        const bool scrub = s.p.kind == kScrub;
        float x = s.p.x, y = s.p.y;
        if (w_ < h_) {                                      // the picture of the TV in the middle of an upright phone
            const float k = scrub && w.scrubType == 2 ? 0.9f : 0.5f;
            x = (2 * x - 1) * k / 2 + 0.5f;
            y = (2 * y - 1) * 0.365625f / 2 + 0.5f;
        }
        const Picture p = p_.picture(scrub ? "scrub" : "swipe");
        if (!p.w) continue;
        const float wide = m_ * 0.7f, high = wide * (float)p.h / (float)p.w * (scrub ? 2 : 1);
        const Matrix to = Matrix::move(x * w_, y * h_) * Matrix::turn(-std::atan2(s.p.dy, -s.p.dx)) * Matrix::move(scrub ? wide * -0.44f : 0, 0);
        p_.image(p, to, {-wide / 2, -high / 2, wide, high}, ink(s.alpha * 64 / 255));
    }
    if (wipe_.alpha > 0) {
        const Picture p = p_.picture("wipe");
        const float wide = m_ * 0.4f, high = p.w ? wide * (float)p.h / (float)p.w : 0;
        p_.image(p, {}, {w_ / 2 - wide / 2, h_ * 0.98f - high, wide, high}, ink(wipe_.alpha));
    }
    static const char* const pictures[] = {"tap", "phone", "exit"};
    static const char* const words[] = {"tap-capitalised", "drag-to-explore-capitalised", "exit-capitalised"};
    auto hint = [&](int what, float alpha) {
        if (alpha <= 0 || what < kTap || what > kExit) return;
        const float whole = m_ * 0.6f;
        const Picture p = p_.picture(pictures[what - 1]);
        if (!p.w) return;
        const float high = whole * (float)p.h / (float)p.w;
        centred(pictures[what - 1], w_ / 2, h_ / 2, whole / 2, ink(alpha));
        paragraph(Body, say(words[what - 1]), h_ / 2 + high * 0.4f, m_ * 0.54f, ink(alpha), h_ / 2 - high * 0.4f - m_ * 0.02f);
    };
    hint(kExplore, choice_.alpha);
    hint(tap_.what, tap_.alpha);

    const Picture pause = p_.picture("pause");
    const float s = m_ / 1080 / 4, pw = 478 * s, ph = 469 * s;
    const Rect at{w_ * 0.95f - pw, h_ * 0.05f, pw, ph};
    p_.image(pause, {}, at, kText);
    target(at, kPause);

    if (!padUsed) return;
    const Picture dot = p_.picture("dot");
    const int n = std::max(1, hand_.count());
    for (int i = 0; i < n; ++i) {
        const Vec v = hand_.count() ? hand_.at(i) : hand_.pointer();
        const float r = m_ * (hand_.count() ? 0.11f : 0.06f);
        p_.image(dot, {}, {v.x - r / 2, v.y - r / 2, r, r}, ink(hand_.count() ? 0.95f : 0.6f));
    }
}

} // namespace erica
