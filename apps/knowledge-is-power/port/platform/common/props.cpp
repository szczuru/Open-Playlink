#include "props.hpp"

#include "../../third_party/stb_image.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace kip {

namespace {
constexpr float kNear = 0.3f;
constexpr float kLight[3] = {-0.569f, 0.660f, -0.491f};     // towards the light of the original, in camera space

// Rounds down; much faster than floor() on the Vita. Good for the coordinates of textures.
int whole(float v) { return (int)(v + 16384.f) - 16384; }

// The first pixel whose middle is not before v.
int first(float v) { return 16384 - (int)(16384.5f - v); }

uint32_t mix(uint32_t to, uint32_t from, unsigned a) {      // a: 0..256
    const uint32_t rb = ((to & 0xFF00FF) * (256 - a) + (from & 0xFF00FF) * a) >> 8 & 0xFF00FF;
    const uint32_t g = ((to & 0xFF00) * (256 - a) + (from & 0xFF00) * a) >> 8 & 0xFF00;
    return 0xFF000000u | rb | g;
}
}

bool FaceProps::load() {
    wire::Bytes data;
    switch (state_) {
    case Waiting:                           // the player sees the camera first
        state_ = Face;
        return true;
    case Face:
        state_ = Models;
        return files_.read("ar/face.bin", data) && face_.load(std::move(data));
    case Models:
        state_ = Pictures;
        return files_.read("ar/" + avatar_ + ".bin", data) && parse(data);
    default:
        if (textures_.size() == names_.size()) { state_ = Ready; return true; }
        textures_.emplace_back();
        return open(textures_.back(), names_[textures_.size() - 1]);
    }
}

bool FaceProps::open(Texture& t, const std::string& name) const {
    wire::Bytes file;
    int channels;
    if (!files_.read("tex/" + name + ".png", file)) return false;
    uint8_t* p = stbi_load_from_memory(file.data(), (int)file.size(), &t.w, &t.h, &channels, 4);
    if (!p) return false;
    t.px.resize((size_t)t.w * t.h);
    memcpy(t.px.data(), p, t.px.size() * 4);
    stbi_image_free(p);
    return true;
}

bool FaceProps::parse(const wire::Bytes& data) {
    size_t at = 0;
    bool good = true;
    auto take = [&](void* to, size_t size) {
        if (!good || size > data.size() - at) { good = false; return; }
        if (size) memcpy(to, data.data() + at, size);
        at += size;
    };
    auto number = [&] { uint32_t v = 0; take(&v, 4); return v; };
    char magic[4] = {};
    take(magic, 4);
    if (memcmp(magic, "KAR1", 4)) return false;
    take(&morph_, 4);
    take(&opaque_, 4);
    const uint32_t textures = number();
    for (uint32_t i = 0; i < textures && good; ++i) {
        uint8_t length = 0;
        take(&length, 1);
        std::string name(length, 0);
        take(&name[0], length);
        names_.push_back(name);
    }
    const uint32_t count = number();
    for (uint32_t i = 0; i < count && good; ++i) {
        uint8_t head[4] = {};
        Part p{};
        take(head, 4);
        p.anchor = head[0]; p.kind = head[1]; p.flags = head[2];
        p.texture = (int)number();
        take(p.colour, 16);
        take(&p.cutoff, 4);
        const uint32_t vertices = number(), indices = number();
        static_assert(sizeof(Vertex) == 24 && sizeof(Moved) == 8, "as written by props.py");
        if (!good || vertices > 65535 || indices > 1000000 || p.texture >= (int)names_.size() || p.kind > Bulge) return false;
        p.vertices.resize(vertices);
        take(p.vertices.data(), vertices * sizeof(Vertex));
        if (head[3]) {
            // All the points first, then all the weights.
            std::vector<uint8_t> raw((size_t)vertices * 8);
            take(raw.data(), raw.size());
            p.moved.resize(vertices);
            for (size_t v = 0; v < vertices; ++v) { memcpy(p.moved[v].point, &raw[v * 4], 4); memcpy(p.moved[v].weight, &raw[(vertices + v) * 4], 4); }
        }
        p.faces.resize(indices / 3 * 3);
        take(p.faces.data(), indices * 2);
        for (uint16_t f : p.faces) if (f >= vertices) return false;
        parts_.push_back(std::move(p));
    }
    return good;
}

