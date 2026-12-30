#include "widgets.hpp"
#include "../../../knowledge-is-power/port/core/text.hpp"

#include <algorithm>
#include <cmath>

namespace frantics {

using playlink::Vec;

static float length(Vec v) { return std::sqrt(v.x * v.x + v.y * v.y); }
static Vec capped(Vec v) { const float n = length(v); return n > 1 ? Vec{v.x / n, v.y / n} : v; }
static constexpr float kDegrees = 57.29578f;

// --- tilting ----------------------------------------------------------------

void Senses::motion(const playlink::Motion& m) {
    there = true;
    std::copy_n(m.gravity, 3, gravity);
    const float* a = m.acceleration;
    force = std::max(force, std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]));
}

Vec Senses::bend(float x, float y, float, float, bool flat) const {
    // GyroInputRangeFactor, then nothing below 0.35 and everything from 0.4 on.
    Vec v{std::clamp(x, -1.f, 1.f), flat ? 0 : std::clamp(y, -1.f, 1.f)};
    static const std::vector<std::array<float, 4>> keys{{0, 0, 0, 0}, {0.35f, 0, 0, 0}, {0.4f, 1, 0, 0}, {1, 1, 0, 0}};
    const float f = curve(keys, length(v));
    return {v.x * f, v.y * f};
}

void Senses::tick(float, float pitch, bool flat) {
    shaken = force;
    force = 0;
    // The gravity as it would be if the device was held flat: turned about its x axis by the usual angle.
    const float a = pitch / kDegrees, y = gravity[1] * std::cos(a) - gravity[2] * std::sin(a), down = gravity[1] * std::sin(a) + gravity[2] * std::cos(a);
    past_[0] = past_[1];
    past_[1] = past_[2];
    past_[2] = gravity[1] * -90;
    steep = (past_[0] + past_[1] + past_[2]) / 3;
    if (length(stick) > 0.2f || !there) {
        tilt = bend(stick.x, stick.y, -1, pitch, flat);
        z = -1;
        return;
    }
    tilt = bend(gravity[0] * 1.75f, y * 1.75f, down, pitch, flat);
    z = std::clamp(down * 1.75f, -1.f, 1.f);
}

// --- buttons ----------------------------------------------------------------

Press::Press(Kit& k, Node& n, int rank) : Widget(k), node(n) {
    const Json& s = n.script("PressButton");
    off_ = colourOf(s["m_DisabledColor"]);
    for (auto& g : s["m_GraphicElementsToUpdate"].items()) if (Node* t = n.number(number(g))) if (auto* part = t->graphic()) parts_.push_back({part, part->colour});
    Hands& h = k.on(n);
    h.rank = rank;
    h.down = [this](Vec) {
        if (!enabled || held) return;
        held = true;
        kit.interacted(node);
        if (down) down();
    };
    h.up = [this](Vec, bool) { if (!held) return; held = false; if (up) up(); };
}

void Press::enable(bool on) {
    enabled = on;
    kit.enable(node, on);
    if (!on && held) { held = false; if (up) up(); }
    for (auto& p : parts_) p.first->colour = on ? p.second : off_;
}

void Press::refresh() {
    for (auto& p : parts_) p.second = p.first->colour;
    enable(enabled);
}

void Press::icon(const std::string& sprite) {
    Node* i = node.number(number(node.script("PressButton")["m_ButtonIcon"]));
    if (!i) return;
    i->show(!sprite.empty());
    Kit::sprite(i, sprite);
}

Hold::Hold(Kit& k, Node& n, float s, int rank) : Widget(k), node(n), seconds(s) {
    fill_ = n.number(number(n.script("ButtonFillController")["m_FillImage"]));
    if (!fill_) fill_ = n.number(number(n.script("GyroCalibrationButton")["m_FillImage"]));
    fill(0);
    Hands& h = k.on(n);
    h.rank = rank;
    h.down = [this](Vec) {
        if (held) return;
        held = true;
        over_ = false;
        kit.interacted(node);
        if (noise) kit.sound(0xc8a6556);
        if (down) down();
    };
    h.up = [this](Vec, bool) { let(); };
}

void Hold::let() {
    if (!held) return;
    held = false;
    if (noise) kit.hush(0xc8a6556);
    fill(0);
    if (up) up();
}

