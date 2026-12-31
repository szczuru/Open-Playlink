// Animators of Unity: steps with clips, ways between them and names that open the ways.
#include "ugui.hpp"

#include <algorithm>
#include <cmath>

namespace playlink::ugui {

using kip::Json;

std::shared_ptr<const Moves> Moves::read(const Json& j) {
    auto m = std::make_shared<Moves>();
    m->first = j["d"].asInt();
    for (auto& v : j["p"].members()) if (v.second.items().size() == 2) m->values[v.first] = {v.second.items()[0].asInt(), v.second.items()[1].asFloat()};
    auto way = [](const Json& w) {
        Way o{};
        auto& v = w.items();
        if (v.size() < 7) return o;
        o.to = v[0].asInt(); o.length = v[1].asFloat(); o.offset = v[2].asFloat(); o.end = v[3].asFloat(); o.fixed = v[4].asInt() != 0; o.again = v[6].asInt() != 0;
        for (auto& c : v[5].items()) if (c.items().size() == 3) o.when.push_back({c.items()[0].asInt(), c.items()[1].asString(), c.items()[2].asFloat()});
        return o;
    };
    for (auto& w : j["any"].items()) m->anywhere.push_back(way(w));
    for (auto& s : j["s"].items()) {
        Step o{s["n"].asString(), s["c"].asInt(-1), s["v"].asFloat(1), s["keep"].asInt() != 0, {}, s["by"].asString()};
        for (auto& w : s["t"].items()) o.ways.push_back(way(w));
        m->steps.push_back(o);
    }
    for (auto& c : j["clips"].items()) {
        Clip o;
        o.length = c["l"].asFloat(); o.begin = c["b"].asFloat(); o.repeats = c["r"].asInt() != 0;
        for (auto& k : c["k"].items()) {
            auto& v = k.items();
            if (v.size() != 3) continue;
            Track t{v[0].asString(), v[1].asString(), {}};
            for (auto& key : v[2].items()) {
                auto& n = key.items();
                if (n.size() == 2) t.keys.push_back({n[0].asFloat(), 0, 0, 0, 0, n[1].asString()});
                else if (n.size() == 5) t.keys.push_back({n[0].asFloat(), n[1].asFloat(), n[2].asFloat(), n[3].asFloat(), n[4].asFloat(), {}});
            }
            if (!t.keys.empty()) o.tracks.push_back(t);
        }
        for (auto& e : c["e"].items()) if (e.items().size() == 2) o.events.push_back({e.items()[0].asFloat(), e.items()[1].asString()});
        m->clips.push_back(o);
    }
    for (Step& s : m->steps) if (s.clip >= (int)m->clips.size()) s.clip = -1;
    const auto bad = [&](const Way& w) { return w.to < 0 || w.to >= (int)m->steps.size(); };
    for (Step& s : m->steps) s.ways.erase(std::remove_if(s.ways.begin(), s.ways.end(), bad), s.ways.end());
    m->anywhere.erase(std::remove_if(m->anywhere.begin(), m->anywhere.end(), bad), m->anywhere.end());
    if (m->first < 0 || m->first >= (int)m->steps.size()) m->first = 0;
    return m->steps.empty() ? nullptr : m;
}

static float* field(Node& n, const std::string& what) {
    const char last = what.back();
    const int axis = last == 'y' ? 1 : 0;
    const std::string name = what.substr(0, what.find('.'));
    if (name == "m_AnchoredPosition" || name == "m_LocalPosition") return &n.at[axis];
    if (name == "m_SizeDelta") return &n.size[axis];
    if (name == "m_AnchorMin") return &n.low[axis];
    if (name == "m_AnchorMax") return &n.high[axis];
    if (name == "m_Pivot") return &n.pivot[axis];
    if (name == "scale") return &n.scale[axis];
    if (name == "euler") return &n.turn;
    if (name == "m_Alpha") return &n.alpha;
    if (name == "m_FillAmount") return n.image ? &n.image->amount : nullptr;
    if (name == "m_Color" || name == "m_fontColor") {
        Graphic* g = name == "m_fontColor" ? n.text.get() : n.graphic();
        return !g ? nullptr : last == 'r' ? &g->colour.r : last == 'g' ? &g->colour.g : last == 'b' ? &g->colour.b : &g->colour.a;
    }
    return nullptr;
}

static Node* below(Node& n, const std::string& way) {
    if (way.empty()) return &n;
    // Names may hold slashes themselves, so every child is tried whole.
    for (auto& k : n.kids) {
        if (k->name == way) return k.get();
        if (way.size() > k->name.size() && way[k->name.size()] == '/' && !way.compare(0, k->name.size(), k->name)) if (Node* f = below(*k, way.substr(k->name.size() + 1))) return f;
    }
    return nullptr;
}

Animator::Animator(Node& root, std::shared_ptr<const Moves> moves) : moves_(std::move(moves)) {
    for (size_t c = 0; c < moves_->clips.size(); ++c)
        for (const Moves::Track& t : moves_->clips[c].tracks) {
            Node* n = below(root, t.way);
            if (!n) continue;
            auto at = std::find_if(channels_.begin(), channels_.end(), [&](const Channel& x) { return x.node == n && x.what == t.what; });
            if (at == channels_.end()) {
                Channel x{n, t.what, 0, {}, std::vector<const Moves::Track*>(moves_->clips.size())};
                const float* f = field(*n, t.what);
                const Graphic* g = n->graphic();
                x.usual = f ? *f : t.what == "m_IsActive" ? n->active : t.what == "m_Enabled" ? (g ? g->on : 1) : t.what == "rotation.z" ? std::sin(n->turn * 0.00872664626f)
                    : t.what == "rotation.w" ? std::cos(n->turn * 0.00872664626f) : 0;
                if (t.what == "m_Sprite" && n->image) x.picture = n->image->sprite;
                channels_.push_back(x);
                at = channels_.end() - 1;
            }
            at->tracks[c] = &t;
        }
    restart();
}

void Animator::restart() {
    values_.clear();
    for (auto& v : moves_->values) values_[v.first] = v.second.second;
    now_ = {moves_->first, 0};
    next_ = {};
}

void Animator::at(float part) {
    now_.time = part * length(now_.step);
    next_ = {};
    apply();
}

void Animator::play(const std::string& name) {
    for (size_t i = 0; i < moves_->steps.size(); ++i) if (moves_->steps[i].name == name) { now_ = {(int)i, 0}; next_ = {}; }
}

void Animator::set(const std::string& name, float v) { if (moves_->values.count(name)) values_[name] = v; }
const std::string& Animator::step() const { return moves_->steps[(size_t)(next_.step >= 0 ? next_.step : now_.step)].name; }
float Animator::length(int step) const { const int c = moves_->steps[(size_t)step].clip; return c < 0 ? 1 : std::max(0.001f, moves_->clips[(size_t)c].length); }
float Animator::part() const { const Now& n = next_.step >= 0 ? next_ : now_; return n.time / length(n.step); }

const Moves::Way* Animator::leaves(float before) {
    const auto open = [&](const Moves::Way& w) {
        for (const Moves::Condition& c : w.when) {
            const float v = values_[c.name];
            const bool ok = c.how == 1 ? v != 0 : c.how == 2 ? v == 0 : c.how == 3 ? v > c.value : c.how == 4 ? v < c.value : c.how == 6 ? v == c.value : v != c.value;
            if (!ok) return false;
        }
        if (w.end < 0) return !w.when.empty();
        const float a = before / length(now_.step), b = now_.time / length(now_.step);
        if (w.end >= 1 || moves_->steps[(size_t)now_.step].clip < 0) return b >= w.end;
        return std::floor(b - w.end) > std::floor(a - w.end) || (a <= 0 && b >= w.end);       // passes it in every round
    };
    for (const Moves::Way& w : moves_->anywhere) if ((w.again || w.to != now_.step) && open(w)) return &w;
    for (const Moves::Way& w : moves_->steps[(size_t)now_.step].ways) if (open(w)) return &w;
    return nullptr;
}

void Animator::update(float dt) {
    dt *= speed;
    auto pace = [&](int step) {
        const Moves::Step& s = moves_->steps[(size_t)step];
        if (s.by.empty()) return s.speed;
        auto v = values_.find(s.by);
        return v == values_.end() ? s.speed : s.speed * v->second;
    };
    const float before = now_.time;
    now_.time += dt * pace(now_.step);
    if (event && moves_->steps[(size_t)now_.step].clip >= 0) {
        const Moves::Clip& c = moves_->clips[(size_t)moves_->steps[(size_t)now_.step].clip];
        for (auto& e : c.events) if (before <= e.first && now_.time > e.first) event(e.second);
    }
    if (next_.step >= 0) {
        next_.time += dt * pace(next_.step);
        blend_ += dt;
        if (blend_ >= blending_) { now_ = next_; next_ = {}; }
    } else if (const Moves::Way* w = leaves(before)) {
        for (const Moves::Condition& c : w->when) if (moves_->values.at(c.name).first == 9) values_[c.name] = 0;
        next_ = {w->to, w->offset * length(w->to)};
        blend_ = 0;
        blending_ = w->fixed ? w->length : w->length * length(now_.step);
        if (blending_ <= 0) { now_ = next_; next_ = {}; }
    }
    apply();
}

float Animator::value(const Channel& c, const Now& n, bool& there) const {
    const Moves::Step& s = moves_->steps[(size_t)n.step];
    const Moves::Track* t = s.clip < 0 ? nullptr : c.tracks[(size_t)s.clip];
    there = t || !s.keep;
    if (!t) return c.usual;
    const Moves::Clip& clip = moves_->clips[(size_t)s.clip];
    float at = n.time;
    if (clip.length > 0) at = clip.repeats ? std::fmod(at, clip.length) : std::min(at, clip.length);
    at += clip.begin;
    const Moves::Key* k = &t->keys[0];
    for (const Moves::Key& o : t->keys) { if (o.t > at + 1e-5f) break; k = &o; }
    if (!k->text.empty()) return (float)(k - t->keys.data());
    const float d = std::max(0.f, at - k->t);
    return ((k->a * d + k->b) * d + k->c) * d + k->d;
}

void Animator::apply() {
    std::map<Node*, std::pair<float, float>> turns;
    for (Channel& c : channels_) {
        bool a, b = false;
        float v = value(c, now_, a);
        const bool later = next_.step >= 0;
        const float w = later ? std::clamp(blend_ / blending_, 0.f, 1.f) : 0;
        const float n = later ? value(c, next_, b) : 0;
        if (!a && !b) continue;
        if (c.what == "m_Sprite") {
            const Now& s = w > 0.5f ? next_ : now_;
            const int clip = moves_->steps[(size_t)s.step].clip;
            const Moves::Track* t = clip < 0 ? nullptr : c.tracks[(size_t)clip];
            if (c.node->image) c.node->image->sprite = t ? t->keys[(size_t)(w > 0.5f ? n : v)].text.substr(2) : c.picture;
            continue;
        }
        if (c.what == "m_IsActive" || c.what == "m_Enabled") {      // no half way: on as soon as one of them wants it
            const bool on = (a && v > 0.5f) || (b && n > 0.5f);
            if (c.what == "m_IsActive") c.node->active = on; else if (Graphic* g = c.node->graphic()) g->on = on;
            continue;
        }
        if (later && b) v = a ? v + (n - v) * w : n;
        if (c.what == "rotation.z") turns[c.node].first = v;
        else if (c.what == "rotation.w") turns[c.node].second = v;
        else if (float* f = field(*c.node, c.what)) *f = v;
    }
    for (auto& t : turns) t.first->turn = 2 * std::atan2(t.second.first, t.second.second) * 57.2957795f;
}

void attach(Node& root, const std::map<int, std::shared_ptr<const Moves>>& all) {
    root.each([&](Node& n) { const auto m = all.find(n.movesId); if (m != all.end()) n.moves = m->second; });
}

void Stage::move(Node& n, float dt) {
    if (!n.active) {                        // begins anew when it is seen again
        n.each([](Node& k) { if (k.animator) { k.animator->restart(); if (k.button) k.button->shown = -1; } });
        return;
    }
    if (n.moves && !n.animator) n.animator = std::make_unique<Animator>(n, n.moves);
    if (n.animator) n.animator->update(dt);
    for (auto& k : n.kids) move(*k, dt);
}

} // namespace playlink::ugui
