#include "kit.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace wordhunters {

using namespace playlink;

Word letters(const std::string& s) {
    Word out;
    for (size_t i = 0; i < s.size();) {
        const uint8_t c = (uint8_t)s[i++];
        int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
        char32_t v = more == 3 ? c & 7 : more == 2 ? c & 15 : more == 1 ? c & 31 : c;
        for (; more && i < s.size(); --more) v = v << 6 | ((uint8_t)s[i++] & 63);
        out += v;
    }
    return out;
}

std::string utf8(const Word& w) { std::string s; for (char32_t c : w) kip::appendUtf8(s, (unsigned)c); return s; }

Kit::Kit(ugui::Stage& s, Sound& sound, Device& d, const Json& screens, Texts texts, std::string logo)
    : stage(s), device(d), sound_(sound), texts_(std::move(texts)), names_(screens["cities"]) {
    for (auto& m : screens["moves"].members()) moves_[std::atoi(m.first.c_str())] = ugui::Moves::read(m.second);
    for (auto& t : screens["trees"].members()) {
        auto n = ugui::build(t.second);
        if (n->name == "MainCanvas") root = std::move(n); else prefabs_[std::atoi(t.first.c_str())] = std::move(n);
    }
    if (!root) root = std::make_unique<Node>();             // without its files it has nothing to show, but must not fail
    ugui::attach(*root, moves_);
    ugui::bind(*root);
    root->at[0] = root->at[1] = root->turn = 0;
    scale(*root, 1);
    root->each([this](Node& n) { prepare(n); });
    index(*root);
    root->each([this](Node& n) {
        const Json& a = n.script("AdjustPositionForAspectRatio");
        if (a.isObject()) edges_.push_back({&n, {a["Mode"].asInt() ? -1.f : 1.f, n.at[1]}});
        if (n.script("Pressable").isObject()) off(n);
    });
    for (int i : {98, 449, 437, 121, 125}) of(i).show(false);        // guides of its makers, what they never used
    for (int i = 418; i <= 422; ++i) of(i).show(std::to_string(i) == logo);
    for (int i : {19, 20, 21, 22, 119}) of(i).say("");
    for (int i : {27, 30, 34, 38, 417, 16}) of(i).show(false);
}

void Kit::index(Node& n) { if (n.id) known_[n.id] = &n; for (auto& k : n.kids) index(*k); }

void Kit::prepare(Node& n) {
    if (const Json& t = n.script("Localize"); t.isObject() && n.text && texts_.count(t["term"].asString())) n.text->say = say(t["term"].asString());
    if (n.text) n.text->whole = true;                       // translated words
    // The original has a round end of a line as a picture of its own.
    if (n.id == 710) n.size[0] = n.size[1] = 100;
}

Node& Kit::spawn(Node& parent, int prefab, float x, float y, float s) {
    auto p = prefabs_.find(prefab);
    auto n = p == prefabs_.end() ? std::make_unique<Node>() : p->second->copy();
    ugui::attach(*n, moves_);
    ugui::bind(*n);
    n->each([this](Node& k) { prepare(k); });
    n->active = true;
    n->low[0] = n->low[1] = n->high[0] = n->high[1] = 0.5f;
    at(*n, x, y);
    scale(*n, s);
    n->parent = &parent;
    parent.kids.push_back(std::move(n));
    return *parent.kids.back();
}

void Kit::drop(const Node& n) {
    hands_.erase(&n);
    effects_.erase(&n);
    if (focus_ == &n) focus_ = nullptr;
    for (Hold* h : {&pad_, &pressed_}) { if (h->node == &n) *h = {}; if (h->target == &n) h->target = nullptr; }
    for (auto& f : fingers_) { if (f.second.hold.node == &n) f.second.hold = {}; if (f.second.hold.target == &n) f.second.hold.target = nullptr; }
    for (auto& k : n.kids) drop(*k);
}

void Kit::gone(Node& n) {
    drop(n);
    if (!n.parent) return;
    auto& list = n.parent->kids;
    for (size_t i = 0; i < list.size(); ++i) if (list[i].get() == &n) { list.erase(list.begin() + (long)i); return; }
}