void Hold::fill(float v) { amount = std::clamp(v, 0.f, 1.f); if (fill_ && fill_->image) fill_->image->amount = amount; }

void Hold::tick(float dt, bool paused) {
    if (!node.visible()) let();
    if (!held || paused || over_) return;
    fill(amount + dt / std::max(seconds, 0.01f));
    if (amount < 1) return;
    if (noise) kit.hush(0xc8a6556);
    if (once) over_ = true; else fill(0);
    if (done) done();
}

void dial(Node& n, float v) {
    const Json& s = n.script("DialTimer");
    if (Node* f = n.number(number(s["m_FillImg"])); f && f->image) f->image->amount = v;
    if (Node* d = n.number(number(s["m_DialImg"]))) d->turn = -360 * v;
}

// --- the sling --------------------------------------------------------------

Sling::Sling(World& w, Node& n) : Widget(w.kit), node(n), w_(w) {
    Node& area = Kit::of(n, 1174);
    if (area.image) area.image->colour.a = 0;
    area.handler = true;
    Hands& h = kit.on(area);
    h.deaf = true;
    auto from = [&area](Vec at) {                           // from where it starts: the pivot of the area
        return Vec{at.x - (area.pivot[0] - 0.5f) * area.is[0], at.y - (area.pivot[1] - 0.5f) * area.is[1]};
    };
    h.down = [this, from](Vec at) { start(); pull({from(at).x / length_, from(at).y / length_}); };
    h.move = [this, from](Vec at) { if (active_) pull({from(at).x / length_, from(at).y / length_}); };
    h.up = [this](Vec, bool still) { end(still); };
}

void Sling::set(const Json& s) {
    place_ = s["LauncherPosition"].asInt(2);
    least_ = s["LauncherMinimumMagnitude"].asFloat();
    flip_ = place_ == 1;
    length_ = place_ == 1 ? 595.f : 960.5f;
    Node &box = Kit::of(node, 1159), &area = Kit::of(node, 1174), &icon = Kit::of(node, 1171);
    box.turn = place_ == 0 ? 180.f : 0.f;
    box.at[1] = place_ == 0 ? 400.f : place_ == 1 ? -456.f : -894.f;
    area.at[1] = place_ == 0 ? 872.f : place_ == 1 ? 652.f : 425.f;
    const std::string sprite = named(s["LauncherSprite2D"]);
    icon.show(!sprite.empty());
    Kit::sprite(&icon, sprite);
    reset();
}

void Sling::reset() {
    active_ = stick_ = false;
    now_ = sent_ = {};
    Node& arm = Kit::of(node, 1162);
    arm.size[1] = 300;
    arm.turn = 180;
    Kit::of(node, 1169).show(true);
    Kit::of(node, 1160).show(false);
    Kit::of(node, 1161).show(false);
}

void Sling::start() {
    kit.sound(0x44dbf19f);
    active_ = true;
    Kit::of(node, 1169).show(false);
    Kit::of(node, 1160).show(place_ == 1);
    Kit::of(node, 1161).show(place_ != 1);
}

void Sling::pull(Vec v) {
    v = capped(v);
    Node& arm = Kit::of(node, 1162);
    arm.size[1] = std::max(1.f, length(v) * length_);
    arm.turn = std::atan2(v.y, v.x) * kDegrees + 90;
    now_ = flip_ ? Vec{-v.x, -v.y} : v;
    const Vec s = length(now_) < least_ ? Vec{} : now_;
    if ((s.x != sent_.x || s.y != sent_.y) && pulled) pulled(s, false);
    sent_ = s;
}

void Sling::end(bool launch) {
    if (!active_) return;
    const Vec v = now_;
    if (launch) kit.sound(0x787a4a47);
    if (launch && length(v) >= least_ && pulled) pulled(v, true);
    else if (!launch && pulled) pulled({}, false);
    reset();
}

void Sling::fire() { if (active_ && stick_) { end(true); spent_ = true; } }

void Sling::tick(bool usable, bool leftToo) {
    Vec s = w_.senses.right;
    if (leftToo && length(w_.senses.stick) > length(s)) s = w_.senses.stick;
    const float n = length(s);
    if (n < 0.2f) spent_ = false;                           // after a shot the stick has to come back first
    if (usable && !active_ && !spent_ && n > 0.3f) { start(); stick_ = true; }
    if (!stick_) return;
    if (!usable || n < 0.2f) { if (pulled && (sent_.x != 0 || sent_.y != 0)) pulled({}, false); reset(); return; }
    pull(s);
}

