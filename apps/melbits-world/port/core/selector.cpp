#include "selector.hpp"

namespace melbits {

static constexpr float kStep = 70;                          // between two things, in units of their list
static const V3 kUp{0, 20, 1.17f}, kHere{0, 0.8f, 1.17f};
static const Turn kFront = degrees(0, 180, 0);

Selector::Selector(World& w) : world_(w), sparks_(w.kit) {
    Kit& k = w.kit;
    k.handle("ClientMelbitSelector.CamTransition", [this](const Json& a, Node&, Node&) { camera(a.asInt() != 0); });
    k.handle("ClientMelbitSelector.ShowMenu", [this](const Json& a, Node&, Node&) { menu(number(a)); });
    k.handle("ClientMelbitSelector.OkClicked", [this](const Json&, Node&, Node&) {
        if (sending_ || number_ < 0) return;
        world_.link.send(MelbitSelected, Writer().packed(world_.id).packed((uint32_t)number_).data);
        if (melbit_) melbit_->dance(true);
        chosen_ = true;
    });
    k.handle("ClientMelbitSelector.Back", [this](const Json&, Node&, Node&) { world_.link.send(Back); });
    k.handle("ClientMelbitSelector.NextMelbit", [this](const Json& a, Node&, Node&) { next(a.asInt() != 0); });
    k.handle("ClientMelbitSelector.ResetPropsPosition", [this](const Json&, Node&, Node&) { scroll_ = 0; for (int i : {386, 387, 388}) world_.kit[i].at[0] = 0; });
    k.handle("ClientMelbitSelector.SetMenu", [this](const Json& a, Node&, Node&) { set(number(a)); });
    k.handle("SelectPropClient.SelectProp", [this](const Json&, Node&, Node& b) { for (auto& l : items_) for (auto& i : l.second) if (i.node == &b) { wear(i.prop); return; } });
    k.handle("UnselectPropClient.UnselectProp", [this](const Json&, Node&, Node& b) {
        if (!melbit_) return;
        melbit_->strip(b.script("UnselectPropClient")["propType"].asInt());
        changed();
    });
    // The shelf is as wide as its background, and nothing hangs beside it.
    Node& shelf = k[385];
    for (int i = 0; i < 2; ++i) { shelf.low[i] = 0; shelf.high[i] = 1; }
    shelf.size[0] = 200;
    for (auto& n : shelf.kids) n->at[1] += shelf.at[1];
    shelf.at[1] = 0;
    shelf.mask = true;
    reset();
}

void Selector::reset() {
    number_ = -1;
    melbit_.reset();
    sending_ = coming_ = chosen_ = thanks_ = false;
    menu(366);
    camera(true);
    view_ = 0;
}

void Selector::open(bool ready, bool master, const std::vector<uint32_t>& unlocked) {
    Kit& k = world_.kit;
    unlocked_.clear();
    // In the order of the game's own list.
    auto& all = world_.models.melbits()["props"].members();
    for (auto& d : k.data("PropsDictionary")["propsDefs"].items())
        for (auto& p : all) if (p.second["n"].asString() == named(d)) { const uint32_t id = (uint32_t)std::strtoul(p.first.c_str(), nullptr, 10); if (std::find(unlocked.begin(), unlocked.end(), id) != unlocked.end()) unlocked_.push_back(id); }
    k.show(374, master);
    if (chosen_ && !ready && melbit_) melbit_->dance(false);
    chosen_ = ready;
    if (!(wardrobe() && !ready)) menu(ready ? 397 : 366);
    lists();
}

void Selector::opened() { if (number_ == -1 && !melbit_ && !sending_) next(true); else sending_ = coming_; }

void Selector::menu(int canvas) {
    Kit& k = world_.kit;
    k.show(368, false);
    k.show(370, false);
    still_ = 0;
    k.only({366, 381, 397}, canvas);
}

void Selector::next(bool right) {
    if (sending_ || !shown() || !world_.kit.on(366)) return;
    depart(right, true);
}

// MoveMelbit: half a second, up and down again; meanwhile the PS4 sends another one.
void Selector::depart(bool right, bool ask) {
    sending_ = true;
    coming_ = false;
    away_ = melbit_ ? 0.25f : 0;
    from_ = melbit_ ? melbit_->place : kUp;
    move_ = 0;
    world_.kit.forget(this);
    world_.kit.later(this, away_, [this, right, ask] {
        melbit_.reset();
        if (ask) world_.link.send(MelbitSelectNext, Writer().packed(world_.id).packed((uint32_t)number_).u8(right).data);
    });
}

void Selector::skin(const Dna& dna, int melbit) {
    auto m = std::make_unique<Melbit>(world_.kit, world_.models);
    if (!m->dress(dna)) { sending_ = false; world_.kit.device.note("a Melbit of unknown parts"); return; }
    world_.kit.forget(this);
    melbit_ = std::move(m);
    melbit_->turn = kFront;
    melbit_->place = kUp;
    melbit_->appear();
    burst_ = false;
    if (chosen_) melbit_->dance(true);
    number_ = melbit;
    sending_ = false;
    coming_ = true;
    move_ = 0;
    force_ = forceUp_ = 0;
    lists();
}

// --- the wardrobe -------------------------------------------------------------

void Selector::lists() {
    head_.clear(); face_.clear(); body_.clear();
    for (uint32_t p : unlocked_) {
        const int type = world_.models.melbits()["props"][std::to_string(p).c_str()]["type"].asInt();
        (type == 0 ? head_ : type == 1 ? face_ : body_).push_back(p);
    }
    list(387, head_, 1172);
    list(386, face_, 1180);
    list(388, body_, 1176);
    const int now = world_.kit.on(387) ? 387 : world_.kit.on(386) ? 386 : world_.kit.on(388) ? 388 : 0;
    set(now && !props(now).empty() ? now : !face_.empty() ? 386 : !head_.empty() ? 387 : 388);
}

void Selector::list(int id, const std::vector<uint32_t>& props, int erase) {
    Kit& k = world_.kit;
    Node& parent = k[id];
    auto& items = items_[id];
    // Only what has changed: a finger may be on it.
    bool same = items.size() == props.size();
    for (size_t i = 0; same && i < props.size(); ++i) same = items[i].prop == props[i];
    if (!same) {
        k.clear(parent);
        items.clear();
        parent.at[0] = 0;
        const int half = (int)props.size() / 2;
        for (size_t i = 0; i <= props.size() && !props.empty(); ++i) {
            const bool last = i == props.size();
            Node& n = k.add(parent, last ? erase : 1169);
            Kit::at(n, (float)((int)i - half) * kStep, 0);
            Kit::scale(n, 1);
            if (last) { if (Node* t = n.find("Text")) t->active = k.knows("IDS_APP_ERASE"); break; }
            const Json& prop = world_.models.melbits()["props"][std::to_string(props[i]).c_str()];
            Kit::sprite(Kit::of(n, 1171), named(k.data(prop["n"].asString())["icon"]));
            items.push_back({&n, props[i]});
        }
    }
    for (auto& i : items) {
        const bool fits = !melbit_ || melbit_->suits(i.prop);
        Kit::enable(*i.node, fits);
        if (Node& icon = Kit::of(*i.node, 1171); icon.image) icon.image->colour = fits ? Colour() : Colour{0.35f, 0.35f, 0.35f, 0.8f};
    }
}

void Selector::set(int id) {
    Kit& k = world_.kit;
    k.only({386, 387, 388}, id);
    const Json& s = k[Screen].script("ClientMelbitSelector");
    for (auto& b : {std::pair<int, int>{391, 387}, {393, 388}, {389, 386}}) {
        Node& n = k[b.first];
        if (!n.button) continue;
        n.button->on = !props(b.second).empty();
        n.active = n.button->on;
        const Colour c = colourOf(s[b.second == id ? "selectedColor" : "notSelectedColor"]);
        for (int i = 0; i < 3; ++i) n.button->colours[i] = c;
        n.button->colours[3] = colourOf(s["notAvailableColor"]);
        n.button->shown = -1;
    }
}

void Selector::section(int by) {
    static const int order[] = {386, 387, 388};             // from left to right
    int now = world_.kit.on(386) ? 0 : world_.kit.on(387) ? 1 : 2;
    for (int i = 0; i < 2; ++i) { now = (now + by + 3) % 3; if (!props(order[now]).empty()) { set(order[now]); world_.kit.focus(items_[order[now]].empty() ? nullptr : items_[order[now]][0].node); return; } }
}

float Selector::angle() const {
    const V3 f = turned(melbit_->turn, {0, 0, 1});
    const float a = std::atan2(f.x, f.z) * 57.29578f;
    return a < 0 ? a + 360 : a;
}

void Selector::wear(uint32_t id) {
    if (!melbit_) return;
    melbit_->wear(id);
    changed();
    // What is worn on the back is shown from there.
    const float y = angle();
    if (world_.models.melbits()["props"][std::to_string(id).c_str()]["back"].asInt()) {
        if (y > 100 && y < 300) { const float f = (1 - std::fabs(200 - y) / 100) * 30 + 10; force_ += y >= 200 ? f : -f; }
    } else if (y > 300) force_ -= std::fabs(y - 300) / 60 * 30 + 10;
    else if (y < 100) force_ += (1 - y / 100) * 30 + 10;
}

void Selector::changed() {
    Writer w;
    writeDna(w, melbit_->dna());
    w.packed((uint32_t)number_);
    world_.link.send(MelbitSkin, w.data);
    thanks_ = true;
}

// --- the picture ----------------------------------------------------------------

void Selector::camera(bool usual) {
    if (usual == usual_) return;
    usual_ = usual;
    if (!usual) { zoom_ = -3; return; }
    if (thanks_ && melbit_) melbit_->thanks();
    thanks_ = false;
}

void Selector::zoom(float by) { zoom_ = std::clamp(zoom_ + by, -3.f, 0.f); }

void Selector::turn(float x, float y, float dt) { if (wardrobe()) { force_ -= x * dt * 45; forceUp_ -= y * dt * 25; } }

void Selector::tick(float dt) {
    if (!shown()) return;
    Kit& k = world_.kit;
    const float frames = dt * 30;                           // the game counts pictures
    view_ = std::clamp(view_ + (usual_ ? -dt : dt) / 0.2f, 0.f, 1.f);

    if (melbit_) {
        move_ += dt;
        if (coming_) {
            melbit_->place = mix(kUp, kHere, std::min(1.f, move_ / 0.25f));
            if (move_ >= 0.25f) coming_ = false;
        } else if (sending_ && away_ > 0) melbit_->place = mix(from_, kUp, std::min(1.f, move_ / away_));
        if (!burst_ && move_ > 0.33f && !sending_) {
            burst_ = true;
            sparks_.burst({k.wide() / k.high() / 2, 0.62f}, 26, 0.012f, 0.5f, {world_.colour, {1, 1, 1, 1}, {1, 0.9f, 0.45f, 1}});
        }
    }

    // The buttons come a moment after the Melbit.
    still_ = melbit_ && !sending_ ? still_ + dt : 0;
    if (k.on(366)) {
        k.show(368, still_ > 0.3f && !unlocked_.empty());
        k.show(370, still_ > 0.3f && !chosen_);
        k.show(376, still_ > 0.3f && !chosen_);
    }

    // Fingers: beside the buttons they turn the Melbit, two of them bring it nearer, on the shelf they move it.
    Vec moved;
    bool shelf = false, first = true;
    std::map<int, Vec> now;
    const Rect& foot = k[384].seen;
    const Node& footer = k[384];
    float gap = 0;
    Vec one;
    for (auto& f : k.fingers) {
        now[f.first] = f.second.at;
        auto old = seen_.find(f.first);
        const Vec px = k.base()(f.second.start.x, f.second.start.y), in = k.inside(footer, px.x, px.y);
        const bool on = footer.visible() && std::fabs(in.x) <= footer.is[0] / 2 && std::fabs(in.y) <= footer.is[1] / 2;
        if (first) {
            if (old != seen_.end()) moved = {f.second.at.x - old->second.x, f.second.at.y - old->second.y};
            shelf = on;
            one = f.second.at;
            if (old == seen_.end() && !f.second.node && !on) ++taps_;
            if (on && f.second.node && std::fabs(f.second.at.x - f.second.start.x) > k.high() * 0.02f) f.second.node = nullptr;          // it moves: no choice
        } else if (gap == 0) gap = std::hypot(f.second.at.x - one.x, f.second.at.y - one.y);
        first = false;
    }
    (void)foot;
    seen_ = now;
    if (wardrobe()) {
        if (gap > 0 && apart_ > 0) zoom((gap - apart_) / std::max(k.wide(), k.high()) * 4);
        else if (!shelf && now.size() == 1) { force_ -= moved.x / k.middle().w * 45; forceUp_ -= moved.y / k.middle().h * 45; }
        if (melbit_) melbit_->turn = degrees(forceUp_ * frames, force_ * frames, 0) * melbit_->turn;
        if (k.pad && k.fingers.empty()) forceUp_ = 0;
    } else if (melbit_) melbit_->turn = mix(melbit_->turn, kFront, std::min(1.f, dt * 5));
    apart_ = gap;
    force_ -= force_ * std::min(1.f, dt * 5);
    forceUp_ -= forceUp_ * std::min(1.f, dt * 5);

    if (taps_ > 0) {
        tapTime_ += dt;
        if (taps_ > 1) { dance(); taps_ = 0; tapTime_ = 0; }
        else if (tapTime_ > 0.5f) { taps_ = 0; tapTime_ = 0; }
    }

    const float want = shelf ? moved.x / k.middle().w * -1080 : 0;
    scroll_ += (want - scroll_) * std::min(1.f, dt * (shelf && moved.x != 0 ? 10 : 2));
    for (int id : {386, 387, 388}) if (k.on(id) && wardrobe()) {
        Node& n = k[id];
        const int count = (int)props(id).size();
        const float scale = n.scale[0] > 0 ? n.scale[0] : 1, unit = kStep * scale, seen = k[385].is[0] / unit;
        if (count < 3) break;
        const float half = ((float)count * 0.5f - seen * 0.5f) + 0.7f, most = unit * (count % 2 ? half : half - 0.5f), least = -unit * (count % 2 ? half : half + 0.5f);
        float x = n.at[0] - scroll_ * frames;
        if (k.pad) if (Node* c = k.chosen(); c && c->parent == &n) x += (-c->at[0] * scale - n.at[0]) * std::min(1.f, dt * 8);
        n.at[0] = most > least ? std::clamp(x, least, most) : 0;
    }

    if (melbit_) melbit_->tick(dt);
    sparks_.tick(dt);
}

void Selector::draw() {
    if (!shown()) return;
    Kit& k = world_.kit;
    const Rect all{0, 0, k.wide(), k.high()};
    static const Lamp lamp{V3{0.963f, 0.857f, 0.808f} * 0.3f, {0.3827f, 0, 0, 0.9239f}};
    const V3 custom = V3{-2.3f, 2.79f, -4.76f} + V3{0.3f, -0.3f, 0.9f} * zoom_;
    Eye eye;
    eye.place = mix({0, 2.3f, -7}, custom, view_);
    eye.turn = mix(degrees(6.64f, 0, 0), degrees(16.26f, 21.03f, 0), view_);
    eye.high = 35;
    if (melbit_) melbit_->draw(eye, lamp, all);
    sparks_.draw();
}

} // namespace melbits
