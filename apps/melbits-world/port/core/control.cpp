#include "control.hpp"

namespace melbits {

static constexpr float kDegrees = 57.29578f;
static float between(float a, float b) { float d = std::fmod(b - a, 360.f); return d > 180 ? d - 360 : d < -180 ? d + 360 : d; }         // counter-clockwise from a to b
static float angleOf(Vec v) { return std::atan2(v.y, v.x) * kDegrees; }

static float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static float length(V3 a) { return std::sqrt(dot(a, a)); }
static V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }

static int prefab(int kind) {
    switch (kind) {
        case Control::Slide: return 1188;
        case Control::Tap: return 1184;
        case Control::Spin: return 1196;
        case Control::Ball: return 1228;
        default: return 1201;
    }
}

Control::Control(World& w, Node& parent, int k, int index, bool two, const Colour& c) : kind(k), world_(w), node_(w.kit.add(parent, prefab(k))), index_(index), two_(two) {
    static const float scales[] = {1, 0.6f, 0.75f, 0.75f, 0.75f, 0.7f, 0.75f};
    if (two && !node_.kids.empty()) Kit::scale(*node_.kids[0], scales[k]);
    node_.each([&](Node& n) {
        if (n.script("OutlineUIClientSetter").isNull()) return;
        if (n.shadow.on) n.shadow.colour = Colour{c.r, c.g, c.b, n.shadow.colour.a};
        else if (n.image) n.image->colour = Colour{c.r, c.g, c.b, n.image->colour.a};
    });
}

bool Control::finger(Node& area, Vec& at, bool* fresh) {
    for (auto& f : world_.kit.fingers) if (f.second.node == &area && !f.second.gone) {
        const Vec p = world_.kit.base()(f.second.at.x, f.second.at.y);
        at = world_.kit.inside(area, p.x, p.y);
        if (fresh) *fresh = f.second.since != began_;
        began_ = f.second.since;
        return true;
    }
    began_ = -1;
    return false;
}

// --- the spring: pulled down, it goes off when it is let go or pushed back ------------

struct SlideControl : Control {
    Node &area, &track, &mask;
    bool released = true, pressing = false, justPressed = false, justReleased = false, held = false;
    float value = 0, most = 0, compression = 0, again = 0, start = 0, wait = 0, pull = 0;
    bool button = false;
    SlideControl(World& w, Node& p, int k, int i, bool two, const Colour& c)
        : Control(w, p, k, i, two, c), area(Kit::of(node_, 1190)), track(Kit::of(node_, 1194)), mask(Kit::of(node_, 1192)) {
        w.kit.hands(track).rank = -1;
        track.handler = true;
        show();
    }
    void begin() { compression = 0; pressing = false; justPressed = true; justReleased = false; value = most = 0; released = false; }
    void drag(float v) {
        if (released) return;
        value = std::clamp(v, 0.f, 1.f);
        if (value + 0.1f < most) { release(); return; }
        compression = value;
        pressing = true;
        justPressed = justReleased = false;
        most = std::max(most, value);
    }
    void release() {
        if (released) return;
        compression = 0; pressing = justPressed = false; justReleased = true;
        most = 0; released = true; again = 0;
    }
    void show() {
        track.low[0] = 0; track.high[0] = 1;
        track.low[1] = track.high[1] = 1 - value;
        mask.at[1] = (0.5f - value) * 136 / 0.2f + 400;
    }
    void press(bool down) override { button = down; if (down) { pull = 0; begin(); } else release(); }
    void stick(float, float y) override {
        if (button) return;
        if (!held && y < -0.25f) { held = true; begin(); }
        if (held) { if (y > -0.15f) { held = false; release(); } else drag((-y - 0.15f) / 0.8f); }
    }
    void tick(float dt) override {
        Vec at;
        bool fresh = false;
        const bool was = began_ >= 0;
        if (finger(track, at, &fresh)) {
            // The handle moves with the finger: the place of the finger is told from the middle of the area.
            const float y = at.y + (0.5f - value) * 136;
            if (fresh) { begin(); start = y; }
            else if (y != start || pressing) drag((start - y) / 136);
        } else if (was) release();
        if (button) { pull = std::min(1.f, pull + dt / 0.8f); drag(pull); }
        if (released) { value -= value * std::min(1.f, dt * 10); again -= dt; }
        show();
        if ((wait -= dt) > 0) return;
        wait = 0.033f;
        if (!pressing && again > 0) return;
        world_.link.input(SpringManipulated, head().u8(pressing).u8(justPressed).u8(justReleased).real(compression).data);
        again = 0.5f;
    }
};

