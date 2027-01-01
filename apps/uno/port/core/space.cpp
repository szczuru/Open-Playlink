#include "space.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace uno {

// --- numbers

float V3::length() const { return std::sqrt(dot(*this)); }

Quat Quat::operator*(const Quat& o) const {
    return {w * o.x + x * o.w + y * o.z - z * o.y, w * o.y - x * o.z + y * o.w + z * o.x, w * o.z + x * o.y - y * o.x + z * o.w, w * o.w - x * o.x - y * o.y - z * o.z};
}
V3 Quat::operator*(const V3& v) const { const Mat m = Mat::of({}, *this, {1, 1, 1}); return m(v); }
Quat Quat::about(const V3& a, float degrees) {
    const float h = degrees * 0.00872664626f, n = std::max(1e-6f, a.length()), s = std::sin(h) / n;
    return {a.x * s, a.y * s, a.z * s, std::cos(h)};
}
Quat Quat::euler(float x, float y, float z) { return about({0, 1, 0}, y) * about({1, 0, 0}, x) * about({0, 0, 1}, z); }
Quat mix(const Quat& a, const Quat& b, float t) {
    const float d = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w, k = d < 0 ? -t : t;
    Quat q{a.x * (1 - t) + b.x * k, a.y * (1 - t) + b.y * k, a.z * (1 - t) + b.z * k, a.w * (1 - t) + b.w * k};
    const float n = std::max(1e-6f, std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w));
    return {q.x / n, q.y / n, q.z / n, q.w / n};
}

Mat Mat::operator*(const Mat& o) const {
    Mat r;
    for (int i = 0; i < 3; ++i) {
        const float a = m[i * 4], b = m[i * 4 + 1], c = m[i * 4 + 2];
        for (int j = 0; j < 4; ++j) r.m[i * 4 + j] = a * o.m[j] + b * o.m[4 + j] + c * o.m[8 + j];
        r.m[i * 4 + 3] += m[i * 4 + 3];
    }
    return r;
}
Mat Mat::inverse() const {
    const float a = m[0], b = m[1], c = m[2], d = m[4], e = m[5], f = m[6], g = m[8], h = m[9], i = m[10];
    const float det = a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g), k = std::fabs(det) < 1e-20f ? 0 : 1 / det;
    Mat r;
    r.m[0] = (e * i - f * h) * k; r.m[1] = (c * h - b * i) * k; r.m[2] = (b * f - c * e) * k;
    r.m[4] = (f * g - d * i) * k; r.m[5] = (a * i - c * g) * k; r.m[6] = (c * d - a * f) * k;
    r.m[8] = (d * h - e * g) * k; r.m[9] = (b * g - a * h) * k; r.m[10] = (a * e - b * d) * k;
    for (int n = 0; n < 3; ++n) r.m[n * 4 + 3] = -(r.m[n * 4] * m[3] + r.m[n * 4 + 1] * m[7] + r.m[n * 4 + 2] * m[11]);
    return r;
}
Mat Mat::of(const V3& p, const Quat& q, const V3& s) {
    Mat r;
    r.m[0] = (1 - 2 * (q.y * q.y + q.z * q.z)) * s.x; r.m[1] = 2 * (q.x * q.y - q.z * q.w) * s.y; r.m[2] = 2 * (q.x * q.z + q.y * q.w) * s.z; r.m[3] = p.x;
    r.m[4] = 2 * (q.x * q.y + q.z * q.w) * s.x; r.m[5] = (1 - 2 * (q.x * q.x + q.z * q.z)) * s.y; r.m[6] = 2 * (q.y * q.z - q.x * q.w) * s.z; r.m[7] = p.y;
    r.m[8] = 2 * (q.x * q.z - q.y * q.w) * s.x; r.m[9] = 2 * (q.y * q.z + q.x * q.w) * s.y; r.m[10] = (1 - 2 * (q.x * q.x + q.y * q.y)) * s.z; r.m[11] = p.z;
    return r;
}

Colour Colour::hex(const std::string& s) {
    float v[4] = {1, 1, 1, 1};
    for (size_t i = 0; i < 4 && i * 2 + 2 <= s.size(); ++i) v[i] = (float)std::strtol(s.substr(i * 2, 2).c_str(), nullptr, 16) / 255;
    return {v[0], v[1], v[2], v[3]};
}

// --- objects

Node::Node() = default;
Node::~Node() = default;

static Node* below(Node& n, const std::string& path) {
    const size_t cut = path.find('/');
    const std::string name = path.substr(0, cut);
    std::vector<Node*> level;
    for (auto& k : n.kids) level.push_back(k.get());
    while (!level.empty()) {                                // the nearest first
        std::vector<Node*> next;
        for (Node* k : level) {
            if (k->name == name) { if (cut == std::string::npos) return k; if (Node* f = below(*k, path.substr(cut + 1))) return f; }
            for (auto& c : k->kids) next.push_back(c.get());
        }
        level.swap(next);
    }
    return nullptr;
}
Node* Node::find(const std::string& path) { return below(*this, path); }
Node& Node::at(const std::string& path) {
    static Node none;
    Node* n = find(path);
    if (n) return *n;
    none.kids.clear(); none.tap = nullptr;
    return none;
}
Node& Node::kid(const std::string& name) {
    for (auto& k : kids) if (k->name == name) return *k;
    return at("\n");
}
Node* Node::number(int wanted) {
    if (wanted < 0) return nullptr;
    if (id == wanted) return this;
    for (auto& k : kids) if (Node* n = k->number(wanted)) return n;
    return nullptr;
}
bool Node::visible() const { for (const Node* n = this; n; n = n->parent) if (!n->on) return false; return true; }
Node& Node::add(std::unique_ptr<Node> child) { child->parent = this; kids.push_back(std::move(child)); return *kids.back(); }
Node& Node::empty(const std::string& n) { auto k = std::make_unique<Node>(); k->name = n; return add(std::move(k)); }
void Node::play(const std::string& step) { if (animator) animator->play(step); }
void Node::trigger(const std::string& n) { if (animator) animator->set(n, 1); }

// --- animations

static float* field(Node& n, const std::string& what) {
    const size_t dot = what.rfind('.');
    const char last = what.back();
    const int c = last == 'r' ? 0 : last == 'g' ? 1 : last == 'b' ? 2 : 3;
    const std::string name = what.substr(0, dot);
    V3* v = name == "m_LocalPosition" ? &n.p : name == "scale" ? &n.s : nullptr;
    if (v) return last == 'x' ? &v->x : last == 'y' ? &v->y : &v->z;
    if (name == "rotation") return last == 'x' ? &n.q.x : last == 'y' ? &n.q.y : last == 'z' ? &n.q.z : &n.q.w;
    if (name == "mColor" || name == "m_Color") return &n.colour.r + c;
    if (name == "material._Color") return &n.ownOnce.r + c;
    if (name == "material._TintColor") return &n.ownTwice.r + c;
    if (what == "mFillAmount") return &n.fill;
    return nullptr;
}

