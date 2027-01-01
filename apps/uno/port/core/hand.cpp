#include "hand.hpp"

#include <algorithm>
#include <cmath>

namespace uno {

static int guidOf(int index) {                              // 108 cards: one 0 and two of everything else in each colour, then the wild ones
    if (index < 100) { const int n = index % 25; return index / 25 * 256 + (n ? (n + 1) / 2 * 16 + (n + 1) % 2 : 0); }
    return index < 104 ? 5328 + index - 100 : 5344 + index - 104;
}

CardAbout CardAbout::byGuid(int guid) {
    CardAbout a;
    a.guid = guid;
    a.colour = std::min(guid >> 8 & 15, 4);
    a.value = guid >> 4 & 15;
    const int order = guid >> 12;
    if (order >= 2) {
        static const char* const names[3][5] = {{"PepperJuice", "LandMine", "ComingThrough", "WildBlueYonder", "WildBlueYonder"}, {"Escape", "PunchingThings", "Dragon", "Mirror", "Mirror"}, {"GetDown", "HotNumber", "CrossFade", "Invader", "Alien"}};
        const int set = std::clamp(order - 3, 0, 2), low = guid & 15, n = std::clamp(set == 1 ? low - 4 : low, 0, 4);
        static const char* const sets[3] = {"Rabbids", "Rayman", "JustDance"};
        static const Theme themes[3] = {Theme::Rabbids, Theme::Rayman, Theme::JustDance};
        a.kind = Kind::Special;
        a.theme = themes[set];
        a.mesh = std::string("Card_") + sets[set] + "_" + names[set][n];
        if (!(set == 2 && n == 4)) { a.action = names[set][n]; for (char& c : a.action) if (c >= 'a') c = (char)(c - 32); }
        return a;
    }
    static const char* const marks[5] = {"Skip", "Reverse", "Draw2", "Wild", "Joker"};
    if (a.value > 9) a.kind = (Kind)(std::min(a.value, 14) - 9);
    if (a.value > 12 || a.colour > 3) { a.mesh = a.kind == Kind::Joker ? "Card_Joker" : "Card_Wild"; a.colour = 4; }
    else a.mesh = std::string("Card_") + "RGYB"[a.colour] + "_" + (a.value > 9 ? std::string(marks[a.value - 10]) : std::to_string(a.value));
    return a;
}

CardAbout CardAbout::byIndex(int index, Theme theme, int specials) {
    int guid = guidOf(std::clamp(index, 0, 107));
    if (index >= 108) {                                     // the special cards that take part, in their order
        int n = index - 108;
        const int first = theme == Theme::Rabbids ? 13552 : theme == Theme::Rayman ? 17652 : 21744;
        guid = first;
        bool found = false;
        for (int i = 0; i < 4 && !found; ++i) if (specials >> i & 1) { if (!n--) { guid = first + i; found = true; } }
        if (!found && theme == Theme::JustDance) guid = 21748 + std::clamp(n, 0, 11);
    }
    CardAbout a = byGuid(guid);
    a.index = index;
    return a;
}

std::string CardAbout::coloured(int c) const {
    return c >= 0 && c < 4 && (kind == Kind::Wild || kind == Kind::Joker) ? std::string("Card_") + "RGYB"[c] + (kind == Kind::Wild ? "_Wild" : "_Joker") : mesh;
}

void Card::fly(const V3& to, const Quat& turned, float seconds, int ease, float pause, std::function<void()> then) {
    draws = false;
    if (seconds <= 0 && !then) { way.on = false; p = to; q = turned; return; }
    way = {};
    way.on = true;
    way.from = p; way.to = to; way.turn = q; way.turned = turned;
    way.length = seconds; way.pause = pause; way.ease = ease; way.then = std::move(then);
}

// --- all of them

static Node& part(Node& n) { Node* m = n.find("CardMesh"); return m ? *m : n; }

Card& Cards::take(const CardAbout& about) {
    Card* c = nullptr;
    for (auto& x : all_) if (!x->used) { c = x.get(); break; }
    if (!c) {
        all_.push_back(std::make_unique<Card>());
        c = all_.back().get();
        c->node = &place_.add(w_.kit.space.tree("theme/common/cards/common_card"));
        c->mesh = &part(*c->node);
        c->shadow = &c->node->add(w_.kit.space.tree("theme/common/gfx/card_shadow_mid"));
        c->shadow->layer = -1;                              // under this card, over the one before
        c->shadow->s = {0.88f, 0.9f, 0.9f};
        c->shadow->tint = {0, 0, 0, 0.75f};
    }
    Node *node = c->node, *mesh = c->mesh, *shadow = c->shadow, *glow = c->glow;
    const Player clip = c->clip;
    *c = Card();
    c->node = node; c->mesh = mesh; c->shadow = shadow; c->glow = glow; c->clip = clip;
    c->about = about;
    c->used = true;
    node->show();
    node->layer = 0;
    node->alpha = 1;
    shadow->show();
    if (glow) glow->show(false);
    look(*c, about.mesh);
    if (c->clip) c->clip.apply(c->clip.length());           // flat again
    return *c;
}

void Cards::give(Card& c) { c.used = false; c.way.then = nullptr; c.way.on = c.draws = false; c.node->show(false); }

void Cards::look(Card& c, const std::string& mesh) {
    Space& s = w_.kit.space;
    const int m = s.named("card/" + mesh);
    if (m >= 0) c.mesh->mesh = m;
    static const char* const names[5] = {"classic", "rayman", "rabbids", "justdance", "classic"};
    const Theme t = c.about.theme == Theme::None ? w_.theme : c.about.theme;
    const int material = s.named(std::string("theme/") + names[(int)t % 5] + "/cards/cards_material");
    if (material >= 0) c.mesh->materials = {material};
}

void Cards::glow(Card& c, bool on) {
    if (on && !c.glow) { 
        // The flames around it are drawn as one soft light.
        c.glow = &c.node->empty("Glow");
        c.glow->mesh = w_.kit.space.named("mesh/quad");
        c.glow->materials = {w_.kit.space.material("Classic_CardGlow_05")};
        c.glow->s = {2.45f, 3.25f, 1};
        c.glow->tint = {1, 0.9f, 0.55f, 1};
        c.glow->layer = -1;
    }
    if (c.glow) c.glow->show(on);
    c.shadow->show(!on);
}

void Cards::light(Card& c, bool dark, float seconds) {
    const float to = dark ? 0.55f : 1;
    if (to == c.dim && c.light == to) return;
    c.dim = to;
    if (!dark || seconds <= 0) c.light = to;
    c.dimming = seconds;
}

void Cards::draw(Card& c, const V3& p, const Quat& q, float pause, std::function<void()> then) {
    Space& s = w_.kit.space;
    c.p = p; c.q = q;
    if (!c.clip) c.clip = Player(*c.node, s.clip(s.named("clip/drawcards_decktobottom02")));
    c.way = {};
    c.way.pause = pause;
    c.way.then = std::move(then);
    c.draws = true;
    c.drawn = 0;
    c.shadow->show(false);
}

void Cards::tick(float dt) {
    for (size_t i = 0; i < all_.size(); ++i) {              // `then` may take more of them
        Card& c = *all_[i];
        if (!c.used) continue;
        const auto over = [&] {
            if (c.way.pause > 0 && c.way.then) { c.way.pause -= dt; if (c.way.pause > 0) return; }
            c.way.on = c.draws = false;
            auto f = std::move(c.way.then);
            c.way.then = nullptr;
            if (f) f();
        };
        if (c.draws) {
            c.drawn += dt;
            const float length = c.clip.length();
            c.clip.apply(std::min(c.drawn, length));        // it moves the node itself
            c.p = c.node->p; c.q = c.node->q;
            if (c.drawn >= length) { if (!c.chosen) c.shadow->show(); over(); }
        } else if (c.way.on) {
            c.way.time += dt;
            const float t = c.way.length > 0 ? std::min(1.f, c.way.time / c.way.length) : 1, e = c.way.ease == 1 ? ease::out(t) : c.way.ease == 2 ? t * t : t;
            c.p = c.way.bends ? mix(mix(c.way.from, c.way.by, e), mix(c.way.by, c.way.to, e), e) : mix(c.way.from, c.way.to, e);
            c.q = mix(c.way.turn, c.way.turned, e);
            if (t >= 1) over();
        }
        if (!c.used) continue;
        if (c.light != c.dim) c.light = c.dimming > 0 ? std::max(c.dim, c.light - 0.45f * dt / c.dimming) : c.dim;
        c.mesh->tint = {c.light, c.light, c.light, 1};
        float turn = 0;
        if (c.shakes < 32) {
            c.shook += dt * 30;
            c.shakes = std::min(32, 16 + (int)c.shook);
            static const float ways[4] = {3, 0, -3, 0};
            if (c.shakes < 32) turn = ways[c.shakes % 4];
        }
        c.node->p = c.p;
        c.node->q = turn != 0 ? c.q * Quat::about({0, 0, 1}, turn) : c.q;
        c.node->s = {c.s, c.s, c.s};
    }
}

Card* Cards::of(const Node* n) const {
    for (; n; n = n->parent) for (auto& c : all_) if (c->used && c->node == n) return c.get();
    return nullptr;
}

// --- a hand

static const float kShut = 0.078f, kGap = 0.25f, kCard = 0.8f, kOpen = 0.5f;

Lie::Lie(float wide) {
    const float w = std::min(wide, 1.f);
    most = (int)(15 * w);
    width_ = std::max(7.6f * w - 1.7f, (kShut + kGap) * 5 + kShut);
    open_ = width_ - (kShut + kGap) * 4 - kShut;
    openFit_ = (int)(open_ / kOpen);
    fit_ = (int)(width_ / kCard);
}

std::vector<V3> Lie::places(const std::vector<Card*>& cards, int chosen, int open) const {
    const V3 middle{0, -1.47f, -0.24f};
    const int n = (int)cards.size();
    std::vector<V3> out;
    if (n <= most) {
        const float step = n > fit_ ? width_ / (float)n : kCard;
        for (int i = 0; i < n; ++i) out.push_back(middle + V3{((float)i - (float)(n - 1) / 2) * step + (chosen < 0 || chosen == i ? 0 : i < chosen ? -0.1f : 0.1f), 0, 0});
        return out;
    }
    int count[5] = {};
    for (Card* c : cards) ++count[c->about.colour];
    float x = 0;
    int i = 0;
    for (int c = 0; c < 5; ++c) {
        const float step = c == open ? count[c] > openFit_ ? open_ / (float)count[c] : kOpen : count[c] > 1 ? kShut / (float)(count[c] - 1) : kShut;
        for (int j = 0; j < count[c]; ++j, ++i) {
            if (chosen >= 0 && i == chosen + 1) x += 0.2f;
            if (j) x += step;
            out.push_back(middle + V3{x, 0, 0});
        }
        if (count[c]) x += c == open ? step : kGap;
    }
    const float half = (out.front().x + out.back().x) / 2;
    for (V3& p : out) p.x -= half;
    return out;
}

} // namespace uno
