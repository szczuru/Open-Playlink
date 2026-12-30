// The sequel's own screens and effects.
#include "timeline.hpp"
#include "ui_parts.hpp"

namespace kip {
using rules::kUnit;

static const Colour kWhite{1, 1, 1, 1}, kInk{0.13f, 0.1f, 0.2f, 1};
static const Rect kScreen{0, 0, 1920, 1080};
static constexpr float kForever = 1e3f;

static float chance() { return rand() / (float)RAND_MAX; }
static float between(float a, float b) { return a + (b - a) * chance(); }
static Affine onScreen(float x, float y, float turn = 0, float k = 1) {     // units from the middle, degrees counterclockwise
    const float c = std::cos(turn / 57.29578f) * k * kUnit, s = std::sin(turn / 57.29578f) * k * kUnit;
    return {c, -s, -s, -c, 960 + x * kUnit, 540 - y * kUnit};
}

// --- colours and animations -------------------------------------------------

// 1 plain, 2 first and 3 second colour of the background, 4 and 5 the same darker, 6 highlight, 7 place of a power play
Colour Ui::room(int kind) const {
    static const int order[8] = {0, 0, 1, 2, 4, 5, 3, 6};
    const Palette* p = stage_.palette(client_.state().screen == Screen::Initial ? 1 : client_.state().room);
    if (!p) p = stage_.palette(1);
    return p ? (*p)[order[kind & 7]] : Colour{0.55f, 0.19f, 0.29f, 1};
}

void Ui::play(Node& n, const char* screen, const char* path, float t) {
    if (const Timeline* l = stage_.timeline(screen, path)) l->play(n, std::min(t, l->length), assets_);
}

static void recolour(Node& n, const std::function<Colour(int)>& room) {
    if (n.palette) {
        Colour c = room(n.palette);
        if (n.keepAlpha) c.a = n.colour.a;
        n.tint(c);
    }
    for (auto& k : n.children) recolour(*k, room);
}

void Ui::enter(Node& n, const std::string& name) {
    recolour(n, [this](int k) { return room(k); });
    static const char* const later[] = {"popup", "lost", "fact", "pause", "options", "status", "topbar", "back", "help", "ip", "ps4", "hint", "before",
                                        "locks", "bug", "zip", "disco", "floor"};
    const bool own = std::none_of(std::begin(later), std::end(later), [&](const char* k) { return name == k; });
    const float t = own && !languageMenu_ ? seen() : kForever;
    for (const char* path : {"Transition_Intro_Vanilla/introSequence/Timeline", "Transition_Intro_Vanilla/IntroSequence/Timeline",
                             "Transition_Intro_vanilla/introSequence/Timeline", "InTransition/Timeline", "IntroTransition/Timeline", "Transitions/In"})
        play(n, name.c_str(), path, t);
}

// The background: rings that run inwards. New colours spread from the middle within half a second.
void Ui::drawRings(ICanvas& c) {
    const auto& s = client_.state();
    Ring want{room(2), room(3)};
    const Challenge* q = s.screen == Screen::Ordering ? &s.ordering : s.screen == Screen::MissingLetter ? (const Challenge*)&s.letters
        : s.screen == Screen::OddOneOut ? (const Challenge*)&s.odd : s.screen == Screen::Matching ? (const Challenge*)&s.matching : nullptr;
    if (q && q->blockedUntil > 0)
        want = q->lastCorrect ? Ring{{0.537f, 0.98f, 0.643f, 1}, {0.459f, 0.922f, 0.569f, 1}} : Ring{{0.8f, 0.357f, 0.439f, 1}, {0.694f, 0.247f, 0.329f, 1}};
    auto same = [](const Ring& x, const Ring& y) { return std::fabs(x.a.r - y.a.r) + std::fabs(x.a.g - y.a.g) + std::fabs(x.b.b - y.b.b) + std::fabs(x.b.r - y.b.r) < 1e-3f; };
    if (!same(want, ringNow_)) { ringOld_ = ringSince_ < 0 ? want : ringNow_; ringNow_ = want; ringSince_ = now_; }
    Widget w;
    w.kind = Widget::Texture;
    w.w = w.h = 2048;
    w.material.kind = Material::Rays;
    w.material.curve = 8 * 3.14159265f;
    w.phase = -(float)std::fmod(now_ * 0.04, 1.0);
    const float grown = (float)(now_ - ringSince_) / 0.5f;
    auto draw = [&](const Ring& r, float outer) { w.material.a = r.a; w.material.b = r.b; w.outer = outer; c.widget(w, onScreen(0, 0), kWhite); };
    if (grown < 1) draw(ringOld_, 2);
    if (grown > 0.01f) draw(ringNow_, grown < 1 ? grown * 1.2f : 2);
}

// --- things that move by themselves -----------------------------------------

struct Scatter { float spin, speed, x, y, angle; };
static const Scatter kScatter[5] = {{50, 80, 130, 150, 20}, {60, 100, 200, 190, 40}, {60, 115, 250, 220, 80}, {70, 130, 300, 250, 100}, {70, 140, 330, 270, 120}};
static const Colour kFloor[8] = {{.8471f, .1569f, .2549f, 1}, {.2558f, .8897f, .2421f, 1}, {.2784f, .4353f, 1, 1}, {.8549f, .2784f, 0, 1},
                                 {1, .2353f, .7539f, 1}, {.6745f, .5608f, .0863f, 1}, {.1373f, .8549f, .9255f, 1}, {.3608f, .0902f, 1, 1}};
static const Colour kInks[8] = {{.9451f, .4314f, .702f, .9f}, {.6824f, .9922f, .6902f, .9f}, {.7294f, .9373f, .9961f, .9f}, {1, .6314f, .2196f, .9f},
                                {.9569f, .5882f, .9882f, .9f}, {.9961f, .9882f, .4314f, .9f}, {.5255f, 1, .9961f, .9f}, {.7725f, .3529f, .9843f, .9f}};
static const std::vector<int> kShades[5] = {{0, 1, 4, 5, 6}, {0, 1, 2, 5}, {4, 5, 6}, {0, 3, 5}, {1, 6}};
static const float kRest[5] = {.75f, .75f, .4f, .4f, .25f}, kChange[5] = {.3f, .3f, .2f, .2f, .1f};
static const int kStars[5] = {2, 5, 7, 11, 15};

static int shade(int level) { const auto& v = kShades[level - 1]; return v[rand() % v.size()]; }

static void wander(float& x, float& y, float& tx, float& ty, float& turn, float& spin, const Scatter& k, float dt, bool fresh) {
    const float dx = tx - x, dy = ty - y, far = std::hypot(dx, dy), step = k.speed * dt;
    if (fresh || far <= step) {
        x = tx; y = ty;
        tx = between(-k.x / 2, k.x / 2);
        ty = between(-k.y / 2, k.y / 2);
        // Back towards upright once it is turned too far.
        spin = turn >= 0 ? (turn > k.angle ? between(-k.spin, 0) : between(-k.spin, k.spin)) : (turn < -k.angle ? between(0, k.spin) : between(-k.spin, k.spin));
    } else { x += dx / far * step; y += dy / far * step; }
    turn = std::clamp(turn + spin * dt, -k.angle, k.angle);
}

static constexpr float kStripSpeed = 5, kStripPull = 5;

int Ui::frontFace(bool thrown) const {
    float at = -prism_ / 72;
    int face = (int)std::lround(at);
    if (thrown && std::fabs(prismThrown_) >= 25) {      // a push takes it to the next side sooner
        const float past = at - face, way = prismThrown_ > 0 ? -1.f : 1.f;
        if (past * way * 72 > 72 - 36 * 1.55f) face += (int)way;
    }
    return ((face % 5) + 5) % 5;
}

void Ui::updateDecades(float dt) {
    const auto& s = client_.state();
    const auto& q = s.trivia;
    if (seen() <= 0) {
        for (auto& d : drift_) d.clear();
        for (auto& d : tiles_) d.clear();
        for (auto& d : inks_) d.clear();
        sparks_.clear();
        prism_ = prismSpeed_ = 0;
        prismSnap_ = -1;
        strip_.clear();
    }
    if (s.screen == Screen::Ordering) {
        bool held = false;
        for (auto& f : fingers_) if (f.second.kind == OrderWord && s.ordering.dragging) {
            held = true;
            const std::pair<float, float> at{(f.second.x - 960) / kUnit, (540 - f.second.y) / kUnit};
            if (!stripHeld_) { strip_.clear(); stripEaten_ = 0; stripSpeed_ = kStripSpeed; }
            if (strip_.empty() || std::hypot(at.first - strip_.back().first, at.second - strip_.back().second) >= 12.5f) strip_.push_back(at);
            stripFromStart_ = false;
        }
        stripHeld_ = held;
        if (!held && !strip_.empty()) {     // it draws back into its end, after a right answer into its beginning
            stripFromStart_ = s.ordering.blockedUntil > 0 && s.ordering.lastCorrect;
            stripSpeed_ += dt * kStripPull;
            stripEaten_ += 2 * stripSpeed_ * dt;
            if (stripEaten_ >= 2 * strip_.size()) strip_.clear();
        }
    }
    if (s.screen == Screen::Trivia && !s.paused && !s.sent) {
        for (int i = 0; i < 4; ++i) {
            if (q.scatter && i < (int)q.consumed.size() && !q.consumed[i])
                for (auto& d : drift_[i]) wander(d.x, d.y, d.tx, d.ty, d.turn, d.spin, kScatter[q.scatter - 1], dt, false);
            if (!q.disco) continue;
            if (tiles_[i].empty()) for (int k = 0; k < 15; ++k) tiles_[i].push_back({shade(q.disco), 0, 0, false});
            for (auto* set : {&tiles_[i], &inks_[i]})
                for (auto& t : *set) {
                    t.t += dt;
                    if (!t.changing && t.t >= kRest[q.disco - 1]) { t.changing = true; t.next = shade(q.disco); t.t = 0; }
                    else if (t.changing && t.t >= kChange[q.disco - 1]) { t.changing = false; t.now = t.next; t.t = 0; }
                }
        }
        if (q.disco) {
            lightTurn_ += dt;
            auto send = [](Spark& p) {
                const float a = between(0, 6.2831853f), v = between(300, 600);
                p.dx = std::cos(a) * v; p.dy = std::sin(a) * v;
                p.spin = between(30, 60) * (chance() < 0.5f ? -1 : 1);
            };
            while ((int)sparks_.size() < kStars[q.disco - 1]) { Spark p{between(-1000, 1000), between(-560, 560), 0, 0, between(0, 360), 0}; send(p); sparks_.push_back(p); }
            for (auto& p : sparks_) {
                p.x += p.dx * dt; p.y += p.dy * dt; p.turn += p.spin * dt;
                if (std::fabs(p.x) > 1020) { p.dx = p.x > 0 ? -std::fabs(p.dx) : std::fabs(p.dx); }
                if (std::fabs(p.y) > 570) { p.dy = p.y > 0 ? -std::fabs(p.dy) : std::fabs(p.dy); }
            }
        }
    }
    if (s.screen == Screen::Matching && !pressed(Prism, 0)) {
        if (std::fabs(prismSpeed_) > 90) {
            prism_ += prismSpeed_ * dt;
            prismSpeed_ *= std::pow(0.69f, dt / 0.02f);
            prismSnap_ = -1;
        } else {
            if (prismSnap_ < 0) {       // the shortest way to the side it stops at
                prismSnap_ = 0;
                prismSpeed_ = 0;
                prismFrom_ = prism_;
                prismTo_ = -72.f * frontFace(true);
                prismTo_ += 360 * std::round((prism_ - prismTo_) / 360);
                prismThrown_ = 0;
            }
            prismSnap_ = std::min(prismSnap_ + dt, 0.2f);
            const float k = prismSnap_ / 0.2f;
            prism_ = prismFrom_ + (prismTo_ - prismFrom_) * k * k * (3 - 2 * k);
        }
    }
}

// --- power plays on the answers ---------------------------------------------

// The text of an answer whose letters wander about or change their colours.
void Ui::drawLetters(ICanvas& c, int answer, const Widget& label, const Affine& m, Colour ink, bool coloured) {
    const auto& q = client_.state().trivia;
    if (!q.scatter && !q.disco) { c.widget(label, m, ink); return; }
    const auto all = c.letters(label);
    auto& drift = drift_[answer];
    auto& inks = inks_[answer];
    while (q.scatter && drift.size() < all.size()) {
        Drift d{};
        wander(d.x, d.y, d.tx, d.ty, d.turn, d.spin, kScatter[q.scatter - 1], 0, true);
        d.x = d.tx; d.y = d.ty;
        wander(d.x, d.y, d.tx, d.ty, d.turn, d.spin, kScatter[q.scatter - 1], 0, true);
        drift.push_back(d);
    }
    while (q.disco && inks.size() < all.size()) inks.push_back({shade(q.disco), 0, 0, false});
    Widget one = label;
    one.w = one.h = label.size * 2.f;
    one.overflow = 2;
    one.pivot = 4;
    one.align = 2;
    one.lines = 1;
    for (size_t i = 0; i < all.size(); ++i) {
        const auto& l = all[i];
        one.text = l.text;
        one.size = l.size;
        float x = l.x, y = l.y, turn = 0;
        if (q.scatter) {
            // They stay on their button.
            x = std::clamp(x + drift[i].x, -400.f, 400.f);
            y = std::clamp(y + drift[i].y, -150.f, 150.f);
            turn = std::round(drift[i].turn) / 57.29578f;
        }
        Colour tint = ink;
        if (q.disco && coloured) {
            const Shine& k = inks[i];
            tint = k.changing ? mix(kInks[k.now], kInks[k.next], std::min(1.f, k.t / kChange[q.disco - 1])) : kInks[k.now];
        }
        c.widget(one, m.then({std::cos(turn), std::sin(turn), -std::sin(turn), std::cos(turn), x, y}), tint);
    }
}

void Ui::drawFloor(ICanvas& c) {
    const auto& q = client_.state().trivia;
    if (!q.disco) return;
    for (int i = 0; i < (int)q.answers.size() && i < 4; ++i) {
        if (q.hidden[i]) continue;
        const Rect r = answerRect(i);
        const float x = (r.x + r.w / 2 - 960) / kUnit, y = (540 - r.y - r.h / 2) / kUnit;
        Node& n = scene("floor");
        n.panel = true;
        n.place(x, y);
        n.at("BorderShadow").place(0, 0).look.h -= 242;
        n.at("Floor").place(0, 0);
        for (const char* k : {"BlackOverlay", "BorderGlow"}) n.at(k).look.h -= 178;
        n.at("Background").place(0, 0);
        n.at("BorderGlow").tint(kFloor[tiles_[i].empty() ? 0 : tiles_[i][7].now]).fade(0.6f);
        Node& model = n.at("TileTemplate");
        for (int k = 0; k < 15 && k < (int)tiles_[i].size(); ++k) {
            const Shine& t = tiles_[i][k];
            const Colour tint = t.changing ? mix(kFloor[t.now], kFloor[t.next], std::min(1.f, t.t / kChange[q.disco - 1])) : kFloor[t.now];
            Node& tile = model.copyTo(n.at("Floor"));
            tile.place((k % 5 - 2) * 160.f, (1 - k / 5) * 104.f).tint(tint);
            tile.look.w = 180;
            tile.look.h = 122;
            tile.at("GlowSprite").tint(tint).fade(0.35f).look.h = 170;
            tile.at("FaintMiddleGlow").look.h = 90;
        }
        model.show(false);
    }
    flush(c);
}

// Two halves of cloth that the slider pulls apart: a grid whose columns fold back behind it.
void Ui::drawZips(ICanvas& c) {
    const auto& q = client_.state().trivia;
    static const char* const names[8] = {"Right", "Down", "Up", "Left", "UpRight", "DownRight", "UpLeft", "DownLeft"};
    static const std::vector<float> fold = {0, 0, 0, 0, .25f, 0, 0, 4.5261f, .3f, .5f, 0, 0, 1, .5f, 0, 0},
        lift = {0, .5f, 0, 0, .25f, .5f, 0, -2.7082f, .3f, .1f, 0, 0, 1, .1f, 0, 0}, near = {0, 0, 2, 2, 1, 1, 0, 0},
        give = {0, .9f, 0, 0, .1704f, .9651f, 0, 0, .3709f, .8642f, -.0095f, -.0095f, .6252f, .9732f, .0072f, .0072f, .7687f, .8793f, -.0465f, -.0465f, 1, 1, 0, 0};
    constexpr int kAcross = 16, kUp = 6;
    for (int i = 0; i < (int)q.zips.size() && i < 4; ++i) {
        const Zip& z = q.zips[i];
        if (z.open || q.hidden[i]) continue;
        const Rect r = answerRect(i);
        const bool upright = z.direction == 1 || z.direction == 2;
        const float mx = (r.x + r.w / 2 - 960) / kUnit, my = (540 - r.y - r.h / 2) / kUnit, wide = 970, tall = r.h / kUnit + 116;
        const float length = upright ? tall : wide, half = upright ? wide / 2 + 20 : tall / 2 + 20, fixed = 129;
        const float fixedV = upright ? 129 / 485.f : 129 / 296.f;
        float ax, ay;
        rules::zipAcross(z.direction, ax, ay);
        const float ux = upright ? 0 : ax > 0 ? 1.f : -1.f, uy = upright ? (ay > 0 ? 1.f : -1.f) : 0;
        const float head = (z.share * 2 - 1) * (upright ? std::fabs(ay) : std::fabs(ax)) + length / 2;
        for (int side = 0; side < 2; ++side) {
            const char* picture = upright ? (side ? "tex/zip_right.png" : "tex/zip_left.png") : side ? "tex/zip_bottom.png" : "tex/zip_top.png";
            const float vx = upright ? (side ? 1.f : -1.f) : 0, vy = upright ? 0 : side ? -1.f : 1.f;
            std::vector<ICanvas::Corner> grid((kAcross + 1) * (kUp + 1)), out;
            bool shut[kAcross + 1];
            for (int k = 0; k <= kAcross; ++k) {
                const float at = length * k / kAcross, d = head - at, m = d >= 0 ? curveAt(near, std::min(1.f, d / 400)) : 0, g = curveAt(give, k / (kAcross + 1.f));
                shut[k] = m <= 0;
                for (int j = 0; j <= kUp; ++j) {
                    float v = j <= 1 ? fixed * j : fixed + (half - fixed) * (j - 1) / (kUp - 1);
                    const float share = j / (kUp + 1.f), texture = v <= fixed ? v / fixed * fixedV : fixedV + (v - fixed) / (half - fixed) * (1 - fixedV);
                    v += m * g * ((half - v) * curveAt(fold, share) + half * curveAt(lift, share));
                    v = std::min(v, half);
                    const float x = mx + ux * (at - length / 2) + vx * (v - 23), y = my + uy * (at - length / 2) + vy * (v - 23);
                    grid[k * (kUp + 1) + j] = {960 + x * kUnit, 540 - y * kUnit, at / length, side ? texture : 1 - texture};
                }
            }
            auto cell = [&](int k0, int k1, int j0, int j1) {
                const auto &a = grid[k0 * (kUp + 1) + j0], &b = grid[k1 * (kUp + 1) + j0], &e = grid[k1 * (kUp + 1) + j1], &f = grid[k0 * (kUp + 1) + j1];
                for (const auto& p : {a, b, e, a, e, f}) out.push_back(p);
            };
            for (int k = 0; k < kAcross;) {
                int last = k + 1;
                if (shut[k] && shut[last]) {        // flat as far as it is closed
                    while (last < kAcross && shut[last + 1]) ++last;
                    cell(k, last, 0, 1);
                    cell(k, last, 1, kUp);
                } else for (int j = 0; j < kUp; ++j) cell(k, last, j, j + 1);
                k = last;
            }
            if (!c.triangles(picture, out.data(), (int)out.size())) {
                const float x = mx * kUnit + 960, y = 540 - my * kUnit;
                c.round({x - (upright && side ? 0 : r.w / 2), y - (!upright && !side ? r.h / 2 : upright ? r.h / 2 : 0), upright ? r.w / 2 : r.w, upright ? r.h : r.h / 2}, 12, {0.16f, 0.42f, 0.7f, 1});
            }
        }
        const float hx = mx + ax * (z.share * 2 - 1), hy = my + ay * (z.share * 2 - 1);
        const float reach = 170 * kUnit;
        if (stage_.ready()) {
            Node& n = scene("zip");
            n.panel = true;
            n.place(0, 0);
            Node& all = n.at("zipVisuals");
            for (auto& k : all.children) k->show(k->name == names[z.direction]);
            Node& one = all.at(names[z.direction]);
            one.at("ZipBG").show(false);
            for (auto& k : one.children)
                if (k->name != "ZipBG") {
                    k->place(hx, hy);
                    if (!z.held) play(n, "zip", (std::string(names[z.direction]) + "/" + k->name + "/base/handle/Excitetimeline").c_str(), (float)std::fmod(seen(), 3.2));
                    k->at("glow").fade(z.held ? 0.8f : 0.25f);
                }
        } else c.round({960 + hx * kUnit - 60, 540 - hy * kUnit - 60, 120, 120}, 60, {0.95f, 0.75f, 0.25f, 1});
        region({960 + hx * kUnit - reach, 540 - hy * kUnit - reach, 2 * reach, 2 * reach}, ZipHead, i);
    }
    flush(c);
}

void Ui::drawLocks(ICanvas& c) {
    const auto& s = client_.state();
    const auto& q = s.trivia;
    if (q.locks.empty()) return;
    const float now = s.clock.elapsed, gone = q.unlockedAt < 0 ? -1 : now - q.unlockedAt;
    if (gone > 0.65f) return;
    if (q.locked()) region(kScreen, Shield);
    if (!stage_.ready()) {
        c.round(kScreen, 0, {0, 0, 0, 0.6f});
        for (int i = 0; i < (int)q.locks.size(); ++i) {
            if (q.locks[i].opened >= 0) continue;
            const Rect r{140 + (i % 4) * 440.f, 260 + (i / 4) * 380.f, 260, 300};
            c.round(r, 30, {0.95f, 0.75f, 0.25f, 1});
            c.round({r.x + 105, r.y + 110, 50, 90}, 25, kInk);
            region(r, LockTouch, i);
        }
        return;
    }
    Node& n = scene("locks");
    Node& model = n.at("padlock template").show(false);
    std::vector<std::pair<Node*, int>> shown;
    float last[8];
    bool used[8] = {}, shut[8] = {};
    std::fill(std::begin(last), std::end(last), 0.f);
    for (auto& l : q.locks) { used[l.chain] = true; shut[l.chain] |= l.opened < 0; last[l.chain] = std::max(last[l.chain], l.opened); }
    char name[32];
    for (int k = 1; k <= 7; ++k) {
        snprintf(name, sizeof name, "frontChain %d", k);
        Node& chain = n.at(name).show(used[k]);
        for (auto& p : chain.children) if (p->name.find("spawnPoint") == 0) p->show(false);
        if (used[k] && !shut[k]) {
            snprintf(name, sizeof name, "frontChain %d/outTimeline", k);
            if (now - last[k] < 0.55f) play(n, "locks", name, now - last[k]); else chain.show(false);
        }
    }
    for (int i = 0; i < (int)q.locks.size(); ++i) {
        const Lock& l = q.locks[i];
        snprintf(name, sizeof name, "frontChain %d/spawnPoint%d", l.chain, l.point);
        Node& point = n.at(name);
        point.show();
        point.at("overlay").show(l.opened < 0);
        const float since = l.opened < 0 ? -1 : now - l.opened;
        if (since > 0.5f) continue;
        Node& lock = model.copyTo(point.at("SpawnPoint"));
        if (since >= 0) play(lock, "locks", "padlock template/BustTimeline", since);
        else {
            play(lock, "locks", "padlock template/ExciteTimeline", (float)std::fmod(seen() + i * 0.7, 3.0));
            shown.push_back({&lock, i});
        }
    }
    if (gone >= 0) play(n, "locks", "HotspotGlobalVisual P12/outTimeline", gone);
    for (auto& k : shown) region(k.first->rect(), LockTouch, k.second);
    flush(c);
}

void Ui::drawBug(ICanvas& c) {
    const auto& s = client_.state();
    const auto& b = s.trivia.bug;
    if (!b.steps) return;
    const float now = s.clock.elapsed, since = now - b.pressedAt;
    const bool dead = !s.trivia.bugged();
    if (dead && since > 0.5f) return;
    const int at = std::min(b.pressed, (int)b.path.size() - 1);
    const float walked = b.walked(now), *to = rules::kBugPlace[b.path[at]], *from = rules::kBugPlace[b.path[std::max(0, at - 1)]];
    const float x = dead ? to[0] : from[0] + (to[0] - from[0]) * walked, y = dead ? to[1] : from[1] + (to[1] - from[1]) * walked;
    static const float least[5] = {.6f, .55f, .55f, .5f, .5f};
    const float size = 1 - (1 - least[std::clamp(b.level, 1, 5) - 1]) * std::min(1.f, b.pressed / (float)std::max(1, b.steps - 1));
    if (!dead) region(kScreen, Shield);
    if (stage_.ready()) {
        Node& n = scene("bug");
        n.at("Distortion").show(false);
        n.at("PPPanel").at("Texture").show(false);
        Node& bug = n.at("Bug").place(x, y);
        bug.at("ScaleContainer").scale(size);
        if (walked < 1) bug.turn = std::atan2(to[1] - from[1], to[0] - from[0]) * 57.29578f - 90;
        if (dead) play(n, "bug", "Timeline/FinishedTimeline", since);
        else {
            n.at("DieWave").show(false);
            if (walked < 1) play(n, "bug", "Sequences/MovingTimeline", (float)std::fmod(since, 0.5));
            else {
                play(n, "bug", "Sequences/ExiteTimeline", (float)std::fmod(seen(), 2.6));
                if (b.pressed && since < 0.28f) play(n, "bug", "Sequences/PressedTimeline", since);
            }
        }
        flush(c);
    } else {
        c.round(kScreen, 0, {0, 0.1f, 0, 0.75f});
        const float r = 200 * size;
        if (!dead) c.round({960 + x * kUnit - r / 2, 540 - y * kUnit - r / 2, r, r}, r / 2, {0.4f, 0.95f, 0.3f, 1});
    }
    const float r = 429 * size * kUnit;
    if (!dead && walked >= 1) region({960 + x * kUnit - r / 2, 540 - y * kUnit - r / 2, r, r}, BugTouch);
}

void Ui::drawLights(ICanvas& c) {
    const auto& q = client_.state().trivia;
    if (!q.disco || !stage_.ready()) return;
    Node& n = scene("disco");
    n.at("BackgroundPanel").show(false);
    // Level 1 has none, 2 and 3 one corner, 4 and 5 both.
    Node &one = n.at("topleft").show(q.disco >= 2), &other = n.at("botright").show(q.disco >= 4);
    const float swing = std::sin(lightTurn_ * 0.9f) * 12;
    one.turn += lightTurn_ * 15 + swing;
    other.turn -= lightTurn_ * 15 - swing;
    for (Node* k : {&one, &other}) if (k->active)       // the sets that turn out of the picture add nothing
        for (auto& set : k->children) {
            for (auto& beam : set->children) {
                const Affine m = beam->world();
                bool inside = false;
                for (float along : {0.25f, 0.6f, 0.95f}) {
                    float x, y;
                    m.at(beam->look.left() + beam->look.w * along, beam->look.bottom() + beam->look.h / 2, x, y);
                    const bool start = std::hypot(x - m.tx, y - m.ty) < 200;
                    inside |= !start && x > -120 && y > -120 && x < 2040 && y < 1200;
                }
                beam->show(inside);
            }
        }
    Node& stars = n.at("stars");
    Node& model = stars.at("star");
    if (model.exists()) {
        for (size_t i = 0; i < sparks_.size(); ++i) {
            Node& k = model.copyTo(stars);
            k.place(sparks_[i].x, sparks_[i].y).turn = sparks_[i].turn;
        }
        model.show(false);
    }
    flush(c);
}

// --- challenges -------------------------------------------------------------

void Ui::counter(Node& n, int left) { n.at("RemainingLabel").say(assets_.text("LinkingAndSortingCounterLabel", std::to_string(left))); }

void Ui::originalOrdering(ICanvas& c) {
    const auto& s = client_.state();
    const auto& q = s.ordering;
    Node& n = scene("ordering");
    counter(n, q.rounds - q.score);
    Node& spiral = n.at("SpiralBg");
    const float since = s.clock.elapsed - q.since;
    const bool blocked = q.blockedUntil > 0;
    rays(spiral, false);
    if (blocked) {
        spiral.look.material.a = q.lastCorrect ? Colour{0.741f, 0.996f, 0.776f, 1} : Colour{0.941f, 0.533f, 0.609f, 1};
        spiral.look.material.b = q.lastCorrect ? Colour{0.369f, 0.812f, 0.506f, 1} : Colour{0.691f, 0.249f, 0.331f, 1};
        if (q.lastCorrect) play(n, "ordering", "Timelines/EndCorrect", since);
    }
    Node& owner = n.at("WordsLayout");
    Node& model = n.at("WordTemplate");
    if (q.done()) return;
    const auto& r = q.all[q.current];
    std::vector<Node*> fitting;
    for (auto& l : owner.children) {
        if (l->name.compare(0, 7, "Layout ")) continue;
        l->show(false);
        if (l->children.size() == r.words.size()) fitting.push_back(l.get());
    }
    if (fitting.empty()) return;
    Node& layout = *fitting[r.layout % fitting.size()];
    for (int i = 0; i < (int)r.words.size(); ++i) {
        const Node& place = *layout.children[i];
                Node& b = model.copyTo(owner).place(place.x, place.y);
        const bool linked = std::find(q.linked.begin(), q.linked.end(), i) != q.linked.end();
        if (blocked && q.lastCorrect) play(b, "ordering", "WordTemplate/Sequences/TransitionOutStart", since);
        else play(b, "ordering", "WordTemplate/Sequences/TimelineIn", q.current ? since : seen() - 0.2f);
        b.at("Label").say(r.words[i]);
        if (linked && !(blocked && q.lastCorrect)) b.at("ScaleContainer").scale(1.1f);
        if (linked) {
            const bool wrong = blocked && !q.lastCorrect;
            b.at("CorrectHighlight").show(!wrong);
            b.at("IncorrectHighlight").show(wrong);
        }
        region(b.at("Collider").rect(), OrderWord, i);
    }
    // The ribbon follows the finger, above the spiral and below the words.
    if (strip_.size() < 2) return;
    Node& under = scene("ordering");
    for (const char* k : {"WordsLayout", "LinkingContainer", "DataCountdownContainer"}) under.at(k).show(false);
    under.at("SpiralBg").look = spiral.look;
    under.at("SpiralBg").turn = spiral.turn;
    under.at("SpiralBg").colour = spiral.colour;
    spiral.show(false);
    auto over = std::move(scene_.front());
    scene_.erase(scene_.begin());
    flush(c);
    std::vector<ICanvas::Corner> mesh;
    float along = 0;
    ICanvas::Corner last[2];
    const size_t eaten = (size_t)std::max(0.f, stripEaten_) / 2;      // two triangles between two points
    const size_t from = stripFromStart_ ? eaten : 0, to = strip_.size() - (stripFromStart_ ? 0 : std::min(eaten, strip_.size()));
    for (size_t i = 0; i < strip_.size(); ++i) {
        const auto &a = strip_[i ? i - 1 : 0], &b = strip_[std::min(i + 1, strip_.size() - 1)];
        const float dx = b.first - a.first, dy = b.second - a.second, length = std::max(0.001f, std::hypot(dx, dy));
        if (i) along += std::hypot(strip_[i].first - a.first, strip_[i].second - a.second);
        ICanvas::Corner now[2];
        for (int k = 0; k < 2; ++k) {
            const float side = k ? -25.f : 25.f;
            now[k] = {960 + (strip_[i].first - dy / length * side) * kUnit, 540 - (strip_[i].second + dx / length * side) * kUnit, 0, (float)k};
        }
        // The picture repeats every 25 units.
        if (i > from && i < to) {
            const float u0 = std::fmod((along - std::hypot(strip_[i].first - a.first, strip_[i].second - a.second)) / 25, 1.f), step = std::hypot(strip_[i].first - a.first, strip_[i].second - a.second) / 25;
            for (float done = 0; done < step;) {
                const float u = std::fmod(u0 + done, 1.f), part = std::min(step - done, std::max(0.001f, 1 - u)), f0 = done / step, f1 = (done + part) / step;
                auto at = [&](int k, float f, float tu) { return ICanvas::Corner{last[k].x + (now[k].x - last[k].x) * f, last[k].y + (now[k].y - last[k].y) * f, tu, (float)k}; };
                const ICanvas::Corner p[4] = {at(0, f0, u), at(0, f1, u + part), at(1, f1, u + part), at(1, f0, u)};
                for (int k : {0, 1, 2, 0, 2, 3}) mesh.push_back(p[k]);
                done += part;
            }
        }
        last[0] = now[0];
        last[1] = now[1];
    }
    if (!mesh.empty()) c.triangles("tex/chain_line.png", mesh.data(), (int)mesh.size());
    scene_.push_back(std::move(over));
}

void Ui::originalLetters() {
    const auto& s = client_.state();
    const auto& q = s.letters;
    Node& n = scene("missing");
    n.at("Question").say(q.text);
    counter(n, q.rounds - q.score);
    if (q.done()) return;
    const auto& r = q.all[q.current];
    const bool blocked = q.blockedUntil > 0;
    const char16_t held = q.last >= 0 && q.last < (int)r.letters.size() ? r.letters[q.last]
        : q.held >= 0 && q.held < (int)r.letters.size() && s.clock.elapsed - q.heldSince >= rules::kLetterShown ? r.letters[q.held] : 0;

    // The word: tiles in lines that break between words.
    struct Tile { char16_t letter; bool blank; int line; float x; };
    std::vector<Tile> tiles;
    std::vector<float> widths;
    const float tile = 180, wide = 1788;
    size_t i = 0;
    float x = 0;
    int line = 0;
    while (i < r.shown.size()) {
        size_t end = i;
        while (end < r.shown.size() && !isWhitespace(r.shown[end])) ++end;
        const float length = (end - i) * tile;
        if (x > 0 && x + tile * 0.5f + length > wide * 1.35f) { widths.push_back(x); x = 0; ++line; }
        else if (x > 0) x += tile * 0.5f;
        for (; i < end; ++i) {
            const bool blank = i < r.logic.size() && r.logic[i] == r.correct;
            tiles.push_back({r.shown[i], blank, line, x + tile / 2});
            x += tile;
        }
        while (i < r.shown.size() && isWhitespace(r.shown[i])) ++i;
    }
    widths.push_back(x);
    const float most = *std::max_element(widths.begin(), widths.end()), high = widths.size() * 200.f - 20;
    const float k = std::min({1.f, wide / std::max(1.f, most), 458 / high});
    Node& model = n.at("DisplayLetterNew");
    Node& owner = n.at("DisplayView");
    Node& bounds = n.at("DisplayViewBounds");
    for (auto& t : tiles) {
        Node& b = model.copyTo(owner);
        b.place((t.x - widths[t.line] / 2) * k - owner.x + bounds.x, bounds.y - owner.y + (high / 2 - 90 - t.line * 200.f) * k).scale(k);
        const char16_t letter = !t.blank ? t.letter : blocked && q.lastCorrect ? r.correct : held;
        b.at("GrabLetter").show(false);
        b.at("Letter").say(letter ? toUtf8(std::u16string(1, letter)) : "");
        if (t.blank && !letter) b.at("Panel").fade(0.55f);
        if (t.blank && blocked) b.at(q.lastCorrect ? "CorrectOverlay" : "WrongOverlay").show();
    }

    Node& board = n.at("LetterBoardView");
    Node& key = board.at("Letter");
    const int count = (int)r.letters.size();
    const float step = std::min(300.f, 1900.f / std::max(1, count));
    for (int a = 0; a < count; ++a) {
        Node& b = key.copyTo(board);
        b.place((a - (count - 1) / 2.f) * step, 0);
        if (step < 300) b.scale(std::max(0.75f, step / 300));
        b.at("PressableContainer/Letter").say(toUtf8(std::u16string(1, r.letters[a])));
        const bool down = pressed(LetterKey, a) && !blocked;
        b.at("Overlay").fade(down ? 0.2f : 0);
        if (down) b.at("PressableContainer").scale(0.94f);
        if (blocked && a == q.last) b.at(q.lastCorrect ? "CorrectOverlay" : "WrongOverlay").show();
        else if (a < (int)q.locked.size() && q.locked[a]) b.at("DisabledOverlay").show();
        region(b.at("Back").rect(), LetterKey, a);
    }
}

void Ui::originalOdd() {
    const auto& s = client_.state();
    const auto& q = s.odd;
    Node& n = scene("odd");
    n.at("QuestionContainer/Question").say(q.text);
    counter(n, q.rounds - q.score);
    const bool blocked = q.blockedUntil > 0;
    const float since = s.clock.elapsed - q.since;
    if (blocked && !q.lastCorrect) play(n, "odd", "Timelines/StartWrong", since);
    Node& block = n.at("OverallBlock").show(blocked && !q.lastCorrect);
    if (block.active) block.at("Label").fade(1);
    Node& row = n.at("AnswersContainer").place(0, 0);
    Node& model = n.at("AnswerTemplate");
    // The next four come in from the right while the old ones leave.
    const float leave = blocked && q.lastCorrect ? std::clamp((since - 0.55f) / 0.45f, 0.f, 1.f) : 0, k = leave * leave * (3 - 2 * leave);
    const float come = q.current == 0 && !blocked ? std::clamp(seen() / 0.45f, 0.f, 1.f) : 1;
    for (int set = 0; set < 2; ++set) {
        const int index = q.current + set;
        if (index >= (int)q.all.size() || (set && leave <= 0)) continue;
        const auto& r = q.all[index];
        const int count = (int)r.answers.size();
        for (int i = 0; i < count; ++i) {
            Node& b = model.copyTo(row);
            const float x = (i - (count - 1) / 2.f) * std::min(500.f, 2000.f / std::max(1, count)) + (set - k) * 2560 + (1 - come) * 2560;
            b.place(x, -510.98f);
            // They swing on their pipes, each at its own pace, and more while the row moves.
            b.turn = std::sin(seen() * (1.1f + 0.13f * i) + i * 1.7f) * (1.2f + 3 * std::sin(leave * 3.14159265f));
            b.at("Visuals/Answer").say(r.answers[i]);
            const bool chosen = !set && blocked && q.chosen == i, locked = !set && i < (int)q.locked.size() && q.locked[i];
            b.at("DisabledOverlay").fade(locked && !chosen ? 0.45f : 0);
            b.at("WrongGlow").fade(chosen && !q.lastCorrect ? 0.8f : 0);
            b.at("RightGlow").fade(0);
            if (chosen && !q.lastCorrect) {
                Node& a = b.at("BadAnimagic/BadAnimagic").show(since < 0.6f);
                char frame[48];
                snprintf(frame, sizeof frame, "AnimagicAtlas:spriteAnim_sortingBad_%02d", std::clamp((int)(since * 12) + 1, 1, 7));
                a.look.picture = frame;
            }
            if (chosen && q.lastCorrect) {
                play(b, "odd", "CurrentAnswerTimelines/SmashCorrectAnswerTimeline", since);
                b.at("Visuals").show(since < 0.08f);
                b.at("SmashedVisuals").show(since >= 0.08f);
                b.at("RemainingFragment").show(since >= 0.08f);
            }
            if (!set && pressed(OddAnswer, i) && !blocked) b.at("ButtonDownOverlay").show();
            if (!set) region(b.at("Visuals/Bg").rect(), OddAnswer, i);
        }
    }
    model.show(false);
}

// The five sides of a prism on an upright axis, seen by a camera with a view of 17 degrees.
void Ui::drawPrism(ICanvas& c) {
    const auto& s = client_.state();
    const auto& q = s.matching;
    static const Colour sides[5] = {{1, .569f, .569f, 1}, {.408f, .569f, .569f, 1}, {.408f, .569f, .925f, 1}, {.475f, .831f, .086f, 1}, {.961f, .8f, .345f, 1}};
    const bool blocked = q.blockedUntil > 0;
    const float in = 300 / std::tan(0.62831853f), view = 500 / std::tan(8.5f / 57.29578f);
    const float since = s.clock.elapsed - q.since, jump = !blocked && q.current && since < 0.5f ? std::sin(since / 0.5f * 6.2831853f) * 30 * (1 - since / 0.5f) : 0;
    struct Side { int face; float turn, depth; };
    std::vector<Side> order;
    for (int i = 0; i < 5; ++i) {
        const float a = std::remainder(prism_ + i * 72, 360.f) / 57.29578f;
        order.push_back({i, a, std::cos(a)});
    }
    std::sort(order.begin(), order.end(), [](const Side& a, const Side& b) { return a.depth < b.depth; });
    for (auto& o : order) {
        const float cosine = std::cos(o.turn), sine = std::sin(o.turn);
        auto project = [&](float x, float y, float& X, float& Y) {      // a point of the side: x along it, y up
            const float wx = x * cosine + in * sine, wz = in * cosine - x * sine, k = view / (3425 - wz);
            X = 960 + wx * k * kUnit;
            Y = 540 - (y + 30 + jump - 130) * k * kUnit;
        };
        if (3425 * cosine - in <= 0) continue;       // turned away
        const float light = 0.72f + 0.28f * cosine;
        auto lit = [&](Colour k) { return Colour{k.r * light, k.g * light, k.b * light, 1}; };
        auto face = [&](const char* picture, float l, float b, float r, float t, Colour tint) {
            std::vector<ICanvas::Corner> out;
            ICanvas::Corner p[9][2];
            for (int i = 0; i < 9; ++i)
                for (int j = 0; j < 2; ++j) {
                    project(l + (r - l) * i / 8, j ? t : b, p[i][j].x, p[i][j].y);
                    p[i][j].u = i / 8.f;
                    p[i][j].v = j ? 0.f : 1.f;
                }
            for (int i = 0; i < 8; ++i) for (const auto& k : {p[i][0], p[i + 1][0], p[i + 1][1], p[i][0], p[i + 1][1], p[i][1]}) out.push_back(k);
            return c.triangles(picture, out.data(), (int)out.size(), tint);
        };
        if (!face("tex/prism_face.png", -300, -300, 300, 300, lit(sides[o.face]))) {
            float x0, y0, x1, y1;
            project(-300, 300, x0, y0);
            project(300, -300, x1, y1);
            c.round({x0, y0, x1 - x0, y1 - y0}, 20, lit(sides[o.face]));
        }
        const bool locked = q.locked[o.face], chosen = blocked && q.chosen == o.face;
        Colour paper{.9922f, .8676f, .6727f, 1}, ink{.4412f, .2837f, .0843f, 1};
        if (chosen && !q.lastCorrect) { paper = {.8456f, .4601f, .4601f, 1}; ink = {.4549f, .2392f, .2392f, 1}; }
        else if (chosen) ink = {.238f, .4559f, .2665f, 1};
        else if (locked || blocked) { paper = {.753f, .6623f, .5203f, 1}; ink = {.453f, .4097f, .3665f, 1}; }
        const float press = pressed(Prism, 0) && o.face == frontFace(false) && !locked ? 0.98f : 1;
        // The window: a slim shade below, the paper above.
        for (int k = 0; k < 2; ++k) {
            const float grow = k ? 0.f : 7.f, down = k ? 0.f : -5.f;
            Widget w;
            w.kind = Widget::Sprite;
            w.type = Widget::Sliced;
            w.picture = "GUISharedNewAtlas:buttonOutlineFilled_square25";
            w.w = 454 + grow; w.h = 274 + grow;
            float mx, my, rx, ry, ux, uy;
            project(0, 86 + down, mx, my);
            project(1, 86 + down, rx, ry);
            project(0, 87 + down, ux, uy);
            const Affine m{(rx - mx) * press, 0, 0, (uy - my) * press, mx, my};
            const Colour tint = k ? lit(paper) : lit(mix(sides[o.face], {0, 0, 0, 1}, 0.35f));
            if (stage_.ready()) c.widget(w, m, tint); else c.round({mx - w.w / 2 * m.a, my + w.h / 2 * m.d, w.w * m.a, -w.h * m.d}, 18, tint);
            if (!k) continue;
            Widget label;
            if (stage_.ready()) label = stage_["matching"].at("FaceTemplate/label").look;
            else { label.kind = Widget::Label; label.size = 60; label.w = 430; label.h = 222; }
            label.text = q.answer(o.face);
            Colour tone = lit(ink);
            if (!blocked && q.current && since < 0.5f) tone.a = since / 0.5f;
            if (stage_.ready()) c.widget(label, m, tone); else c.text(Font::Body, label.text, {mx - 215 * m.a, my + 111 * m.d, 430 * m.a, -222 * m.d}, 50, tone);
        }
        if (chosen && stage_.ready()) {
            Node& n = scene("matching");
            for (const char* k : {"2D_View", "Transitions"}) n.at(k).show(false);
            n.at("3D_View").place(0, 0);
            Node& f = n.at("FaceTemplate/visuals");
            float x, y;
            project(0, 86, x, y);
            n.at("Prism").place(0, 0);
            f.place((x - 960) / kUnit, (540 - y) / kUnit);
            f.at("label").show(false);
            f.at(q.lastCorrect ? "CorrectBorderGlowSprite" : "WrongBorderGlowSprite").show();
            flush(c);
        }
    }
}

void Ui::originalMatching(ICanvas& c) {
    const auto& s = client_.state();
    const auto& q = s.matching;
    Node& n = scene("matching");
    n.at("3D_View").show(false);
    n.at("RenderTexture").show(false);
    counter(n, q.rounds - q.score);
    if (!q.done()) {
        n.at("Question").say(q.all[q.current].question);
        if (q.current && q.blockedUntil <= 0) play(n, "matching", "QuestionContainer/QuestionTimeline", s.clock.elapsed - q.since);
    }
    region(kScreen, Prism);
    flush(c);
    if (!q.done()) drawPrism(c);
}

// --- power plays, tips ------------------------------------------------------

std::string Ui::powerName(const Ability& a) const {
    return t((std::string("PowerPlayName_") + (a.second ? "DoubleTrouble" : powerSuffix(a.type))).c_str());
}

std::string Ui::powerText(const Ability& a) const {
    const std::string one = powerSuffix(a.type), two = a.second ? powerSuffix(a.second) : "";
    const std::string id = "PowerPlayDescription_" + one + two, text = t(id.c_str());
    return !a.second || (!text.empty() && text != id) ? text : t(("PowerPlayDescription_" + two + one).c_str());
}

void Ui::powerPicture(Node& slot, const Ability& a) {
    slot.at("Icon").show(!a.second);
    Node& pair = slot.at("DoublePowerPlay").show(a.second != 0);
    if (!a.second) { slot.at("Icon").look.picture = std::string("GUIKipPPIcon:PowerPlayIcon_") + powerSuffix(a.type); return; }
    pair.at("LeftIcon").look.picture = std::string("GUIKipPPIcon:PowerPlayIcon_Left_") + powerSuffix(a.type);
    pair.at("RightIcon").look.picture = std::string("GUIKipPPIcon:PowerPlayIcon_Right_") + powerSuffix(a.second);
}

// What the others have in store, shown while the question is on its way.
void Ui::originalBefore() {
    const auto& s = client_.state();
    Node& n = scene("before");
    Node& owner = n.at("PPListContainer");
    Node& model = owner.at("PPDisplay");
    const int count = std::min((int)s.before.size(), 6);
    for (int i = 0; i < count; ++i) {
        Node& b = model.copyTo(owner);
        b.place((i - (count - 1) / 2.f) * 320, 0);
        const std::string suffix = powerSuffix(s.before[i].type);
        b.at("PPSprite").look.picture = "GUIKipPPIcon:PowerPlayIcon_" + suffix;
        b.at("NameLabel").say(t(("PowerPlayName_" + suffix).c_str()));
    }
}

void Ui::originalHint() {
    const auto& s = client_.state();
    const auto& q = s.trivia;
    if (s.sent || s.paused || client_.inputBlocked() || !fingers_.empty()) { progress_ = std::max(progress_, now_ - 1); if (s.sent || s.paused || client_.inputBlocked()) return; }
    const char* text = nullptr;
    float y = 0, wait = 5;
    switch (s.screen) {
    case Screen::Trivia:
        if (q.bugged()) { text = "Simon"; wait = q.bug.pressed ? 1.f : 3.f; }
        else if (q.locked()) { text = "Lockdown"; y = -420; }
        else if (std::any_of(q.paint.begin(), q.paint.end(), [](int l) { return l > 0; })) { text = "Paint"; wait = 1; }
        else if (std::any_of(q.zips.begin(), q.zips.end(), [](const Zip& z) { return !z.open; })) { text = "Zip"; wait = 3; }
        else if (std::any_of(q.ice.begin(), q.ice.end(), [](int l) { return l > 0; })) { text = "Ice"; wait = 3; }
        else { text = "Answer"; wait = 3; }
        break;
    case Screen::Sorting: text = "Sorting"; y = 265; break;
    case Screen::Linking: text = "Linking"; y = -30; break;
    case Screen::Ordering: text = "Ordering"; break;
    case Screen::MissingLetter: text = "MissingLetter"; y = -170; break;
    case Screen::OddOneOut: text = "Eliminating"; y = 265; break;
    case Screen::Matching: text = s.matching.current ? "AnswerCubeSelectAnswer" : "AnswerCubeMove"; y = -420; break;
    case Screen::PowerPlay: if (s.ability.chosen < 0) return; text = "PowerPlaySelect"; break;
    default: return;
    }
    if (now_ - progress_ < wait) return;
    Node& n = scene("hint");
    n.at("DynamicHintLabel").say(t((std::string("TutorialHint") + text).c_str()));
    n.at("Container_PositionIsSetByCode").place(0, y);
    play(n, "hint", "InTransition/Timeline", (float)(now_ - progress_) - wait);
}

// --- without the assets -----------------------------------------------------

void Ui::drawEffects(ICanvas& c) {
    drawZips(c);
    drawLocks(c);
    drawBug(c);
}

void Ui::drawChallenge(ICanvas& c) {
    const auto& s = client_.state();
    auto card = [&](Rect r, const std::string& text, Kind k, int i, Colour tint) {
        c.round(r, 30, tint);
        c.text(Font::Body, text, r.inset(16), 54, kInk);
        region(r, k, i);
    };
    auto tone = [&](const Challenge& q, bool chosen, bool locked) {
        if (chosen && q.blockedUntil > 0) return q.lastCorrect ? Colour{0.5f, 0.95f, 0.6f, 1} : Colour{0.95f, 0.45f, 0.45f, 1};
        return locked ? Colour{0.6f, 0.6f, 0.65f, 1} : Colour{0.96f, 0.93f, 0.86f, 1};
    };
    auto head = [&](const Challenge& q, const std::string& text) {
        c.text(Font::Title, text, {100, 60, 1500, 160}, 56, kWhite);
        c.text(Font::Title, std::to_string(q.score) + "/" + std::to_string(q.rounds), {1640, 60, 220, 100}, 56, kWhite);
    };
    timer(c);
    if (s.screen == Screen::Ordering) {
        const auto& q = s.ordering;
        head(q, q.text);
        if (q.done()) return;
        const auto& words = q.all[q.current].words;
        const int n = (int)words.size();
        for (int i = 0; i < n; ++i) {
            const int at = (i * 2 + q.all[q.current].layout % n) % n, k = n % 2 ? at : (i + q.all[q.current].layout % n) % n;
            card({140 + (k % 3) * 580.f, 300 + (k / 3) * 340.f, 480, 240}, words[i], OrderWord, i,
                 tone(q, std::find(q.linked.begin(), q.linked.end(), i) != q.linked.end(), std::find(q.linked.begin(), q.linked.end(), i) != q.linked.end()));
        }
    } else if (s.screen == Screen::MissingLetter) {
        const auto& q = s.letters;
        head(q, q.text);
        if (q.done()) return;
        const auto& r = q.all[q.current];
        std::u16string shown = r.shown;
        for (size_t i = 0; i < shown.size() && i < r.logic.size(); ++i) if (r.logic[i] == r.correct && !(q.blockedUntil > 0 && q.lastCorrect)) shown[i] = u'_';
        c.text(Font::Title, toUtf8(shown), {100, 300, 1720, 260}, 130, kWhite);
        const int n = (int)r.letters.size();
        const float step = std::min(260.f, 1800.f / std::max(1, n));
        for (int i = 0; i < n; ++i) card({960 + (i - n / 2.f) * step + 10, 740, step - 20, 200}, toUtf8(std::u16string(1, r.letters[i])), LetterKey, i, tone(q, i == q.last, q.locked[i]));
    } else if (s.screen == Screen::OddOneOut) {
        const auto& q = s.odd;
        head(q, q.text);
        if (q.done()) return;
        const auto& r = q.all[q.current];
        for (int i = 0; i < (int)r.answers.size(); ++i) card({200 + (i % 2) * 800.f, 300 + (i / 2) * 340.f, 720, 260}, r.answers[i], OddAnswer, i, tone(q, i == q.chosen, q.locked[i]));
    } else {
        const auto& q = s.matching;
        head(q, q.done() ? "" : q.all[q.current].question);
        region(kScreen, Prism);
        if (!q.done()) drawPrism(c);
    }
}

} // namespace kip