// --- swiping ----------------------------------------------------------------

Swiper::Swiper(Kit& k, Node& n) : Widget(k), node(n) {
    if (n.image) n.image->colour.a = 0;
    for (int i : {1177, 1178, 1179}) Kit::of(n, i).show(false);
    n.handler = true;
    Hands& h = k.on(n);
    h.deaf = true;
    h.down = [this](Vec at) { from_ = at; down_ = true; sent_ = false; hand(); };
    auto send = [this](Vec at) {
        if (sent_) return;
        sent_ = true;
        down_ = false;
        ++count_;
        hand();
        if (swiped) swiped({(at.x - from_.x) * kit.units(), (at.y - from_.y) * kit.units()});
    };
    h.move = [this, send](Vec at) { if (down_ && length({at.x - from_.x, at.y - from_.y}) > 220.8f) send(at); };      // a tenth of the height
    h.up = [this, send](Vec at, bool still) { if (down_ && still) send(at); down_ = false; hand(); };
    ways(15);
}

void Swiper::ways(int d) {
    ways_ = d & 15;
    Kit::of(node, 1221).show(!ways_);
    Kit::of(node, 1180).show(ways_ != 0);
    Kit::of(node, 1203).show(ways_ == 4);
    Kit::of(node, 1186).show(ways_ != 4);
    Kit::of(node, 1220).show(ways_ != 0);
    hand();
}

void Swiper::hand() { Kit::of(node, 1185).show(teaching_ > 0 && !down_ && ways_ && count_ < 2); }

void Swiper::tick(float dt, bool covered) {
    if (!node.active || covered || teaching_ <= 0) return;
    teaching_ -= dt;
    if (teaching_ <= 0) hand();
}

void Swiper::step(int dx, int dy) {
    if (!ways_) return;
    ++count_;
    hand();
    if (swiped) swiped({dx * 400 * kit.units(), -dy * 400 * kit.units()});
}

// --- choosing a player ------------------------------------------------------

Choice::Choice(World& w, Node& n) : Widget(w.kit), node(n), w_(w) { about("", "", ""); }

const Json& Choice::side() const { return node.script("PlayerChoiceUI")[uses_ ? "m_WithAcceptUI" : "m_WithoutAcceptUI"]; }
Node& Choice::part(const char* name) const { return Kit::of(node, number(side()[name])); }

void Choice::accept(bool uses, const std::string& label) {
    uses_ = uses;
    Kit::of(node, 1223).show(uses);
    Kit::of(node, 1238).show(!uses);
    if (!uses) return;
    if (!label.empty()) part("AcceptButtonText").say(kit.say(label));
    Node& b = part("AcceptButton");
    kit.click(b, [this] { if (blocked_ || who_.empty()) return; blocked_ = true; const std::string who = who_; select(); if (chosen) chosen(who); }, 8);
}

void Choice::about(const std::string& sprite, const std::string& name, const std::string& text, int cost) {
    Node &i = part("DefaultDescriptionImage"), &a = part("DefaultDescriptionText1"), &b = part("DefaultDescriptionText2"), &c = part("CoinsCostParent");
    i.show(!sprite.empty());
    Kit::sprite(&i, sprite);
    a.show(!name.empty());
    a.say(name);
    b.show(!text.empty());
    b.say(text);
    kit.clear(c);
    if (cost > 0) Kit::of(kit.add(c, 1494), 1497).say(std::to_string(cost));
}

void Choice::open(const std::vector<std::string>& alive, const std::vector<std::string>& all) {
    alive_ = alive;
    all_ = all;
    node.show(true);
    refresh();
}

void Choice::close() { node.show(false); who_.clear(); }

