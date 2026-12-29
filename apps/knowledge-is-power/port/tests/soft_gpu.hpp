// A graphics chip made of plain code, so that GpuCanvas can be tested on a computer.
#pragma once
#include "../platform/common/gpu.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>
#include <vector>

struct SoftGpu : kip::Gpu {
    struct Texture { int w, h; std::vector<uint32_t> px; };
    std::map<int, Texture> textures;
    std::vector<uint32_t>& screen;
    int w, h, last = 0, created = 0;
    bool blind = false;         // only counts and checks: for frames that nobody looks at
    size_t bytes = 0, most = 0, vertices = 0, calls = 0, filled = 0;        // the last three since the start of the frame

    SoftGpu(std::vector<uint32_t>& s, int width, int height) : screen(s), w(width), h(height) {}
    void begin() { vertices = calls = filled = 0; }

    int create(int tw, int th, const uint32_t* px, int stride) override {
        Texture t{tw, th, std::vector<uint32_t>((size_t)tw * th)};
        textures[++last] = std::move(t);
        ++created;
        bytes += (size_t)tw * th * 4;
        most = std::max(most, bytes);
        update(last, 0, 0, tw, th, px, stride);
        return last;
    }
    void update(int id, int x, int y, int uw, int uh, const uint32_t* px, int stride) override {
        Texture& t = textures.at(id);
        if (x < 0 || y < 0 || x + uw > t.w || y + uh > t.h) abort();
        for (int j = 0; j < uh; ++j) std::copy_n(px + (size_t)j * stride, uw, &t.px[(size_t)(y + j) * t.w + x]);
    }
    void release(int id) override { bytes -= textures.at(id).px.size() * 4; textures.erase(id); }

    void triangles(int id, const Vertex* v, int count, uint32_t tint, bool light) override {
        const Texture& t = textures.at(id);     // a released picture must never be drawn
        ++calls;
        vertices += count;
        if (blind) return;
        for (int i = 0; i + 2 < count; i += 3) triangle(t, v[i], v[i + 1], v[i + 2], tint, light);
    }

private:
    void triangle(const Texture& t, Vertex a, Vertex b, Vertex c, uint32_t tint, bool light) {
        double area = (double)(b.x - a.x) * (c.y - a.y) - (double)(b.y - a.y) * (c.x - a.x);
        if (area == 0) return;
        if (area < 0) { std::swap(b, c); area = -area; }
        const int x0 = std::max(0, (int)std::floor(std::min({a.x, b.x, c.x}))), x1 = std::min(w, (int)std::ceil(std::max({a.x, b.x, c.x})));
        const int y0 = std::max(0, (int)std::floor(std::min({a.y, b.y, c.y}))), y1 = std::min(h, (int)std::ceil(std::max({a.y, b.y, c.y})));
        auto edge = [](const Vertex& p, const Vertex& q, double x, double y) { return (q.x - p.x) * (y - p.y) - (q.y - p.y) * (x - p.x); };
        auto owns = [](const Vertex& p, const Vertex& q) { return p.y == q.y ? q.x > p.x : q.y < p.y; };        // top left rule
        for (int y = y0; y < y1; ++y)
            for (int x = x0; x < x1; ++x) {
                const double X = x + 0.5, Y = y + 0.5, wa = edge(b, c, X, Y), wb = edge(c, a, X, Y), wc = edge(a, b, X, Y);
                if (wa < 0 || wb < 0 || wc < 0 || (wa == 0 && !owns(b, c)) || (wb == 0 && !owns(c, a)) || (wc == 0 && !owns(a, b))) continue;
                ++filled;
                put(screen[(size_t)y * w + x], t, (float)((a.u * wa + b.u * wb + c.u * wc) / area), (float)((a.v * wa + b.v * wb + c.v * wc) / area), tint, light);
            }
    }
    static void put(uint32_t& to, const Texture& t, float u, float v, uint32_t tint, bool light) {
        const float x = std::clamp(u * t.w - 0.5f, 0.f, t.w - 1.f), y = std::clamp(v * t.h - 0.5f, 0.f, t.h - 1.f);
        const int ix = (int)x, iy = (int)y, jx = std::min(ix + 1, t.w - 1), jy = std::min(iy + 1, t.h - 1);
        const float fx = x - ix, fy = y - iy;
        const uint32_t p[4] = {t.px[(size_t)iy * t.w + ix], t.px[(size_t)iy * t.w + jx], t.px[(size_t)jy * t.w + ix], t.px[(size_t)jy * t.w + jx]};
        const float k[4] = {(1 - fx) * (1 - fy), fx * (1 - fy), (1 - fx) * fy, fx * fy};
        float c[4] = {};
        for (int i = 0; i < 4; ++i) for (int n = 0; n < 4; ++n) c[n] += k[i] * (p[i] >> 8 * n & 255);
        for (int n = 0; n < 4; ++n) c[n] *= (tint >> 8 * n & 255) / 255.f;
        const float a = c[3] / 255;
        uint32_t out = 0xFF000000u;
        for (int n = 0; n < 3; ++n) out |= (uint32_t)std::min(255.f, c[n] * a + (to >> 8 * n & 255) * (light ? 1 : 1 - a) + 0.5f) << 8 * n;
        to = out;
    }
};