// Vertices to the screen, with the light that falls on them.
void FaceProps::place(const Part& p, const Pose& pose, bool follow) {
    const float f = FaceFinder::focal(n_), half = n_ / 2.f;
    Vec3 move;
    if (follow && p.anchor != 27) {
        // Fixed to another point of the face than the nose bridge. The place of a moustache is between nose and lip.
        const Vec3 at = face_.place(p.anchor);
        Vec3 s;
        if (p.anchor == 209) {
            const Vec3 a = face_.shift(33), b = face_.shift(50), c = face_.shift(52);
            s = {(a.x + (b.x + c.x) / 2) / 2, (a.y + (b.y + c.y) / 2) / 2, (a.z + (b.z + c.z) / 2) / 2};
        } else if (p.anchor < FaceFinder::kPoints) s = face_.shift(p.anchor);
        move = {at.x + s.x, at.y + s.y, at.z + s.z};
    } else if (follow) move = face_.shift(27);
    corners_.resize(p.vertices.size());
    for (size_t i = 0; i < p.vertices.size(); ++i) {
        const Vertex& v = p.vertices[i];
        Corner& c = corners_[i];
        Vec3 q{v.p.x + move.x, v.p.y + move.y, v.p.z + move.z};
        if (follow && !p.moved.empty()) {
            q = v.p;
            for (int k = 0; k < 4; ++k) {
                const int point = p.moved[i].point[k];
                if (point >= FaceFinder::kPoints) continue;
                const Vec3 s = face_.shift(point);
                const float w = p.moved[i].weight[k] / 255.f;
                q.x += s.x * w; q.y += s.y * w; q.z += s.z * w;
            }
        }
        q = pose.at(q);
        c.w = q.z > kNear ? 1 / q.z : 0;
        c.x = half + f * q.x * c.w;
        c.y = half - f * q.y * c.w;
        c.u = v.u; c.v = v.v;
        c.light = 1;
        if (p.flags & Unlit) continue;
        const Vec3 n = pose.turn({v.n[0] / 127.f, v.n[1] / 127.f, v.n[2] / 127.f});
        if (p.flags & Glass) {
            const float rim = 1 - std::min(1.f, std::fabs(n.z));
            c.light = 1 + 2.5f * rim * rim;
        } else {
            const float lit = std::max(0.f, n.x * kLight[0] + n.y * kLight[1] + n.z * kLight[2]);
            c.light = 0.75f + 0.2f * n.y + 0.75f * lit;     // from the sky and from the lamp
        }
    }
}

// Calls paint(pixel index, 1/distance, u, v, light) for every pixel of the placed part.
template <class Paint> void FaceProps::fill(const Part& p, Paint paint) {
    for (size_t i = 0; i + 2 < p.faces.size(); i += 3) {
        const Corner &a = corners_[p.faces[i]], &b = corners_[p.faces[i + 1]], &c = corners_[p.faces[i + 2]];
        if (a.w == 0 || b.w == 0 || c.w == 0) continue;
        const float area = (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y);
        if (std::fabs(area) < 1e-6f || (area < 0 && !(p.flags & TwoSided))) continue;       // the front turns clockwise
        const float left = std::min({a.x, b.x, c.x}), right = std::max({a.x, b.x, c.x});
        const float top = std::min({a.y, b.y, c.y}), low = std::max({a.y, b.y, c.y});
        if (right < 0 || low < 0 || left > n_ || top > n_ || right - left > 8000 || low - top > 8000) continue;
        const int y0 = std::max(0, first(top)), y1 = std::min(n_, first(low)) - 1;
        if (y0 > y1 || first(left) >= first(right)) continue;       // between the middles of the pixels
        const bool tiny = right - left < 2 && low - top < 2;       // of one colour; most are, and slopes take long
        const float k = tiny ? 0 : 1 / area;
        // Everything is linear on the screen once it is divided by the distance.
        struct Slope { float at, dx, dy; };
        auto slope = [&](float va, float vb, float vc) {
            if (tiny) return Slope{va, 0, 0};
            const float dx = ((vb - va) * (c.y - a.y) - (vc - va) * (b.y - a.y)) * k, dy = ((vc - va) * (b.x - a.x) - (vb - va) * (c.x - a.x)) * k;
            return Slope{va - dx * a.x - dy * a.y, dx, dy};
        };
        const Slope w = slope(a.w, b.w, c.w), u = slope(a.u * a.w, b.u * b.w, c.u * c.w), v = slope(a.v * a.w, b.v * b.w, c.v * c.w), l = slope(a.light, b.light, c.light);
        for (int y = y0; y <= y1; ++y) {
            const float cy = y + 0.5f;
            float from = 1e9f, to = -1e9f;
            auto edge = [&](const Corner& s, const Corner& e) {
                if ((s.y <= cy) == (e.y <= cy)) return;
                const float x = s.x + (e.x - s.x) * (cy - s.y) / (e.y - s.y);
                from = std::min(from, x); to = std::max(to, x);
            };
            edge(a, b); edge(b, c); edge(c, a);
            if (from >= to) continue;
            const int x0 = std::max(0, first(std::max(from, -1.f))), x1 = std::min(n_, first(std::min(to, n_ + 1.f)));
            const float cx = x0 + 0.5f;
            float iw = w.at + w.dx * cx + w.dy * cy, iu = u.at + u.dx * cx + u.dy * cy, iv = v.at + v.dx * cx + v.dy * cy, il = l.at + l.dx * cx + l.dy * cy;
            for (size_t at = (size_t)y * n_ + x0, end = (size_t)y * n_ + std::max(x0, x1); at < end; ++at, iw += w.dx, iu += u.dx, iv += v.dx, il += l.dx)
                paint(at, iw, iu, iv, il);
        }
    }
}