void Choice::refresh() {
    if (!node.active) return;
    blocked_ = false;
    Node& panel = part("TargetButtonsPanel");
    kit.clear(panel);
    buttons_.clear();
    const PlayerInfo* own = w_.link.own();
    for (auto& id : all_) {
        const PlayerInfo* p = w_.link.player(id);
        Node& b = kit.add(panel, 1486);
        buttons_.push_back(&b);
        const bool alive = std::find(alive_.begin(), alive_.end(), id) != alive_.end();
        const Json& s = b.script("TargetAvatarButton");
        Kit::of(b, number(s["m_NameText"])).say(p ? w_.kit.nameOf(*p) : "");
        // The frame has the colours of the one who chooses; the head those of the player.
        kit.paint(b, own);
        for (auto& t : s["m_ImageToTint"].items()) if (Node* n = b.number(number(t))) if (auto* g = n->graphic()) g->colour = kit.colour(p, Kit::Avatar);
        Node& head = kit.add(Kit::of(b, number(s["m_Panel"])), number(s["m_PlayerAvatarWidgetPrefab"]));
        Kit::scale(head, 0.55f);
        if (p) kit.portrait(head, p);
        if (!alive) {
            const Colour dark = colourOf(s["m_DisabledColor"]);
            b.each([&](Node& n) { if (auto* g = n.graphic()) g->colour = g->colour * dark; });
        }
        kit.enable(b, alive);
        if (alive) kit.click(b, [this, id] {
            if (blocked_) return;
            who_ = id;
            select();
            if (uses_) return;
            blocked_ = true;
            who_.clear();
            if (chosen) chosen(id);
        }, 5);
        if (!alive && who_ == id) who_.clear();
    }
    select();
}

void Choice::select() {
    Node& pointer = part("Pointer");
    pointer.show(false);
    int found = -1;
    for (size_t i = 0; i < buttons_.size(); ++i) {
        const bool it = i < all_.size() && all_[i] == who_ && !who_.empty();
        if (it) found = (int)i;
        kit.play(*buttons_[i], "Clicked", it);
    }
    if (found >= 0) {
        Node& b = *buttons_[(size_t)found];
        // It hangs below the button: a copy of it, as the button is made anew each time.
        for (size_t i = 0; i < buttons_.size(); ++i) if (Node* old = buttons_[i]->find("PointerCopy")) kit.destroy(*old);
        b.kids.push_back(pointer.copy());
        Node& p = *b.kids.back();
        p.parent = &b;
        p.name = "PointerCopy";
        p.show(true);
        if (uses_) Kit::of(node, 1226).show(false);
    } else if (uses_) Kit::of(node, 1226).show(true);
    if (uses_) kit.enable(part("AcceptButton"), found >= 0 && !blocked_);
}

// --- the fox ----------------------------------------------------------------

Dialogue::Dialogue(World& w, Node& parent, float bottom) : Widget(w.kit), node(w.kit.add(parent, 1277)), w_(w), panel_(Kit::of(node, 1279)) {
    if (bottom > 0) { node.pivot[1] = 1; node.size[1] = -bottom; node.at[1] = 0; }                  // offsetMin (0, bottom)
    clear();
}

void Dialogue::clear() { kit.forget(this); kit.clear(panel_); }

void Dialogue::fox(const std::string& text, const std::string& sprite) {
    clear();
    Node& n = kit.add(panel_, 1499);
    kit.paint(n, w_.link.own());
    Kit::of(n, 1503).say(text);
    Kit::of(n, 1505).show(!sprite.empty());
    Kit::sprite(&Kit::of(n, 1505), sprite);
    kit.sound(0x2b616cda);
    kit.vibrate(500);
}

void Dialogue::answer() {
    Node& n = kit.add(panel_, 1506);
    kit.paint(n, w_.link.own());
    char key[40];
    std::snprintf(key, sizeof key, "SECRET_C_AnimalResponse%02d", kit.chance(1, 12));
    Kit::of(n, 1509).say(kit.say(kit.knows(key) ? key : "SECRET_C_AnimalResponse"));
    kit.sound(0x5779fb67);
    Node* bubble = &n;
    const float x = n.at[0];
    kit.over(this, 0.5f, [bubble, x](float t) { bubble->at[0] = t < 1 ? x + (1 - t) * 90 * std::sin(t * 31.4f) * 0.5f : x; });
}

// --- the arrow that shows the tilt ------------------------------------------

Arrow::Arrow(Kit& k, Node& n) : Widget(k), node(n), s_(n.script("ClientUIGyroArrow")) {}