static Node* byWay(Node& n, const std::string& way) {
    if (way.empty()) return &n;
    for (auto& k : n.kids) {
        if (k->name == way) return k.get();
        if (way.size() > k->name.size() && way[k->name.size()] == '/' && !way.compare(0, k->name.size(), k->name)) if (Node* f = byWay(*k, way.substr(k->name.size() + 1))) return f;
    }
    return nullptr;
}

static float valueAt(const Clip& clip, const Clip::Track& t, float time) {
    if (clip.length > 0) time = clip.repeats ? std::fmod(std::max(0.f, time), clip.length) : std::min(time, clip.length);
    time += clip.begin;
    auto k = std::upper_bound(t.keys.begin(), t.keys.end(), time + 1e-5f, [](float v, const Clip::Key& o) { return v < o.t; });
    if (k != t.keys.begin()) --k;
    const float d = std::max(0.f, time - k->t);
    return ((k->a * d + k->b) * d + k->c) * d + k->d;
}

// What an animation writes: most of it numbers, some of it states of the object.
static void put(Node& n, const std::string& what, float v) {
    if (what == "m_IsActive") { n.on = v > 0.5f; return; }
    if (what == "m_Enabled") { n.hidden = v <= 0.5f; return; }
    if (what == "mWidth") { n.w = v; return; }
    if (what == "mHeight") { n.h = v; return; }
    if (what.compare(0, 9, "material.") == 0) { if (what[10] == 'T') n.doubledTint = true; else n.tinted = true; }
    if (float* f = field(n, what)) *f = v;
}
static float get(Node& n, const std::string& what) {
    if (what == "m_IsActive") return n.on;
    if (what == "m_Enabled") return !n.hidden;
    if (what == "mWidth") return n.w;
    if (what == "mHeight") return n.h;
    if (float* f = field(n, what)) return *f;
    return 0;
}

Player::Player(Node& root, std::shared_ptr<const Clip> clip) : clip_(std::move(clip)) {
    if (clip_) for (auto& t : clip_->tracks) if (Node* n = byWay(root, t.way)) parts_.push_back({n, &t});
}
void Player::apply(float time) const { for (auto& p : parts_) put(*p.first, p.second->what, valueAt(*clip_, *p.second, time)); }

Animator::Animator(Node& root, std::shared_ptr<const Moves> moves) : moves_(std::move(moves)) {
    for (size_t c = 0; c < moves_->clips.size(); ++c) {
        if (!moves_->clips[c]) continue;
        for (const Clip::Track& t : moves_->clips[c]->tracks) {
            Node* n = byWay(root, t.way);
            if (!n) continue;
            auto at = std::find_if(channels_.begin(), channels_.end(), [&](const Channel& x) { return x.node == n && x.what == t.what; });
            if (at == channels_.end()) {
                channels_.push_back({n, t.what, get(*n, t.what), std::vector<const Clip::Track*>(moves_->clips.size())});
                at = channels_.end() - 1;
            }
            at->tracks[c] = &t;
        }
    }
    restart();
}

void Animator::restart() {
    values_.clear();
    for (auto& v : moves_->values) values_[v.first] = v.second.second;
    now_ = moves_->first; time_ = 0; next_ = -1;
}
void Animator::play(const std::string& name) { for (size_t i = 0; i < moves_->steps.size(); ++i) if (moves_->steps[i].name == name) { now_ = (int)i; time_ = 0; next_ = -1; apply(); return; } }
bool Animator::has(const std::string& name) const { for (auto& s : moves_->steps) if (s.name == name) return true; return false; }
void Animator::set(const std::string& name, float v) { if (moves_->values.count(name)) values_[name] = v; }
const std::string& Animator::step() const { return moves_->steps[(size_t)(next_ >= 0 ? next_ : now_)].name; }
float Animator::length(int step) const {
    const int c = moves_->steps[(size_t)step].clip;
    return c < 0 || !moves_->clips[(size_t)c] ? 1 : std::max(0.001f, moves_->clips[(size_t)c]->length);
}
float Animator::part() const { return next_ >= 0 ? nextTime_ / length(next_) : time_ / length(now_); }

bool Animator::open(const Moves::Way& w, float before) {
    for (const Moves::Condition& c : w.when) {
        const float v = values_[c.name];
        const bool ok = c.how == 1 ? v != 0 : c.how == 2 ? v == 0 : c.how == 3 ? v > c.value : c.how == 4 ? v < c.value : c.how == 6 ? v == c.value : v != c.value;
        if (!ok) return false;
    }
    if (w.end < 0) return !w.when.empty();
    const float a = before / length(now_), b = time_ / length(now_);
    if (w.end >= 1 || moves_->steps[(size_t)now_].clip < 0) return b >= w.end;
    return std::floor(b - w.end) > std::floor(a - w.end) || (a <= 0 && b >= w.end);
}
const Moves::Way* Animator::leaves(float before) {
    for (const Moves::Way& w : moves_->anywhere) if ((w.again || w.to != now_) && open(w, before)) return &w;
    for (const Moves::Way& w : moves_->steps[(size_t)now_].ways) if (open(w, before)) return &w;
    return nullptr;
}

void Animator::update(float dt) {
    dt *= speed;
    const float before = time_;
    time_ += dt * moves_->steps[(size_t)now_].speed;
    const int c = moves_->steps[(size_t)now_].clip;
    if (event && c >= 0 && moves_->clips[(size_t)c]) for (auto& e : moves_->clips[(size_t)c]->events) if (before <= e.first && time_ > e.first) event(e.second);
    if (next_ >= 0) {
        nextTime_ += dt * moves_->steps[(size_t)next_].speed;
        blend_ += dt;
        if (blend_ >= blending_) { now_ = next_; time_ = nextTime_; next_ = -1; }
    } else if (const Moves::Way* w = leaves(before)) {
        for (const Moves::Condition& o : w->when) { auto v = moves_->values.find(o.name); if (v != moves_->values.end() && v->second.first == 9) values_[o.name] = 0; }
        next_ = w->to; nextTime_ = w->offset * length(w->to); blend_ = 0;
        blending_ = w->fixed ? w->length : w->length * length(now_);
        if (blending_ <= 0) { now_ = next_; time_ = nextTime_; next_ = -1; }
    }
    apply();
}

float Animator::value(const Channel& c, int step, float time, bool& there) const {
    const Moves::Step& s = moves_->steps[(size_t)step];
    const Clip::Track* t = s.clip < 0 ? nullptr : c.tracks[(size_t)s.clip];
    there = t || !s.keep;
    return t ? valueAt(*moves_->clips[(size_t)s.clip], *t, time) : c.usual;
}