void FaceProps::put(const Part& p, uint32_t* px) {
    float* depth = depth_.data();
    if (p.kind == Hide) {
        fill(p, [=](size_t at, float w, float, float, float) { if (w > depth[at]) depth[at] = w; });
        return;
    }
    static const uint32_t white = 0xFFFFFFFFu;
    const Texture* t = p.texture < 0 ? nullptr : &textures_[p.texture];
    const uint32_t* tex = t ? t->px.data() : &white;
    const int tw = t ? t->w : 1, th = t ? t->h : 1;
    const int tint[3] = {(int)(p.colour[0] * 256), (int)(p.colour[1] * 256), (int)(p.colour[2] * 256)};
    const unsigned alpha = (unsigned)(std::clamp(p.colour[3], 0.f, 1.f) * 256), least = p.kind == Cutout ? (unsigned)(p.cutoff * 255) : 1;
    const bool solid = p.kind == Solid, blend = p.kind == Blend;
    fill(p, [=](size_t at, float w, float u, float v, float light) {
        if (w <= depth[at]) return;
        const float z = 1 / w;
        int x = whole(u * z * tw), y = whole(v * z * th);
        if ((unsigned)x >= (unsigned)tw) { x %= tw; if (x < 0) x += tw; }
        if ((unsigned)y >= (unsigned)th) { y %= th; if (y < 0) y += th; }
        const uint32_t c = tex[(size_t)y * tw + x];
        const unsigned a = c >> 24;
        if (!solid && a < least) return;
        const int k = (int)(light * 256);
        const uint32_t r = std::clamp((int)(c & 255) * tint[0] * k >> 16, 0, 255), g = std::clamp((int)(c >> 8 & 255) * tint[1] * k >> 16, 0, 255),
                       b = std::clamp((int)(c >> 16 & 255) * tint[2] * k >> 16, 0, 255);
        const uint32_t out = 0xFF000000u | b << 16 | g << 8 | r;
        if (blend) { px[at] = mix(px[at], out, (a + (a >> 7)) * alpha >> 8); return; }
        px[at] = out;
        depth[at] = w;
    });
}

// Make-up tints the skin and keeps its light and shadow, as in the shader of the original.
void FaceProps::paint(const Part& p, uint32_t* px) {
    if (p.texture < 0) return;
    const Texture& t = textures_[p.texture];
    float* depth = depth_.data();
    const float opaque = opaque_, *tint = p.colour;
    fill(p, [&, px](size_t at, float w, float u, float v, float) {
        if (w <= depth[at]) return;
        depth[at] = w;
        const int x = std::clamp((int)(u / w * t.w), 0, t.w - 1), y = std::clamp((int)(v / w * t.h), 0, t.h - 1);
        const uint32_t c = t.px[(size_t)y * t.w + x], s = px[at];
        const float a = (c >> 24) / 255.f * std::min(1.f, tint[3]);
        if (a < 0.004f) return;
        const float over[3] = {(c & 255) / 255.f * tint[0], (c >> 8 & 255) / 255.f * tint[1], (c >> 16 & 255) / 255.f * tint[2]};
        const float skin[3] = {(s & 255) / 255.f, (s >> 8 & 255) / 255.f, (s >> 16 & 255) / 255.f};
        const float grey = skin[0] * 0.3f + skin[1] * 0.59f + skin[2] * 0.11f, bright = over[0] * 0.3f + over[1] * 0.59f + over[2] * 0.11f;
        uint32_t out = 0xFF000000u;
        for (int i = 0; i < 3; ++i) {
            const float to = skin[i] + (grey - skin[i]) * 0.7f * a, product = over[i] * to;
            const float overlay = grey > 0.5f ? 1 - 2 * (1 - to) * (1 - over[i]) : 2 * product;
            float r = to + (product + (overlay - product) * bright - to) * a;
            r += (over[i] - r) * a * opaque;
            out |= (uint32_t)(std::clamp(r, 0.f, 1.f) * 255 + 0.5f) << 8 * i;
        }
        px[at] = out;
    });
}