void Arrow::tick(const Senses& s, bool on, bool alarm) {
    if (!node.active) return;
    Node& arrow = Kit::of(node, number(s_["m_ArrowTransform"]));
    arrow.show(on);
    if (Node* d = node.number(number(s_["m_Dotted"])); d && d->image) d->image->colour.a = on ? 0.63f : 0.2f;
    kit.play(node, "Overtilt", alarm);
    const bool ax = s_["m_AxisX"].asInt(1) != 0, ay = s_["m_AxisY"].asInt(1) != 0;
    const Vec to{ax ? s.tilt.x : 0, ay ? s.tilt.y : 0};
    const float f = 0.6f;
    now_ = {now_.x + (to.x - now_.x) * f, now_.y + (to.y - now_.y) * f};
    const float n = length(now_), most = s_["m_MinMaxRange"].items().size() == 2 ? s_["m_MinMaxRange"].items()[1].asFloat() : 300;
    arrow.turn = std::atan2(now_.y, now_.x) * kDegrees - 90;
    if (ax && ay) arrow.size[1] = std::min(n, 1.f) * most;
    else if (ax) arrow.at[0] = (now_.x < 0 ? -1.f : 1.f) * std::min(n, 1.f) * most;
    else arrow.at[1] = (now_.y < 0 ? -1.f : 1.f) * std::min(n, 1.f) * most;
    Kit::of(node, number(s_["m_ZeroArrow"])).show(n < 0.15f);
    Kit::of(node, number(s_["m_HalfArrow"])).show(n >= 0.15f && n < 0.75f);
    Kit::of(node, number(s_["m_Arrow"])).show(n >= 0.75f);
}

// --- "hold it still" --------------------------------------------------------

Balance::Balance(World& w, Node& parent, int prefab) : Widget(w.kit), node(w.kit.add(parent, prefab)), w_(w), s_(node.script("CalibrationWidget")) {
    node.each([](Node& n) { if (n.group.on) return; });
    kit.paint(node, w.link.own());
    begin();
}

void Balance::begin() {
    finished = false;
    time_ = clock_ = 0;
    pace_ = 0;
    past_.clear();
    Kit::of(node, number(s_["m_CalibrationHolder"])).show(true);
    Kit::of(node, number(s_["m_CalibrationCompleteAnimator"])).show(false);
}

void Balance::tick(float dt, bool paused) {
    if (finished || !node.visible()) { if (noise_) { noise_ = false; kit.hush(0xc8a6556); } return; }
    clock_ += dt;
    const bool flat = s_["m_Is2D"].asInt() != 0;
    past_.push_back({w_.senses.tilt.x, flat ? 0 : w_.senses.tilt.y});
    if (past_.size() > 3) past_.erase(past_.begin());
    Vec m;
    for (auto& p : past_) { m.x += p.x / (float)past_.size(); m.y += p.y / (float)past_.size(); }
    const float range = s_["m_IndicatorRange"].asFloat(400), n = length(m);
    Kit::at(Kit::of(node, number(s_["m_Indicator"])), m.x * range, m.y * range);
    const bool still = std::fabs(m.x) < 0.01f && std::fabs(m.y) < 0.01f;
    Node& target = Kit::of(node, number(s_["m_Target"]));
    time_ = still && !paused ? time_ + dt : 0;
    const float need = s_["m_NeutralDuration"].asFloat(1.7f), part = std::min(1.f, time_ / need);
    if (Node& f = Kit::of(node, number(s_["m_FillImage"])); f.image) f.image->amount = part;
    Kit::scale(target, 1 + (s_["m_RingScaleOnSuccess"].asFloat(1.2f) - 1) * std::min(1.f, time_ / 0.2f));
    Node& arrows = Kit::of(node, number(s_["m_ArrowsParent"]));
    arrows.show(!still);
    arrows.alpha = 1 - std::fabs(std::fmod(clock_, 2.f) - 1);
    if (still != noise_) { noise_ = still; if (still) kit.sound(0xc8a6556); else kit.hush(0xc8a6556); }
    const int pace = still || paused ? 0 : n > 0.75f ? 3 : n > 0.5f ? 2 : 1;
    if (pace != pace_) {
        pace_ = pace;
        if (!pace) kit.vibrate(0);
        else kit.vibrate(pace == 3 ? std::vector<int>{80, 80} : pace == 2 ? std::vector<int>{200, 100} : std::vector<int>{500, 100}, 3600);
    }
    if (part < 1) return;
    finished = true;
    noise_ = false;
    kit.hush(0xc8a6556);
    kit.vibrate(0);
    Kit::of(node, number(s_["m_CalibrationHolder"])).show(false);
    Node& good = Kit::of(node, number(s_["m_CalibrationCompleteAnimator"]));
    good.show(true);
    if (good.animator) good.animator->restart();
    kit.sound(0x3a3f72bd);
    if (done) done();
}