void Animator::apply() {
    std::vector<std::pair<Node*, Quat>> starts;
    for (Channel& c : channels_) {
        bool a = false, b = false;
        float v = value(c, now_, time_, a);
        if (next_ >= 0) {
            const float n = value(c, next_, nextTime_, b), w = blending_ > 0 ? std::min(1.f, blend_ / blending_) : 1;
            if (c.what == "m_IsActive" || c.what == "m_Enabled") v = (a && v > 0.5f) || (b && n > 0.5f);
            else if (b) v = a ? v + (n - v) * w : n;
        }
        if (a || b) put(*c.node, c.what, v);
    }
    for (Channel& c : channels_) if (c.what == "rotation.w") {
        Quat& q = c.node->q;
        const float n = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
        if (n > 1e-4f) q = {q.x / n, q.y / n, q.z / n, q.w / n};
    }
}

// --- files

static void index(const std::vector<uint8_t>& all, std::map<std::string, std::pair<size_t, size_t>>& to) {
    for (size_t at = 0; at < all.size();) {
        const uint8_t* end = (const uint8_t*)std::memchr(all.data() + at, '\n', all.size() - at);
        const size_t stop = end ? (size_t)(end - all.data()) : all.size();
        if (const uint8_t* tab = (const uint8_t*)std::memchr(all.data() + at, '\t', stop - at)) {
            const size_t t = (size_t)(tab - all.data());
            to[std::string((const char*)all.data() + at, t - at)] = {t + 1, stop - t - 1};
        }
        at = stop + 1;
    }
}

static Colour colourOf(const Json& j, Colour usual) {
    auto& v = j.items();
    return v.size() < 4 ? usual : Colour{v[0].asFloat(), v[1].asFloat(), v[2].asFloat(), v[3].asFloat()};
}

bool Space::read(const std::string& folder, std::function<std::string(const std::string&)> words) {
    words_ = std::move(words);
    std::vector<uint8_t> b;
    if (!readFile(folder + "trees.txt", treeText_) || !readFile(folder + "moves.txt", moveText_) || !readFile(folder + "meshes.bin", meshData_) || !readFile(folder + "scene.json", b)) return false;
    data_ = Json::parse((const char*)b.data(), b.size());
    index(treeText_, trees_);
    index(moveText_, moves_);
    for (auto& n : data_["named"].members()) if (n.second.type() == Json::Number) named_[n.first] = n.second.asInt(-1);
    for (auto& p : data_["pictures"].members()) {
        auto& v = p.second.items();
        if (v.size() < 3) continue;
        Size s{v[0].asString(), v[1].asFloat(), v[2].asFloat(), {}, {}};
        for (size_t i = 0; i < 4 && v.size() >= 11; ++i) { s.border[i] = v[3 + i].asFloat(); s.pad[i] = v[7 + i].asFloat(); }
        sizes_[p.first] = s;
    }
    for (auto& m : data_["materials"].items()) {
        Material o;
        o.name = m["n"].asString(); o.kind = m["k"].asInt(); o.texture = m["t"].asString();
        o.once = colourOf(m["c"], {}); o.twice = colourOf(m["d"], o.twice); o.doubled = !m["d"].isNull(); o.shape = o.kind == Material::Solid || !m["s"].isNull();
        for (size_t i = 0; i < 4 && m["o"].items().size() == 4; ++i) o.place[i] = m["o"].items()[i].asFloat();
        materials_.push_back(o);
    }
    meshes_.resize(data_["meshes"].items().size());
    return !trees_.empty();
}

const Mesh& Space::mesh(int number) {
    static const Mesh none;
    if (number < 0 || number >= (int)meshes_.size()) return none;
    Mesh& m = meshes_[(size_t)number];
    if (!m.corners.empty()) return m;
    const Json& j = data_["meshes"].items()[(size_t)number];
    const size_t at = (size_t)j["at"].asInt(), count = (size_t)j["v"].asInt();
    if (at + count * sizeof(Mesh::Corner) > meshData_.size()) return none;
    m.name = j["n"].asString();
    m.size = j["s"].asFloat(1);
    m.corners.resize(count);
    std::memcpy(m.corners.data(), meshData_.data() + at, count * sizeof(Mesh::Corner));
    size_t p = at + count * sizeof(Mesh::Corner);
    for (auto& t : j["t"].items()) {
        const size_t n = (size_t)t.asInt() * 3;
        std::vector<uint16_t> part(n);
        if (p + n * 2 > meshData_.size()) break;
        std::memcpy(part.data(), meshData_.data() + p, n * 2);
        p += n * 2;
        for (uint16_t& c : part) if (c >= count) c = 0;
        m.parts.push_back(std::move(part));
    }
    for (auto& b : j["b"].items()) { Mat o; for (size_t i = 0; i < 12 && i < b.items().size(); ++i) o.m[i] = b.items()[i].asFloat(); m.binds.push_back(o); }
    int low[3] = {32767, 32767, 32767}, high[3] = {-32767, -32767, -32767};
    for (auto& c : m.corners) for (int i = 0; i < 3; ++i) { low[i] = std::min(low[i], (int)c.p[i]); high[i] = std::max(high[i], (int)c.p[i]); }
    float span[3], k = m.size / 32767;
    for (int i = 0; i < 3; ++i) span[i] = (float)(high[i] - low[i]);
    m.middle = {(float)(low[0] + high[0]) * k / 2, (float)(low[1] + high[1]) * k / 2, (float)(low[2] + high[2]) * k / 2};
    // Flat things hide nothing of their own.
    m.deep = std::min({span[0], span[1], span[2]}) > 0.06f * std::max({span[0], span[1], span[2]});
    return m;
}

std::string Space::line(const std::map<std::string, std::pair<size_t, size_t>>& where, const std::vector<uint8_t>& all, const std::string& key) const {
    auto i = where.find(key);
    return i == where.end() ? std::string() : std::string((const char*)all.data() + i->second.first, i->second.second);
}

std::shared_ptr<const Clip> Space::clip(int number) {
    if (number < 0) return nullptr;
    auto& kept = readClips_[number];
    if (kept) return kept;
    const Json c = Json::parse(line(moves_, moveText_, "c" + std::to_string(number)));
    auto o = std::make_shared<Clip>();
    o->name = c["n"].asString(); o->length = c["l"].asFloat(); o->begin = c["b"].asFloat(); o->repeats = c["r"].asInt() != 0;
    for (auto& k : c["k"].items()) {
        auto& v = k.items();
        if (v.size() != 3) continue;
        Clip::Track t{v[0].asString(), v[1].asString(), {}};
        for (auto& key : v[2].items()) { auto& n = key.items(); if (n.size() == 5) t.keys.push_back({n[0].asFloat(), n[1].asFloat(), n[2].asFloat(), n[3].asFloat(), n[4].asFloat()}); }
        if (!t.keys.empty()) o->tracks.push_back(std::move(t));
    }
    for (auto& e : c["e"].items()) if (e.items().size() == 2) o->events.push_back({e.items()[0].asFloat(), e.items()[1].asString()});
    return kept = o;
}

