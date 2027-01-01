#include "kit.hpp"

#include <algorithm>
#include <cmath>

namespace uno {

float ease::round(float t) { t -= 1; return std::sqrt(std::max(0.f, 1 - t * t)); }
float ease::soft(float t) { return t * t * (3 - 2 * t); }

void Timeline::run(float seconds, std::function<void(float)> each, std::function<void()> then, float delay) {
    if (each && delay <= 0) each(0);
    all_.push_back({delay, seconds, 0, std::move(each), std::move(then)});
}

void Timeline::tick(float dt) {
    const int age = age_;
    size_t n = all_.size();                                 // what is added meanwhile begins with the next picture
    for (auto i = all_.begin(); n && i != all_.end(); --n) {
        Thing& t = *i;
        float d = dt;
        if (t.wait > 0) { t.wait -= d; if (t.wait > 0) { ++i; continue; } d = -t.wait; t.wait = 0; }
        t.time += d;
        const bool over = t.time >= t.length;
        if (t.each) {
            auto f = t.each;                                // it may clear the list
            f(over ? 1 : t.time / t.length);
            if (age != age_) return;
        }
        if (!over) { ++i; continue; }
        auto f = std::move(t.then);
        i = all_.erase(i);
        if (f) { f(); if (age != age_) return; }
    }
}

Node* tappable(Node* n) {
    while (n && !n->tap) n = n->parent;
    return n;
}

Kit::Kit(Space& s, Painter& p, Sound& sound, Device& d) : space(s), painter(p), device(d), sound_(sound) {
    flat_.camera = true;
    flat_.p = {0, 0, -1000};
    flat_.view[0] = 2 * 57.29578f * std::atan(540 / 1000.f);
    // A soft frame for what the cross has chosen.
    const int n = 64;
    std::vector<uint32_t> px(n * n);
    for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) {
        const float half = n / 2.f, round = 16, edge = half - 7;
        const float dx = std::max(0.f, std::fabs(x + 0.5f - half) - (edge - round)), dy = std::max(0.f, std::fabs(y + 0.5f - half) - (edge - round));
        const float away = std::fabs(std::sqrt(dx * dx + dy * dy) - round);     // from the line
        px[y * n + x] = rgba(1, 1, 1, std::max(std::clamp(3.5f - away, 0.f, 1.f), 0.45f * std::clamp(1 - away / 7, 0.f, 1.f)));
    }
    ring_ = painter.keep("uno-ring", n, n, px.data());
}

void Kit::frame(float w, float h, float left, float right) {
    whole_ = {0, 0, w, h};
    window_ = {left, 0, w - left - right, h};
    if (window_.w * 9 < window_.h * 16) { const float high = window_.w * 9 / 16; window_.y = (h - high) / 2; window_.h = high; }
    space.window(window_);
    wide = window_.w / (window_.h / 9) / 16;
    slim = window_.h / window_.w <= 0.5f;
}

View Kit::view(Layer& l) { return space.view(l.camera ? *l.camera : flat_); }

Layer& Kit::open(const std::string& tree, bool modal) {
    layers_.push_back(std::make_unique<Layer>());
    Layer& l = *layers_.back();
    l.modal = modal;
    if (!tree.empty()) l.root.add(space.tree(tree));
    return l;
}

void Kit::raise(Layer* l) {
    const auto i = std::find_if(layers_.begin(), layers_.end(), [l](auto& o) { return o.get() == l; });
    if (i != layers_.end()) std::rotate(i, i + 1, layers_.end());
}

void Kit::close(Layer* l) {
    if (!l) return;
    l->gone = true;
    l->on = false;
    if (held_ == l) { held_ = nullptr; pressed_ = nullptr; }
    chosen_ = nullptr;
}

Layer* Kit::top() {
    for (size_t i = layers_.size(); i--;) {
        Layer& l = *layers_[i];
        if (l.on && (l.modal || l.button || l.back)) return &l;
    }
    return nullptr;
}

void Kit::tick(float dt) {
    pulse_ += dt;
    for (size_t i = 0; i < layers_.size(); ++i) {           // new ones may come meanwhile
        Layer& l = *layers_[i];
        if (l.gone) continue;
        l.time.tick(dt);
        if (!l.gone && l.tick) l.tick(dt);
        if (!l.gone && l.on) space.tick(l.root, dt);
    }
    if (std::any_of(layers_.begin(), layers_.end(), [](auto& l) { return l->gone; })) {
        bool pressed = false, chosen = false;               // what was held or chosen may be in one that stays
        for (auto& l : layers_) if (!l->gone) l->root.each([&](Node& n) { pressed |= &n == pressed_; chosen |= &n == chosen_; });
        if (!pressed) pressed_ = nullptr;
        if (!chosen) chosen_ = nullptr;
        layers_.erase(std::remove_if(layers_.begin(), layers_.end(), [](auto& l) { return l->gone; }), layers_.end());
    }
}