void Kit::front(Node& n) {
    if (!n.parent) return;
    auto& list = n.parent->kids;
    for (size_t i = 0; i < list.size(); ++i) if (list[i].get() == &n) { std::rotate(list.begin() + (long)i, list.begin() + (long)i + 1, list.end()); return; }
}

ugui::Text* Kit::label(Node& n) {
    if (n.text) return n.text.get();
    for (auto& k : n.kids) if (auto* t = label(*k)) return t;
    return nullptr;
}

void Kit::write(Node& n, char32_t c) { if (auto* t = label(n)) t->say = c == U' ' || c == U'_' || !c ? "" : utf8(Word(1, c)); }

void Kit::city(Node& card, const std::string& language) {
    card.each([&](Node& n) {
        const Json& all = names_[std::to_string(n.id).c_str()];
        if (!n.text || !all.isObject()) return;
        const auto& v = all[language.c_str()].items().empty() ? all["en"].items() : all[language.c_str()].items();
        if (v.size() < 3) return;
        auto s = stage.sprites.find(v[0].asString());
        if (s == stage.sprites.end()) return;
        n.text.reset();
        n.image = std::make_unique<ugui::Image>();
        n.image->sprite = v[0].asString();
        n.image->through = true;
        n.size[0] = s->second.w / s->second.unit;
        n.size[1] = s->second.h / s->second.unit;
        const float a = n.turn * 3.14159265f / 180, x = v[1].asFloat(), y = v[2].asFloat();
        n.at[0] += std::cos(a) * x - std::sin(a) * y;
        n.at[1] += std::sin(a) * x + std::cos(a) * y;
    });
}

int Kit::chance(int from, int upTo) {
    dice_ = dice_ * 1664525 + 1013904223 + (uint32_t)(now * 1000);
    return upTo <= from ? from : from + (int)((dice_ >> 8) % (uint32_t)(upTo - from + 1));
}

void Kit::forget(const void* owner) { for (auto& d : delayed_) if (d.owner == owner) d.f = nullptr; }

// --- events -----------------------------------------------------------------

void Kit::feedback(Node& n, int events) {
    if (!n.extra) return;
    for (auto& m : n.extra->members()) {
        const Json& s = m.second;
        if (!(s["feedbackType"].asInt() & events)) continue;
        const std::string kind = m.first.substr(0, m.first.find(' '));
        const float seconds = std::max(0.01f, s["Duration"].asFloat(0.2f));
        if (kind == "AudioFeedback") { const std::string& c = s["clip"].asString(); if (c.size() > 2) sound(c.substr(2), s["volume"].asFloat(1)); continue; }
        // One after another from the upper left corner of the screen.
        const float delay = s["Pattern"].asInt() ? 0 : std::max(0.f, (n.at[0] + 800 + (450 - n.at[1])) / 8000);
        Effect& e = effects_[&n];
        if (kind == "Appear_AlphaRise") {
            e.appearing = true; e.vanishing = false; e.falling = false; e.fall = 0; e.speed = 0;
            e.appear = -delay; e.appearFor = seconds; e.rise = s["Rise"].asFloat(); e.from = s["Scale"].asFloat(1);
        } else if (kind == "Disappear_AlphaRise") {
            if (e.vanishing) continue;
            e.vanishing = true; e.vanish = -delay; e.vanishFor = seconds; e.rise2 = s["Rise"].asFloat(); e.to = s["Scale"].asFloat(1);
        } else if (kind == "Jiggler") { e.jiggle = 0; e.offset = chance() * 10; }
        else if (kind == "Throb") { e.throb = 0; e.throbFor = seconds; e.throbFrom = s["ScaleAmount"].asFloat(1); }
        else if (kind == "Fall") { if (!e.falling) { e.falling = true; e.speed = 0; e.spin = chance() * 50 - 25; } }
        else if (kind == "Explode") { e.vanishing = true; e.vanish = 0; e.vanishFor = 0.12f; e.rise2 = 0; e.to = 1.3f; }
    }
}

void Kit::remove(Node& n) {
    Effect& old = effects_[&n];
    if (old.doomed) return;
    const bool before = old.vanishing;
    feedback(n, Disappear);
    n.each([this](Node& k) { hands_.erase(&k); });
    Effect& e = effects_[&n];
    e.doomed = true;
    if (!e.vanishing && !before) { e.vanishing = true; e.vanish = 0; e.vanishFor = 0.001f; }
    for (Hold* h : {&pad_, &pressed_}) if (h->node == &n) *h = {};
    for (auto& f : fingers_) if (f.second.hold.node == &n) f.second.hold = {};
    if (focus_ == &n) focus_ = nullptr;
}

