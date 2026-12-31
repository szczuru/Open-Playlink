#include "figure.hpp"
#include "../../../../shared/core/photo.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace melbits {

using namespace playlink;

namespace {
constexpr int kRamp = 64, kSpot = 64;                       // columns of the picture; size of the spot of shadow in it
constexpr float kNear = 0.05f, kDeep = 0.04f;               // the nearest that is seen; the deepest triangle
constexpr float kBehind = 1e6f;                             // depth of a shadow
constexpr int kPlain = -0x7FFFFFFF;                         // no place in the sheet

V3 three(const Json& j, V3 otherwise = {}) { auto& v = j.items(); return v.size() < 3 ? otherwise : V3{v[0].asFloat(), v[1].asFloat(), v[2].asFloat()}; }
V3 times(V3 a, V3 b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
}

// --- numbers ------------------------------------------------------------------

Turn operator*(const Turn& a, const Turn& b) {
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}

Turn mix(const Turn& a, const Turn& b, float t) {
    const float s = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w < 0 ? -t : t, r = 1 - t;
    Turn q{a.x * r + b.x * s, a.y * r + b.y * s, a.z * r + b.z * s, a.w * r + b.w * s};
    const float n = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    if (n < 1e-6f) return b;
    const float k = 1 / n;
    return {q.x * k, q.y * k, q.z * k, q.w * k};
}

Turn degrees(float x, float y, float z) {
    const float k = 3.14159265f / 360;
    const Turn a{std::sin(x * k), 0, 0, std::cos(x * k)}, b{0, std::sin(y * k), 0, std::cos(y * k)}, c{0, 0, std::sin(z * k), std::cos(z * k)};
    return b * a * c;
}

Pose Pose::of(V3 p, const Turn& q, V3 s) {
    const float x = q.x * 2, y = q.y * 2, z = q.z * 2, xx = q.x * x, yy = q.y * y, zz = q.z * z, xy = q.x * y, xz = q.x * z, yz = q.y * z, wx = q.w * x, wy = q.w * y, wz = q.w * z;
    Pose r;
    const float m[12] = {(1 - yy - zz) * s.x, (xy - wz) * s.y, (xz + wy) * s.z, p.x, (xy + wz) * s.x, (1 - xx - zz) * s.y, (yz - wx) * s.z, p.y, (xz - wy) * s.x, (yz + wx) * s.y, (1 - xx - yy) * s.z, p.z};
    std::copy_n(m, 12, r.m);
    return r;
}

Pose Pose::operator*(const Pose& b) const {
    Pose r;
    for (int i = 0; i < 12; i += 4) {
        for (int j = 0; j < 4; ++j) r.m[i + j] = m[i] * b.m[j] + m[i + 1] * b.m[4 + j] + m[i + 2] * b.m[8 + j];
        r.m[i + 3] += m[i + 3];
    }
    return r;
}

V3 turned(const Turn& q, V3 v) { return Pose::of({}, q, {1, 1, 1})(v); }

// --- files --------------------------------------------------------------------

Thing* Thing::find(const std::string& n) {
    if (name == n) return this;
    for (auto& k : kids) if (Thing* t = k->find(n)) return t;
    return nullptr;
}

Thing* Thing::path(const std::string& way) {
    Thing* t = this;
    for (size_t at = 0; t && at < way.size();) {
        const size_t end = std::min(way.find('/', at), way.size());
        Thing* next = nullptr;
        for (auto& k : t->kids) if (way.compare(at, end - at, k->name) == 0) { next = k.get(); break; }
        t = next;
        at = end + 1;
    }
    return t;
}

void Models::read(const std::string& f) {
    folder = f;
    std::vector<uint8_t> text;
    if (readFile(f + "models.json", text)) json_ = Json::parse((const char*)text.data(), text.size());
    if (!readFile(f + "models.bin", data_)) json_ = Json();
    const auto inside = [this](size_t at, size_t n) { return at <= data_.size() && n <= data_.size() - at; };
    for (auto& j : json_["meshes"].items()) {
        Mesh m;
        const size_t at = (size_t)j["at"].asDouble();
        int all = 0;
        for (auto& n : j["t"].items()) { m.parts.push_back(n.asInt()); all += n.asInt(); }
        const int count = j["v"].asInt();
        if (count > 0 && inside(at, (size_t)count * sizeof(Mesh::Corner) + (size_t)all * 6)) {
            m.corners = (const Mesh::Corner*)(data_.data() + at);
            m.order = data_.data() + at + (size_t)count * sizeof(Mesh::Corner);
            m.count = count;
        } else m.parts.clear();
        m.size = j["s"].asFloat(1);
        for (auto& b : j["b"].items()) { Pose p; auto& v = b.items(); for (size_t i = 0; i < 12 && i < v.size(); ++i) p.m[i] = v[i].asFloat(); m.binds.push_back(p); }
        for (auto& c : j["c"].items()) { const long v = std::strtol(c.asString().c_str(), nullptr, 16); m.colours.push_back({(float)(v >> 16 & 255) / 255, (float)(v >> 8 & 255) / 255, (float)(v & 255) / 255}); }
        meshes_.push_back(std::move(m));
    }
    for (auto& j : json_["materials"].items()) {
        Material m;
        m.colour = three(j["c"], {1, 1, 1});
        m.light = three(j["h"], {1, 1, 1});
        m.shade = three(j["s"], {1, 1, 1});
        auto& r = j["r"].items();
        if (r.size() == 2) { m.middle = r[0].asFloat(); m.soft = r[1].asFloat(); }
        m.face = j["face"].asInt() != 0;
        m.shadow = j["shadow"].asInt() != 0;
        m.flat = j["flat"].asInt() != 0;
        materials_.push_back(m);
    }
    for (auto& j : json_["moves"].items()) {
        Movement m;
        m.name = j["n"].asString();
        const size_t at = (size_t)j["at"].asDouble();
        for (auto& w : j["w"].items()) m.ways.push_back(w.asString());
        for (auto& h : j["h"].items()) m.has.push_back(h.asInt());
        m.has.resize(m.ways.size());
        m.frames = j["f"].asInt();
        if (m.frames > 0 && inside(at, (size_t)m.frames * m.ways.size() * 20)) m.table = data_.data() + at; else m.frames = 0;
        m.length = j["l"].asFloat();
        m.size = j["s"].asFloat(1);
        m.repeats = j["r"].asInt() != 0;
        movements_.push_back(std::move(m));
    }

    // A cube: Unity has one of its own.
    std::vector<Mesh::Corner> c;
    std::vector<uint16_t> o;
    for (int side = 0; side < 6; ++side) {
        const int axis = side / 2, sign = side % 2 ? 1 : -1, u = (axis + 1) % 3, v = (axis + 2) % 3;
        for (int i = 0; i < 4; ++i) {
            Mesh::Corner k{};
            k.place[axis] = (int16_t)(sign * 32767);
            k.place[u] = i == 1 || i == 2 ? 32767 : -32767;
            k.place[v] = i > 1 ? 32767 : -32767;
            k.normal[axis] = (int8_t)(sign * 127);
            c.push_back(k);
        }
        const int b = side * 4;
        const int turn[2][6] = {{0, 1, 2, 0, 2, 3}, {0, 2, 1, 0, 3, 2}};
        for (int i : turn[sign < 0]) o.push_back((uint16_t)(b + i));
    }
    box_.resize(c.size() * sizeof c[0] + o.size() * 2);
    std::memcpy(box_.data(), c.data(), c.size() * sizeof c[0]);
    std::memcpy(box_.data() + c.size() * sizeof c[0], o.data(), o.size() * 2);
    Mesh m;
    m.corners = (const Mesh::Corner*)box_.data();
    m.order = box_.data() + c.size() * sizeof c[0];
    m.count = (int)c.size();
    m.size = 0.5f;
    m.parts = {12};
    cube_ = (int)meshes_.size();
    meshes_.push_back(std::move(m));
}

std::unique_ptr<Thing> Models::make(const Json& j) const {
    auto t = std::make_unique<Thing>();
    t->name = j["n"].asString();
    t->rest.place = three(j["p"]);
    auto& q = j["q"].items();
    if (q.size() == 4) t->rest.turn = {q[0].asFloat(), q[1].asFloat(), q[2].asFloat(), q[3].asFloat()};
    t->rest.scale = three(j["k"], {1, 1, 1});
    t->now = t->rest;
    t->on = !j["off"].asInt();
    auto& d = j["d"].items();
    if (d.size() > 1) {
        t->mesh = d[0].asInt();
        for (auto& m : d[1].items()) t->materials.push_back(m.asInt());
        t->drawn = d.size() < 3;
    }
    for (auto& b : j["b"].items()) t->ways.push_back(b.asString());
    for (auto& k : j["o"].items()) t->add(make(k));
    return t;
}

// --- movement -----------------------------------------------------------------

void Figure::play(int number, float blend, float from) {
    const Movement* m = models.movement(number);
    if (!m || !m->frames || !model) return;
    old_ = std::move(now_);
    now_ = {m, {}, from * m->length};
    for (auto& w : m->ways) now_.things.push_back(model->path(w));
    blend_ = old_.movement ? blend : 0;
    blending_ = 0;
    part_ = from;
}

void Figure::pose(const Track& t, float share, bool first) {
    const Movement& m = *t.movement;
    const float at = m.length > 0 ? std::clamp(t.time / m.length, 0.f, 1.f) * (float)(m.frames - 1) : 0;
    const int a = std::min((int)at, m.frames - 1), b = std::min(a + 1, m.frames - 1);
    const float f = at - (float)a, place = m.size / 32767, turn = 1.f / 32767, scale = 1.f / 4096;
    const size_t row = m.ways.size() * 20;
    for (size_t i = 0; i < t.things.size(); ++i) {
        Thing* o = t.things[i];
        if (!o) continue;
        int16_t p[10], q[10];
        std::memcpy(p, m.table + (size_t)a * row + i * 20, 20);
        std::memcpy(q, m.table + (size_t)b * row + i * 20, 20);
        Placed r = o->rest;
        const auto v = [&](int k) { return (float)p[k] + ((float)q[k] - (float)p[k]) * f; };
        if (m.has[i] & 1) r.place = {v(0) * place, v(1) * place, v(2) * place};
        if (m.has[i] & 2) r.turn = mix(Turn{(float)p[3] * turn, (float)p[4] * turn, (float)p[5] * turn, (float)p[6] * turn}, Turn{(float)q[3] * turn, (float)q[4] * turn, (float)q[5] * turn, (float)q[6] * turn}, f);
        if (m.has[i] & 4) r.scale = {v(7) * scale, v(8) * scale, v(9) * scale};
        if (first) o->now = r;
        else { o->now.place = mix(o->now.place, r.place, share); o->now.turn = mix(o->now.turn, r.turn, share); o->now.scale = mix(o->now.scale, r.scale, share); }
    }
}

void Figure::tick(float dt) {
    const auto pass = [dt](Track& t) {
        t.time += dt;
        if (t.movement->repeats && t.movement->length > 0) while (t.time >= t.movement->length) t.time -= t.movement->length;
    };
    if (!now_.movement) return;
    pass(now_);
    part_ += now_.movement->length > 0 ? dt / now_.movement->length : 1;
    if (blend_ > 0 && (blending_ += dt) < blend_) {
        pass(old_);
        for (Thing* t : now_.things) if (t) t->now = t->rest;
        pose(old_, 1, true);
        pose(now_, blending_ / blend_, false);
    } else {
        if (old_.movement) for (Thing* t : old_.things) if (t) t->now = t->rest;
        old_ = {};
        blend_ = 0;
        pose(now_, 1, true);
    }
}

// --- the picture with all colours -----------------------------------------------

void Figure::picture(const Lamp& lamp) {
    struct Row { V3 colour; const Material* m; };
    std::vector<Row> rows;
    bool faces = false;
    top->each([&](Thing& t) {
        t.rows.clear();
        const Mesh* mesh = models.mesh(t.mesh);
        if (!mesh) return;
        for (size_t i = 0; i < mesh->parts.size(); ++i) {
            const Material& m = models.material(i < t.materials.size() ? t.materials[i] : -1);
            t.rows.push_back((int)rows.size());
            V3 c = m.colour;
            for (auto& o : t.colours) if (o.first == (int)i || o.first < 0) c = o.second;
            faces |= m.face;
            if (mesh->colours.empty()) rows.push_back({c, &m});
            else for (V3 k : mesh->colours) rows.push_back({times(c, k), &m});
        }
        if (t.bones.empty()) for (auto& w : t.ways) { Thing* b = model ? model->path(w) : nullptr; if (!b) b = top->path(w); t.bones.push_back(b); }
    });
    // How bright the front of the figure is.
    const auto lit = [&](V3 colour, const Material& m, float ndl) {
        if (m.flat) return colour;
        const float low = m.middle - m.soft / 2, t = std::clamp((ndl - low) / std::max(m.soft, 0.001f), 0.f, 1.f), ramp = t * t * (3 - 2 * t);
        const V3 c = times(times(colour, lamp.colour), mix(m.shade, m.light, ramp)) + times(colour, lamp.around);
        return V3{std::min(c.x, 1.f), std::min(c.y, 1.f), std::min(c.z, 1.f)};
    };
    const Material* skin = nullptr;
    for (auto& r : rows) if (r.m->face) skin = r.m;

    // The face stays the same when a Melbit changes its clothes, and it takes the Vita a while.
    static struct { std::string sheet; V3 mouth, inner, light, around; const Material* skin; std::vector<uint32_t> px; int w, h; } last;
    const auto same = [](V3 a, V3 b) { return a.x == b.x && a.y == b.y && a.z == b.z; };
    if (faces && !sheet.empty() && !(last.w && last.sheet == sheet && last.skin == skin && same(last.mouth, mouth) && same(last.inner, inner) && same(last.light, lamp.colour) && same(last.around, lamp.around))) {
        last = {sheet, mouth, inner, lamp.colour, lamp.around, skin, {}, 0, 0};
        std::vector<uint8_t> file;
        if (!readFile(models.folder + "img/" + sheet, file) || !fromJpeg(file, last.px, last.w, last.h)) last.w = last.h = 0;
        for (size_t i = 0; i < (size_t)last.w * (size_t)last.h && skin; ++i) {
            const uint32_t p = last.px[i], r = p & 255, g = p >> 8 & 255, l = p >> 16 & 255;
            const bool own = r >= g && r >= l;
            const float grey = (float)r * (1.f / 255), a = (float)(p >> 24) * (1.f / 255);
            const V3 c = lit(own ? V3{grey, grey, grey} : mix(g >= l ? mouth : inner, {grey, grey, grey}, a), *skin, 0.8f);
            last.px[i] = rgba(c.x, c.y, c.z, own ? a : 1);
        }
    }
    const int w = faces && !sheet.empty() ? last.w : 0, h = w ? last.h : 0;
    face_ = w;
    const int wide = w + kRamp, high = std::max(h, (int)rows.size() * 2 + kSpot);
    std::vector<uint32_t> all((size_t)wide * high, 0);

    for (int y = 0; y < h; ++y) std::copy_n(last.px.begin() + (long)y * w, w, all.begin() + (long)y * wide);
    // Every colour has two rows, so that nothing of its neighbours is mixed in.
    for (size_t i = 0; i < rows.size(); ++i) for (int x = 0; x < kRamp; ++x) {
        const V3 c = lit(rows[i].colour, *rows[i].m, (float)x / (kRamp - 1));
        all[i * 2 * wide + w + x] = all[(i * 2 + 1) * wide + w + x] = rgba(c.x, c.y, c.z, 1);
    }
    for (int y = 0; y < kSpot; ++y) for (int x = 0; x < kSpot; ++x) {
        const float dx = ((float)x + 0.5f) / kSpot * 2 - 1, dy = ((float)y + 0.5f) / kSpot * 2 - 1, d = std::clamp(1 - std::sqrt(dx * dx + dy * dy), 0.f, 1.f);
        all[(size_t)(high - kSpot + y) * wide + w + x] = rgba(0, 0, 0, 0.45f * d * d * (3 - 2 * d));
    }
    picture_ = painter_.keep("figure:" + name_, wide, high, all.data());
    fresh_ = true;
}

// --- drawing --------------------------------------------------------------------

void Figure::put(Thing& t, const Pose& eye, V3 light, float fx, float fy, float cx, float cy) {
    const Mesh& m = *models.mesh(t.mesh);
    const uint32_t base = (uint32_t)seen_.size();
    seen_.resize(base + (size_t)m.count);
    const float k = m.size / 32767;
    struct Bone { Pose p; V3 l; };
    Bone bones[64];
    const size_t n = m.binds.empty() || t.bones.empty() ? 0 : std::min({m.binds.size(), t.bones.size(), (size_t)64});
    const auto prepare = [&](Bone& b, const Pose& world) {
        b.p = eye * world;
        for (int r = 0; r < 12; r += 4) for (int c = 0; c < 3; ++c) b.p.m[r + c] *= k;
        const float* w = world.m;                           // the light as the bone sees it; its scales leave the length alone
        const auto axis = [&](int c) { const float s = std::sqrt(w[c] * w[c] + w[4 + c] * w[4 + c] + w[8 + c] * w[8 + c]); return (w[c] * light.x + w[4 + c] * light.y + w[8 + c] * light.z) / std::max(s, 1e-6f) / 127; };
        b.l = {axis(0), axis(1), axis(2)};
    };
    if (n) for (size_t i = 0; i < n; ++i) prepare(bones[i], (t.bones[i] ? t.bones[i]->world : t.world) * m.binds[i]);
    else prepare(bones[0], t.world);
    const float u0 = (float)face_ + 0.5f, wide = 1.f / (float)picture_.w;
    for (int i = 0; i < m.count; ++i) {
        const Mesh::Corner& c = m.corners[i];
        const V3 v{(float)c.place[0], (float)c.place[1], (float)c.place[2]};
        const V3 f{(float)c.normal[0], (float)c.normal[1], (float)c.normal[2]};
        V3 p;
        float d;
        const Bone& b0 = bones[n ? std::min<size_t>(c.bone[0], n - 1) : 0];
        if (!n || c.weight[0] > 250) { p = b0.p(v); d = f.x * b0.l.x + f.y * b0.l.y + f.z * b0.l.z; }
        else {
            p = {};
            d = 0;
            for (int j = 0; j < 4 && c.weight[j]; ++j) {
                const Bone& b = bones[std::min<size_t>(c.bone[j], n - 1)];
                const float w = (float)c.weight[j] * (1.f / 255);
                p = p + b.p(v) * w;
                d += (f.x * b.l.x + f.y * b.l.y + f.z * b.l.z) * w;
            }
        }
        Seen& s = seen_[base + (size_t)i];
        const float z = p.z < kNear ? 0 : 1 / p.z;
        s = {cx + p.x * z * fx, cy - p.y * z * fy, p.z, (u0 + std::clamp(d * 0.5f + 0.5f, 0.f, 1.f) * (kRamp - 1)) * wide};
    }

    const uint8_t* o = m.order;
    const float high = 1.f / (float)picture_.h;
    for (size_t part = 0; part < m.parts.size(); ++part) {
        const Material& mat = models.material(part < t.materials.size() ? t.materials[part] : -1);
        const int row = part < t.rows.size() ? t.rows[part] : 0;
        const bool face = mat.face && face_;
        uint32_t uv = 0;
        if (face || mat.shadow) {
            uv = (uint32_t)uvs_.size();
            // The meshes mean the first of the nine pictures; the next ones lie to the right and below, and beyond the edge it begins again.
            float du = (float)(this->face % 3) / 3, dv = (float)(this->face / 3 % 3) / 3;
            if ((float)m.corners[0].uv[0] / 65535 + du > 1.05f) du -= 1;
            if (1 - (float)m.corners[0].uv[1] / 65535 + dv > 1.05f) dv -= 1;
            for (int i = 0; i < m.count; ++i) {
                const float u = (float)m.corners[i].uv[0] / 65535, v = 1 - (float)m.corners[i].uv[1] / 65535;
                if (face) uvs_.push_back({(u + du) * (float)face_ * wide, (v + dv) * (float)face_ * high});
                else uvs_.push_back({((float)face_ + 1 + u * (kSpot - 2)) * wide, 1 - (float)(kSpot - 1) * high + v * (kSpot - 2) * high});
            }
        }
        for (int i = 0; i < m.parts[part]; ++i, o += 6) {
            uint16_t c[3];
            std::memcpy(c, o, 6);
            if (c[0] >= m.count || c[1] >= m.count || c[2] >= m.count) continue;
            const Seen &a = seen_[base + c[0]], &b = seen_[base + c[1]], &d = seen_[base + c[2]];
            if (a.z < kNear || b.z < kNear || d.z < kNear) continue;
            const float area = (b.x - a.x) * (d.y - a.y) - (b.y - a.y) * (d.x - a.x);
            if (area <= 0) continue;               // its back
            if (mat.shadow) { tris_.push_back({kBehind, base + c[0], base + c[1], base + c[2], 0, (int)uv - (int)base}); continue; }
            const float v = ((float)(row + m.corners[c[0]].colour) * 2 + 1) * high;
            cut({base + c[0], base + c[1], base + c[2]}, v, face ? (int)uv - (int)base : kPlain, 0);
        }
    }
}

static void place(Thing& t, const Pose& p) {
    t.world = p * Pose::of(t.now.place, t.now.turn, t.now.scale);
    for (auto& k : t.kids) place(*k, t.world);
}

template <class F> static void shown(Thing& t, F f) {
    if (!t.on) return;
    if (t.drawn && t.mesh >= 0) f(t);
    for (auto& k : t.kids) shown(*k, f);
}

// Triangles are sorted by their middles. Those that reach far into the picture are cut in two, or they would cover what they should not.
void Figure::cut(const uint32_t (&c)[3], float v, int uv, int depth) {
    const float z[3] = {seen_[c[0]].z, seen_[c[1]].z, seen_[c[2]].z};
    if (depth < 4 && std::max({z[0], z[1], z[2]}) - std::min({z[0], z[1], z[2]}) > kDeep) {
        const float d[3] = {std::fabs(z[0] - z[1]), std::fabs(z[1] - z[2]), std::fabs(z[2] - z[0])};
        const int i = d[0] >= d[1] && d[0] >= d[2] ? 0 : d[1] >= d[2] ? 1 : 2, j = (i + 1) % 3, k = (i + 2) % 3;
        const Seen a = seen_[c[i]], b = seen_[c[j]];
        const uint32_t half = (uint32_t)seen_.size();
        const float zz = (a.z + b.z) / 2, s = a.z / (a.z + b.z);          // the middle of the edge, seen from the player
        seen_.push_back({a.x + (b.x - a.x) * (1 - s), a.y + (b.y - a.y) * (1 - s), zz, (a.u + b.u) / 2});
        int to = uv;
        if (uv != kPlain) {
            const Vec p = uvs_[(size_t)((int)c[i] + uv)], q = uvs_[(size_t)((int)c[j] + uv)];
            const Vec r = uvs_[(size_t)((int)c[k] + uv)];
            to = (int)uvs_.size() - (int)half;
            uvs_.push_back({(p.x + q.x) / 2, (p.y + q.y) / 2});
            // Corners of a piece lie side by side.
            const uint32_t first = (uint32_t)seen_.size();
            for (uint32_t n : {c[i], c[j], c[k]}) { const Seen copy = seen_[n]; seen_.push_back(copy); }
            uvs_.push_back(p); uvs_.push_back(q); uvs_.push_back(r);
            cut({first, half, first + 2}, v, to, depth + 1);
            cut({half, first + 1, first + 2}, v, to, depth + 1);
            return;
        }
        cut({c[i], half, c[k]}, v, to, depth + 1);
        cut({half, c[j], c[k]}, v, to, depth + 1);
        return;
    }
    const float middle = z[0] + z[1] + z[2];
    tris_.push_back({middle, c[0], c[1], c[2], v, kPlain});
    if (uv != kPlain) tris_.push_back({middle, c[0], c[1], c[2], 0, uv});
}

void Figure::draw(const Eye& eye, const Lamp& lamp, const Rect& view, float bright) {
    if (!top) return;
    if (!fresh_) picture(lamp);
    seen_.clear(); uvs_.clear(); tris_.clear(); sorted_.clear();
    const Turn back{-eye.turn.x, -eye.turn.y, -eye.turn.z, eye.turn.w};
    Pose look = Pose::of({}, back, {1, 1, 1});
    const V3 e = look(eye.place);
    look.m[3] = -e.x; look.m[7] = -e.y; look.m[11] = -e.z;
    const V3 light = turned(lamp.turn, {0, 0, -1});
    const float f = view.h / 2 / std::tan(eye.high * 3.14159265f / 360);

    place(*top, Pose());
    shown(*top, [&](Thing& t) { if (models.mesh(t.mesh)) put(t, look, light, f, f, view.x + view.w / 2, view.y + view.h / 2); });
    if (tris_.empty()) return;

    // Far ones first. Sorted into slices; within one they keep the order in which they came, so a face stays on its skin.
    float near = 1e9f, far = -1e9f;
    for (auto& t : tris_) if (t.z < kBehind) { near = std::min(near, t.z); far = std::max(far, t.z); }
    constexpr int kSlices = 4096;
    const float k = far > near ? (kSlices - 2) / (far - near) : 0;
    const auto slice = [&](const Tri& t) { return t.z >= kBehind ? 0u : (uint32_t)((far - t.z) * k) + 1; };
    heads_.assign(kSlices + 1, 0);
    for (auto& t : tris_) ++heads_[slice(t) + 1];
    for (int i = 1; i <= kSlices; ++i) heads_[(size_t)i] += heads_[(size_t)i - 1];
    sorted_.resize(tris_.size());
    for (uint32_t i = 0; i < tris_.size(); ++i) sorted_[heads_[slice(tris_[i])]++] = i;

    out_.resize(tris_.size() * 3);
    Gpu::Vertex* v = out_.data();
    for (uint32_t i : sorted_) {
        const Tri& t = tris_[i];
        for (uint32_t c : {t.a, t.b, t.c}) {
            const Seen& s = seen_[c];
            const Vec at = base(s.x, s.y);
            if (t.uv == kPlain) *v++ = {at.x, at.y, s.u, t.v};
            else { const Vec& uv = uvs_[(size_t)((int)c + t.uv)]; *v++ = {at.x, at.y, uv.x, uv.y}; }
        }
    }
    painter_.triangles(picture_, out_.data(), (int)out_.size(), rgba(bright, bright, bright, 1));
}

} // namespace melbits