// --- a tap -----------------------------------------------------------------------------

struct TapControl : Control {
    Node &area, &picture;
    bool tapped = false;
    float wait = 0, small = 0;
    TapControl(World& w, Node& p, int k, int i, bool two, const Colour& c) : Control(w, p, k, i, two, c), area(Kit::of(node_, 1187)), picture(Kit::of(node_, 1186)) {
        auto& h = w.kit.hands(area);
        h.down = [this](Vec) { hit(); };
        h.rank = -1;
        area.handler = true;
    }
    void hit() { tapped = true; small = 1; }
    void press(bool down) override { if (down) hit(); }
    void tick(float dt) override {
        small = std::max(0.f, small - dt / 0.2f);
        Kit::scale(picture, 1 - 0.25f * small);
        if ((wait -= dt) > 0) return;
        wait = 0.067f;
        if (!tapped) return;
        tapped = false;
        world_.link.input(TapChanged, head().u8(1).u8(1).data);
    }
};

// --- the wheel ---------------------------------------------------------------------------

struct SpinControl : Control {
    Node &area, &wheel;
    Vec last, lean, leaned;
    float sum = 0, again = 0, wait = 0;
    bool pressed = false;
    SpinControl(World& w, Node& p, int k, int i, bool two, const Colour& c) : Control(w, p, k, i, two, c), area(Kit::of(node_, 1199)), wheel(Kit::of(node_, 1198)) {
        for (int id : {1199, 1200}) { Node& n = Kit::of(node_, id); w.kit.hands(n).rank = -1; n.handler = true; }
    }
    void stick(float x, float y) override { lean = {x, y}; }
    void by(float angle) { sum -= angle; wheel.turn += angle; }
    void tick(float dt) override {
        Vec at;
        bool fresh = false;
        pressed = finger(area, at, &fresh);
        if (pressed) {
            const float dead = 37;
            if (!fresh && std::hypot(at.x, at.y) > dead && std::hypot(last.x, last.y) > dead) by(between(angleOf(last), angleOf(at)));
            last = at;
        } else if (std::hypot(lean.x, lean.y) > 0.5f) {
            pressed = true;
            if (std::hypot(leaned.x, leaned.y) > 0.5f) by(between(angleOf(leaned), angleOf(lean)));
        }
        leaned = lean;
        if (pressed) again = 0; else again -= dt;
        if ((wait -= dt) > 0) return;
        wait = 0.067f;
        if (pressed || again <= 0) {
            world_.link.input(WheelSpun, head().real((float)world_.kit.now).u8(pressed).real(sum).data);
            if (!pressed) again = 0.5f;
        }
        sum = 0;
    }
};

// --- turning the device to the left or right, or four dots with a finger ------------------