// --- pages ------------------------------------------------------------------

Pages::Pages(World& w, Node& n) : Widget(w.kit), node(n), w_(w), s_(n.script("UIClientFirstTimeUse")), moving_(Kit::of(n, number(s_["m_MovingTransform"]))) {
    for (auto& d : s_["m_PageDots"].items()) dots_.push_back(&Kit::of(n, number(d)));
    const int first = dots_.empty() ? 0 : dots_.back()->id + 1;
    for (int i = 0; i < 6; ++i) if (Node* b = n.number(first + i)) kit.click(*b, [this, i] { go(i); }), kit.on(*b).deaf = true;
    n.handler = true;
    // Finger on the page: Unity watches the whole screen.
    Hands& h = kit.on(n);
    h.deaf = true;
    auto down = std::make_shared<Vec>();
    h.down = [this, down](Vec at) { kit.forget(this); *down = at; from_ = moving_.at[0]; };
    h.move = [this, down](Vec at) {
        const float room = s_["m_EndOfRangeBuffer"].asFloat(200), wide = s_["m_SpaceBetweenSlides"].asFloat(2000);
        moving_.at[0] = std::clamp(from_ + (at.x - down->x) * s_["m_SwipeFactor"].asFloat(2), -wide * 5 - room, room);
    };
    h.up = [this, down](Vec at, bool) {
        const float moved = (at.x - down->x) * s_["m_SwipeFactor"].asFloat(2), need = s_["m_PageChangeThreshold"].asFloat(0.1f) * s_["m_SpaceBetweenSlides"].asFloat(2000);
        go(moved < -need ? page_ + 1 : moved > need ? page_ - 1 : page_);
    };
}

void Pages::begin(Call over) {
    over_ = std::move(over);
    kit.forget(this);
    node.show(true);
    moving_.at[0] = 0;
    if (Node* last = node.number(number(s_["m_Panels"].items().back()))) {
        if (ball_) { Node& old = ball_->node; ball_.reset(); kit.destroy(old); }
        ball_ = std::make_unique<Balance>(w_, *last, number(s_["m_CalibrationWidgetPrefab"]));
        ball_->done = [this] {
            kit.later(this, 3, [this] {
                if (!w_.settings.taught) { w_.settings.taught = true; kit.device.remember(); }
                Call f = over_;
                if (f) f(); else if (ball_) ball_->begin();
            });
        };
    }
    show(0);
}

void Pages::show(int p) {
    if (p == 5 && page_ != 5 && ball_) ball_->begin();
    page_ = p;
    for (size_t i = 0; i < dots_.size(); ++i) dots_[i]->show((int)i == p);
}

void Pages::go(int p) {
    p = std::clamp(p, 0, 5);
    kit.forget(this);
    const float from = moving_.at[0], to = -(float)p * s_["m_SpaceBetweenSlides"].asFloat(2000);
    if (p != page_) kit.sound(0x54f96c66);
    show(p);
    const auto keys = keysOf(s_["m_TransitionCurve"]);
    kit.over(this, 0.4f, [this, from, to, keys](float t) { moving_.at[0] = from + (to - from) * curve(keys, t * 0.4f); });
}

bool Pages::turn(int by) { go(page_ + by); return true; }

void Pages::tick(float dt) {
    if (!node.visible()) return;
    time_ += dt;
    if (time_ >= s_["m_ImageDisplayTime"].asFloat(1.5f)) { time_ = 0; image_ = (image_ + 1) % 5; }
    int i = 0;
    for (auto& n : s_["m_AnimatedSequenceImages"].items()) Kit::of(node, number(n)).show(i++ == image_);
    if (ball_ && page_ == 5) ball_->tick(dt, false);
}

// --- settings ---------------------------------------------------------------