std::shared_ptr<const Moves> Space::moves(int number) {
    auto& kept = readMoves_[number];
    if (kept) return kept;
    const Json j = Json::parse(line(moves_, moveText_, "a" + std::to_string(number)));
    auto m = std::make_shared<Moves>();
    m->first = j["d"].asInt();
    for (auto& v : j["p"].members()) if (v.second.items().size() == 2) m->values[v.first] = {v.second.items()[0].asInt(), v.second.items()[1].asFloat()};
    const auto way = [](const Json& w) {
        Moves::Way o{-1, 0, 0, -1, false, {}, false};
        auto& v = w.items();
        if (v.size() < 7) return o;
        o.to = v[0].asInt(); o.length = v[1].asFloat(); o.offset = v[2].asFloat(); o.end = v[3].asFloat(); o.fixed = v[4].asInt() != 0; o.again = v[6].asInt() != 0;
        for (auto& c : v[5].items()) if (c.items().size() == 3) o.when.push_back({c.items()[0].asInt(), c.items()[1].asString(), c.items()[2].asFloat()});
        return o;
    };
    for (auto& w : j["any"].items()) m->anywhere.push_back(way(w));
    for (auto& s : j["s"].items()) {
        m->steps.push_back({s["n"].asString(), s["c"].asInt(-1), s["v"].asFloat(1), s["keep"].asInt() != 0, {}});
        for (auto& w : s["t"].items()) m->steps.back().ways.push_back(way(w));
    }
    for (auto& c : j["clips"].items()) m->clips.push_back(clip(c.asInt(-1)));
    for (auto& s : m->steps) if (s.clip >= (int)m->clips.size() || (s.clip >= 0 && !m->clips[(size_t)s.clip])) s.clip = -1;
    const auto bad = [&](const Moves::Way& w) { return w.to < 0 || w.to >= (int)m->steps.size(); };
    for (auto& s : m->steps) s.ways.erase(std::remove_if(s.ways.begin(), s.ways.end(), bad), s.ways.end());
    m->anywhere.erase(std::remove_if(m->anywhere.begin(), m->anywhere.end(), bad), m->anywhere.end());
    if (m->first < 0 || m->first >= (int)m->steps.size()) m->first = 0;
    return kept = m;
}

static V3 vector(const Json& j, V3 usual) { auto& v = j.items(); return v.size() < 3 ? usual : V3{v[0].asFloat(), v[1].asFloat(), v[2].asFloat()}; }

std::unique_ptr<Node> Space::make(const Json& j, Node* parent) {
    auto made = std::make_unique<Node>();
    Node& n = *made;
    n.parent = parent;
    n.name = j["n"].asString();
    n.id = j["i"].asInt(-1);
    n.p = vector(j["p"], {});
    n.s = vector(j["s"], {1, 1, 1});
    if (j["q"].items().size() == 4) { auto& v = j["q"].items(); n.q = {v[0].asFloat(), v[1].asFloat(), v[2].asFloat(), v[3].asFloat()}; }
    n.on = j["off"].isNull();
    n.hidden = !j["hid"].isNull();
    if (j["w"].items().size() == 4) {
        auto& v = j["w"].items();
        n.kind = !j["f"].isNull() ? Node::Label : !j["img"].isNull() ? Node::Sprite : Node::Area;
        n.w = v[0].asFloat(); n.h = v[1].asFloat(); n.depth = v[2].asInt(); n.pivot = v[3].asInt();
    }
    if (!j["c"].isNull()) n.colour = Colour::hex(j["c"].asString());
    n.picture = j["img"].asString();
    if (n.kind == Node::Sprite && n.picture.compare(0, 2, "t_") == 0) n.kind = Node::Texture;
    if (n.kind == Node::Sprite && n.picture.empty()) n.kind = Node::Texture;
    n.type = j["t"].asInt(); n.flip = j["flip"].asInt(); n.middle = j["mid"].isNull();
    if (j["fill"].items().size() == 3) { auto& v = j["fill"].items(); n.fillWay = v[0].asInt(); n.fill = v[1].asFloat(); n.fillBack = v[2].asInt() != 0; }
    for (size_t i = 0; i < 4 && j["uv"].items().size() == 4; ++i) n.uv[i] = j["uv"].items()[i].asFloat();
    n.text = j["txt"].asString(); n.key = j["key"].asString();
    n.size = j["f"].asInt(); n.overflow = j["ov"].asInt(); n.align = j["al"].asInt(); n.lines = j["ml"].asInt();
    if (j["ef"].items().size() == 4) { auto& v = j["ef"].items(); n.effect = v[0].asInt(); n.effectColour = Colour::hex(v[1].asString()); n.effectX = v[2].asFloat(); n.effectY = v[3].asFloat(); }
    if (j["sp"].items().size() == 2) { n.gapX = j["sp"].items()[0].asFloat(); n.gapY = j["sp"].items()[1].asFloat(); }
    if (auto& v = j["ratio"].items(); v.size() == 2) { n.shaped = v[0].asInt(); n.ratio = v[1].asFloat(); }
    if (j["a"].items().size() == 4) {
        n.anchored = j["ah"].asInt() == 1 ? 2 : 1;
        for (size_t i = 0; i < 4; ++i) { auto& v = j["a"].items()[i].items(); if (v.size() == 3) n.sides[i] = {v[0].asInt(), v[1].asFloat(), v[2].asFloat()}; }
    }
    if (auto& v = j["pan"].items(); v.size() >= 3) {
        n.panel = true; n.panelDepth = v[0].asInt(); n.alpha = v[1].asFloat(1); n.clipping = v[2].asInt();
        for (size_t i = 0; i < 4 && v.size() >= 9; ++i) n.clip[i] = v[3 + i].asFloat();
        for (size_t i = 0; i < 2 && v.size() >= 9; ++i) n.soft[i] = v[7 + i].asFloat();
    }
    if (j["box"].items().size() == 6) { n.box = true; for (size_t i = 0; i < 6; ++i) n.reach[i] = j["box"].items()[i].asFloat(); }
    if (j["btn"].isObject()) {
        n.button = std::make_unique<Node::Button>();
        const Json& b = j["btn"];
        n.button->usual = n.picture; n.button->pressed = b["p"].asString(); n.button->off = b["d"].asString();
        if (!b["pc"].isNull()) n.button->pressedColour = Colour::hex(b["pc"].asString());
        n.button->target = b["on"].asInt(-1);
    }
    n.heard = j["act"].asString();
    if (j["grid"].items().size() == 5) { n.grid[0] = j["grid"].items()[2].asFloat(); n.grid[1] = j["grid"].items()[3].asFloat(); }
    if (auto& v = j["tw"].items(); v.size() == 5) n.pulse = {true, v[0].asInt() != 0, v[1].asFloat(), std::max(0.01f, v[2].asFloat()), 0, vector(v[3], n.s), vector(v[4], n.s)};
    if (j["m"].items().size() == 2) { n.mesh = j["m"].items()[0].asInt(-1); for (auto& m : j["m"].items()[1].items()) n.materials.push_back(m.asInt(-1)); }
    for (auto& b : j["b"].items()) n.bones.push_back(b.asInt(-1));
    if (auto& v = j["sr"].items(); v.size() == 3) { n.piece = v[0].asString(); n.order = v[1].asInt(); n.colour = Colour::hex(v[2].asString()); }
    n.particles = j["ps"].asInt(-1);
    if (auto& v = j["cam"].items(); v.size() == 4) { n.camera = true; for (size_t i = 0; i < 3; ++i) n.view[i] = v[i].asFloat(); n.ground = Colour::hex(v[3].asString()); }
    n.moves = j["an"].asInt(-1); n.still = !j["still"].isNull();
    for (auto& k : j["o"].items()) n.kids.push_back(make(k, &n));
    return made;
}