static Colour colour(const Json& j) { auto& v = j.items(); return v.size() < 4 ? Colour() : Colour{v[0].asFloat(), v[1].asFloat(), v[2].asFloat(), v[3].asFloat()}; }

void Kit::style(Node& root, int style) {
    static const char* const names[3] = {"normal", "highlighted", "greyed"};
    const std::string name = names[style];
    root.each([&](Node& n) {
        if (const Json& c = n.script("ImageColourSwitcher"); c.isObject() && n.image) n.image->colour = colour(c[name.c_str()]);
        if (const Json& c = n.script("ImageSwitcher"); c.isObject() && n.image) {
            const std::string& s = c[name.c_str()].asString();
            n.image->on = s.size() > 2;
            if (s.size() > 2) n.image->sprite = s.substr(2);
        }
        if (const Json& c = n.script("TextSwitcher"); c.isObject()) if (auto* t = label(n)) t->colour = colour(c[(name + "FontColour").c_str()]);
    });
}

// --- the picture ------------------------------------------------------------

void Kit::frame(float w, float h) {
    width_ = w;
    height_ = h;
    scale_ = std::min(w / 1600, h / 900);                   // CanvasScaler: at least 1600 x 900 units
    const float more = std::max(0.f, (high() - 900) / 2);
    for (auto& e : edges_) e.first->at[1] = e.second[1] + e.second[0] * more;
    if (Node& back = of(8); back.id == 8) scale(back, std::max(1.f, std::max(wide() / 1600, high() / 1200)));       // the original has nothing beside it
}

void Kit::lay() {
    // Effects move only what is seen: the places of the objects stay as the game has set them.
    struct Usual { Node* n; float at[2], scale[2], turn, alpha; };
    std::vector<Usual> usual;
    usual.reserve(effects_.size());
    for (auto& i : effects_) {
        const Effect& e = i.second;
        if (!e.busy()) continue;
        Node& n = *const_cast<Node*>(i.first);
        usual.push_back({&n, {n.at[0], n.at[1]}, {n.scale[0], n.scale[1]}, n.turn, n.alpha});
        float k = 1;
        if (e.appearing) {
            const float t = std::clamp(e.appear / e.appearFor, 0.f, 1.f);
            n.at[1] -= e.rise * (1 - t);
            n.alpha *= t;
            k *= e.from + (1 - e.from) * t;
        }
        if (e.vanishing) {
            const float t = std::clamp(e.vanish / e.vanishFor, 0.f, 1.f);
            n.at[1] += e.rise2 * t;
            n.alpha *= 1 - t;
            k *= 1 + (e.to - 1) * t;
        }
        if (e.throb >= 0) k *= e.throbFrom + (1 - e.throbFrom) * std::clamp(e.throb / e.throbFor, 0.f, 1.f);
        if (e.jiggle >= 0) n.turn += 10 * std::sin(e.offset + e.jiggle * 30) * (1 - 2 * e.jiggle);
        if (e.falling) { n.at[1] -= e.fall; n.turn += e.spin * e.speed / 4295; }
        n.scale[0] *= k;
        n.scale[1] *= k;
    }
    stage.arrange(*root, width_, height_, scale_);
    for (auto& u : usual) { std::copy_n(u.at, 2, u.n->at); std::copy_n(u.scale, 2, u.n->scale); u.n->turn = u.turn; u.n->alpha = u.alpha; }
}