struct GyroControl : Control {
    Node &area, &circles, &images, &manual;
    float rest, angle = 0, before = 0, turned = 0, goal = 0, wait = 0, step = 0, usual = 1;
    int last = 0, lastByHand = 0, send = 0;
    bool wasHeld = false, shock = false;
    float shockSign = 0, raw[3] = {};
    std::vector<std::pair<double, V3>> felt;
    Vec first, lean;
    GyroControl(World& w, Node& p, int k, int i, bool two, const Colour& c)
        : Control(w, p, k, i, two, c), area(Kit::of(node_, 1221)), circles(Kit::of(node_, 1212)), images(Kit::of(node_, 1206)), manual(Kit::of(node_, 1211)) {
        rest = circles.turn;
        turned = goal = images.turn;
        auto& h = w.kit.hands(area);
        h.rank = -1;
        area.handler = true;
        Node &s = Kit::of(node_, 1222), &b = Kit::of(node_, 1227);
        if (two) {
            s.low[1] = s.high[1] = 0;
            s.at[1] = 73;
            Kit::scale(area, 1 / 0.75f);
        }
        w.kit.hands(b).click = [this] { other(); };
        w.kit.hands(b).rank = -1;
        b.handler = true;
        usual = manual.alpha;
        if (!w.kit.device.moves()) s.active = false;
        choose(byHand(), true);
    }
    bool byHand() const { return world_.settings.byHand || !world_.kit.device.moves(); }
    void choose(bool hand, bool now) {
        world_.kit.play(Kit::of(node_, 1222), "Enabled", hand);
        const float from = manual.alpha, to = hand ? usual : 0;
        if (now) { manual.alpha = to; return; }
        world_.kit.over(this, 0.25f, [this, from, to](float t) { manual.alpha = from + (to - from) * t; });
    }
    ~GyroControl() override { world_.kit.forget(this); }
    void other() override {
        if (!world_.kit.device.moves()) return;
        world_.settings.byHand = !world_.settings.byHand;
        world_.kit.device.remember();
        lastByHand = last = 0;
        choose(world_.settings.byHand, false);
    }
    void go(int direction) {
        send = direction;
        goal += direction > 0 ? 90.f : -90.f;
    }
    void turn(int by) override { go(-by); }                 // to the right is clockwise
    void stick(float x, float y) override { lean = {x, y}; }

    void feel(float dt) {
        const float* a = world_.motion.acceleration;
        const double now = world_.kit.now;
        felt.push_back({now, {a[0], a[1], a[2]}});
        while (felt.size() > 1 && felt.front().first < now - 0.1) felt.erase(felt.begin());
        if ((step += dt) < 1 / 30.f) return;                // the game's own pictures: its limits are made for them
        const float passed = std::min(step, 0.1f);
        step = 0;
        V3 mean;
        for (auto& f : felt) mean = mean + f.second;
        mean = mean * (1.f / (float)felt.size());
        const float whole = length(mean);
        if (whole < 0.1f) return;
        const float h = 0.70710678f;
        const V3 n{0, h, -h}, f{0, -h, -h};
        V3 p = mean + n * -dot(mean, n);
        const float d = dot(p, f);
        p = p + f * (std::fabs(d) - d);
        const float l = length(p);
        if (l < 0.05f) return;
        float now_ = std::acos(std::clamp(dot(p, f) / l, -1.f, 1.f)) * kDegrees;
        if (dot(n, cross(f, p)) < 0) now_ = -now_;
        // A knock is no turn.
        raw[0] = raw[1]; raw[1] = raw[2]; raw[2] = now_;
        const float diff = raw[2] - raw[1];
        if (shock && (now_ * shockSign <= 0 || (whole > 0.9f && whole < 1.1f))) shock = false;
        else if (!shock && std::fabs(diff / passed) > 250 && std::fabs(diff) > 20 && (whole <= 0.9f || whole >= 1.1f)) { shock = true; shockSign = now_ < 0 ? -1.f : 1.f; }
        angle = before;                                     // one behind, as in the game
        before = shock ? now_ / 20 : now_;
        const float limit = two_ ? 50.f : 55.f, zone = two_ ? 12.f : 20.f;
        const int direction = std::fabs(angle) <= limit - zone * (float)std::abs(last) ? 0 : angle < 0 ? -1 : 1;
        if (direction != last) { last = direction; if (direction) go(direction); }
        fill(angle / limit);
    }
    void fill(float part) {                                 // -1..1
        const float v = 0.125f - std::clamp(part, -1.f, 1.f) * 0.125f;
        for (int id : {1208, 1210}) if (auto& i = Kit::of(node_, id).image) i->amount = v;
    }
    void tick(float dt) override {
        if (!byHand()) feel(dt);
        else {
            Vec at;
            bool fresh = false, held = finger(area, at, &fresh);
            if (!held && std::hypot(lean.x, lean.y) > 0.5f) { at = lean; held = true; fresh = !wasHeld; }
            if (held) {
                if (fresh) first = at;
                const float a = between(angleOf(first), angleOf(at)), shown = std::clamp(a, -45.f, 45.f);
                circles.turn = rest + shown;
                const int direction = a < 0 ? -1 : 1;
                if (std::fabs(shown) >= 45 && direction != lastByHand) { lastByHand = direction; go(direction); }
                if (std::fabs(a) >= 135) { const float t = shown / kDegrees; first = {first.x * std::cos(t) - first.y * std::sin(t), first.x * std::sin(t) + first.y * std::cos(t)}; lastByHand = 0; }
            } else {
                lastByHand = 0;
                circles.turn += (rest - circles.turn) * std::min(1.f, dt * 10);
            }
            wasHeld = held;
            fill((circles.turn - rest) / 45);
        }
        turned += std::clamp(goal - turned, -900 * dt, 900 * dt);
        images.turn = turned;
        if ((wait -= dt) > 0) return;
        wait = 0.033f;
        if (!send) return;
        world_.link.input(GyroTurned, head().packed((uint32_t)send).data);
        send = 0;
    }
};

