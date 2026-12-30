#include "kit.hpp"
#include "../../../knowledge-is-power/port/core/text.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace frantics {

using namespace playlink;
using ugui::Image;

std::vector<std::array<float, 4>> keysOf(const Json& j) {
    std::vector<std::array<float, 4>> keys;
    for (auto& k : j.items()) if (auto& v = k.items(); v.size() == 4) keys.push_back({v[0].asFloat(), v[1].asFloat(), v[2].asFloat(), v[3].asFloat()});
    return keys;
}

float curve(const std::vector<std::array<float, 4>>& keys, float t) {
    if (keys.empty()) return 1;
    if (t <= keys.front()[0]) return keys.front()[1];
    for (size_t i = 1; i < keys.size(); ++i) {
        const auto &a = keys[i - 1], &b = keys[i];
        if (t > b[0]) continue;
        const float d = b[0] - a[0];
        if (d <= 0) return b[1];
        const float s = (t - a[0]) / d, s2 = s * s, s3 = s2 * s;
        return (2 * s3 - 3 * s2 + 1) * a[1] + (s3 - 2 * s2 + s) * d * a[3] + (3 * s2 - 2 * s3) * b[1] + (s3 - s2) * d * b[2];
    }
    return keys.back()[1];
}

Kit::Kit(ugui::Stage& s, Sound& sound, Device& d, const std::string& data, Json screens, const Json& sounds, Texts texts, std::string language)
    : stage(s), device(d), sound_(sound), folder_(data), language_(std::move(language)), screens_(std::move(screens)), texts_(std::move(texts)) {
    for (auto& t : screens_["trees"].members()) prefabs_[t.first] = ugui::build(t.second);
    for (auto& m : screens_["moves"].members()) moves_[std::atoi(m.first.c_str())] = ugui::Moves::read(m.second);
    for (auto& a : screens_["lasting"]["AvatarDistributor"]["m_avatars"].items()) {
        const Json& v = this->data(named(a));
        animals_.push_back({v["m_NameKey"].asString(), named(v["m_AvatarRingSprite"]), named(v["m_AvatarAnimalSticker"]), named(v["m_TextMessageAnimalSticker"]),
                            named(v["m_TEMPStaticClientAnimal"])});
    }
    for (auto& i : sounds.members()) {
        Heard h{{}, i.second["volume"].asFloat(1), i.second["loop"].asInt() != 0};
        for (auto& f : i.second["files"].items()) h.names.push_back(f.asString());
        sounds_[(uint32_t)std::strtoul(i.first.c_str(), nullptr, 16)] = h;
    }
}

// --- objects ----------------------------------------------------------------

std::unique_ptr<Node> Kit::make(int prefab) {
    auto i = prefabs_.find(std::to_string(prefab));
    if (i == prefabs_.end()) return std::make_unique<Node>();
    auto n = i->second->copy();
    ugui::attach(*n, moves_);
    ugui::bind(*n);
    n->each([this](Node& k) { localize(k); });
    n->active = true;
    fit(*n);
    return n;
}

Node& Kit::add(Node& parent, int prefab) {
    parent.kids.push_back(make(prefab));
    parent.kids.back()->parent = &parent;
    return *parent.kids.back();
}