void Kit::tick(float dt) {
    now += dt;
    for (size_t i = 0; i < delayed_.size();) {              // calls may add others
        if (delayed_[i].f && delayed_[i].when > now) { ++i; continue; }
        Call f = std::move(delayed_[i].f);
        delayed_.erase(delayed_.begin() + (long)i);
        if (f) { f(); i = 0; }
    }
    std::vector<Node*> over;
    for (auto i = effects_.begin(); i != effects_.end();) {
        Effect& e = i->second;
        if (e.appearing && (e.appear += dt) >= e.appearFor) e.appearing = false;
        if (e.vanishing) e.vanish += dt;
        if (e.throb >= 0 && (e.throb += dt) >= e.throbFor) e.throb = -1;
        if (e.jiggle >= 0 && (e.jiggle += dt) >= 0.5f) e.jiggle = -1;
        if (e.falling) { e.speed += 4295 * dt; e.fall += e.speed * dt; }        // 40 units of the world, of which a canvas unit is 0.0093
        if (e.doomed && e.vanish >= e.vanishFor) over.push_back(const_cast<Node*>(i->first));
        if (!e.busy()) i = effects_.erase(i); else ++i;
    }
    for (Node* n : over) if (effects_.count(n)) gone(*n);
    // What a hand holds follows it also when nothing moves.
    stage.look(*root, nullptr, dt);
    stage.move(*root, dt);
    lay();
}

void Kit::draw() {
    stage.draw(*root);
    if (!pad || device.phone()) return;
    Node* n = pad_.node ? pad_.target ? pad_.target : pad_.node : chosen();
    if (!n) return;
    Node* of = n;                                           // some buttons are small and only their pictures are large
    if (!n->graphic()) for (auto& k : n->kids) if (k->image && k->visible() && k->is[0] > of->is[0]) of = k.get();
    const float m = 12, t = 8, w = of->is[0], h = of->is[1];
    const uint32_t c = rgba(1, 0.52f, 0.08f, 0.75f + 0.25f * std::sin((float)now * 5));
    Painter& p = stage.painter;
    p.fill(of->world, {-m, -m, w + m * 2, t}, c);
    p.fill(of->world, {-m, h + m - t, w + m * 2, t}, c);
    p.fill(of->world, {-m, -m + t, t, h + (m - t) * 2}, c);
    p.fill(of->world, {w + m - t, -m + t, t, h + (m - t) * 2}, c);
}

// --- fingers ----------------------------------------------------------------

Vec Kit::within(const Node& n, float x, float y) const {
    Matrix back;
    if (!n.world.invert(back)) return {};
    const Vec v = back(x, y);
    return {v.x - n.is[0] / 2, n.is[1] / 2 - v.y};
}

Node* Kit::handler(Node* n) {
    for (; n; n = n->parent) {
        auto h = hands_.find(n);
        if (h != hands_.end() && (h->second.press || h->second.lift || h->second.release)) return h->second.on ? n : nullptr;
    }
    return nullptr;
}

Node* Kit::under(float x, float y) { return stage.hit(*root, x, y); }

void Kit::unstroke(const void* owner) {
    for (auto& f : fingers_) if (f.second.stroke == owner) f.second.stroke = nullptr;
    strokes_.erase(std::remove_if(strokes_.begin(), strokes_.end(), [&](auto& s) { return s.owner == owner; }), strokes_.end());
}

void Kit::aim(Hold& h, Node* target) {
    if (h.target == target) return;
    if (Node* old = h.target) { style(*old, Normal); feedback(*old, Unlit); }
    h.target = target;
    if (target) { style(*target, Highlight); feedback(*target, Lit); }
}

void Kit::take(Hold& h, Node& n, Vec at) {
    h = {};
    h.node = &n;
    h.start = at;
    h.since = now;
    h.home = {n.at[0], n.at[1]};
    h.offset = {n.at[0] - at.x, n.at[1] - at.y};
    const Hands hands = hands_[&n];
    h.drags = (bool)hands.lift;
    if (h.drags) { front(n); hands.lift(); }
    else if (hands.press) hands.press();
}

void Kit::move(Hold& h, Vec at) {
    if (!h.node || !h.drags) return;
    Node& n = *h.node;
    if (std::hypot(at.x - h.start.x, at.y - h.start.y) > 12) h.moved = true;
    Kit::at(n, at.x + h.offset.x, at.y + h.offset.y);
    // The nearest of those that take it and that it touches.
    Node* best = nullptr;
    float least = 1e9f;
    if (n.parent) for (auto& k : n.parent->kids) {
        auto i = hands_.find(k.get());
        if (i == hands_.end() || !i->second.takes) continue;
        const float dx = std::fabs(k->at[0] - n.at[0]), dy = std::fabs(k->at[1] - n.at[1]);
        if (dx * 2 > k->size[0] * k->scale[0] + n.size[0] * n.scale[0] || dy * 2 > k->size[1] * k->scale[1] + n.size[1] * n.scale[1]) continue;
        const float d = dx * dx + dy * dy;
        if (d < least && i->second.takes(n)) { least = d; best = k.get(); }
    }
    aim(h, best);
    if (auto i = hands_.find(&n); i != hands_.end() && i->second.move) { const auto f = i->second.move; f(); }
}