// --- the ball: thrown by moving the device ------------------------------------------------

struct BallControl : Control {
    Node& ball;
    struct Sample { double when; float angle; };
    std::vector<Sample> all;
    float wait = 0, average = 0, shown = 0.25f, away = 0;
    bool still = false;
    Vec lean;
    BallControl(World& w, Node& p, int k, int i, bool two, const Colour& c) : Control(w, p, k, i, two, c), ball(Kit::of(node_, 1231)) {
        // Without a feeling for movement a tap has to do.
        Node& area = Kit::of(node_, 1229);
        w.kit.hands(area).rank = -1;
        w.kit.hands(area).click = [this] { if (!world_.kit.device.moves()) throwIt(6); };
        area.handler = !w.kit.device.moves();
    }
    void throwIt(float speed) {
        world_.link.input(GyroSpeed, head().real(speed).data);
        all.clear();
        average = speed;
        shown = 1;
        away = 0.3f;
    }
    void press(bool down) override { if (down) throwIt(6); }
    void turn(int) override { throwIt(6); }
    void stick(float x, float y) override {
        const float now = std::hypot(x, y);
        if (now > 0.8f && std::hypot(lean.x, lean.y) < 0.8f && still) { throwIt(6); still = false; }
        if (now < 0.3f) still = true;
        lean = {x, y};
    }
    void tick(float dt) override {
        const double now = world_.kit.now;
        if (world_.kit.device.moves()) {
            const float* a = world_.motion.acceleration;
            const float l = std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
            if (l > 0.01f) all.push_back({now, std::acos(std::clamp(a[1] / l, -1.f, 1.f))});
            while (!all.empty() && all.front().when < now - 0.15) all.erase(all.begin());
            const double passed = all.empty() ? 0 : all.back().when - all.front().when;
            average = passed > 0.02 ? std::fabs(all.back().angle - all.front().angle) / (float)passed : 0;
        } else average = 0;
        away -= dt;
        if (away <= 0) shown += (std::clamp(-0.5f + 1.75f * std::min(1.f, average / 3), 0.25f, 1.f) - shown) * std::min(1.f, dt * 8);
        Kit::scale(ball, shown);
        if ((wait -= dt) > 0) return;
        wait = 0.067f;
        if (average > 3 && all.size() > 2 && all.back().when - all.front().when > 0.1) throwIt(average);
    }
};

std::unique_ptr<Control> Control::make(World& w, Node& parent, int kind, int index, bool two, const Colour& c) {
    switch (kind) {
        case Slide: return std::make_unique<SlideControl>(w, parent, kind, index, two, c);
        case Tap: return std::make_unique<TapControl>(w, parent, kind, index, two, c);
        case Spin: return std::make_unique<SpinControl>(w, parent, kind, index, two, c);
        case Gyro: case GyroToo: return std::make_unique<GyroControl>(w, parent, kind, index, two, c);
        case Ball: return std::make_unique<BallControl>(w, parent, kind, index, two, c);
        default: return nullptr;
    }
}

// --- all of them ----------------------------------------------------------------------------