std::unique_ptr<Node> Space::tree(const std::string& key) {
    auto i = readTrees_.find(key);
    if (i == readTrees_.end()) i = readTrees_.emplace(key, Json::parse(line(trees_, treeText_, key))).first;
    auto made = make(i->second, nullptr);
    Node& root = *made;
    root.each([&](Node& n) { for (int b : n.bones) n.boneNodes.push_back(root.number(b)); });
    root.each([&](Node& n) {
        // The colours of the materials, for animations that change only a part of them.
        if (!n.materials.empty() && n.materials[0] >= 0 && n.materials[0] < (int)materials_.size()) { n.ownOnce = materials_[(size_t)n.materials[0]].once; n.ownTwice = materials_[(size_t)n.materials[0]].twice; }
        if (n.moves >= 0) n.animator = std::make_unique<Animator>(n, moves(n.moves));
    });
    return made;
}

// --- seeing

View Space::view(Node& camera) const {
    View v;
    v.eye = camera.world().inverse();
    v.cx = window_.x + window_.w / 2; v.cy = window_.y + window_.h / 2;
    v.halfHeight = std::tan(camera.view[0] * 0.00872664626f);
    v.halfWidth = v.halfHeight * window_.w / std::max(1.f, window_.h);
    v.focus = window_.h / 2 / v.halfHeight;
    return v;
}

bool View::point(const V3& w, Vec& out, float* away) const {
    const V3 p = eye(w);
    if (away) *away = p.z;
    if (p.z < 0.05f) return false;
    out = {cx + p.x / p.z * focus, cy - p.y / p.z * focus};
    return true;
}

void Space::tick(Node& n, float dt) {
    if (!n.on) return;
    if (n.animator && !n.still) n.animator->update(dt);
    if (n.pulse.on) {
        Node::Pulse& u = n.pulse;
        u.time += dt;
        const float t = (u.time - u.delay) / u.length;
        if (t >= 0) { const float r = u.loop ? std::fmod(t, 2.f) : std::min(1.f, t); n.s = mix(u.from, u.to, r > 1 ? 2 - r : r); }
    }
    for (size_t i = 0; i < n.kids.size(); ++i) tick(*n.kids[i], dt);
}

static V3 corner(const Node& n, int i) {                    // left, right, bottom, top of a widget in its own units
    const float l = -(float)(n.pivot % 3) * 0.5f * n.w, b = -(1 - (float)(n.pivot / 3) * 0.5f) * n.h;
    return i == 0 ? V3{l, 0, 0} : i == 1 ? V3{l + n.w, 0, 0} : i == 2 ? V3{0, b, 0} : V3{0, b + n.h, 0};
}

void Space::arrange(Node& root, const View& v) {
    const Mat back = v.eye.inverse();
    struct Walk {
        Space& space; Node& root; const View& v; const Mat& back;
        void go(Node& n) {
            if (!n.on) return;
            if (n.anchored && n.parent && (n.anchored == 2 || n.stamp != space.stamp_)) {
                n.stamp = space.stamp_;
                const Mat up = n.parent->world(), down = up.inverse();
                const float away = v.eye(up({0, 0, n.p.z})).z;
                float at[4] = {n.p.x + corner(n, 0).x, n.p.x + corner(n, 1).x, n.p.y + corner(n, 2).y, n.p.y + corner(n, 3).y};
                for (int i = 0; i < 4; ++i) {
                    const Node::Side& s = n.sides[i];
                    if (s.id == -2) continue;
                    Node* to = s.id < 0 ? nullptr : root.number(s.id);
                    float ends[2];
                    for (int e = 0; e < 2; ++e) {
                        V3 p;
                        if (to && to->kind != Node::None && !(to->panel && !to->clipping)) p = down(to->world()(corner(*to, (i < 2 ? 0 : 2) + e)));
                        else if (to && to->panel && to->clipping) p = down(to->world()(i < 2 ? V3{to->clip[0] + (e ? 0.5f : -0.5f) * to->clip[2], 0, 0} : V3{0, to->clip[1] + (e ? 0.5f : -0.5f) * to->clip[3], 0}));
                        else p = down(back(i < 2 ? V3{(e ? 1.f : -1.f) * v.halfWidth * away, 0, away} : V3{0, (e ? 1.f : -1.f) * v.halfHeight * away, away}));
                        ends[e] = i < 2 ? p.x : p.y;
                    }
                    at[i] = ends[0] + (ends[1] - ends[0]) * s.part + s.plus;
                }
                n.w = std::floor(at[1] - at[0] + 0.5f); n.h = std::floor(at[3] - at[2] + 0.5f);
                n.p.x = at[0] + (at[1] - at[0]) * (float)(n.pivot % 3) * 0.5f;
                n.p.y = at[2] + (at[3] - at[2]) * (1 - (float)(n.pivot / 3) * 0.5f);
                if (n.shaped == 1 && n.ratio > 0) n.h = std::floor(n.w / n.ratio + 0.5f);
                if (n.shaped == 2 && n.ratio > 0) n.w = std::floor(n.h * n.ratio + 0.5f);
            }
            for (size_t i = 0; i < n.kids.size(); ++i) go(*n.kids[i]);
        }
    };
    Walk{*this, root, v, back}.go(root);
}