void Kit::release(Hold h, bool kept) {
    if (!alive(h.node)) return;
    Node* n = h.node;
    const Hands hands = hands_[n];
    if (!h.drags) { if (hands.release) hands.release(); return; }
    Node* target = alive(h.target) ? h.target : nullptr;
    if (target) { style(*target, Normal); feedback(*target, Unlit); }
    const bool real = (h.moved && now - h.since >= 0.1) || target;
    if (!kept) target = nullptr;
    const bool stays = hands.drop && hands.drop(target);
    if (stays && alive(target)) feedback(*target, Filled);
    if (stays && alive(n)) feedback(*n, Filled);
    if (kept && !real && hands.press && alive(n)) hands.press();
}

void Kit::touch(int number, bool down, float x, float y) {
    auto old = fingers_.find(number);
    if (down && old == fingers_.end()) {
        pad = false;
        cancel();
        Finger& f = fingers_[number];
        f.at = {x, y};
        if (Node* n = handler(under(x, y)); n && !held(*n)) {
            Hold h;
            take(h, *n, within(*n->parent, x, y));
            if (alive(n) && fingers_.count(number)) fingers_[number].hold = h;
        } else if (!n && !strokes_.empty()) {
            const Stroke s = strokes_.back();
            for (auto& o : fingers_) if (o.second.stroke == s.owner) return;
            f.stroke = s.owner;
            if (s.begin) s.begin(within(*s.area, x, y));
        }
        return;
    }
    if (old == fingers_.end()) return;
    if (down) {
        old->second.at = {x, y};
        if (Node* n = old->second.hold.node) move(old->second.hold, within(*n->parent, x, y));
        else if (old->second.stroke) for (auto& s : strokes_) if (s.owner == old->second.stroke) { const Stroke c = s; if (c.move) c.move(within(*c.area, x, y)); break; }
        return;
    }
    const Finger f = old->second;
    fingers_.erase(old);
    if (f.hold.node) release(f.hold, true);
    else if (f.stroke) for (auto& s : strokes_) if (s.owner == f.stroke) { const Call end = s.end; if (end) end(); break; }
}

void Kit::letGo() {
    auto all = std::move(fingers_);
    fingers_.clear();
    for (auto& f : all) {
        if (f.second.hold.node) release(f.second.hold, false);
        else if (f.second.stroke) for (auto& s : strokes_) if (s.owner == f.second.stroke) { const Call end = s.end; if (end) end(); break; }
    }
    cancel();
    const Hold h = pressed_;
    pressed_ = {};
    if (h.node) release(h, false);
}

bool Kit::held(const Node& n) const {
    if (pad_.node == &n) return true;
    for (auto& f : fingers_) if (f.second.hold.node == &n && f.second.hold.drags) return true;
    return false;
}

bool Kit::dragging() const {
    if (pad_.node) return true;
    for (auto& f : fingers_) if (f.second.stroke || (f.second.hold.node && f.second.hold.drags)) return true;
    return false;
}

// --- buttons of a console ---------------------------------------------------

bool Kit::reachable(Node& n) {
    auto h = hands_.find(&n);
    if (h == hands_.end() || !h->second.on || (!h->second.press && !h->second.lift && !h->second.pick) || !n.visible() || n.strength < 0.1f) return false;
    const Vec c = n.world(n.is[0] / 2, n.is[1] / 2);
    if (c.x < 0 || c.y < 0 || c.x >= width_ || c.y >= height_) return false;
    for (Node* k = under(c.x, c.y); k; k = k->parent) {     // something may lie over it
        if (k == &n) return true;
        if (auto o = hands_.find(k); o != hands_.end() && !o->second.takes) return false;
    }
    return true;
}

void Kit::choose(Vec from, const std::vector<Node*>& of) {
    float least = 1e9f;
    for (Node* n : of) {
        auto h = hands_.find(n);
        if (h == hands_.end() || !h->second.on) continue;
        const float d = std::hypot(n->at[0] - from.x, n->at[1] - from.y);
        if (d < least) { least = d; focus_ = n; own_ = false; }
    }
}

