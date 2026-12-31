#include "virus.hpp"

namespace melbits {

static const V3 kEye{0, 0.55f, -22};
static constexpr float kView = 4.5f;
enum Step { Closed, Opening, Opened, Closing, Hurt };
static const std::vector<Colour> kGreen{{0.55f, 0.85f, 0.2f, 1}, {0.75f, 0.95f, 0.35f, 1}, {0.35f, 0.6f, 0.12f, 1}};

float Viruses::half(float z) const { return (z - kEye.z) * std::tan(kView / 2 / 57.29578f); }

Vec Viruses::seen(V3 p) const {
    const float h = half(p.z);
    return {world_.kit.wide() / world_.kit.high() / 2 + (p.x - kEye.x) / h / 2, 0.5f - (p.y - kEye.y) / h / 2};
}

// --- beginning and end ----------------------------------------------------------------

void Viruses::start(int kind) {
    Kit& k = world_.kit;
    off();
    kind_ = kind;
    const Json& all = world_.models.viruses();
    const Json& tree = all[kind == Shaken ? "accel" : kind == Hit ? "tap" : "voxel"];
    auto whole = world_.models.make(tree);
    if (Thing* v = whole->find("Virus")) v->on = true;
    if (kind == Shaken) {
        figure_ = std::make_unique<Figure>(world_.models, k.stage.painter, "virus");
        figure_->top = std::move(whole);
        figure_->model = figure_->top->find("virus_1_screen");
        if (figure_->model && k.lies()) figure_->model->now.place = {0, -0.033f, -8};
        figure_->play(all["moves"]["virus_1_app"]["idle"].asInt(-1), 0);
    } else if (kind == Hit) {
        for (int i = 0; i < 3; ++i) {
            Eyes& e = eyes_[i];
            e = Eyes();
            e.figure = std::make_unique<Figure>(world_.models, k.stage.painter, "virus" + std::to_string(i));
            e.figure->top = world_.models.make(tree);
            if (Thing* v = e.figure->top->find("Virus")) {
                v->on = true;
                for (int q = 0; q < 3; ++q) if (Thing* t = v->find("virus_3_screen" + std::to_string(q + 1))) { t->on = q == i; if (q == i) e.figure->model = t->find("Model"); }
            }
            enter(e, Closed);
            hide(e);
            e.wait = 0.5f * (float)i + 0.01f * (float)i + 0.5f * k.chance();
        }
    } else {
        figure_ = std::make_unique<Figure>(world_.models, k.stage.painter, "snot");
        figure_->top = std::move(whole);
        if (Thing* v = figure_->top->find("voxel_snot")) {
            figure_->model = v;
            if (k.lies()) { v->now.place = {-0.6f, -0.07f, -0.4f}; v->now.turn = {0, 0, 0.70710678f, 0.70710678f}; v->now.scale = {0.18f, 0.18f, 0.5f}; }
            else { v->now.place = {-0.35f, 0.9f, -0.4f}; v->now.turn = {}; v->now.scale = {0.1f, 0.1f, 0.5f}; }
            const int snot = all["snot"].asInt(-1);
            for (auto& c : v->kids) if (c->name.rfind("voxel", 0) == 0) { c->mesh = world_.models.cube(); c->materials.assign(1, snot); cubes_.push_back(c.get()); }
        }
        figure_->tick(0);
    }
    controls_.hide(true);
    glitch_ = 0.5f;
    k.vibrate(500);
    k.sound("app_glitch");
    k.sound("app_virus_background", true);
    aim_ = {0.5f, 0.5f};
}

void Viruses::end() {
    kind_ = None;
    closing_ = false;
    figure_.reset();
    for (auto& e : eyes_) e.figure.reset();
    cubes_.clear();
    sparks_.clear();
    old_.clear();
    strength_ = sent_ = last_ = stir_ = 0;
    shaken_ = false;
    move_ = {};
    down_ = handy_ = false;
    controls_.hide(false);
}

void Viruses::off() {
    if (kind_ == None) return;
    world_.kit.forget(this);
    world_.kit.hush("app_virus_background");
    end();
}

void Viruses::stop() {
    if (kind_ == None || closing_) return;
    Kit& k = world_.kit;
    k.hush("app_virus_background");
    if (kind_ != Snot) k.sound("app_virus_out");
    world_.link.send(FinishVirus, Writer().packed(world_.id).u8(0).data);
    if (kind_ != Snot) return end();
    closing_ = true;
    k.later(this, 0.3f, [this] {
        for (Thing* c : cubes_) if (c->on) { if (world_.kit.chance(0, 3) == 0) burst(seen(c->world({}))); c->on = false; }
        for (const char* s : {"snot_broken", "snot_broken2", "snot_broken3", "snot_broken4", "snot_broken5", "snot_broken6"}) world_.kit.sound(s);
        world_.kit.later(this, 0.5f, [this] { end(); });
    });
}

void Viruses::burst(Vec at) { sparks_.burst(at, 5, 0.011f, 0.35f, kGreen); }

// --- the three with eyes ----------------------------------------------------------------

void Viruses::enter(Eyes& e, int step) {
    static const char* names[] = {"closedEyes", "openEyes", "openedEyes", "closeEyes", "hitEyes"};
    e.step = step;
    e.figure->play(world_.models.viruses()["moves"]["virus_3_app"][names[step]].asInt(-1), step == Hurt ? 0.05f : 0);
}

void Viruses::hide(Eyes& e) {
    int n;
    do n = world_.kit.chance(0, 9); while (n == eyes_[0].place || n == eyes_[1].place || n == eyes_[2].place);
    e.place = n;
    Thing* all = e.figure->top->find(world_.kit.lies() ? "RandPositionsLandScape" : "RandPositionsPortrait");
    if (all && n < (int)all->kids.size() && e.figure->model) e.figure->model->now.place = all->kids[(size_t)n]->now.place;
}

void Viruses::hit(Eyes& e) {
    if (e.safe > 0 || (e.step != Opening && e.step != Opened)) return;
    e.safe = 0.5f;
    enter(e, Hurt);
    world_.kit.sound("ouch_virus_3");
    world_.kit.vibrate(10);
    damage(VirusTapAdd1, 1);
}

void Viruses::hitAt(Vec at, bool fresh) {
    if (!fresh) return;
    Eyes* best = nullptr;
    float least = 1e9f;
    for (auto& e : eyes_) if (e.figure && e.figure->model) {
        const V3 p = e.figure->model->now.place;
        const Vec s = seen({p.x, p.y + 0.12f, p.z});
        const float d = std::hypot(s.x - at.x, s.y - at.y), r = std::max(0.33f / half(p.z) / 2, 0.05f);
        if (d < r && p.z < least) { least = p.z; best = &e; }
    }
    if (best) hit(*best);
}

// --- the snot -------------------------------------------------------------------------------

bool Viruses::wipe(Vec at) {
    if (closing_) return false;
    Thing* best = nullptr;
    float least = 1e9f;
    for (Thing* c : cubes_) if (c->on) {
        const V3 p = c->world({});
        const Vec s = seen(p);
        const float r = 0.5f * (world_.kit.lies() ? 0.18f : 0.1f) / half(p.z) / 2 * 1.05f;
        if (std::fabs(s.x - at.x) <= r && std::fabs(s.y - at.y) <= r) { const float d = std::hypot(s.x - at.x, s.y - at.y); if (d < least) { least = d; best = c; } }
    }
    if (!best) return false;
    best->on = false;
    figure_->dressed();
    damage(VirusVoxelAdd, 1);
    if (snap_ <= 0) {
        const int n = world_.kit.chance(1, 6);
        world_.kit.sound(n == 1 ? "snot_broken" : "snot_broken" + std::to_string(n));
        snap_ = 0.2f;
    }
    world_.kit.vibrate(5);
    burst(at);
    return true;
}

// --- all of them ----------------------------------------------------------------------------------

void Viruses::stick(float x, float y) {
    if (std::hypot(x - lean_.x, y - lean_.y) > 0.5f) { stir_ = 0.25f; lean_ = {x, y}; }
    handy_ = handy_ || std::hypot(x, y) > 0.3f;
    move_ = {x, y};
}

void Viruses::press(bool down) {
    down_ = down;
    if (!down) return;
    if (kind_ == Shaken) stir_ = 0.2f;
    if (kind_ != Hit) { handy_ = true; return; }
    if (handy_) { hitAt({aim_.x * world_.kit.wide() / world_.kit.high(), aim_.y}, true); return; }
    // Without a hand the button takes the first one that looks.
    for (auto& e : eyes_) if (e.figure && e.safe <= 0 && (e.step == Opened || e.step == Opening)) { hit(e); return; }
}

void Viruses::tick(float dt) {
    if (kind_ == None) return;
    Kit& k = world_.kit;
    glitch_ -= dt;
    ouch_ -= dt;
    snap_ -= dt;
    stir_ -= dt;
    sparks_.tick(dt);
    aim_ = {std::clamp(aim_.x + move_.x * dt * 0.9f * k.high() / k.wide(), 0.02f, 0.98f), std::clamp(aim_.y - move_.y * dt * 0.9f, 0.02f, 0.98f)};

    if (kind_ == Shaken) {
        if (world_.shaking || stir_ > 0) strength_ += dt;
        if ((sent_ -= dt) <= 0) {
            sent_ = 0.05f;
            if (strength_ > last_) {
                if (figure_ && figure_->model && !shaken_) figure_->play(world_.models.viruses()["moves"]["virus_1_app"]["virus_1_screen_shake"].asInt(-1), 0.1f);
                shaken_ = true;
                if (ouch_ <= 0) { ouch_ = 0.6f; k.sound("ouch_virus_1"); }
                damage(VirusAccelAdd, strength_);
                strength_ = 0;
            } else if (shaken_ && figure_ && figure_->part() >= 1) {
                figure_->play(world_.models.viruses()["moves"]["virus_1_app"]["idle"].asInt(-1), 0.15f);
                shaken_ = false;
            }
        }
        if (figure_) figure_->tick(dt);
        return;
    }

    // Fingers, and the hand of a console.
    const float h = k.high();
    std::map<int, Vec> now;
    for (auto& f : k.fingers) now[f.first] = {f.second.at.x / h, f.second.at.y / h};
    if (down_ && kind_ == Snot) now[-1] = {aim_.x * k.wide() / h, aim_.y};
    for (auto& f : now) {
        auto old = old_.find(f.first);
        if (kind_ == Hit) { hitAt(f.second, old == old_.end()); continue; }
        // Everything between the last place and this one.
        const Vec from = old == old_.end() ? f.second : old->second;
        const float way = std::hypot(f.second.x - from.x, f.second.y - from.y);
        const int steps = std::min(40, 1 + (int)(way / 0.02f));
        for (int i = 1; i <= steps; ++i) { const float t = (float)i / (float)steps; wipe({from.x + (f.second.x - from.x) * t, from.y + (f.second.y - from.y) * t}); }
    }
    old_ = std::move(now);

    if (kind_ == Hit) for (auto& e : eyes_) if (e.figure) {
        e.wait = std::max(0.f, e.wait - dt);
        e.safe -= dt;
        e.figure->tick(e.step == Opening ? dt * 2 : dt);
        if (e.step == Closed) { if (e.wait <= 0) enter(e, Opening); }
        else if (e.figure->part() >= 1) {
            if (e.step == Opening) enter(e, Opened);
            else if (e.step == Opened || e.step == Hurt) enter(e, Closing);
            else { enter(e, Closed); hide(e); }
        }
    }
}

void Viruses::draw() {
    if (kind_ == None) return;
    Kit& k = world_.kit;
    auto& p = k.stage.painter;
    const float w = k.wide(), h = k.high();
    const Rect all{0, 0, w, h};
    const Eye eye{kEye, {}, kView};
    if (kind_ == Hit) p.fill(k.base(), all, 0xFF000000u);
    if (kind_ == Hit) {
        const Lamp lamp{{1, 0.929f, 0.875f}, {}};
        Eyes* order[3] = {&eyes_[0], &eyes_[1], &eyes_[2]};
        std::sort(order, order + 3, [](const Eyes* a, const Eyes* b) { const auto z = [](const Eyes* e) { return e->figure && e->figure->model ? e->figure->model->now.place.z : 0; }; return z(a) > z(b); });
        for (Eyes* e : order) if (e->figure) { e->figure->base = k.base(); e->figure->draw(eye, lamp, all); }
    } else if (figure_) {
        figure_->base = k.base();
        const Lamp lamp = kind_ == Shaken ? Lamp{V3{1, 0.929f, 0.875f} * 1.2f, {}} : Lamp{V3{0.825f, 0.934f, 0.714f} * 0.25f, {0.408f, -0.235f, 0.109f, 0.875f}};
        figure_->draw(eye, lamp, all);
    }
    sparks_.draw();
    if (handy_ && kind_ != Shaken) {
        const float r = h * (down_ ? 0.02f : 0.03f);
        k.stage.ring(k.base(), aim_.x * w, aim_.y * h, r * 1.25f, r * 0.45f, 0x90000000u);
        k.stage.ring(k.base(), aim_.x * w, aim_.y * h, r * 1.15f, r * 0.25f, 0xFFFFFFFFu);
    }
    if (glitch_ > 0) for (int i = 0; i < 14; ++i) {
        const float y = k.chance() * h, high = (0.004f + 0.05f * k.chance() * k.chance()) * h, x = (k.chance() - 0.5f) * w * 0.6f;
        static const uint32_t colours[] = {0x90FFFF00u, 0x90FF00FFu, 0x9000FFFFu, 0xA0000000u, 0x80FFFFFFu};
        p.fill(k.base(), {std::max(0.f, x), y, std::min(w, w + x) - std::max(0.f, x), high}, colours[k.chance(0, 4)]);
    }
}

} // namespace melbits
