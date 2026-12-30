#include "raster.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>

namespace playlink {

static uint64_t mix(uint64_t h, const void* data, size_t bytes) {
    const uint8_t* p = static_cast<const uint8_t*>(data);
    for (; bytes >= 8; bytes -= 8, p += 8) { uint64_t v; memcpy(&v, p, 8); h = (h ^ v) * 0x9E3779B97F4A7C15ull; h ^= h >> 29; }
    for (; bytes; --bytes, ++p) h = (h ^ *p) * 0x100000001B3ull;
    return h;
}

int Raster::create(int w, int h, const uint32_t* px, int stride) {
    auto t = std::make_shared<Texture>(Texture{w, h, false, std::vector<uint32_t>((size_t)w * h)});
    bytes += t->px.size() * 4;
    textures_[++last_] = t;
    update(last_, 0, 0, w, h, px, stride);
    t->solid = std::all_of(t->px.begin(), t->px.end(), [](uint32_t c) { return c >> 24 == 255; });
    return last_;
}

void Raster::update(int id, int x, int y, int w, int h, const uint32_t* px, int stride) {
    auto i = textures_.find(id);
    if (i == textures_.end()) return;
    Texture& t = *i->second;
    if (x < 0 || y < 0 || x + w > t.w || y + h > t.h) return;
    for (int j = 0; j < h; ++j) std::copy_n(px + (size_t)j * stride, w, &t.px[(size_t)(y + j) * t.w + x]);
    t.solid = false;
    before_ = 0;
}

void Raster::release(int id) {
    auto i = textures_.find(id);
    if (i == textures_.end()) return;
    bytes -= i->second->px.size() * 4;
    textures_.erase(i);
}

void Raster::triangles(int id, const Vertex* v, int count, uint32_t tint, bool light) {
    auto i = textures_.find(id);
    if (i == textures_.end() || count < 3 || !(tint >> 24)) return;
    const uint32_t head[4] = {(uint32_t)id, (uint32_t)count, tint, light};
    hash_ = mix(mix(hash_, head, sizeof head), v, sizeof(Vertex) * (size_t)count);
    calls_.push_back({i->second, corners_.size(), count, tint, light, hash_});
    corners_.insert(corners_.end(), v, v + count);
}

bool Raster::finish(uint32_t* out, int width, int height, int stride) {
    const bool same = hash_ == before_;
    before_ = hash_;
    hash_ = 1;
    if (!same) {
        size_t start = 0, common = 0;           // calls that the kept picture has already; that are the same as last time
        while (common < calls_.size() && common < last_calls_.size() && calls_[common].hash == last_calls_[common]) ++common;
        if (baseWidth_ == width && baseHeight_ == height)
            for (size_t i = 0; i < calls_.size() && !start; ++i) if (calls_[i].hash == baseHash_) start = i + 1;
        const bool keep = common > start;
        if (keep) { base_.resize((size_t)width * height); baseHash_ = calls_[common - 1].hash; baseWidth_ = width; baseHeight_ = height; }

        // Strips are shared out by a counter, so that a core with little to draw takes more of them.
        static constexpr int kStrip = 24;
        std::atomic<int> next{0};
        const std::function<void(int)> work = [&](int) {
            for (int top; (top = next.fetch_add(kStrip)) < height;) {
                const Target to{out, width, stride, top, std::min(height, top + kStrip)};
                auto draw = [&](size_t from, size_t end) {
                    for (size_t n = from; n < end; ++n)
                        for (int i = 0; i + 2 < calls_[n].count; i += 3) {
                            const Vertex* v = &corners_[calls_[n].first + i];
                            const float y0 = std::min({v[0].y, v[1].y, v[2].y}), y1 = std::max({v[0].y, v[1].y, v[2].y});
                            if (y1 > to.top && y0 < to.bottom) triangle(to, *calls_[n].texture, v[0], v[1], v[2], calls_[n].tint, calls_[n].light);
                        }
                };
                for (int y = to.top; y < to.bottom; ++y) {
                    uint32_t* row = out + (size_t)y * stride;
                    if (start) std::copy_n(&base_[(size_t)y * width], width, row); else std::fill_n(row, width, 0xFF000000u);
                }
                if (keep) {
                    draw(start, common);
                    for (int y = to.top; y < to.bottom; ++y) std::copy_n(out + (size_t)y * stride, width, &base_[(size_t)y * width]);
                }
                draw(keep ? common : start, calls_.size());
            }
        };
        if (parallel_) parallel_(3, work); else work(0);
        last_calls_.clear();
        for (auto& c : calls_) last_calls_.push_back(c.hash);
    }
    calls_.clear();
    corners_.clear();
    return !same;
}

void Raster::triangle(const Target& to, const Texture& t, Vertex a, Vertex b, Vertex c, uint32_t tint, bool light) {
    const float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
    if (std::fabs(area) < 1e-6f) return;
    // How the place in the picture changes along x and y.
    const float dux = ((b.u - a.u) * (c.y - a.y) - (c.u - a.u) * (b.y - a.y)) / area, duy = ((c.u - a.u) * (b.x - a.x) - (b.u - a.u) * (c.x - a.x)) / area;
    const float dvx = ((b.v - a.v) * (c.y - a.y) - (c.v - a.v) * (b.y - a.y)) / area, dvy = ((c.v - a.v) * (b.x - a.x) - (b.v - a.v) * (c.x - a.x)) / area;
    const Vertex o = a;
    auto before = [](const Vertex& p, const Vertex& q) { return p.y < q.y || (p.y == q.y && p.x < q.x); };
    if (before(b, a)) std::swap(a, b);
    if (before(c, b)) std::swap(b, c);
    if (before(b, a)) std::swap(a, b);
    // Sorted ends give the same edge in both triangles that share it: no gaps and nothing drawn twice.
    auto along = [](const Vertex& p, const Vertex& q, float y) { return p.x + (q.x - p.x) * ((y - p.y) / (q.y - p.y)); };
    const int y0 = std::max(to.top, (int)std::ceil(a.y - 0.5f)), y1 = std::min(to.bottom, (int)std::ceil(c.y - 0.5f));
    for (int y = y0; y < y1; ++y) {
        const float Y = y + 0.5f;
        float l = along(a, c, Y), r = Y < b.y ? along(a, b, Y) : along(b, c, Y);
        if (l > r) std::swap(l, r);
        const int x0 = std::max(0, (int)std::ceil(l - 0.5f)), x1 = std::min(to.width, (int)std::ceil(r - 0.5f));
        if (x0 >= x1) continue;
        const float X = x0 + 0.5f - o.x, D = Y - o.y;
        span(to.px + (size_t)y * to.stride + x0, x1 - x0, t, o.u + X * dux + D * duy, o.v + X * dvx + D * dvy, dux, dvx, tint, light);
    }
}

static inline uint32_t half(uint32_t a, uint32_t b, uint32_t f) {      // between two colours, f of 256
    const uint32_t x = a & 0xFF00FF, y = a >> 8 & 0xFF00FF;
    return ((x + (((b & 0xFF00FF) - x) * f >> 8)) & 0xFF00FF) | ((y + (((b >> 8 & 0xFF00FF) - y) * f >> 8)) & 0xFF00FF) << 8;
}

static inline uint32_t times(uint32_t v, uint32_t k) { v = v * k + 128; return (v + (v >> 8)) >> 8; }

static inline void put(uint32_t& to, uint32_t c, bool light) {
    const uint32_t a = c >> 24;
    if (!a) return;
    if (light) {
        uint32_t out = 0xFF000000u;
        for (int s = 0; s < 24; s += 8) out |= std::min(255u, times(c >> s & 255, a) + (to >> s & 255)) << s;
        to = out;
        return;
    }
    if (a == 255) { to = c; return; }
    const uint32_t k = a + (a >> 7), n = 256 - k;
    to = 0xFF000000u | (((c & 0xFF00FF) * k + (to & 0xFF00FF) * n) >> 8 & 0xFF00FF) | (((c & 0xFF00) * k + (to & 0xFF00) * n) >> 8 & 0xFF00);
}

void Raster::span(uint32_t* to, int n, const Texture& t, float u, float v, float du, float dv, uint32_t tint, bool light) {
    const bool plain = tint == 0xFFFFFFFFu;
    const uint32_t tr = tint & 255, tg = tint >> 8 & 255, tb = tint >> 16 & 255, ta = tint >> 24;
    auto coloured = [&](uint32_t c) { return times(c & 255, tr) | times(c >> 8 & 255, tg) << 8 | times(c >> 16 & 255, tb) << 16 | times(c >> 24, ta) << 24; };
    if (t.w == 8 && t.h == 8 && t.solid && t.px[0] == 0xFFFFFFFFu) {        // a plain area
        if (ta == 255 && !light) std::fill_n(to, n, tint); else for (int i = 0; i < n; ++i) put(to[i], tint, light);
        return;
    }
    // Places in the picture as 16.16 numbers, so that the middle of a dot is a whole number.
    int64_t U = (int64_t)std::llround((u * t.w - 0.5f) * 65536.0), V = (int64_t)std::llround((v * t.h - 0.5f) * 65536.0);
    const int64_t dU = std::llround((double)du * t.w * 65536), dV = std::llround((double)dv * t.h * 65536);
    const int maxX = t.w - 1, maxY = t.h - 1;
    const uint32_t* px = t.px.data();
    auto off = [](int64_t p) { const int64_t f = (p + 0x8000) & 0xFFFF; return std::llabs(f - 0x8000) < 0x400; };
    if (dV == 0 && std::llabs(dU - 65536) * n < 0x800 && off(U) && off(V)) {       // dot for dot
        const uint32_t* row = px + (size_t)std::clamp<int64_t>((V + 0x8000) >> 16, 0, maxY) * t.w;
        int64_t x = (U + 0x8000) >> 16;
        if (t.solid && plain && !light && x >= 0 && x + n <= t.w) { memcpy(to, row + x, (size_t)n * 4); return; }
        for (int i = 0; i < n; ++i, ++x) {
            const uint32_t c = row[std::clamp<int64_t>(x, 0, maxX)];
            put(to[i], plain ? c : coloured(c), light);
        }
        return;
    }
    for (int i = 0; i < n; ++i, U += dU, V += dV) {
        const int64_t cu = std::clamp<int64_t>(U, 0, (int64_t)maxX << 16), cv = std::clamp<int64_t>(V, 0, (int64_t)maxY << 16);
        const int x = (int)(cu >> 16), y = (int)(cv >> 16), x2 = std::min(x + 1, maxX);
        const uint32_t* a = px + (size_t)y * t.w;
        const uint32_t* b = y < maxY ? a + t.w : a;
        const uint32_t p = a[x], q = a[x2], r = b[x], s = b[x2];
        if (!t.solid && !((p | q | r | s) >> 24)) continue;
        const uint32_t fx = (uint32_t)(cu >> 8 & 255), fy = (uint32_t)(cv >> 8 & 255);
        const uint32_t c = p == q && r == s && p == r ? p : half(half(p, q, fx), half(r, s, fx), fy);
        put(to[i], plain ? c : coloured(c), light);
    }
}

} // namespace playlink