void Kit::draw() {
    // What lies below a full ground is not drawn.
    size_t first = 0;
    for (size_t i = layers_.size(); i-- && !first;) {
        Layer& l = *layers_[i];
        if (!l.on || l.alpha < 1) continue;
        l.root.each([&](Node& n) {
            if (first || n.picture != "t_UI_bg_nologo" || n.w < 1920 || n.colour.a < 1) return;
            for (const Node* a = &n; a; a = a->parent) if (!a->on || a->alpha < 1) return;
            first = i;
        });
    }
    for (size_t i = first; i < layers_.size(); ++i) {
        Layer& l = *layers_[i];
        if (!l.on || l.alpha <= 0) continue;
        const View v = view(l);
        space.arrange(l.root, v);
        space.draw(l.root, v, l.alpha);
    }
    Layer* l = pad ? top() : nullptr;
    if (l && !l->deaf && chosen_) for (auto& t : targets(*l)) if (t.first == chosen_) ring(t.second);
    // Beside a picture that is not as wide or as high as the screen.
    if (window_.y > 0) { painter.fill({}, {0, 0, whole_.w, window_.y}, 0xFF000000); painter.fill({}, {0, window_.bottom(), whole_.w, whole_.h - window_.bottom()}, 0xFF000000); }
    if (window_.x > 0) painter.fill({}, {0, 0, window_.x, whole_.h}, 0xFF000000);
    if (window_.right() < whole_.w) painter.fill({}, {window_.right(), 0, whole_.w - window_.right(), whole_.h}, 0xFF000000);
}

void Kit::ring(const Rect& r) {
    const float grow = window_.h * (0.006f + 0.003f * std::sin(pulse_ * 5)), m[4] = {0.45f, 0.45f, 0.45f, 0.45f};
    const float size = std::min({window_.h * 0.055f, (r.w + 2 * grow) * 0.49f, (r.h + 2 * grow) * 0.49f}) / 0.45f;
    painter.box(ring_, {}, {r.x - grow, r.y - grow, r.w + 2 * grow, r.h + 2 * grow}, m, size, size, rgba(1, 0.86f, 0.2f, 0.95f), false);
}

Node* Kit::under(float x, float y, Layer** of) {
    for (size_t i = layers_.size(); i--;) {
        Layer& l = *layers_[i];
        if (!l.on) continue;
        *of = &l;
        if (!l.deaf) if (Node* n = space.hit(l.root, view(l), x, y)) return n;
        if (l.modal || l.finger) return nullptr;
    }
    *of = nullptr;
    return nullptr;
}

static void hold(Node* n, bool down) { if (n && n->button) n->button->down = down; }

void Kit::touch(int finger, bool down, float x, float y) {
    if (finger_ >= 0 && finger != finger_) return;          // one finger at a time, as in the original
    const Vec now{x, y};
    if (down && finger_ < 0) {
        finger_ = finger;
        from_ = last_ = now;
        taken_ = false;
        chosen_ = nullptr;
        Layer* l = nullptr;
        pressed_ = under(x, y, &l);
        held_ = l;
        if (l && !l->deaf && l->finger) l->finger(Phase::Down, x, y);
        hold(pressed_, true);
        return;
    }
    if (finger_ < 0) return;
    if (down) {
        last_ = now;
        if (held_ && !held_->deaf && held_->finger && held_->finger(Phase::Move, x, y) && !taken_) { taken_ = true; hold(pressed_, false); pressed_ = nullptr; }
        if (pressed_) hold(pressed_, space.over(*pressed_, view(*held_), x, y));
        return;
    }
    finger_ = -1;
    Layer* l = held_;
    Node* n = pressed_;
    held_ = nullptr;
    pressed_ = nullptr;
    hold(n, false);
    if (!l || l->gone || l->deaf) return;
    const bool on = n && !taken_ && space.over(*n, view(*l), last_.x, last_.y);
    if (l->finger && l->finger(Phase::Up, last_.x, last_.y)) return;
    if (on) if (Node* t = tappable(n)) press(*t);
}