void Kit::drop(const Node& n) {
    hands_.erase(&n);
    if (focus_ == &n) focus_ = nullptr;
    if (pushed_ == &n) pushed_ = nullptr;
    for (auto& f : fingers_) { if (f.second.node == &n) f.second.node = nullptr; if (f.second.scroll == &n) f.second.scroll = nullptr; }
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

void Kit::interacted(Node& n, bool on) {
    // The animator is made when the object is seen for the first time.
    if (n.moves && !n.animator) n.animator = std::make_unique<ugui::Animator>(n, n.moves);
    if (!n.animator) return;
    n.animator->set("Interacted", on ? 1.f : 0.f);
    if (n.button) n.button->shown = -1;                     // says again how it is
}

void Kit::play(Node& n, const char* name, float v) {
    if (n.moves && !n.animator) n.animator = std::make_unique<ugui::Animator>(n, n.moves);
    if (n.animator) n.animator->set(name, v);
}

void Kit::localize(Node& n) {
    if (n.text) {
        const Json& t = n.script("TextLocalizer");
        if (t["m_ShouldLocalizeText"].asInt() || (!t.isObject() && texts_.count(n.text->say))) n.text->say = say(n.text->say);
        // An override with the size of a language goes before the largest size of all.
        float size = t["m_MaxSizeAtStart"].asFloat(-1);
        for (auto& o : t["m_OverrideSizes"].items()) if (o["Lang"].asString() == language_) size = o["Size"].asFloat();
        if (size > 0) { if (n.text->high > 0) n.text->high = std::max(size, n.text->low); else n.text->size = size; }
        if (n.text->say == "\xE2\x80\x8B") n.text->say.clear();
    }
    if (n.image && n.script("SpriteLocalizer").isObject()) {
        std::string name = "logo-" + language_;
        n.image->sprite = stage.sprites.count(name) ? name : "logo-en-gb";
    }
    if (n.name.compare(0, 4, "DBG_") == 0 || n.name == "DebugSkipButton" || n.name.compare(0, 4, "TMP ") == 0) n.active = false;
}

// UIAspectRatioResizer: some objects are smaller on wider screens.
void Kit::fit(Node& root) {
    root.each([this](Node& n) {
        const Json& r = n.script("UIAspectRatioResizer");
        if (r.isObject()) scale(n, curve(keysOf(r["m_AspectRatioToScale"]), safe_.w / safe_.h));
    });
}

// --- words ------------------------------------------------------------------

std::string Kit::say(const std::string& key, const std::string& with) const {
    std::string s = say(key);
    for (size_t i = 0; (i = s.find("{0}", i)) != std::string::npos; i += with.size()) s.replace(i, 3, with);
    return s;
}

std::string Kit::upper(const std::string& key) const { return kip::toUpper(say(key)); }

Item Kit::item(int boost) const {
    Item out;
    for (auto& b : data("GameBoostInfoList")["m_BoostInfos"].items())
        if (b["BoostType"].asInt() == boost) { out.name = b["DisplayName"].asString(); out.about = b["Description"].asString(); out.tutorial = number(b["TutorialAnimation"]); }
    for (auto& b : data("GameBoostInfoIconList_Client")["m_BoostIconInfos"].items()) if (b["BoostType"].asInt() == boost) out.sprite = named(b["Sprite"]);
    return out;
}

int Kit::chance(int from, int upTo) {
    dice_ = dice_ * 1664525 + 1013904223 + (uint32_t)(now * 1000);
    return upTo <= from ? from : from + (int)((dice_ >> 8) % (uint32_t)(upTo - from + 1));
}

std::string Kit::pick(const Json& list) { return list.items().empty() ? "" : list.items()[(size_t)chance(0, (int)list.items().size() - 1)].asString(); }

// --- players ----------------------------------------------------------------

Colour Kit::colour(const PlayerInfo* p, int shade) const {
    static const char* const names[3] = {"AvatarColor", "UIColor", "UISecondaryColor"};
    const Json& d = screens_["lasting"]["AvatarDistributor"];
    const auto& all = d["m_PlayerColors"].items();
    const Json& c = p && p->colour >= 0 && p->colour < (int)all.size() ? all[(size_t)p->colour] : d["DefaultColors"];
    return colourOf(c[names[std::clamp(shade, 0, 2)]]);
}

void Kit::paint(Node& root, const PlayerInfo* p) {
    std::vector<std::pair<Node*, const Json*>> found;
    root.each([&](Node& n) {
        for (const char* kind : {"PlayerColoredGraphic", "PlayerColoredImage", "PlayerColoredLabel"}) if (const Json& s = n.script(kind); s.isObject()) found.push_back({&n, &s});
        if (const Json& t = n.script("PlayerTexturedImage"); t.isObject() && p && p->avatar >= 0) {
            const Animal& a = animal(p->avatar);
            const int which = t["m_TextureSelection"].asInt();
            sprite(&n, which == 1 ? a.sticker : which == 2 ? a.still : which == 3 ? a.message : a.ring);
        }
    });
    for (auto& f : found) {
        const Json& s = *f.second;
        const Colour c = colour(p, s["m_ColorType"].asInt());
        std::vector<Node*> targets;
        for (auto& t : s["m_specificComponents"].items()) if (Node* n = root.number(number(t))) targets.push_back(n);
        if (targets.empty()) targets.push_back(f.first);
        if (s["b_AffectChildren"].asInt()) f.first->each([&](Node& n) { targets.push_back(&n); });
        for (Node* t : targets) if (auto* g = t->graphic()) { const float a = g->colour.a; g->colour = c; g->colour.a = std::min(c.a, a); }     // areas for fingers stay unseen
    }
}

bool Kit::pixels(const std::string& sprite, std::vector<uint32_t>& px, int& w, int& h) const {
    std::vector<uint8_t> file;
    auto s = stage.sprites.find(sprite);
    return s != stage.sprites.end() && readFile(folder_ + "img/" + s->second.file, file) && fromJpeg(file, px, w, h);
}

Picture Kit::shaped(const std::string& key, std::vector<uint32_t> px, int n) {
    if (mask_.empty()) {
        if (!pixels("Avatar_Mask", mask_, maskWide_, maskHigh_)) { mask_.assign(1, 0xFFFFFFFF); maskWide_ = maskHigh_ = 1; }
    }
    cut(px, n, mask_, maskWide_, maskHigh_);
    return stage.painter.keep("photo:" + key, n, n, px.data());
}

Picture Kit::photo(const std::string& key, const Bytes& jpeg) {
    size_t sum = jpeg.size();
    for (uint8_t b : jpeg) sum = sum * 131 + b;
    auto& p = photos_[key];
    if (p.second.texture && p.first == sum) return p.second;
    std::vector<uint32_t> px;
    int w = 0, h = 0;
    p = {sum, {}};
    if (!fromJpeg(jpeg, px, w, h)) return {};
    const int side = std::min(w, h);
    if (w != h) {
        std::vector<uint32_t> square((size_t)side * side);
        for (int y = 0; y < side; ++y) std::copy_n(&px[(size_t)(y + (h - side) / 2) * w + (w - side) / 2], side, &square[(size_t)y * side]);
        px.swap(square);
    }
    return p.second = shaped(key, resized(px, side, 256), 256);
}

void Kit::portrait(Node& widget, const PlayerInfo* p) {
    paint(widget, p);
    const Json& s = widget.script("UIPlayerAvatarWidget_Client");
    if (Node* face = widget.number(number(s["m_Picture"])); face && face->image) {
        face->image->own = p ? photo(p->guid, p->photo) : Picture();
        face->image->colour = face->image->own.texture ? Colour() : Colour{0, 0, 0, 0};
        if (face->parent && face->parent->image && face->parent->mask) {       // the picture has the shape of its mask already
            face->parent->mask = false;
            face->parent->image->colour = Colour{0, 0, 0, face->image->own.texture ? 0.f : 1.f};
        }
    }
    // Players of the console itself would have the other picture, but nobody tells the phone about those.
    if (Node* n = widget.number(number(s["m_AnimalAIImage"])); n && n->image) n->image->on = false;
    if (Node* n = widget.number(number(s["m_AnimalImage"])); n && p && p->avatar >= 0) sprite(n, animal(p->avatar).ring);
    for (auto& t : s["m_ImagesToTint"].items()) if (Node* n = widget.number(number(t))) if (auto* g = n->graphic()) g->colour = colour(p, Avatar);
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

// --- senses -----------------------------------------------------------------

void Kit::sound(uint32_t id) {
    auto i = sounds_.find(id);
    if (i == sounds_.end() || i->second.names.empty()) return;
    const Heard& h = i->second;
    sound_.play(h.names[(size_t)chance(0, (int)h.names.size() - 1)], h.volume, h.loop);
}

float Kit::voice(uint32_t id, bool aloud) {
    auto i = sounds_.find(id);
    if (i == sounds_.end() || i->second.names.empty()) return 1;
    std::string name = i->second.names[(size_t)chance(0, (int)i->second.names.size() - 1)];
    std::vector<uint8_t> file;
    const size_t star = name.find('*');
    for (const std::string& l : {language_, std::string("en-gb")}) {
        std::string there = name;
        if (star != std::string::npos) there.replace(star, 1, l);
        if (readFile(folder_ + "snd/" + there + ".ogg", file)) { name = there; break; }
    }
    if (file.size() < 60) return 1;
    // The last page of an Ogg file knows the number of samples; the rate stands in the first packet.
    size_t p = file.size() - 27;
    while (p && std::memcmp(&file[p], "OggS", 4)) --p;
    uint64_t samples = 0;
    uint32_t rate = 0;
    std::memcpy(&samples, &file[p + 6], 8);
    std::memcpy(&rate, &file[40], 4);
    spoken_ = name;
    if (aloud) sound_.play(name, i->second.volume, false);
    return rate ? std::clamp((float)samples / (float)rate, 0.5f, 60.f) : 1;
}

void Kit::hush(uint32_t id) {
    auto i = sounds_.find(id);
    if (i != sounds_.end() && !spoken_.empty() && i->second.names.size() && i->second.names[0].find('*') != std::string::npos) { sound_.stop(spoken_); spoken_.clear(); }
    if (i != sounds_.end()) for (auto& n : i->second.names) sound_.stop(n);
}

void Kit::vibrate(const std::vector<int>& pattern, float seconds) {
    pattern_ = pattern;
    if (pattern_.size() == 1) pattern_.push_back(0);
    beat_ = 0;
    nextBeat_ = now;
    patternEnd_ = now + seconds;
}

// --- the picture ------------------------------------------------------------

void Kit::frame(float w, float h, float top, float bottom, bool phone) {
    // The canvas is as high as 2208 units on every screen. UISafeAreaLimiter allows a square at most; screens that lie are given the
    // width of the background, as on a tablet.
    const float widest = phone ? 1.f : 0.75f;
    Rect safe{0, top, w, h - top - bottom};
    safe.w = std::min(w, safe.h * widest);
    safe.x = (w - safe.w) / 2;
    const bool other = safe.w != safe_.w || safe.h != safe_.h || w != whole_.w;
    whole_ = {0, 0, w, h};
    safe_ = safe;
    scale_ = h / 2208;
    if (other) for (Node* r : roots_) fit(*r);
}

void Kit::lay() { for (Node* r : roots_) if (r->active) stage.arrange(*r, Matrix::move(safe_.x, safe_.y) * Matrix::scale(scale_, scale_), wide(), high()); }

void Kit::tick(float dt, const std::vector<Node*>& roots) {
    now += dt;
    if (roots != roots_) { roots_ = roots; for (Node* r : roots_) fit(*r); }

    // Calls may add others.
    std::vector<Call> due;
    for (size_t i = 0; i < delayed_.size();) {
        if (delayed_[i].f && delayed_[i].when > now) { ++i; continue; }
        if (delayed_[i].f) {
            const void* owner = delayed_[i].owner;
            Call f = std::move(delayed_[i].f);
            delayed_.erase(delayed_.begin() + (long)i);
            (void)owner;
            f();
            i = 0;
        } else delayed_.erase(delayed_.begin() + (long)i);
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

    if (!pattern_.empty() && now >= nextBeat_) {
        if (now >= patternEnd_) pattern_.clear();
        else {
            const int ms = pattern_[beat_ % pattern_.size()];
            if (beat_ % 2 == 0) device.vibrate(ms);
            nextBeat_ = now + std::max(ms, 10) * 0.001;
            ++beat_;
        }
    }

    const Node* pressed = pushed_;
    for (auto& f : fingers_) if (f.second.node && !f.second.dragging) pressed = f.second.node;
    for (Node* r : roots_) { if (r->active) stage.look(*r, pressed, dt); stage.move(*r, dt); }
    lay();
}

void Kit::draw() {
    Painter& p = stage.painter;
    if (safe_.w < whole_.w - 1) {           // beside the screen: the clay of the background, darker
        if (auto s = stage.sprites.find("Clay_BG"); s != stage.sprites.end() && !roots_.empty())
            if (const Picture c = p.picture(s->second.file); c.texture) p.image(c, {}, whole_, 0xFF4A4A4A);
    }
    for (Node* r : roots_) stage.draw(*r);
    if (!pad || device.phone()) return;
    if (Node* n = chosen()) {               // where the buttons of a console are
        // Some buttons are small and only their pictures are large.
        const float m = 14, t = 7;
        Node* of = n;
        if (!n->graphic()) for (auto& k : n->kids) if (k->image && k->visible() && k->is[0] > of->is[0]) of = k.get();
        n = of;
        const float w = n->is[0], h = n->is[1];
        const uint32_t white = rgba(1, 1, 1, 0.55f + 0.35f * std::sin((float)now * 5));
        p.fill(n->world, {-m, -m, w + m * 2, t}, white);
        p.fill(n->world, {-m, h + m - t, w + m * 2, t}, white);
        p.fill(n->world, {-m, -m + t, t, h + (m - t) * 2}, white);
        p.fill(n->world, {w + m - t, -m + t, t, h + (m - t) * 2}, white);
    }
}

// --- fingers ----------------------------------------------------------------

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
    for (size_t i = roots_.size(); i--;) if (roots_[i]->active) if (Node* n = stage.hit(*roots_[i], x, y)) return n;
    return nullptr;
}

bool Kit::holds(const Node* n) const {
    if (pushed_ == n && n) return true;
    for (auto& f : fingers_) if (f.second.node == n && n) return true;
    return false;
}

void Kit::touch(int number, bool down, float x, float y) {
    auto old = fingers_.find(number);
    if (down) {
        pad = false;
        if (old == fingers_.end()) {
            Finger f;
            f.start = f.at = {x, y};
            Node* hit = under(x, y);
            f.node = handler(hit);
            for (Node* n = hit; n; n = n->parent) if (const Json& s = n->script("ScrollRect"); s.isObject()) { f.scroll = n->number(frantics::number(s["m_Content"])); break; }
            if (f.scroll) f.from = f.scroll->at[1];
            fingers_[number] = f;
            if (f.node) { const Hands h = hands_[f.node]; if (h.down) h.down(inside(*f.node, x, y)); }
            return;
        }
        Finger& f = old->second;
        f.at = {x, y};
        if (f.scroll && std::fabs(y - f.start.y) > 25 * scale_ && !f.dragging) {
            f.dragging = true;
            if (Node* n = f.node) { f.node = nullptr; const Hands h = hands_[n]; if (h.up) h.up(inside(*n, x, y), false); }
        }
        if (f.dragging && f.scroll) {
            const float room = f.scroll->parent ? f.scroll->parent->is[1] : 0, most = std::max(0.f, f.scroll->is[1] - room);
            const float sign = f.scroll->pivot[1] > 0.5f ? 1.f : -1.f, y0 = f.from + (f.start.y - y) / scale_;
            f.scroll->at[1] = sign > 0 ? std::clamp(y0, 0.f, most) : std::clamp(y0, -most, 0.f);
            return;
        }
        if (f.node) { const Hands h = hands_[f.node]; if (h.move) h.move(inside(*f.node, x, y)); }
        return;
    }
    if (old == fingers_.end()) return;
    const Finger f = old->second;
    fingers_.erase(old);
    if (!f.node || f.dragging) return;
    const Hands h = hands_[f.node];         // a copy: what it does may take the object away
    const bool still = handler(under(f.at.x, f.at.y)) == f.node && (!f.node->button || f.node->button->on);
    const Vec at = inside(*f.node, f.at.x, f.at.y);
    if (h.up) h.up(at, true);
    if (still && h.click) h.click();
}

void Kit::letGo() {
    auto all = std::move(fingers_);
    fingers_.clear();
    for (auto& f : all) if (f.second.node) { const Hands h = hands_[f.second.node]; if (h.up) h.up(inside(*f.second.node, f.second.at.x, f.second.at.y), false); }
    if (pushed_) { const Hands h = hands_[pushed_]; pushed_ = nullptr; if (h.up) h.up({}, false); }
}

bool Kit::reachable(Node& n) {
    auto h = hands_.find(&n);
    if (h == hands_.end() || h->second.deaf || (!h->second.click && !h->second.down) || (n.button && !n.button->on) || !n.visible() || n.strength < 0.1f) return false;
    const Vec c = n.world(n.is[0] / 2, n.is[1] / 2);
    if (c.x < 0 || c.y < 0 || c.x >= whole_.w || c.y >= whole_.h) return false;
    // Something may lie over it.
    Node* top = handler(under(c.x, c.y));
    if (top == &n) return true;
    for (Node* k = under(c.x, c.y); k; k = k->parent) if (k == &n) return true;
    return !under(c.x, c.y);
}

Node* Kit::chosen() {
    Node* best = nullptr;
    int rank = 0;
    for (Node* r : roots_)
        if (r->active) r->each([&](Node& n) {
            auto h = hands_.find(&n);
            if (h != hands_.end() && h->second.rank > rank && reachable(n)) { best = &n; rank = h->second.rank; }
        });
    // Something more important has appeared: the choice moves there.
    if (!focus_ || rank > best_ || !reachable(*focus_)) focus_ = best;
    best_ = rank;
    return focus_;
}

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

void Kit::step(int dx, int dy) {
    pad = true;
    Node* from = chosen();
    const Vec a = from ? from->world(from->is[0] / 2, from->is[1] / 2) : Vec{whole_.w / 2 - whole_.w * (float)dx, whole_.h / 2 - whole_.h * (float)dy};
    Node* best = nullptr;
    float least = 1e9f;
    for (Node* r : roots_)
        if (r->active) r->each([&](Node& n) {
            if (&n == from) return;
            if (auto h = hands_.find(&n); h == hands_.end() || h->second.rank < 0 || !reachable(n)) return;
            const Vec b = n.world(n.is[0] / 2, n.is[1] / 2);
            const float along = (b.x - a.x) * (float)dx + (b.y - a.y) * (float)dy, across = std::fabs((b.x - a.x) * (float)dy) + std::fabs((b.y - a.y) * (float)dx);
            if (along < 4 || across > along * 3) return;
            const float far = along + across * 2;
            if (far < least) { least = far; best = &n; }
        });
    if (best) focus_ = best;
}

} // namespace frantics