void Space::collect(Node& n, const Mat& m, const View& v, int layer, float away, int panel, float alpha, Rect clip, bool clipped, bool flat, std::vector<Item>& out, bool touch) {
    if (!n.on) return;
    layer += n.layer;
    alpha *= n.alpha;
    if (alpha < 0.004f) return;
    if (n.panel) {
        panel = n.panelDepth;
        if (!flat) { flat = true; away = v.eye({m.m[3], m.m[7], m.m[11]}).z; }
        if (n.clipping) {
            Vec a, b;
            if (!v.point(m({n.clip[0] - n.clip[2] / 2, n.clip[1] + n.clip[3] / 2, 0}), a) || !v.point(m({n.clip[0] + n.clip[2] / 2, n.clip[1] - n.clip[3] / 2, 0}), b)) return;
            Rect r{std::min(a.x, b.x), std::min(a.y, b.y), std::fabs(b.x - a.x), std::fabs(b.y - a.y)};
            if (clipped) { const float x0 = std::max(r.x, clip.x), y0 = std::max(r.y, clip.y), x1 = std::min(r.right(), clip.right()), y1 = std::min(r.bottom(), clip.bottom()); r = {x0, y0, std::max(0.f, x1 - x0), std::max(0.f, y1 - y0)}; }
            clip = r; clipped = true;
        }
    }
    const float mine = flat ? away : v.eye({m.m[3], m.m[7], m.m[11]}).z;
    if (touch) {
        if (n.box) {
            int depth = panel * 1000 + n.depth;             // a box that shows nothing counts as the lowest picture in it, or lies below all
            if (n.kind == Node::None) { int least = 1 << 30; n.each([&](Node& k) { if (k.kind != Node::None && k.visible()) least = std::min(least, k.depth); }); depth = least == 1 << 30 ? 0 : panel * 1000 + least; }
            out.push_back({layer, mine, 0, depth, 0, &n, m, alpha, clip, clipped});
        }
    } else if (!n.hidden) {
        if (n.kind > Node::Area && n.w > 0) out.push_back({layer, mine, panel, n.depth, 0, &n, m, alpha * n.colour.a, clip, clipped});
        else if (!n.piece.empty()) out.push_back({layer, mine, panel, 9999, n.order, &n, m, alpha * n.colour.a, clip, clipped});
        if (n.mesh >= 0) {
            const Mesh& x = mesh(n.mesh);
            const Node* b = n.boneNodes.empty() ? nullptr : n.boneNodes[0];
            out.push_back({layer, v.eye(b ? b->world()({}) : m(x.middle)).z, panel, flat ? n.depth : 0, 0, &n, m, alpha, clip, clipped});
        }
    }
    for (size_t i = 0; i < n.kids.size(); ++i) collect(*n.kids[i], m * n.kids[i]->local(), v, layer, away, panel, alpha, clip, clipped, flat, out, touch);
}

static bool before(int la, float aa, int pa, int da, int oa, int lb, float ab, int pb, int db, int ob) {
    if (la != lb) return la < lb;
    const int a = (int)std::lround(aa * 200), b = (int)std::lround(ab * 200);
    if (a != b) return a > b;                               // the farthest first
    if (pa != pb) return pa < pb;
    return da != db ? da < db : oa < ob;
}

void Space::draw(Node& root, const View& v, float alpha) {
    items_.clear();
    drawn = 0;
    collect(root, root.world(), v, 0, 0, 0, alpha, {}, false, false, items_, false);
    std::stable_sort(items_.begin(), items_.end(), [](const Item& a, const Item& b) { return before(a.layer, a.away, a.panel, a.depth, a.order, b.layer, b.away, b.panel, b.depth, b.order); });
    for (const Item& i : items_) {
        if (i.alpha < 0.004f && i.node->mesh < 0) continue;
        if (i.clipped) painter_.clip(i.clip);
        const Node& n = *i.node;
        if (n.kind == Node::Label) label(i, v);
        else if (n.kind > Node::Area) sprite(i, v);
        else if (!n.piece.empty()) piece(i, v);
        else mesh(i, v);
        if (i.clipped) painter_.unclip();
        if (n.kind > Node::Area && n.mesh >= 0) mesh(i, v);
    }
}

// Units of a flat thing to pixels: exact when it is parallel to the picture, else as it is in its middle.
bool Space::plane(const Item& i, const View& v, Matrix& out) const {
    Vec o, x, y;
    const Node& n = *i.node;
    const float w = std::max(1e-3f, n.w / 2), h = std::max(1e-3f, n.h / 2);
    if (!v.point(i.world({}), o) || !v.point(i.world({w, 0, 0}), x) || !v.point(i.world({0, h, 0}), y)) return false;
    out = {(x.x - o.x) / w, (x.y - o.y) / w, (y.x - o.x) / h, (y.y - o.y) / h, o.x, o.y};
    return true;
}

void Space::sprite(const Item& i, const View& v) {
    Node& n = *i.node;
    Matrix m;
    if ((n.picture.empty() && !n.own.texture) || !plane(i, v, m)) return;
    const Size none, *s = n.own.texture ? nullptr : picture(n.picture);
    if (!s) s = &none;
    const float w0 = n.w, h0 = n.h, reach = (w0 + h0) * std::max(std::hypot(m.a, m.b), std::hypot(m.c, m.d));
    if (m.tx + reach < window_.x || m.tx - reach > window_.right() || m.ty + reach < window_.y || m.ty - reach > window_.bottom()) return;
    const Picture p = n.own.texture ? n.own : s->file.empty() ? Picture{} : painter_.picture(s->file);
    if (!p.texture) return;
    Colour c = n.colour;
    if (n.button && n.button->down && n.button->pressed.empty()) c = c * n.button->pressedColour;
    c.a = i.alpha;
    const uint32_t tint = c.pack();
    const V3 left = corner(n, 0), low = corner(n, 2);
    float w = n.w, h = n.h, l = left.x, t = -(low.y + n.h);
    const bool whole = n.type == 0 || n.type == 3;
    if (n.kind == Node::Sprite && n.type != 2) {
        const float kx = whole && s->w ? w / (s->w + s->pad[0] + s->pad[2]) : 1, ky = whole && s->h ? h / (s->h + s->pad[1] + s->pad[3]) : 1;
        l += s->pad[0] * kx; t += s->pad[1] * ky;
        w -= (s->pad[0] + s->pad[2]) * kx; h -= (s->pad[1] + s->pad[3]) * ky;
    }
    m = m * Matrix::scale(1, -1);
    if ((n.type == 1 || n.type == 4) && s->w && s->border[0] + s->border[1] + s->border[2] + s->border[3] > 0) {
        const float margin[4] = {s->border[0] / s->w, s->border[1] / s->h, s->border[2] / s->w, s->border[3] / s->h};
        painter_.box(p, m, {l, t, w, h}, margin, s->w, s->h, tint, n.middle);
        return;
    }
    Rect from{n.uv[0], 1 - n.uv[1] - n.uv[3], n.uv[2], n.uv[3]};
    if (n.type == 2 && s->w > 1 && s->h > 1) {
        for (float y = 0; y < h; y += s->h) for (float x = 0; x < w; x += s->w) {
            const float cw = std::min(s->w, w - x), ch = std::min(s->h, h - y);
            painter_.image(p, m, {l + x, t + y, cw, ch}, tint, {0, 0, cw / s->w, ch / s->h});
        }
        return;
    }
    if (n.type == 3) {
        const float f = std::clamp(n.fill, 0.f, 1.f);
        if (n.fillWay > 1) { painter_.pie(p, m, {l, t, w, h}, n.fillWay, n.fillWay == 4 ? 2 : 0, f, !n.fillBack, tint); return; }
        if (n.fillWay == 0) { if (n.fillBack) { l += w * (1 - f); from.x += from.w * (1 - f); } w *= f; from.w *= f; }
        else { if (!n.fillBack) { t += h * (1 - f); from.y += from.h * (1 - f); } h *= f; from.h *= f; }
    }
    if (n.flip & 1) { from.x += from.w; from.w = -from.w; }
    if (n.flip & 2) { from.y += from.h; from.h = -from.h; }
    painter_.image(p, m, {l, t, w, h}, tint, from);
}