std::vector<std::pair<Node*, Rect>> Kit::targets(Layer& l) {
    std::vector<std::pair<Node*, Rect>> all;
    const View v = view(l);
    l.root.each([&](Node& n) {
        if (!n.tap || !n.visible()) return;
        Node* shape = &n;
        if (!n.box && n.kind == Node::None) n.each([&](Node& k) { if (shape == &n && (k.box || k.kind != Node::None)) shape = &k; });
        const Rect r = space.bounds(*shape, v);
        if (r.w > 1 && r.h > 1 && r.x + r.w / 2 > window_.x && r.x + r.w / 2 < window_.right() && r.y + r.h / 2 > window_.y && r.y + r.h / 2 < window_.bottom()) all.push_back({&n, r});
    });
    return all;
}

void Kit::button(Button b, bool down) {
    if (down) finger_ = -1;
    Layer* l = top();
    if (!l || l->deaf) return;
    if (l->button && l->button(b, down)) return;
    if (!down) return;
    if (b == Button::Back) { if (l->back) { auto f = l->back; f(); } return; }
    const auto all = targets(*l);
    const auto now = std::find_if(all.begin(), all.end(), [&](auto& t) { return t.first == chosen_; });
    if (b == Button::Accept) { if (now != all.end()) press(*now->first); else if (!all.empty()) chosen_ = all.size() == 1 ? (press(*all[0].first), nullptr) : all.back().first; return; }
    const int dx = b == Button::Right ? 1 : b == Button::Left ? -1 : 0, dy = b == Button::Down ? 1 : b == Button::Up ? -1 : 0;
    if ((!dx && !dy) || all.empty()) return;
    if (now == all.end()) { chosen_ = all.back().first; return; }
    const auto middle = [](const Rect& r) { return Vec{r.x + r.w / 2, r.y + r.h / 2}; };
    const Vec a = middle(now->second);
    float best = 1e9f;
    Node* next = nullptr;
    for (auto& t : all) {
        if (t.first == chosen_) continue;
        const Vec c = middle(t.second);
        const float along = (c.x - a.x) * dx + (c.y - a.y) * dy, aside = std::fabs((c.x - a.x) * dy) + std::fabs((c.y - a.y) * dx);
        if (along <= 1 || aside > along * 4) continue;
        if (along + aside * 2 < best) { best = along + aside * 2; next = t.first; }
    }
    if (next) { chosen_ = next; play("ui_common_tab"); }
}

Layer& Kit::question(const std::string& title, const std::string& text, const std::string& yes, const std::string& no, std::function<void()> sure, std::function<void()> not_) {
    Layer& l = open("prefabs/ui/commonpopup", true);
    Node& r = l.root;
    r.at("LabelTitle").say(words(title));
    Node& t = r.at("LabelContent").say(words(text));
    r.at("ScrollBar").show(false);
    t.box = false;
    const bool one = no.empty();
    r.at("CancelButton").show(!one);
    r.at("ConfrimButton").show(!one);
    r.at("SingleConfrimButton").show(one);
    const auto shut = [this, &l](const char* sound, std::function<void()> then) {
        return [this, &l, sound, then] { if (l.gone) return; play(sound); close(&l); if (then) then(); };
    };
    Node& ok = r.at(one ? "SingleConfrimButton" : "ConfrimButton");
    ok.at("Label").say(words(yes));
    ok.tap = shut("ui_common_confirm", sure);
    if (!one) {
        Node& c = r.at("CancelButton");
        c.at("Label").say(words(no));
        c.tap = shut("ui_common_cancel", not_);
        l.back = c.tap;
    }
    chosen_ = &ok;
    play("ui_common_popout");
    return l;
}

void Kit::toast(const std::string& text, float seconds) {
    Layer& l = open();
    auto board = std::make_unique<Node>();
    board->kind = Node::Sprite;
    board->picture = "Common/MenuDescBg";
    board->w = 1500;
    board->h = 110;
    board->p = {0, -300, 0};
    Node& b = l.root.add(std::move(board));
    auto line = std::make_unique<Node>();
    line->kind = Node::Label;
    line->w = 1300;
    line->h = 80;
    line->size = 42;
    line->depth = 1;
    line->say(words(text));
    b.add(std::move(line));
    l.time.run(0.25f, [&l](float t) { l.alpha = t; });
    l.time.run(0.25f, [&l](float t) { l.alpha = 1 - t; }, [this, &l] { close(&l); }, seconds);
}

} // namespace uno