SettingsPanel::SettingsPanel(World& w, Node& parent, bool inGame)
    : Widget(w.kit), node(w.kit.add(parent, 820)), w_(w), pages_(w, Kit::of(node, 872)), hold_(w.kit, Kit::of(node, 1010), 1.5f) {
    node.show(false);
    node.handler = true;
    kit.paint(node, nullptr);
    kit.click(Kit::of(node, 822), [this] { kit.sound(0x5197cdf9); close(); });
    kit.click(Kit::of(node, 824), [this] { back(); });
    const std::pair<int, Where> rows[] = {{829, Leave}, {836, Help}, {843, Tilt}, {850, Calibration}, {857, About}};
    for (auto& r : rows) { const Where to = r.second; kit.click(Kit::of(node, r.first), [this, to] { kit.sound(0x5197cdf9); go(to); }, r.first == 836 ? 2 : 1); }
    Kit::of(node, 827).show(inGame);
    // There are no statistics in this program and so nothing to be set about them; a console opens no web pages.
    Kit::of(node, 862).show(false);
    Kit::of(node, 869).show(false);
    Kit::of(node, 870).show(false);
    if (Node& v = Kit::of(node, 871); v.text) v.say(kit.say("GEN_Settings_About_Version", std::string("1.8 (") + std::to_string(Link::kBuild) + ")"));
    kit.click(Kit::of(node, 985), [this] { kit.sound(0x5197cdf9); close(); if (leave) leave(); }, 1);
    kit.click(Kit::of(node, 986), [this] { kit.sound(0x5197cdf9); home(); }, 2);
    kit.click(Kit::of(node, 979), [this] { if (w_.senses.there) { w_.settings.gyro = true; kit.device.remember(); kit.sound(0x5197cdf9); sensor(); } }, 1);
    kit.click(Kit::of(node, 980), [this] { if (w_.senses.there) { w_.settings.gyro = false; kit.device.remember(); kit.sound(0x5197cdf9); sensor(); } }, 1);
    kit.click(Kit::of(node, 1025), [this] { kit.sound(0x17363019); calibrationPage(990); }, 5);
    kit.click(Kit::of(node, 1033), [this] { kit.sound(0x5197cdf9); calibrationPage(990); }, 5);
    kit.click(Kit::of(node, 1004), [this] {
        w_.settings.pitch = 40;
        kit.device.remember();
        kit.sound(0x6a5c0b2);
        Kit::of(node, 997).at[1] = place(40);
    }, 1);
    hold_.noise = false;
    hold_.down = [this] { kit.sound(0x495b773c); };
    hold_.up = [this] { kit.hush(0x495b773c); };
    hold_.done = [this] {
        kit.hush(0x495b773c);
        if (w_.senses.steep >= -10 && w_.senses.steep <= 80 && w_.senses.gravity[2] <= 0) {
            w_.settings.pitch = w_.senses.steep;
            kit.device.remember();
            kit.sound(0x6a5c0b2);
            calibrationPage(1042);
        } else { kit.sound(0x1bf8515a); calibrationPage(1032); }
    };
}

Node& SettingsPanel::panel(Where p) const { static const int ids[] = {826, 863, 872, 951, 987, 981}; return Kit::of(node, ids[p]); }

void SettingsPanel::open() {
    kit.forget(this);
    node.show(true);
    kit.over(this, 0.15f, [this](float t) { node.alpha = t; });
    for (int i = Main; i <= Leave; ++i) panel((Where)i).show(i == Main);
    where_ = Main;
    Node& m = panel(Main);
    m.at[0] = 0;
    m.alpha = 1;
    Kit::of(node, 821).say(kit.upper("GEN_Settings"));
    Kit::of(node, 824).show(false);
    Kit::of(node, 822).show(true);
    kit.sound(0x5197cdf9);
}

void SettingsPanel::close() {
    if (!node.active) return;
    kit.forget(this);
    kit.over(this, 0.15f, [this](float t) { node.alpha = 1 - t; }, [this] { node.show(false); if (closed) closed(); });
}

bool SettingsPanel::back() {
    if (!node.active) return false;
    kit.sound(0x5197cdf9);
    if (where_ == Main) close(); else home();
    return true;
}

