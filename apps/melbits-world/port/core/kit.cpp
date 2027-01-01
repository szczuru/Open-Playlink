#include "kit.hpp"

#include <cmath>
#include <cstdlib>

namespace melbits {

using namespace playlink;
using ugui::Image;

static constexpr float kPattern = 1024;                     // one tile of the moving backgrounds, in units

Kit::Kit(ugui::Stage& s, Sound& sound, Device& d, Json screens, const Json& sounds, Texts texts)
    : stage(s), device(d), sound_(sound), screens_(std::move(screens)), texts_(std::move(texts)) {
    for (auto& m : screens_["moves"].members()) moves_[std::atoi(m.first.c_str())] = ugui::Moves::read(m.second);
    for (auto& i : sounds.members()) sounds_[i.first] = i.second.asString();
    for (auto& t : screens_["trees"].members()) if (const int id = std::atoi(t.first.c_str()); id != Scene) prefabs_[id] = ugui::build(t.second);
    const Json& scene = screens_["trees"]["15"];
    top_ = scene.isObject() ? ugui::build(scene) : std::make_unique<Node>();
    for (auto& p : stage.sprites) if (p.first.rfind("t:melbit_pattern", 0) == 0) p.second.unit = p.second.w / kPattern * (p.first.find("lite") == std::string::npos ? 1 : 1.5f);
    top_->each([this](Node& n) { nodes_[n.id] = &n; });
    prepare(*top_);
    if (Node& f = (*this)[271]; f.image) { f.low[0] = f.low[1] = f.high[0] = f.high[1] = 0.5f; f.size[0] = f.size[1] = 9000; }      // covers the sides too
}

// --- objects ----------------------------------------------------------------

Node& Kit::operator[](int id) { auto i = nodes_.find(id); return i == nodes_.end() ? top_->get("/") : *i->second; }

void Kit::show(int id, bool on) { if (auto i = nodes_.find(id); i != nodes_.end()) i->second->active = on; }

void Kit::prepare(Node& root) {
    ugui::attach(root, moves_);
    ugui::bind(root);
    std::vector<std::pair<Node*, const Json*>> loud;
    root.each([&](Node& n) {
        localize(n);
        if (n.script("NonDrawingEffect").isObject() && !n.image && !n.text) {           // only for fingers
            n.image = std::make_unique<Image>();
            n.image->colour = {0, 0, 0, 0};
        }
        if (const Json& c = n.script("Canvas"); c.isObject() && c["on"].asInt()) {
            auto& size = c["size"].items();
            canvases_.push_back({&n, c["order"].asInt(), c["camera"].asInt() != 0, n.name == "BackgroundCanvas", size.size() > 1 ? size[0].asFloat() : 1080, size.size() > 1 ? size[1].asFloat() : 1920, c["match"].asFloat()});
        }
        if (n.script("BackButtonMobile").isObject()) backs_.push_back(&n);
        if (const Json& t = n.script("TextureOffsetAnimUI"); t.isObject() && n.image) {
            const float tile = n.image->sprite.find("lite") == std::string::npos ? kPattern : kPattern / 1.5f;
            n.image->type = Image::Tiled;
            for (float& v : n.size) v += tile * 2;
            drifts_.push_back({&n, t["velocityX"].asFloat(), t["velocityY"].asFloat(), tile});
        }
        const Json& calls = n.script("Button");
        if (n.button) {
            Hands& h = hands_[&n];
            Node* b = &n;
            h.click = [this, b] { pressed(*b); };
            const Node* of = n.image && n.image->colour.a > 0 ? &n : n.parent;
            h.rank = n.name.find("Button") != std::string::npos && (n.name == "leftButton" || n.name == "rightButton") ? -1 : of && of->name.find("small") != std::string::npos ? 0 : 1;
        }
        (void)calls;
        if (n.script("EmphasizeButton").isObject()) loud.push_back({&n, &n.script("EmphasizeButton")});
    });
    for (auto& l : loud) {
        Node& n = *l.first;
        const Json& e = *l.second;
        if (!n.image) continue;
        auto c = std::make_unique<Node>();
        c->name = "emphasis";
        c->low[0] = c->low[1] = 0;
        c->high[0] = c->high[1] = 1;
        c->image = std::make_unique<Image>(*n.image);
        c->image->through = true;
        c->active = false;
        c->parent = &n;
        pulses_.push_back({&n, c.get(), e["scaleX"].asFloat(), e["scaleY"].asFloat(), e["startDelay"].asFloat(), e["restartDelay"].asFloat(), std::max(0.05f, e["fadeTime"].asFloat()), 0});
        n.kids.insert(n.kids.begin(), std::move(c));
        if (auto h = hands_.find(&n); h != hands_.end()) h->second.rank = 2;
    }
    ugui::bind(root);                                       // the ways to the pictures have changed
}

Node& Kit::add(Node& parent, int prefab) {
    auto i = prefabs_.find(prefab);
    parent.kids.push_back(i == prefabs_.end() ? std::make_unique<Node>() : i->second->copy());
    Node& n = *parent.kids.back();
    n.parent = &parent;
    n.active = true;
    prepare(n);
    return n;
}

void Kit::drop(const Node& n) {
    hands_.erase(&n);
    if (focus_ == &n) focus_ = nullptr;
    if (pushed_ == &n) pushed_ = nullptr;
    for (auto& f : fingers) { if (f.second.node == &n) f.second.node = nullptr; if (f.second.under == &n) f.second.under = nullptr; }
    const auto gone = [&n](auto& list, auto of) { list.erase(std::remove_if(list.begin(), list.end(), [&](auto& e) { return of(e) == &n; }), list.end()); };
    gone(pulses_, [](Pulse& p) { return p.button; });
    gone(drifts_, [](Drift& d) { return d.node; });
    gone(backs_, [](Node* b) { return b; });
    for (auto& k : n.kids) drop(*k);
}

void Kit::destroy(Node& n) {
    drop(n);
    if (!n.parent) return;
    auto& list = n.parent->kids;
    for (size_t i = 0; i < list.size(); ++i) if (list[i].get() == &n) { list.erase(list.begin() + (long)i); return; }
}

void Kit::clear(Node& parent) {
    for (auto& k : parent.kids) drop(*k);
    parent.kids.clear();
}

ugui::Animator* Kit::animator(Node& n) {
    if (n.moves && !n.animator) n.animator = std::make_unique<ugui::Animator>(n, n.moves);
    return n.animator.get();
}

void Kit::localize(Node& n) {
    const Json& l = n.script("Localize");
    if (!n.text || !l.isObject()) return;
    const std::string& term = l["term"].asString();
    if (!term.empty() && term != "-") n.text->say = say(term);
}

void Kit::paint(const Json& list, const Colour& c) {
    for (auto& i : list.items()) if (auto* g = (*this)[number(i)].graphic()) { const float a = g->colour.a; g->colour = c; g->colour.a = a; }
}

// A press of a button that the files know.
void Kit::pressed(Node& n) {
    const std::shared_ptr<const Json> all = n.extra;        // the button may go away meanwhile
    if (!all) return;
    for (auto& call : (*all)["Button"].items()) {
        auto& c = call.items();
        if (c.size() < 4) continue;
        const std::string &on = c[0].asString(), &what = c[1].asString();
        const int target = number(c[3]);
        if (on == "AudioPlayer") sound(named(c[2]));
        else if (on.empty() && what == "SetActive") show(target, c[2].asInt() != 0);
        else if (auto h = handlers_.find(on + "." + what); h != handlers_.end()) { const Handler f = h->second; f(c[2], (*this)[target], n); }
    }
}

// --- words ------------------------------------------------------------------

std::string Kit::say(const std::string& key, const std::string& parameter, const std::string& value) const {
    std::string s = say(key);
    const std::string mark = "{[" + parameter + "]}";
    for (size_t i = 0; (i = s.find(mark, i)) != std::string::npos; i += value.size()) s.replace(i, mark.size(), value);
    return s;
}

int Kit::chance(int from, int upTo) {
    dice_ = dice_ * 1664525 + 1013904223 + (uint32_t)(now * 1000);
    return upTo <= from ? from : from + (int)((dice_ >> 8) % (uint32_t)(upTo - from + 1));
}

// --- time -------------------------------------------------------------------

void Kit::forget(const void* owner) {
    for (auto& d : delayed_) if (d.owner == owner) d.f = nullptr;
    for (auto& o : overs_) if (o.owner == owner) o.f = nullptr, o.then = nullptr;
}

void Kit::over(const void* owner, float seconds, std::function<void(float)> f, Call then) {
    if (f) f(0);
    overs_.push_back({owner, now, std::max(seconds, 0.0001f), std::move(f), std::move(then)});
}

void Kit::fade(int canvas, bool in, float seconds, Call then) {
    Node* n = &(*this)[canvas];
    forget(n);
    over(n, seconds, [n, in](float t) { n->alpha = in ? t : 1 - t; }, std::move(then));
}

// --- senses -----------------------------------------------------------------

void Kit::sound(const std::string& name, bool loop) { if (auto i = sounds_.find(name); i != sounds_.end()) sound_.play(i->second, 1, loop); }
void Kit::hush(const std::string& name) { if (auto i = sounds_.find(name); i != sounds_.end()) sound_.stop(i->second); }

// --- the picture ------------------------------------------------------------

void Kit::frame(float w, float h, float top, float bottom, bool phone, int console) {
    w_ = w;
    h_ = h;
    top__ = top;
    bottom_ = bottom;
    phone_ = phone;
    turned_ = console;
    // A phone is turned to the left for it, a console back to how it usually lies.
    const bool turned = lies_ && (phone || console), other = !phone && console == 2;
    wide_ = turned ? h : w;
    high_ = turned ? w : h;
    base_ = !turned ? Matrix() : other ? Matrix{0, -1, 1, 0, 0, h} : Matrix{0, 1, -1, 0, w, 0};
    if (turned) middle_ = {top, 0, h - top - bottom, w};
    else if (lies_) middle_ = {0, 0, w, h};
    else {
        middle_ = {0, top, w, h - top - bottom};
        if (!phone) { middle_.w = std::min(w, middle_.h * 0.75f); middle_.x = (w - middle_.w) / 2; }
    }
}

void Kit::lie(bool on) {
    if (on == lies_) return;
    lies_ = on;
    letGo();
    frame(w_, h_, top__, bottom_, phone_, turned_);
}

void Kit::lay() {
    shown_.clear();
    for (Canvas& c : canvases_) {
        bool on = true;
        for (Node* n = c.node; n && on; n = n->parent) on = n->active;
        if (on) shown_.push_back(&c);
    }
    std::stable_sort(shown_.begin(), shown_.end(), [](Canvas* a, Canvas* b) { return a->camera != b->camera ? a->camera : a->order < b->order; });
    for (Canvas* c : shown_) {
        const Rect r = c->back ? Rect{0, 0, wide_, high_} : middle_;
        const float scale = std::pow(2.f, std::log2(r.w / c->w) * (1 - c->match) + std::log2(r.h / c->h) * c->match);
        const Vec a = base_(0, 0), b = base_(wide_, high_);
        const Rect all{std::min(a.x, b.x), std::min(a.y, b.y), std::fabs(b.x - a.x), std::fabs(b.y - a.y)};
        const bool slides = c->node->id == 1003;            // the next one waits beside it
        const float alpha = c->node->alpha;
        stage.arrange(*c->node, base_ * Matrix::move(r.x, r.y) * Matrix::scale(scale, scale), r.w / scale, r.h / scale, slides ? nullptr : &all);
        (void)alpha;
    }
}

void Kit::tick(float dt) {
    now += dt;

    // Calls may add others.
    for (size_t i = 0; i < delayed_.size();) {
        if (delayed_[i].f && delayed_[i].when > now) { ++i; continue; }
        const Call f = std::move(delayed_[i].f);
        delayed_.erase(delayed_.begin() + (long)i);
        if (f) { f(); i = 0; }
    }
    for (size_t i = 0; i < overs_.size(); ++i) {
        if (!overs_[i].f && !overs_[i].then) continue;
        const float t = std::min(1.f, (float)(now - overs_[i].start) / overs_[i].length);
        if (auto f = overs_[i].f) f(t);
        if (t < 1) continue;
        Call then = std::move(overs_[i].then);
        overs_[i].f = nullptr;
        overs_[i].then = nullptr;
        if (then) then();
    }
    overs_.erase(std::remove_if(overs_.begin(), overs_.end(), [](auto& o) { return !o.f && !o.then; }), overs_.end());

    for (auto& f : fingers) {                               // a finger that rests does not swipe
        if (f.second.at.x == f.second.before.x && f.second.at.y == f.second.before.y) ++f.second.still; else f.second.still = 0;
        f.second.before = f.second.at;
        if (f.second.still > 6) f.second.gone = true;
    }

    for (Drift& d : drifts_) {
        if (!d.node->visible()) continue;
        // The script eases towards the next place by a tenth part of a second, at the 30 pictures per second of the game.
        const float k = dt / 3 * d.tile;
        d.node->at[0] = std::fmod(d.node->at[0] - d.x * k, d.tile);
        d.node->at[1] = std::fmod(d.node->at[1] - d.y * k, d.tile);
    }
    for (Pulse& p : pulses_) {
        if (!p.button->visible()) { p.time = 0; p.copy->active = false; continue; }
        p.time += dt;
        const float over = p.time - p.begin;
        p.copy->active = over > 0;
        if (over <= 0) continue;
        const float t = std::min(1.f, over / p.length);
        p.copy->alpha = 1 - t;
        p.copy->image->colour = p.button->image->colour;
        p.copy->scale[0] = 1 + (p.wide - 1) * t;
        p.copy->scale[1] = 1 + (p.high - 1) * t;
        if (over > p.length + p.again) p.time = p.begin;
    }

    lay();
    const Node* pressed = pushed_;
    for (auto& f : fingers) if (f.second.node) pressed = f.second.node;
    for (Canvas* c : shown_) { stage.look(*c->node, pressed, dt); stage.move(*c->node, dt); }
    lay();
}

void Kit::draw() {
    Painter& p = stage.painter;
    bool drawn = false;
    for (Canvas* c : shown_) {
        if (!c->camera && !drawn) { if (scene) scene(middle_); drawn = true; }
        stage.draw(*c->node);
    }
    if (!drawn && scene) scene(middle_);
    if (!pad || phone_) return;
    if (Node* n = chosen()) {                               // where the buttons of a console are
        const float m = 10, t = 6;
        if (n->image && n->image->colour.a < 0.01f && n->parent && n->parent->image) n = n->parent;
        const float w = n->is[0], h = n->is[1];
        const uint32_t white = rgba(1, 1, 1, 0.55f + 0.35f * std::sin((float)now * 5)), dark = rgba(0, 0, 0, 0.35f);
        const auto edge = [&](float m, float t, uint32_t c) {
            p.fill(n->world, {-m, -m, w + m * 2, t}, c);
            p.fill(n->world, {-m, h + m - t, w + m * 2, t}, c);
            p.fill(n->world, {-m, -m + t, t, h + (m - t) * 2}, c);
            p.fill(n->world, {w + m - t, -m + t, t, h + (m - t) * 2}, c);
        };
        edge(m + 3, 3, dark);
        edge(m, t, white);
    }
}

// --- fingers ----------------------------------------------------------------

Vec Kit::held(Vec p) const { Matrix back; return base_.invert(back) ? back(p.x, p.y) : p; }

Vec Kit::inside(const Node& n, float x, float y) const {
    Matrix back;
    if (!n.world.invert(back)) return {};
    const Vec v = back(x, y);
    return {v.x - n.is[0] / 2, n.is[1] / 2 - v.y};
}

Node* Kit::handler(Node* n) {
    for (; n; n = n->parent) {
        if (n->button) return n->button->on && hands_.count(n) ? n : nullptr;           // one that is switched off still hides what is below
        if (hands_.count(n)) return n;
    }
    return nullptr;
}

Node* Kit::under(float x, float y) {
    for (size_t i = shown_.size(); i--;) if (Node* n = stage.hit(*shown_[i]->node, x, y)) return n;
    return nullptr;
}

bool Kit::holds(const Node* n) const {
    if (pushed_ == n && n) return true;
    for (auto& f : fingers) if (f.second.node == n && n) return true;
    return false;
}

void Kit::touch(int number, bool down, float x, float y) {
    auto old = fingers.find(number);
    const Vec p = held({x, y});
    if (down) {
        pad = false;
        if (old == fingers.end()) {
            Finger f;
            f.start = f.at = f.before = p;
            f.since = now;
            f.under = under(x, y);
            f.node = handler(f.under);
            fingers[number] = f;
            if (f.node) { const Hands h = hands_[f.node]; if (h.down) h.down(inside(*f.node, x, y)); }
            return;
        }
        Finger& f = old->second;
        f.at = p;
        if (f.node) { const Hands h = hands_[f.node]; if (h.move) h.move(inside(*f.node, x, y)); }
        return;
    }
    if (old == fingers.end()) return;
    const Finger f = old->second;
    fingers.erase(old);
    const Vec px = base_(f.at.x, f.at.y);
    if (f.node) {
        const Hands h = hands_[f.node];                     // a copy: what it does may take the object away
        const bool still = handler(under(px.x, px.y)) == f.node && (!f.node->button || f.node->button->on);
        if (h.up) h.up(inside(*f.node, px.x, px.y), true);
        if (still && h.click) h.click();
    }
    const float dx = f.at.x - f.start.x, dy = f.at.y - f.start.y, units = 1920 / std::max(1.f, middle_.h);
    if (swiped && !f.gone && now - f.since <= 10 && std::fabs(dx) > std::fabs(dy) && std::fabs(dx) * units >= 100) swiped(dx < 0);
}

void Kit::letGo() {
    auto all = std::move(fingers);
    fingers.clear();
    for (auto& f : all) if (f.second.node) { const Hands h = hands_[f.second.node]; if (h.up) h.up({}, false); }
    if (pushed_) { const Hands h = hands_[pushed_]; pushed_ = nullptr; if (h.up) h.up({}, false); }
}

bool Kit::reachable(Node& n) {
    auto h = hands_.find(&n);
    if (h == hands_.end() || (!h->second.click && !h->second.down) || (n.button && !n.button->on) || !n.visible() || n.strength < 0.1f) return false;
    const Vec c = n.world(n.is[0] / 2, n.is[1] / 2);
    if (c.x < 0 || c.y < 0 || c.x >= w_ || c.y >= h_) return false;
    Node* top = under(c.x, c.y);                            // something may lie over it
    for (Node* k = top; k; k = k->parent) if (k == &n) return true;
    return false;
}

Node* Kit::chosen() {
    Node* best = nullptr;
    int rank = 0;
    for (auto& h : hands_) {
        if (h.second.rank < rank || h.second.rank < 1) continue;
        Node* n = const_cast<Node*>(h.first);
        if (!reachable(*n)) continue;
        const bool first = !best || h.second.rank > rank || n->world(0, 0).y < best->world(0, 0).y - 1;          // the upper one of two
        if (first) { best = n; rank = h.second.rank; }
    }
    // Something more important has appeared: the choice moves there.
    if (!focus_ || rank > best_ || !reachable(*focus_)) focus_ = best;
    best_ = rank;
    return focus_;
}

bool Kit::press(Node& n) {
    if (!reachable(n)) return false;
    const Hands h = hands_[&n];
    if (h.click) h.click();
    return true;
}

bool Kit::back() { for (Node* b : backs_) if (press(*b)) return true; return false; }

void Kit::push(bool down) {
    pad = true;
    if (down) {
        Node* n = chosen();
        if (!n) return;
        pushed_ = n;
        const Hands h = hands_[n];
        if (h.down) h.down({});
        return;
    }
    Node* n = pushed_;
    pushed_ = nullptr;
    if (!n) return;
    const Hands h = hands_[n];
    if (h.up) h.up({}, true);
    if (h.click && reachable(*n)) h.click();
}

bool Kit::step(int dx, int dy) {
    pad = true;
    Node* from = chosen();
    const Vec a = from ? from->world(from->is[0] / 2, from->is[1] / 2) : Vec{w_ / 2 - w_ * (float)dx, h_ / 2 - h_ * (float)dy};
    Node* best = nullptr;
    float least = 1e9f;
    for (auto& h : hands_) {
        Node* n = const_cast<Node*>(h.first);
        if (n == from || h.second.rank < 0 || !n->visible()) continue;
        const Vec b = n->world(n->is[0] / 2, n->is[1] / 2);
        const float along = (b.x - a.x) * (float)dx + (b.y - a.y) * (float)dy, across = std::fabs((b.x - a.x) * (float)dy) + std::fabs((b.y - a.y) * (float)dx);
        if (along < 4 || across > along * 3) continue;
        const float far = along + across * 2;
        if (far < least && reachable(*n)) { least = far; best = n; }
    }
    if (best) focus_ = best;
    return best != nullptr;
}

} // namespace melbits