static std::string plain(const std::string& s) {            // without the marks of colours that NGUI knows
    std::string o;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '[') {
            const size_t end = s.find(']', i);
            if (end != std::string::npos && end - i <= 9) {
                const std::string in = s.substr(i + 1, end - i - 1);
                const bool hex = (in.size() == 6 || in.size() == 8) && in.find_first_not_of("0123456789abcdefABCDEF") == std::string::npos;
                if (hex || in == "-" || in == "b" || in == "/b" || in == "i" || in == "/i" || in == "u" || in == "/u" || in == "c" || in == "/c") { i = end; continue; }
            }
        }
        if (s[i] == '\\' && i + 1 < s.size() && s[i + 1] == 'n') { o += '\n'; ++i; continue; }
        if (s[i] != '\r') o += s[i];
    }
    return o;
}

const Fit& Space::fit(Node& n, const std::string& text) {
    if (!n.laid) n.laid = std::make_unique<Fit>();
    Fit& f = *n.laid;
    if (f.text == text && f.w == n.w && f.h == n.h && f.asked == n.size) return f;
    f.text = text; f.w = n.w; f.h = n.h; f.asked = n.size;
    const std::string said = plain(text);
    const int font = fonts.empty() ? 0 : fonts[0];
    float s = (float)n.size;
    const bool free = n.overflow == 2;
    for (int tries = 0; tries < 60; ++tries) {
        f.lines = painter_.lay(font, s, said, free ? 0 : n.w);
        bool fits = true;
        if (n.overflow == 0 || n.overflow == 3) for (auto& l : f.lines) if (l.cut || l.width > n.w + 0.5f) fits = false;
        if (n.overflow == 0) {
            if (n.lines && (int)f.lines.size() > n.lines) fits = false;
            if ((float)f.lines.size() * (s + n.gapY) - n.gapY > n.h + 0.5f) fits = false;
        }
        if (fits || n.overflow == 1 || free || s < 8) break;
        s = std::max(6.f, std::floor(s * 0.96f - 0.5f));
    }
    if (n.lines) while ((int)f.lines.size() > n.lines) f.lines.pop_back();
    if (n.overflow == 1) while (f.lines.size() > 1 && (float)f.lines.size() * (s + n.gapY) > n.h + s * 0.3f) f.lines.pop_back();
    f.size = s;
    return f;
}

void Space::label(const Item& i, const View& v) {
    Node& n = *i.node;
    Matrix m;
    const std::string text = n.key.empty() ? n.text : words_(n.key);
    if (text.empty() || fonts.empty() || !plane(i, v, m)) return;
    const Fit& f = fit(n, text);
    const float step = f.size + n.gapY, all = step * (float)f.lines.size() - n.gapY;
    const int column = n.align ? n.align - 1 : n.pivot % 3, row = n.pivot / 3;
    float w = n.w, l = corner(n, 0).x, top = -(corner(n, 2).y + n.h);
    if (n.overflow == 2) { w = 0; for (auto& x : f.lines) w = std::max(w, x.width); l = -(float)(n.pivot % 3) * 0.5f * w; top = row == 0 ? 0 : row == 1 ? -all / 2 : -all; }
    else if (n.overflow == 3) top = row == 0 ? 0 : row == 1 ? -all / 2 : -all;
    else top += (n.h - all) * (float)row * 0.5f;
    m = m * Matrix::scale(1, -1);
    // Where the letters of the font of the app stand in a line of NGUI: its bracket is in the middle.
    constexpr float kBase = 0.763f;
    const auto all4 = [&](float dx, float dy, uint32_t c) {
        float y = top;
        for (auto& x : f.lines) {
            painter_.line(fonts[0], f.size, x.text, m, l + (column == 1 ? (w - x.width) / 2 : column == 2 ? w - x.width : 0) + dx, y + f.size * kBase + dy, c);
            y += step;
        }
    };
    if (n.effect) {
        const uint32_t c = n.effectColour.pack(i.alpha);
        all4(n.effectX, n.effectY, c);
        if (n.effect > 1) { all4(-n.effectX, n.effectY, c); all4(n.effectX, -n.effectY, c); all4(-n.effectX, -n.effectY, c); }
    }
    Colour c = n.colour;
    c.a = i.alpha;
    all4(0, 0, c.pack());
}

void Space::piece(const Item& i, const View& v) {
    Node& n = *i.node;
    const Size* s = picture(n.piece);
    Matrix m;
    if (!s || !plane(i, v, m)) return;
    const Picture p = painter_.picture(s->file);
    Colour c = n.colour;
    c.a = i.alpha;
    painter_.image(p, m * Matrix::scale(1, -1), {-s->w / 2, -s->h / 2, s->w, s->h}, c.pack());
}