void SettingsPanel::go(Where to) {
    kit.forget(this);
    node.alpha = 1;
    static const char* const titles[] = {"GEN_Settings", "GEN_Settings_About", "GEN_Help", "GEN_Settings_TiltInput", "SETTINGS_CalibrateGyro_Header", "GEN_Settings_LeaveGame"};
    Kit::of(node, 821).say(kit.upper(titles[to]));
    where_ = to;
    Node& next = panel(to);
    next.show(true);
    if (to == Leave) {
        Kit::scale(next, 2);
        next.alpha = 0;
        kit.over(this, 0.35f, [&next](float t) { Kit::scale(next, 2 - ease(t)); next.alpha = std::min(1.f, t * 0.35f / 0.15f); });
        Kit::of(node, 822).show(false);
        return;
    }
    Kit::of(node, 824).show(true);
    Kit::of(node, 822).show(false);
    if (to == Help) pages_.begin(nullptr);
    if (to == Tilt) sensor();
    if (to == Calibration) calibrationPage(1021);
    const float wide = kit.wide();
    Node& old = panel(Main);
    kit.over(this, 0.35f, [&old, &next, wide](float t) { const float e = ease(t); old.at[0] = -wide * e; next.at[0] = wide * (1 - e); }, [&old] { old.show(false); });
}

void SettingsPanel::home() {
    kit.forget(this);
    node.alpha = 1;
    Node &old = panel(where_), &next = panel(Main);
    const bool leaving = where_ == Leave;
    where_ = Main;
    Kit::of(node, 821).say(kit.upper("GEN_Settings"));
    Kit::of(node, 824).show(false);
    Kit::of(node, 822).show(true);
    next.show(true);
    if (leaving) { kit.over(this, 0.15f, [&old](float t) { old.alpha = 1 - t; }, [&old] { old.show(false); }); return; }
    const float wide = kit.wide();
    kit.over(this, 0.35f, [&old, &next, wide](float t) { const float e = ease(t); next.at[0] = -wide * (1 - e); old.at[0] = wide * e; }, [&old] { old.show(false); });
}

void SettingsPanel::sensor() {
    const bool there = w_.senses.there, gyro = w_.settings.gyro;
    Kit::of(node, 961).show(there && gyro);
    Kit::of(node, 960).show(there && !gyro);
    Kit::of(node, 964).show(!there);
    Kit::of(node, 971).show(there && !gyro);
    Kit::of(node, 970).show(there && gyro);
    Kit::of(node, 974).show(!there);
}

float SettingsPanel::place(float p) const { return 2 * 360 * std::clamp((p + 10) / 90 - 0.5f, -0.5f, 0.5f); }

void SettingsPanel::calibrationPage(int id) {
    for (int i : {990, 1021, 1032, 1042}) Kit::of(node, i).show(i == id);
    if (id == 990 || id == 1042) {
        Kit::of(node, 994).at[1] = Kit::of(node, 1046).at[1] = place(40);
        Kit::of(node, 997).at[1] = Kit::of(node, 1049).at[1] = place(w_.settings.pitch);
    }
    if (id == 1042) Kit::of(node, 1052).say(kit.say("SETTINGS_CalibrateGyro_Complete_Body"));
}

void SettingsPanel::tick(float dt) {
    if (!node.active) return;
    hold_.tick(dt, false);
    pages_.tick(dt);
    if (where_ != Calibration) return;
    const float p = w_.senses.steep;
    Kit::of(node, 1000).at[1] = place(p);
    Kit::of(node, 1018).show(p < -10 || p > 80 || w_.senses.gravity[2] > 0);
}

// --- no network -------------------------------------------------------------

NoWifi::NoWifi(Kit& k, Node& parent) : Widget(k), node(k.add(parent, 1053)) {
    node.show(false);
    node.handler = true;
    k.click(Kit::of(node, 1069), [this] { kit.sound(0x5197cdf9); node.show(false); }, 2);
    k.click(Kit::of(node, 1063), [this] { kit.sound(0x5197cdf9); Kit::of(node, 1054).show(false); Kit::of(node, 1074).show(true); }, 1);
    k.click(Kit::of(node, 1101), [this] { back(); }, 1);
}

void NoWifi::open() {
    if (node.active) return;
    node.show(true);
    Kit::of(node, 1054).show(true);
    Kit::of(node, 1074).show(false);
    kit.play(Kit::of(node, 1102), "ShowTopBar", 1);
}

bool NoWifi::back() {
    if (!node.active) return false;
    kit.sound(0x5197cdf9);
    if (Kit::of(node, 1074).active) { Kit::of(node, 1074).show(false); Kit::of(node, 1054).show(true); } else node.show(false);
    return true;
}

} // namespace frantics