// Makes the mouth bigger: the texture says from where every pixel takes its colour.
void FaceProps::bulge(const Part& p, uint32_t* px) {
    if (p.texture < 0) return;
    copy_.assign(px, px + (size_t)n_ * n_);
    const Texture& t = textures_[p.texture];
    const Pose& pose = face_.pose();
    const float right = std::hypot(pose.r[0], pose.r[3]), up = std::hypot(pose.r[1], pose.r[4]), reach = 0.5f * morph_ * 2.5f / pose.t.z * n_;
    if (right < 0.1f || up < 0.1f) return;
    const float rx = pose.r[0] / right * reach, ry = -pose.r[3] / right * reach, ux = pose.r[1] / up * reach, uy = -pose.r[4] / up * reach;
    const int n = n_;
    const uint32_t* from = copy_.data();
    fill(p, [&, px](size_t at, float w, float u, float v, float) {
        const float fx = std::clamp(u / w * t.w - 0.5f, 0.f, t.w - 1.001f), fy = std::clamp(v / w * t.h - 0.5f, 0.f, t.h - 1.001f);
        const int x = (int)fx, y = (int)fy;
        const float ax = fx - x, ay = fy - y;
        const uint32_t* c = &t.px[(size_t)y * t.w + x];
        auto channel = [&](int s) {
            const float top = (c[0] >> s & 255) * (1 - ax) + (c[1] >> s & 255) * ax, low = (c[t.w] >> s & 255) * (1 - ax) + (c[t.w + 1] >> s & 255) * ax;
            return (top * (1 - ay) + low * ay) / 255;
        };
        const float mx = channel(8) * 0.7544379f + channel(0) * 0.2514793f - 0.504931f, my = channel(24) * 0.7544379f + channel(16) * 0.2514793f - 0.504931f;
        const float sx = std::clamp((float)(at % n) + mx * rx + my * ux, 0.f, n - 1.001f), sy = std::clamp((float)(at / n) + mx * ry + my * uy, 0.f, n - 1.001f);
        const int qx = (int)sx, qy = (int)sy;
        const uint32_t* s = from + (size_t)qy * n + qx;
        const unsigned kx = (unsigned)((sx - qx) * 256), ky = (unsigned)((sy - qy) * 256);
        px[at] = mix(mix(s[0], s[1], kx), mix(s[n], s[n + 1], kx), ky);
    });
}

// Stands still behind the player, so it is drawn only once for every size of the picture.
void FaceProps::background() {
    behind_.clear();
    behindSize_ = n_;
    bool any = false;
    for (const Part& p : parts_) any |= p.anchor == kBackground;
    if (!any) return;
    behind_.assign((size_t)n_ * n_, 0);
    depth_.assign((size_t)n_ * n_, 0);
    for (int pass : {Solid, Cutout, Blend})
        for (const Part& p : parts_)
            if (p.anchor == kBackground && p.kind == pass) { place(p, Pose(), false); put(p, behind_.data()); }
}

void FaceProps::follow(const std::vector<uint32_t>& px, int n) {
    seen_ = false;
    if (state_ == Missing || px.size() != (size_t)n * n) return;
    if (state_ == Ready) { seen_ = face_.find(px.data(), n); return; }
    if (load()) return;
    state_ = Missing;
    parts_.clear();
    textures_.clear();
}

void FaceProps::draw(std::vector<uint32_t>& px, int n) {
    if (!seen_ || px.size() != (size_t)n * n) return;
    n_ = n;
    if (behindSize_ != n) background();
    const Pose& pose = face_.pose();
    auto each = [&](int kind, void (FaceProps::*how)(const Part&, uint32_t*)) {
        for (const Part& p : parts_)
            if (p.kind == kind && p.anchor != kBackground) { place(p, pose, true); (this->*how)(p, px.data()); }
    };
    depth_.assign((size_t)n * n, 0);
    each(Bulge, &FaceProps::bulge);
    each(Makeup, &FaceProps::paint);
    depth_.assign((size_t)n * n, 0);
    each(Hide, &FaceProps::put);
    each(Solid, &FaceProps::put);
    each(Cutout, &FaceProps::put);
    if (!behind_.empty())
        for (size_t i = 0; i < px.size(); ++i) if (depth_[i] == 0 && behind_[i]) px[i] = behind_[i];
    each(Blend, &FaceProps::put);
}

} // namespace kip