Node* Kit::chosen() {
    Node* best = nullptr;
    int rank = 0;
    float place = 0;
    root->each([&](Node& n) {
        auto h = hands_.find(&n);
        if (h == hands_.end() || h->second.rank < std::max(rank, 1)) return;
        const Vec v = n.world(n.is[0] / 2, n.is[1] / 2);    // of equal ones the upper left one
        const float p = v.y * 4 + v.x;
        if ((h->second.rank > rank || p < place) && reachable(n)) { best = &n; rank = h->second.rank; place = p; }
    });
    if (!focus_ || own_ || rank > best_ || !hands_.count(focus_) || !reachable(*focus_)) focus_ = best, own_ = true;       // or something more important has appeared
    best_ = rank;
    return focus_;
}

void Kit::push(bool down) {
    pad = true;
    if (!down) { const Hold h = pressed_; pressed_ = {}; if (h.node) release(h, true); return; }
    if (pad_.node) { const Hold h = pad_; pad_ = {}; release(h, true); return; }
    Node* n = chosen();
    if (!n) return;
    own_ = false;
    const Hands h = hands_[n];
    if (h.put) h.put();
    else if (h.pick) h.pick();
    else if (h.lift) { Hold t; take(t, *n, {n->at[0], n->at[1]}); if (alive(n)) { t.since = -1; pad_ = t; } }
    else { Hold t; take(t, *n, {}); if (alive(n)) pressed_ = t; }
}

bool Kit::cancel() {
    if (!pad_.node) return false;
    const Hold h = pad_;
    pad_ = {};
    release(h, false);
    return true;
}

void Kit::step(int dx, int dy) {
    pad = true;
    if (Node* n = pad_.node) {
        const Hands h = hands_[n];
        pad_.moved = true;
        if (h.nudge) { h.nudge(dx, dy); return; }
        Vec best{};
        float least = 1e9f;
        auto look = [&](Vec b) {
            const float along = (b.x - n->at[0]) * (float)dx - (b.y - n->at[1]) * (float)dy, across = std::fabs((b.x - n->at[0]) * (float)dy) + std::fabs((b.y - n->at[1]) * (float)dx);
            if (along > 4 && across <= along * 4 && along + across * 1.5f < least) { least = along + across * 1.5f; best = b; }
        };
        look(pad_.home);
        if (n->parent) for (auto& k : n->parent->kids) if (auto i = hands_.find(k.get()); i != hands_.end() && i->second.takes && i->second.takes(*n)) look({k->at[0], k->at[1]});
        if (least < 1e9f) move(pad_, {best.x - pad_.offset.x, best.y - pad_.offset.y});
        return;
    }
    Node* from = chosen();
    const Vec a = from ? from->world(from->is[0] / 2, from->is[1] / 2) : Vec{width_ / 2 * (float)(1 - dx), height_ / 2 * (float)(1 - dy)};
    Node* best = nullptr;
    float least = 1e9f;
    root->each([&](Node& n) {
        if (&n == from) return;
        if (auto h = hands_.find(&n); h == hands_.end() || h->second.rank < 0 || !reachable(n)) return;
        const Vec b = n.world(n.is[0] / 2, n.is[1] / 2);
        const float along = (b.x - a.x) * (float)dx + (b.y - a.y) * (float)dy, across = std::fabs((b.x - a.x) * (float)dy) + std::fabs((b.y - a.y) * (float)dx);
        if (along < 4 || across > along * 4) return;
        if (along + across * 2 < least) { least = along + across * 2; best = &n; }
    });
    if (best) focus_ = best, own_ = false;
}

bool Kit::hasQuick() { for (auto& h : hands_) if (h.second.quick && h.second.on && const_cast<Node*>(h.first)->visible()) return true; return false; }

bool Kit::quick() {
    pad = true;
    for (auto& h : hands_)
        if (h.second.quick && h.second.on && const_cast<Node*>(h.first)->visible()) {
            const Hands c = h.second;
            Node* n = const_cast<Node*>(h.first);
            if (c.press) c.press();
            if (c.release && alive(n)) c.release();
            return true;
        }
    return false;
}

} // namespace wordhunters