Controls::Controls(World& w) : world_(w) {
    Kit& k = w.kit;
    k.handle("ClientControlManager.TogglePause", [this](const Json&, Node&, Node&) { pause(); });
    const auto holding = [&k](int id, std::function<void(bool)> f) {
        auto& h = k.hands(k[id]);
        h.down = [f](Vec) { f(true); };
        h.up = [f](Vec, bool) { f(false); };
        h.rank = -1;
        k[id].handler = true;
    };
    for (int id : {416, 423}) holding(id, [this](bool on) { faster(on); });
    holding(425, [this](bool on) { if (on) swap(); });
    for (int id : {418, 427}) holding(id, [this](bool on) { info(0, on); });
    holding(429, [this](bool on) { info(1, on); });
    for (int id : {420, 431}) k.hands(k[id]).rank = -1;
}

void Controls::clear() {
    Kit& k = world_.kit;
    std::vector<Node*> old;
    for (int parent : {407, 409, 411}) for (auto& n : k[parent].kids) if (n->id == 1184 || n->id == 1188 || n->id == 1196 || n->id == 1201 || n->id == 1228) old.push_back(n.get());
    all_.clear();
    for (Node* n : old) k.destroy(*n);
    index_.clear();
    if (swapped_) { std::swap(k[409].low[0], k[411].low[0]); std::swap(k[409].high[0], k[411].high[0]); }
    swapped_ = false;
}

void Controls::hide(bool on) {
    Kit& k = world_.kit;
    hidden_ = on;
    k.show(413, !on);
    for (int parent : {407, 409, 411}) for (auto& n : k[parent].kids) if (n->id == 1184 || n->id == 1188 || n->id == 1196 || n->id == 1201 || n->id == 1228) n->active = !on;
}

void Controls::start(const std::string& roles, bool master) {
    Kit& k = world_.kit;
    clear();
    master_ = master;
    std::vector<std::pair<int, int>> all;
    const Json list = Json::parse(roles);
    for (auto& r : list.items()) {
        const int kind = r["widgetType"].asInt();
        if (kind >= Control::Slide && kind <= Control::GyroToo && all.size() < 2) all.push_back({kind, r["controlIndex"].asInt()});
        else world_.kit.device.note("a control of the unknown kind " + std::to_string(kind));
    }
    const bool two = all.size() > 1;
    const Colour &c = world_.colour, &a = world_.add;
    const Colour other{std::clamp(c.r + a.r, 0.f, 1.f), std::clamp(c.g + a.g, 0.f, 1.f), std::clamp(c.b + a.b, 0.f, 1.f), 1};
    k.show(407, !two);
    k.show(409, two);
    k.show(411, two);
    for (int id : {407, 409}) if (auto& i = k[id].image) i->colour = c;
    if (auto& i = k[411].image) i->colour = other;
    for (size_t i = 0; i < all.size(); ++i) {
        all_.push_back(Control::make(world_, k[!two ? 407 : i ? 411 : 409], all[i].first, all[i].second, two, i ? other : c));
        index_.push_back(all[i].second);
    }
    k.show(414, !two);
    k.show(421, two);
    k.show(419, master);
    k.show(430, master);
    k[433].say(world_.name());
    hide(false);
}

Control* Controls::at(int side) {
    if (all_.empty()) return nullptr;
    if (all_.size() < 2) return all_[0].get();
    return all_[(size_t)((side ? 1 : 0) ^ (swapped_ ? 1 : 0))].get();
}

void Controls::swap() {
    if (all_.size() != 2) return;
    Kit& k = world_.kit;
    std::swap(k[409].low[0], k[411].low[0]);
    std::swap(k[409].high[0], k[411].high[0]);
    swapped_ = !swapped_;
}

void Controls::faster(bool on) { if (any()) world_.link.send(AllAtOnce, Writer().i32(1).u8(on).data); }

void Controls::info(int side, bool on) {
    if (index_.empty()) return;
    const size_t i = index_.size() < 2 ? 0 : (size_t)((side ? 1 : 0) ^ (swapped_ ? 1 : 0));
    world_.link.send(ShowPlayerIndicators, Writer().packed((uint32_t)index_[i]).u8(on).data);
}

void Controls::tick(float dt) { if (shown() && !hidden_) for (auto& c : all_) c->tick(dt); }

} // namespace melbits
