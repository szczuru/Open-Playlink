#include "melbit.hpp"

#include <cmath>

namespace melbits {

static const Json& part(const Models& m, const char* kind, uint32_t id) { return m.melbits()[kind][std::to_string(id).c_str()]; }
static V3 rgb(const Json& palette, size_t i) {
    auto& all = palette.items();
    if (i >= all.size() || all[i].items().size() < 3) return {1, 1, 1};
    auto& c = all[i].items();
    return {c[0].asFloat(), c[1].asFloat(), c[2].asFloat()};
}

bool Melbit::dress(const Dna& dna) {
    dna_ = dna;
    build();
    return figure_ != nullptr;
}

void Melbit::tint(Thing& root, int body) {                  // of ears
    const Json& palette = part(models_, "palettes", dna_.palette);
    root.each([&](Thing& t) {
        if (t.name == "bodyMaterial") t.materials.assign(1, body);
        else if (t.name == "faceMaterial") t.colours.push_back({0, rgb(palette, 0)});
        else if (t.name == "hornsMaterial") { t.materials.assign(1, body); t.colours.push_back({0, rgb(palette, 3)}); }
    });
}

void Melbit::build() {
    const auto last = [](const std::vector<uint32_t>& v) { return v.size() > 2 ? v[2] : v.empty() ? 0u : v.back(); };      // the one for phones
    const Json &shapes = models_.melbits()["shapes"], &shape = shapes[std::to_string(last(dna_.prefabs)).c_str()];
    figure_.reset();
    if (!shape.isObject()) return;
    shape_ = shape["kind"].asInt();                         // square, triangle, ball: the order of the things to wear too
    figure_ = std::make_unique<Figure>(models_, kit_.stage.painter, "melbit");
    Figure& f = *figure_;
    f.top = models_.make(shape);
    f.model = f.top->find("Model");

    const Json& palette = part(models_, "palettes", dna_.palette);
    const int body = part(models_, "bodies", dna_.body).asInt(), arms = part(models_, "arms", dna_.arms).asInt(-1), face = part(models_, "faces", dna_.face).asInt(-1);
    f.top->each([&](Thing& t) {
        if (t.name.rfind("arms_", 0) == 0) {
            t.drawn = t.mesh == arms;
            if (!t.materials.empty()) t.materials[0] = body;
            if (t.materials.size() > 1) { t.materials[1] = body; t.colours.push_back({1, rgb(palette, 3)}); }
        } else if (t.name == "body") { if (!t.materials.empty()) t.materials[0] = body; }
        else if (t.name == "face") { t.mesh = face; t.colours.push_back({0, rgb(palette, 0)}); }
    });
    f.mouth = rgb(palette, 1);
    f.inner = rgb(palette, 2);
    f.sheet = part(models_, "sheets", dna_.sheet).asString();

    bool ears = true;
    for (uint32_t p : dna_.props) {
        const Json& prop = part(models_, "props", p);
        if (!prop.isObject()) continue;
        if (prop["type"].asInt() == 0 && !prop["ears"].asInt()) ears = false;
        auto& on = prop["on"].items();
        static const char* const parents[] = {"HeadPropsParent", "FacePropsParent", "BodyPropsParent", "PelvisPropsParent"};
        if ((int)on.size() <= shape_ || !on[(size_t)shape_].isObject()) continue;
        if (Thing* at = f.top->find(parents[std::clamp(prop["at"].asInt(), 0, 3)])) at->add(models_.make(on[(size_t)shape_]));
    }
    if (const Json& e = part(models_, "ears", dna_.ears); ears && e.isObject()) if (Thing* at = f.top->find("EarsParent")) {
        auto t = models_.make(e);
        tint(*t, body);
        at->add(std::move(t));
    }
    f.dressed();
    enter(dance_ ? Dance : Idle, 0);
}

void Melbit::wear(uint32_t id) {
    const Json& prop = part(models_, "props", id);
    if (!prop.isObject()) return;
    const int type = prop["type"].asInt();
    std::vector<uint32_t> kept;
    for (uint32_t p : dna_.props) {
        const Json& other = part(models_, "props", p);
        const int t = other["type"].asInt();
        auto &a = prop["with"].items(), &b = other["with"].items();
        const auto allows = [](const std::vector<Json>& with, int type) { return type < 0 || type >= (int)with.size() || with[(size_t)type].asInt() != 0; };
        if (p != id && t != type && allows(a, t) && allows(b, type)) kept.push_back(p);
    }
    kept.push_back(id);
    dna_.props = kept;
    const State s = state_;
    build();
    if (s == Dance) enter(Dance, 0);
}

void Melbit::strip(int type) {
    auto& v = dna_.props;
    v.erase(std::remove_if(v.begin(), v.end(), [&](uint32_t p) { return part(models_, "props", p)["type"].asInt(-1) == type; }), v.end());
    build();
}

bool Melbit::suits(uint32_t id) const {
    const Json& prop = part(models_, "props", id);
    if (prop["type"].asInt() != 1) return true;
    for (auto& i : prop["not"].items()) if ((uint32_t)i.asDouble() == dna_.sheet || i.asString() == std::to_string(dna_.sheet)) return false;
    return true;
}

// --- the animator -------------------------------------------------------------

void Melbit::enter(State s, float blend) {
    state_ = s;
    if (!figure_) return;
    const uint32_t moves = dna_.movements.size() > 2 ? dna_.movements[2] : dna_.movements.empty() ? 0 : dna_.movements.back();
    auto& all = part(models_, "moves", moves).items();
    if ((size_t)s < all.size()) figure_->play(all[(size_t)s].asInt(), blend);
    face_ = s == Idle ? 2 * kit_.chance() : 0;
    if (s != Appear && s != Thanks) return;
    auto& sounds = part(models_, "sounds", dna_.sounds).items();
    const size_t which = s == Appear ? 0 : 1;
    if (which >= sounds.size()) return;
    const std::string name = named(sounds[which]);
    for (auto& h : heard_) if (h.name == name) { if (kit_.now - h.when < 3) return; h.when = kit_.now; kit_.sound(name); return; }
    heard_.push_back({name, kit_.now});
    kit_.sound(name);
}

void Melbit::dance(bool on) { dance_ = on; }

void Melbit::tick(float dt) {
    if (!figure_) return;
    figure_->tick(dt);
    const float part = figure_->part();
    if (dance_ && state_ != Dance && state_ != Appear) enter(Dance, 0.25f);
    else if (state_ == Thanks && part >= 0.9f) enter(Idle, 0.1f);
    else if (state_ == Appear && part >= 0.847f) enter(Idle, 0.25f);
    else if (state_ == Dance && !dance_) enter(Idle, 0.25f);

    static const char* const names[] = {"face_idle", "face_laught", "face_laught", "face_happy"};
    auto& e = models_.melbits()["expressions"][names[state_]].items();
    face_ += dt;
    if (e.size() < 2) return;
    const float length = std::max(0.01f, e[0].asFloat()), t = std::fmod(face_, length);
    for (auto& k : e[1].items()) if (k.items().size() > 1 && k.items()[0].asFloat() <= t) figure_->face = k.items()[1].asInt();
}

void Melbit::draw(const Eye& eye, const Lamp& lamp, const playlink::Rect& view) {
    if (!figure_) return;
    figure_->top->now.place = place;
    figure_->top->now.turn = turn;
    figure_->draw(eye, lamp, view);
}

} // namespace melbits