void Space::mesh(const Item& item, const View& v) {
    Node& n = *item.node;
    const Mesh& x = mesh(n.mesh);
    if (x.corners.empty() || n.materials.empty()) return;
    const size_t count = x.corners.size();
    spots_.resize(count);
    aways_.resize(count);
    const float k = x.size / 32767;
    const auto see = [&](size_t i, const V3& p) {
        aways_[i] = p.z;
        const float f = p.z > 0.05f ? v.focus / p.z : 0;
        spots_[i] = {v.cx + p.x * f, v.cy - p.y * f};
    };
    if (!x.binds.empty() && n.boneNodes.size() >= x.binds.size()) {
        Mat bones[16];
        const size_t many = std::min<size_t>(16, x.binds.size());
        for (size_t b = 0; b < many; ++b) bones[b] = v.eye * (n.boneNodes[b] ? n.boneNodes[b]->world() : item.world) * x.binds[b];
        for (size_t i = 0; i < count; ++i) {
            const Mesh::Corner& c = x.corners[i];
            const V3 p{(float)c.p[0] * k, (float)c.p[1] * k, (float)c.p[2] * k};
            V3 sum;
            if (c.weight[0] > 250) sum = bones[c.bone[0] & 15](p);
            else for (int w = 0; w < 4; ++w) if (c.weight[w]) sum = sum + bones[c.bone[w] & 15](p) * ((float)c.weight[w] / 255);
            see(i, sum);
        }
    } else {
        const Mat m = v.eye * item.world;
        for (size_t i = 0; i < count; ++i) { const Mesh::Corner& c = x.corners[i]; see(i, m({(float)c.p[0] * k, (float)c.p[1] * k, (float)c.p[2] * k})); }
    }
    for (size_t part = 0; part < x.parts.size(); ++part) {
        const int number = n.materials[std::min(part, n.materials.size() - 1)];
        if (number < 0 || number >= (int)materials_.size()) continue;
        const Material& mat = materials_[(size_t)number];
        const Size* s = picture(n.picture.empty() ? mat.texture : n.picture);        // the program may give it another picture
        if (!s) continue;
        Colour c = (n.tinted ? n.ownOnce : mat.once) * n.tint;
        if (mat.doubled) { const Colour d = n.doubledTint ? n.ownTwice : mat.twice; c = {c.r * d.r * 2, c.g * d.g * 2, c.b * d.b * 2, c.a * d.a * 2}; }
        if (mat.kind == Material::Solid) c.a = n.tint.a;
        c.a *= item.alpha;
        if (c.a < 0.004f) continue;
        const Picture p = painter_.picture(s->file);
        if (!p.texture) continue;
        corners_.clear();
        const auto& t = x.parts[part];
        const Rect& edge = item.clipped ? item.clip : window_;
        const auto shown = [&](size_t i) {
            const uint16_t a = t[i], b = t[i + 1], d = t[i + 2];
            if (aways_[a] < 0.05f || aways_[b] < 0.05f || aways_[d] < 0.05f) return false;
            // Solid things are not seen from behind.
            const float l = std::min({spots_[a].x, spots_[b].x, spots_[d].x}), r = std::max({spots_[a].x, spots_[b].x, spots_[d].x}), u = std::min({spots_[a].y, spots_[b].y, spots_[d].y}), o = std::max({spots_[a].y, spots_[b].y, spots_[d].y});
            if (r < edge.x || l > edge.right() || o < edge.y || u > edge.bottom()) return false;      // much of a hand lies below the picture
            const float side = (spots_[b].x - spots_[a].x) * (spots_[d].y - spots_[a].y) - (spots_[b].y - spots_[a].y) * (spots_[d].x - spots_[a].x);
            return mat.shape ? side > 0 : side != 0;
        };
        const auto put = [&](size_t i) {
            for (size_t j = 0; j < 3; ++j) {
                const uint16_t a = t[i + j];
                const Mesh::Corner& q = x.corners[a];
                corners_.push_back({spots_[a].x, spots_[a].y, (float)q.uv[0] / 8192 * mat.place[0] + mat.place[2], 1 - ((float)q.uv[1] / 8192 * mat.place[1] + mat.place[3])});
            }
        };
        if (x.deep && mat.shape) {
            std::vector<std::pair<float, size_t>> order;
            for (size_t i = 0; i + 2 < t.size(); i += 3) if (shown(i)) order.push_back({aways_[t[i]] + aways_[t[i + 1]] + aways_[t[i + 2]], i});
            std::sort(order.begin(), order.end(), [](auto& a, auto& b) { return a.first > b.first; });
            for (auto& o : order) put(o.second);
        } else for (size_t i = 0; i + 2 < t.size(); i += 3) if (shown(i)) put(i);
        drawn += (int)corners_.size() / 3;
        painter_.triangles(p, corners_.data(), (int)corners_.size(), c.pack(), mat.kind == Material::Add);
    }
}

// --- touching

static bool inside(const Node& n, const Mat& m, const View& v, float x, float y) {
    // The finger's ray in the units of the collider.
    const Mat back = (v.eye * m).inverse();
    const V3 from = back({0, 0, 0}), to = back({(x - v.cx) / v.focus, (v.cy - y) / v.focus, 1}), d = to - from;
    float near = 0, far = 1e9f;
    const float o[3] = {from.x, from.y, from.z}, r[3] = {d.x, d.y, d.z};
    for (int i = 0; i < 3; ++i) {
        const float half = std::max(n.reach[i], 1e-3f) / 2, low = n.reach[3 + i] - half, high = n.reach[3 + i] + half;
        if (std::fabs(r[i]) < 1e-12f) { if (o[i] < low || o[i] > high) return false; continue; }
        const float a = (low - o[i]) / r[i], b = (high - o[i]) / r[i];
        near = std::max(near, std::min(a, b)); far = std::min(far, std::max(a, b));
    }
    return near <= far;
}

Node* Space::hit(Node& root, const View& v, float x, float y) {
    std::vector<Item> found;
    collect(root, root.world(), v, 0, 0, 0, 1, {}, false, false, found, true);
    const Item* best = nullptr;
    for (const Item& i : found) {
        if (i.clipped && (x < i.clip.x || y < i.clip.y || x > i.clip.right() || y > i.clip.bottom())) continue;
        if (!inside(*i.node, i.world, v, x, y)) continue;
        if (!best || !before(i.layer, i.away, i.panel, i.depth, 0, best->layer, best->away, best->panel, best->depth, 0)) best = &i;
    }
    return best ? best->node : nullptr;
}

bool Space::over(Node& n, const View& v, float x, float y) { return n.box && n.visible() && inside(n, n.world(), v, x, y); }

Rect Space::bounds(Node& n, const View& v) {
    const Mat m = n.world();
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (int i = 0; i < 8; ++i) {
        V3 p;
        if (n.kind != Node::None) p = {corner(n, i & 1).x, corner(n, 2 + (i >> 1 & 1)).y, 0};
        else p = {n.reach[3] + (i & 1 ? 0.5f : -0.5f) * n.reach[0], n.reach[4] + (i & 2 ? 0.5f : -0.5f) * n.reach[1], n.reach[5] + (i & 4 ? 0.5f : -0.5f) * n.reach[2]};
        Vec s;
        if (!v.point(m(p), s)) continue;
        x0 = std::min(x0, s.x); x1 = std::max(x1, s.x); y0 = std::min(y0, s.y); y1 = std::max(y1, s.y);
    }
    return x1 < x0 ? Rect{} : Rect{x0, y0, x1 - x0, y1 - y0};
}

} // namespace uno
