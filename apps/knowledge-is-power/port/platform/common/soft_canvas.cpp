#include "soft_canvas.hpp"
#include "../../core/text.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STBI_MAX_DIMENSIONS 4096
#define STB_TRUETYPE_IMPLEMENTATION
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#endif
#include "../../third_party/stb_image.h"
#include "../../third_party/stb_truetype.h"
#define STBI_WRITE_NO_STDIO
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../../third_party/stb_image_write.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#include <tuple>

namespace kip {

static unsigned byte(float v) { return (unsigned)(std::clamp(v, 0.f, 1.f) * 255 + 0.5f); }

SoftCanvas::SoftCanvas(Assets& assets, int width, int height)
    : assets_(assets), w_(width), h_(height), scale_(height / 1080.f), cx1_(width), cy1_(height) {}
SoftCanvas::~SoftCanvas() = default;

// --- pictures ---------------------------------------------------------------

SoftCanvas::Image SoftCanvas::decode(const wire::Bytes& data) {
    Image im;
    int n;
    uint8_t* p = stbi_load_from_memory(data.data(), (int)data.size(), &im.w, &im.h, &n, 4);
    if (!p) return Image();
    im.px.resize((size_t)im.w * im.h);
    memcpy(im.px.data(), p, im.px.size() * 4);
    stbi_image_free(p);
    return im;
}

SoftCanvas::Image SoftCanvas::open(const std::string& name) const {
    wire::Bytes data;
    Image im;
    if (assets_.files().read(name, data)) im = decode(data);
    // Without the user's picture gloop is a plain blob, so that it can still be seen and wiped.
    if (!im.w && (name.find("/splat_") != std::string::npos || name.find("/bit_") != std::string::npos)) {
        im.w = im.h = 128;
        for (int y = 0; y < 128; ++y)
            for (int x = 0; x < 128; ++x) {
                float d = std::pow(std::fabs(x - 63.5f) / 64, 6.f) + std::pow(std::fabs(y - 63.5f) / 64, 6.f);
                im.px.push_back((d < 0.9f ? 0xFFu : 0u) << 24 | (d < 0.6f ? 0xD8D8D8u : 0xB0B0B0u));
            }
    }
    // Mask atlas: green marks the part to be tinted, red its highlights, black stays black.
    if (name.find("TintMask") != std::string::npos)
        for (uint32_t& p : im.px) {
            unsigned v = std::min<uint32_t>(255, (p >> 8 & 255) * 3 / 4 + (p & 255) / 4);
            p = (p & 0xFF000000u) | v << 16 | v << 8 | v;
        }
    return im;
}

const SoftCanvas::Image* SoftCanvas::load(const std::string& name) {
    auto it = images_.find(name);
    if (it == images_.end()) {
        Image im = open(name);
        im.id = ++imageId_;
        it = images_.emplace(name, std::move(im)).first;
    }
    it->second.used = frame_;
    return it->second.w ? &it->second : nullptr;
}

void SoftCanvas::trim() {
    ++frame_;
    size_t total = 0;
    for (auto& i : images_) total += i.second.px.size() * 4;
    while (total > imageBudget) {
        auto oldest = images_.end();
        for (auto i = images_.begin(); i != images_.end(); ++i) {
            // Portraits from the console cannot be loaded again, and the atlases are part of every screen.
            if (i->second.px.empty() || i->first.compare(0, 6, "atlas/") == 0 || i->first.compare(0, 7, "player:") == 0 || frame_ - i->second.used < 60) continue;
            if (oldest == images_.end() || i->second.used < oldest->second.used) oldest = i;
        }
        if (oldest == images_.end()) return;
        total -= oldest->second.px.size() * 4;
        images_.erase(oldest);
    }
}

void SoftCanvas::preload() {
    for (auto& a : assets_.atlases()) load(a);
    load("tex/glitter.png");
}

void SoftCanvas::preload(const std::vector<std::string>& more) {
    preload();
    std::vector<Image> made(more.size());
    size_t loaded = 0;
    for (auto& i : images_) loaded += i.second.px.size() * 4;
    std::atomic<size_t> next{0}, total{loaded};
    auto work = [&](int) {
        for (size_t i; total <= imageBudget && (i = next.fetch_add(1)) < more.size();) {
            if (images_.count(more[i])) continue;
            Image im = open(more[i]);
            if ((total += im.px.size() * 4) <= imageBudget) made[i] = std::move(im);      // the others come when they are needed
        }
    };
    if (parallel) parallel(3, work); else work(0);
    for (size_t i = 0; i < more.size(); ++i) {
        if (!made[i].w) continue;
        made[i].id = ++imageId_;
        made[i].used = frame_;
        images_.emplace(more[i], std::move(made[i]));
    }
}

void SoftCanvas::putImage(const std::string& name, const wire::Bytes& encoded) {
    Image& im = images_[name] = decode(encoded);
    im.id = ++imageId_;
    stamps_.clear();
    sheets_.clear();
    sheetUse_.clear();
    sheetBytes_ = 0;
}

void SoftCanvas::setPicture(const std::string& name, int w, int h, const std::vector<uint32_t>& px) {
    Image& im = images_[name];
    if (im.w != w || im.h != h) im.id = ++imageId_;
    im.w = w; im.h = h;
    im.px = px;
    ++im.version;
}

const std::vector<uint32_t>* SoftCanvas::picture(const std::string& name, int& w, int& h) {
    const Image* im = load(name);
    if (!im) return nullptr;
    w = im->w; h = im->h;
    return &im->px;
}

bool SoftCanvas::live(const Widget& w, const Affine& m, Colour tint) {
    if (w.kind != Widget::Texture || w.picture != kLivePicture) return false;
    float x0, y0, x1, y1;
    m.at(w.left(), w.bottom() + w.h, x0, y0);
    m.at(w.left() + w.w, w.bottom(), x1, y1);
    image(w.picture, {x0, y0, x1 - x0, y1 - y0}, tint);
    return true;
}

wire::Bytes SoftCanvas::jpeg(int size, const std::function<void(ICanvas&)>& draw, int quality) {
    std::vector<uint32_t> px((size_t)size * size, 0xFF000000u);
    auto old = std::make_tuple(w_, h_, stride_, scale_, px_, cx1_, cy1_);
    w_ = h_ = stride_ = cx1_ = cy1_ = size;
    scale_ = 1;
    px_ = px.data();
    draw(*this);
    std::tie(w_, h_, stride_, scale_, px_, cx1_, cy1_) = old;
    wire::Bytes out;
    stbi_write_jpg_to_func([](void* to, void* data, int n) {
        auto* p = static_cast<uint8_t*>(data);
        static_cast<wire::Bytes*>(to)->insert(static_cast<wire::Bytes*>(to)->end(), p, p + n);
    }, &out, size, size, 4, px.data(), quality);
    return out;
}

void SoftCanvas::blend(int x, int y, unsigned r, unsigned g, unsigned b, unsigned a) {
    uint32_t& d = px_[y * stride_ + x];
    if (a >= 255) { d = 0xFF000000u | b << 16 | g << 8 | r; return; }
    unsigned ia = 255 - a;
    unsigned dr = (d & 255) * ia + r * a, dg = (d >> 8 & 255) * ia + g * a, db = (d >> 16 & 255) * ia + b * a;
    d = 0xFF000000u | (db * 257 + 257) >> 16 << 16 | (dg * 257 + 257) >> 16 << 8 | (dr * 257 + 257) >> 16;
}

void SoftCanvas::blit(const Image& im, float sx, float sy, float sw, float sh, Rect r, Colour t) {
    float dx = r.x * scale_, dy = r.y * scale_, dw = r.w * scale_, dh = r.h * scale_;
    int x0 = std::max(0, (int)std::lround(dx)), x1 = std::min(w_, (int)std::lround(dx + dw));
    int y0 = std::max(0, (int)std::lround(dy)), y1 = std::min(h_, (int)std::lround(dy + dh));
    if (x0 >= x1 || y0 >= y1 || dw <= 0 || dh <= 0) return;
    unsigned tr = byte(t.r) + 1, tg = byte(t.g) + 1, tb = byte(t.b) + 1, ta = byte(t.a) + 1;
    float ux = sw / dw, uy = sh / dh;
    int minX = (int)sx, maxX = std::max(minX, (int)(sx + sw) - 1), minY = (int)sy, maxY = std::max(minY, (int)(sy + sh) - 1);
    int stepX = (int)(ux * 65536);
    for (int y = y0; y < y1; ++y) {
        float v = std::clamp(sy + (y + 0.5f - dy) * uy - 0.5f, (float)minY, (float)maxY);
        int vy = (int)v, fy = (int)((v - vy) * 256), vy1 = std::min(vy + 1, maxY);
        const uint32_t *a = &im.px[(size_t)vy * im.w], *b = &im.px[(size_t)vy1 * im.w];
        int u = (int)((sx + (x0 + 0.5f - dx) * ux - 0.5f) * 65536);
        for (int x = x0; x < x1; ++x, u += stepX) {
            int c = std::clamp(u, minX << 16, maxX << 16);
            int ix = c >> 16, fx = (c >> 8) & 255, ix1 = std::min(ix + 1, maxX);
            uint32_t p00 = a[ix], p01 = a[ix1], p10 = b[ix], p11 = b[ix1];
            unsigned w11 = (unsigned)(fx * fy) >> 8, w01 = fx - w11, w10 = fy - w11, w00 = 256 - fx - fy + w11;
            unsigned al = ((p00 >> 24) * w00 + (p01 >> 24) * w01 + (p10 >> 24) * w10 + (p11 >> 24) * w11) >> 8;
            al = al * ta >> 8;
            if (!al) continue;
            uint32_t rb = ((p00 & 0xFF00FF) * w00 + (p01 & 0xFF00FF) * w01 + (p10 & 0xFF00FF) * w10 + (p11 & 0xFF00FF) * w11) >> 8;
            unsigned g = ((p00 >> 8 & 255) * w00 + (p01 >> 8 & 255) * w01 + (p10 >> 8 & 255) * w10 + (p11 >> 8 & 255) * w11) >> 8;
            blend(x, y, (rb & 255) * tr >> 8, g * tg >> 8, (rb >> 16 & 255) * tb >> 8, al);
        }
    }
}

bool SoftCanvas::image(const std::string& name, Rect r, Colour tint) {
    const Image* im = load(name);
    if (!im) return false;
    float k = std::min(r.w / im->w, r.h / im->h), w = im->w * k, h = im->h * k;
    blit(*im, 0, 0, (float)im->w, (float)im->h, {r.x + (r.w - w) / 2, r.y + (r.h - h) / 2, w, h}, tint);
    return true;
}

// Straight-alpha sample; transparent texels do not darken the edges.
static void sample(const uint32_t* px, int w, int h, float x, float y, float out[4]) {
    x = std::clamp(x - 0.5f, 0.f, w - 1.f);
    y = std::clamp(y - 0.5f, 0.f, h - 1.f);
    int ix = (int)x, iy = (int)y, ix1 = std::min(ix + 1, w - 1), iy1 = std::min(iy + 1, h - 1);
    float fx = x - ix, fy = y - iy, sum[4] = {};
    const uint32_t p[4] = {px[(size_t)iy * w + ix], px[(size_t)iy * w + ix1], px[(size_t)iy1 * w + ix], px[(size_t)iy1 * w + ix1]};
    if (!((p[0] | p[1] | p[2] | p[3]) >> 24)) { out[0] = out[1] = out[2] = out[3] = 0; return; }
    if (p[0] == p[1] && p[0] == p[2] && p[0] == p[3]) {
        for (int c = 0; c < 4; ++c) out[c] = (float)(p[0] >> (8 * c) & 255);
        return;
    }
    const float k[4] = {(1 - fx) * (1 - fy), fx * (1 - fy), (1 - fx) * fy, fx * fy};
    for (int i = 0; i < 4; ++i) {
        float a = k[i] * (p[i] >> 24);
        for (int c = 0; c < 3; ++c) sum[c] += a * (p[i] >> (8 * c) & 255);
        sum[3] += a;
    }
    for (int c = 0; c < 3; ++c) out[c] = sum[3] > 0 ? sum[c] / sum[3] : 0;
    out[3] = sum[3];
}

void SoftCanvas::measureRows(Stamp& s) {
    for (int y = 0; y < s.h; ++y) {
        const uint32_t* row = &s.px[(size_t)y * s.w];
        Span r{s.w, 0, 0, 0};
        for (int x = 0, run = 0; x < s.w; ++x) {
            unsigned a = row[x] >> 24;
            if (a) { r.from = std::min(r.from, x); r.to = x + 1; }
            run = a >= 255 ? run + 1 : 0;
            if (run > r.solidTo - r.solidFrom) { r.solidTo = x + 1; r.solidFrom = x + 1 - run; }
        }
        s.rows.push_back(r);
    }
}

SoftCanvas::Stamp SoftCanvas::stamp(const Image& im, const Quad& q, Colour t, const Image* face) const {
    Stamp s;
    float xs[] = {q.x, q.x + q.ux, q.x + q.vx, q.x + q.ux + q.vx}, ys[] = {q.y, q.y + q.uy, q.y + q.vy, q.y + q.uy + q.vy};
    s.x = std::max(0, (int)std::floor(*std::min_element(xs, xs + 4) * scale_));
    s.y = std::max(0, (int)std::floor(*std::min_element(ys, ys + 4) * scale_));
    s.w = std::max(0, std::min(w_, (int)std::ceil(*std::max_element(xs, xs + 4) * scale_)) - s.x);
    s.h = std::max(0, std::min(h_, (int)std::ceil(*std::max_element(ys, ys + 4) * scale_)) - s.y);
    s.px.assign((size_t)s.w * s.h, 0);
    float aspect = std::hypot(q.ux, q.uy) / std::max(1e-3f, std::hypot(q.vx, q.vy));
    rows(s.h, s.w, [&](int from, int to) { for (int y = from; y < to; ++y)
        for (int x = 0; x < s.w; ++x) {
            float u, v, c[4];
            if (!q.locate((s.x + x + 0.5f) / scale_, (s.y + y + 0.5f) / scale_, u, v) || u < 0 || v < 0 || u >= 1 || v >= 1) continue;
            sample(im.px.data(), im.w, im.h, u * im.w, v * im.h, c);
            if (c[3] < 1) continue;
            if (face) {
                // The portrait is a square a little higher than the picture and fades out towards its edge.
                float fu = (u - 0.5f) * aspect / 1.2f, fv = (v - 0.5f) / 1.2f, d = std::hypot(fu, fv) / 0.4f, f[4];
                if (d < 1) {
                    sample(face->px.data(), face->w, face->h, (fu + 0.5f) * face->w, (fv + 0.5f) * face->h, f);
                    float light = (0.3f * f[0] + 0.59f * f[1] + 0.11f * f[2]) / 255;
                    float k = 1 - 0.7f * (1 - light) * std::min(1.f, (1 - d) * 3);
                    for (int i = 0; i < 3; ++i) c[i] *= k;
                }
            }
            s.px[(size_t)y * s.w + x] = (uint32_t)(c[3] * t.a) << 24 | (uint32_t)(c[2] * t.b) << 16 | (uint32_t)(c[1] * t.g) << 8 | (uint32_t)(c[0] * t.r);
        } });
    measureRows(s);
    return s;
}

bool SoftCanvas::place(const std::string& name, const Quad& q, Colour tint, const WipeTable* wiped, const std::string& face) {
    const Image* im = load(name);
    if (!im) return false;
    char where[160];
    snprintf(where, sizeof where, "|%.1f %.1f %.1f %.1f %.1f %.1f|%.2f %.2f %.2f %.2f|", q.x, q.y, q.ux, q.uy, q.vx, q.vy, tint.r, tint.g, tint.b, tint.a);
    const std::string key = name + where + face;
    auto it = stamps_.find(key);
    if (it == stamps_.end()) {
        if (stamps_.size() >= 48) stamps_.clear();
        it = stamps_.emplace(key, stamp(*im, q, tint, face.empty() ? nullptr : load(face))).first;
    }
    const Stamp& s = it->second;
    auto put = [&](int x, int y, uint32_t p, unsigned a) { blend(s.x + x, s.y + y, p & 255, p >> 8 & 255, p >> 16 & 255, a); };
    // Opaque runs are copied: gloop fills the screen in several layers.
    auto copy = [&](int x, int y, const uint32_t* from, int count) { memcpy(px_ + (size_t)(s.y + y) * stride_ + s.x + x, from, (size_t)count * 4); };
    if (!wiped || !wiped->touched()) {
        for (int y = 0; y < s.h; ++y) {
            const uint32_t* row = &s.px[(size_t)y * s.w];
            const Span& r = s.rows[y];
            for (int x = r.from; x < r.to; ++x) {
                if (x == r.solidFrom && r.solidTo > x) { copy(x, y, row + x, r.solidTo - x); x = r.solidTo - 1; }
                else if (row[x] >> 24) put(x, y, row[x], row[x] >> 24);
            }
        }
        return true;
    }
    // Cover of every cell averaged with its neighbours, so that the wiped edge is smooth.
    const int n = wiped->size();
    std::vector<float> cover((size_t)n * n);
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x) {
            int left = 0;
            for (int j = -1; j <= 1; ++j)
                for (int i = -1; i <= 1; ++i) left += !wiped->clean(std::clamp(x + i, 0, n - 1), std::clamp(y + j, 0, n - 1));
            cover[(size_t)y * n + x] = left / 9.f;
        }
    float u0, v0, u1, v1;
    for (int y = 0; y < s.h; ++y) {
        float py = (s.y + y + 0.5f) / scale_, px = (s.x + 0.5f) / scale_;
        q.locate(px, py, u0, v0);
        q.locate(px + 1 / scale_, py, u1, v1);
        const float du = (u1 - u0) * n, dv = (v1 - v0) * n;
        const float uStart = u0 * n - 0.5f, vStart = v0 * n - 0.5f;
        auto coverAt = [&](int x) {
            float cu = std::clamp(uStart + du * x, 0.f, n - 1.f), cv = std::clamp(vStart + dv * x, 0.f, n - 1.f);
            int iu = (int)cu, iv = (int)cv, iu1 = std::min(iu + 1, n - 1), iv1 = std::min(iv + 1, n - 1);
            float fu = cu - iu, fv = cv - iv;
            const float *a = &cover[(size_t)iv * n], *b = &cover[(size_t)iv1 * n];
            return (a[iu] * (1 - fu) + a[iu1] * fu) * (1 - fv) + (b[iu] * (1 - fu) + b[iu1] * fu) * fv;
        };
        const uint32_t* row = &s.px[(size_t)y * s.w];
        const Span& r = s.rows[y];
        // Eight pixels are less than a blurred cell, so a block with equal ends is all covered or all clean.
        for (int x = r.from; x < r.to; ++x) {
            if ((x & 7) == 0 && x + 8 <= r.to) {
                float first = coverAt(x), last = coverAt(x + 7);
                if (first <= 0.01f && last <= 0.01f) { x += 7; continue; }
                if (first >= 0.99f && last >= 0.99f && x >= r.solidFrom && x + 8 <= r.solidTo) { copy(x, y, row + x, 8); x += 7; continue; }
            }
            uint32_t p = row[x];
            if (!(p >> 24)) continue;
            float k = coverAt(x);
            if (k <= 0.35f) continue;
            if (k < 0.85f) {     // a darker rim gives the gloop some thickness
                unsigned shade = (unsigned)(150 + (k - 0.35f) * 210);
                p = (p & 0xFF000000u) | ((p >> 16 & 255) * shade >> 8) << 16 | ((p >> 8 & 255) * shade >> 8) << 8 | (p & 255) * shade >> 8;
            }
            put(x, y, p, (unsigned)((p >> 24) * std::min(1.f, (k - 0.35f) * 8)));
        }
    }
    return true;
}

bool SoftCanvas::sprite(const char* name, Rect r, Colour tint) {
    const Sprite* s = assets_.sprite(name);
    const Image* im = s ? load(assets_.atlases()[s->atlas]) : nullptr;
    if (!im || s->x + s->tw > im->w || s->y + s->th > im->h) return false;
    if (!(s->bl | s->br | s->bt | s->bb)) {
        float kx = r.w / (s->w + s->pl + s->pr), ky = r.h / (s->h + s->pt + s->pb);
        blit(*im, (float)s->x, (float)s->y, (float)s->tw, (float)s->th, {r.x + s->pl * kx, r.y + s->pt * ky, s->w * kx, s->h * ky}, tint);
        return true;
    }
    // Below its natural size the whole sprite shrinks, so that its middle part stays visible.
    float k = std::min({1.f, std::max(r.w / s->w, 1e-3f), std::max(r.h / s->h, 1e-3f)});
    float sx[4] = {0, (float)s->tl, (float)(s->tw - s->tr), (float)s->tw}, sy[4] = {0, (float)s->tt, (float)(s->th - s->tb), (float)s->th};
    float dx[4] = {0, s->bl * k, r.w - s->br * k, r.w}, dy[4] = {0, s->bt * k, r.h - s->bb * k, r.h};
    for (int j = 0; j < 3; ++j)
        for (int i = 0; i < 3; ++i) {
            float sw = sx[i + 1] - sx[i], sh = sy[j + 1] - sy[j];
            // An atlas may have borders that meet in the middle: stretch the texel between them.
            float ox = sw <= 0 && i == 1 ? 1.f : 0.f, oy = sh <= 0 && j == 1 ? 1.f : 0.f;
            if ((sw <= 0 && !ox) || (sh <= 0 && !oy)) continue;
            blit(*im, s->x + sx[i] - ox, s->y + sy[j] - oy, sw > 0 ? sw : 1, sh > 0 ? sh : 1,
                 {r.x + dx[i], r.y + dy[j], dx[i + 1] - dx[i], dy[j + 1] - dy[j]}, tint);
        }
    return true;
}

// --- shapes -----------------------------------------------------------------

bool SoftCanvas::triangles(const std::string& name, const Corner* c, int count, Colour t) {
    const Image* im = load(name);
    if (!im) return false;
    for (int k = 0; k + 2 < count; k += 3) {
        float x[3], y[3];
        for (int i = 0; i < 3; ++i) { x[i] = c[k + i].x * scale_; y[i] = c[k + i].y * scale_; }
        const float area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
        if (std::fabs(area) < 1e-3f) continue;
        const int x0 = std::max(cx0_, (int)std::floor(std::min({x[0], x[1], x[2]}))), x1 = std::min(cx1_, (int)std::ceil(std::max({x[0], x[1], x[2]})));
        const int y0 = std::max(cy0_, (int)std::floor(std::min({y[0], y[1], y[2]}))), y1 = std::min(cy1_, (int)std::ceil(std::max({y[0], y[1], y[2]})));
        // Pixels on a common edge belong to one of the two triangles only.
        bool own[3];
        for (int i = 0; i < 3; ++i) {
            const int a = (i + 1) % 3, b = (i + 2) % 3;
            const float dx = (x[b] - x[a]) * (area > 0 ? 1 : -1), dy = (y[b] - y[a]) * (area > 0 ? 1 : -1);
            own[i] = dy < 0 || (dy == 0 && dx > 0);
        }
        for (int j = y0; j < y1; ++j)
            for (int i = x0; i < x1; ++i) {
                const float px = i + 0.5f, py = j + 0.5f;
                float w[3];
                bool in = true;
                for (int e = 0; e < 3 && in; ++e) {
                    const int a = (e + 1) % 3, b = (e + 2) % 3;
                    w[e] = ((x[b] - x[a]) * (py - y[a]) - (px - x[a]) * (y[b] - y[a])) / area;
                    in = w[e] > 0 || (w[e] == 0 && own[e]);
                }
                if (!in) continue;
                float s[4], u = 0, v = 0;
                for (int e = 0; e < 3; ++e) { u += w[e] * c[k + e].u; v += w[e] * c[k + e].v; }
                sample(im->px.data(), im->w, im->h, u * im->w, v * im->h, s);
                if (s[3] > 0) blend(i, j, byte(s[0] / 255 * t.r), byte(s[1] / 255 * t.g), byte(s[2] / 255 * t.b), byte(s[3] / 255 * t.a));
            }
    }
    return true;
}

void SoftCanvas::clear(Colour c) {
    uint32_t v = 0xFF000000u | byte(c.b) << 16 | byte(c.g) << 8 | byte(c.r);
    for (int y = 0; y < h_; ++y) std::fill_n(px_ + (size_t)y * stride_, w_, v);
}

void SoftCanvas::round(Rect r, float radius, Colour c) {
    float x = r.x * scale_, y = r.y * scale_, w = r.w * scale_, h = r.h * scale_;
    float rad = std::min({radius * scale_, w / 2, h / 2});
    int x0 = std::max(0, (int)std::floor(x)), x1 = std::min(w_, (int)std::ceil(x + w));
    int y0 = std::max(0, (int)std::floor(y)), y1 = std::min(h_, (int)std::ceil(y + h));
    unsigned cr = byte(c.r), cg = byte(c.g), cb = byte(c.b);
    float a = std::clamp(c.a, 0.f, 1.f) * 255;
    for (int j = y0; j < y1; ++j) {
        float qy = std::fabs(j + 0.5f - (y + h / 2)) - (h / 2 - rad);
        for (int i = x0; i < x1; ++i) {
            float qx = std::fabs(i + 0.5f - (x + w / 2)) - (w / 2 - rad);
            float d = qx > 0 && qy > 0 ? std::sqrt(qx * qx + qy * qy) - rad : std::max(qx, qy) - rad;
            if (d < 0.5f) blend(i, j, cr, cg, cb, (unsigned)(a * std::min(1.f, 0.5f - d)));
        }
    }
}

void SoftCanvas::line(float ax, float ay, float bx, float by, float width, Colour c) {
    ax *= scale_; ay *= scale_; bx *= scale_; by *= scale_;
    float hw = width * scale_ / 2, dx = bx - ax, dy = by - ay, len = std::max(dx * dx + dy * dy, 1e-3f);
    int x0 = std::max(0, (int)(std::min(ax, bx) - hw - 1)), x1 = std::min(w_ - 1, (int)(std::max(ax, bx) + hw + 1));
    int y0 = std::max(0, (int)(std::min(ay, by) - hw - 1)), y1 = std::min(h_ - 1, (int)(std::max(ay, by) + hw + 1));
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            float px = x + 0.5f - ax, py = y + 0.5f - ay, t = std::clamp((px * dx + py * dy) / len, 0.f, 1.f);
            float d = std::hypot(px - t * dx, py - t * dy) - hw;
            if (d < 0.5f) blend(x, y, byte(c.r), byte(c.g), byte(c.b), (unsigned)(c.a * 255 * std::min(1.f, 0.5f - d)));
        }
}

// --- text -------------------------------------------------------------------

bool SoftCanvas::addFace(Face& f, const uint8_t* data, size_t size) {
    f.info.reset();
    if (size < 12) return false;
    auto info = std::make_unique<stbtt_fontinfo>();
    int at = stbtt_GetFontOffsetForIndex(data, 0);
    if (at < 0 || !stbtt_InitFont(info.get(), data, at)) return false;
    f.info = std::move(info);
    return true;
}

void SoftCanvas::loadFonts() {
    static const char* names[] = {"font/title.ttf", "font/body.ttf"};
    glyphs_.clear();
    for (int i = 0; i < 2; ++i)
        if (!assets_.files().read(names[i], faces_[i].data) || !addFace(faces_[i], faces_[i].data.data(), faces_[i].data.size()))
            faces_[i].info.reset();
}

void SoftCanvas::addFallbackFont(const uint8_t* data, size_t size) {
    Face f;
    if (addFace(f, data, size)) fallback_.push_back(std::move(f));
}

bool SoftCanvas::systemLetter(unsigned cp, int px, Glyph& out) const {
    SystemGlyph s;
    if (!systemGlyph || !systemGlyph(cp, s) || s.w <= 0 || s.h <= 0) return false;
    const float k = px / s.line;
    out.advance = s.advance * k;
    out.x = (int)std::floor(s.left * k);
    out.y = (int)std::lround(s.top * k);
    out.w = std::max(1, (int)std::ceil(s.w * k));
    out.h = std::max(1, (int)std::ceil(s.h * k));
    out.a.resize((size_t)out.w * out.h);
    constexpr int kTaps = 3;
    for (int y = 0; y < out.h; ++y)
        for (int x = 0; x < out.w; ++x) {
            float sum = 0;
            for (int t = 0; t < kTaps * kTaps; ++t) {
                const float u = std::clamp((x + (t % kTaps + 0.5f) / kTaps) / k - 0.5f, 0.f, s.w - 1.f), v = std::clamp((y + (t / kTaps + 0.5f) / kTaps) / k - 0.5f, 0.f, s.h - 1.f);
                const int a = (int)u, b = (int)v, a1 = std::min(a + 1, s.w - 1), b1 = std::min(b + 1, s.h - 1);
                const float p = u - a, q = v - b;
                sum += (s.a[b * s.w + a] * (1 - p) + s.a[b * s.w + a1] * p) * (1 - q) + (s.a[b1 * s.w + a] * (1 - p) + s.a[b1 * s.w + a1] * p) * q;
            }
            out.a[(size_t)y * out.w + x] = (uint8_t)(sum / (kTaps * kTaps) + 0.5f);
        }
    return true;
}

const SoftCanvas::Glyph& SoftCanvas::glyph(Font f, int px, unsigned cp, bool em) {
    uint64_t key = (uint64_t)em << 41 | (uint64_t)f << 40 | (uint64_t)px << 24 | cp;
    auto it = glyphs_.find(key);
    if (it != glyphs_.end()) return it->second;
    Glyph g;
    if (cp == kEatenChar) g.advance = px * 0.55f;
    else {
        const stbtt_fontinfo* info = faces_[(int)f].info.get();
        int index = info ? stbtt_FindGlyphIndex(info, (int)cp) : 0;
        for (auto& b : fallback_) {
            if (index) break;
            index = stbtt_FindGlyphIndex(b.info.get(), (int)cp);
            if (index || !info) info = b.info.get();
        }
        if (!index && cp > 32 && systemLetter(cp, px, g)) {}
        else if (info) {
            float k = em ? stbtt_ScaleForMappingEmToPixels(info, (float)px) : stbtt_ScaleForPixelHeight(info, (float)px);
            int adv, lsb, x0, y0, x1, y1;
            stbtt_GetGlyphHMetrics(info, index, &adv, &lsb);
            stbtt_GetGlyphBitmapBox(info, index, k, k, &x0, &y0, &x1, &y1);
            g.advance = adv * k;
            g.w = x1 - x0;
            g.h = y1 - y0;
            g.x = x0;
            g.y = y0;
            if (g.w > 0 && g.h > 0) {
                g.a.resize((size_t)g.w * g.h);
                stbtt_MakeGlyphBitmap(info, g.a.data(), g.w, g.h, g.w, k, k, index);
            }
        } else g.advance = px * 0.5f;
    }
    return glyphs_.emplace(key, std::move(g)).first->second;
}

float SoftCanvas::wrap(Font f, int px, const std::vector<unsigned>& s, float width, std::vector<Line>& out, bool em) {
    out.clear();
    size_t from = 0, space = std::string::npos;
    float w = 0, atSpace = 0, widest = 0;
    auto push = [&](size_t to, float lw) { out.push_back({from, to, lw}); widest = std::max(widest, lw); };
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\n') { push(i, w); from = i + 1; w = 0; space = std::string::npos; continue; }
        if (s[i] == ' ') { space = i; atSpace = w; }
        w += glyph(f, px, s[i], em).advance;
        if (w > width && space != std::string::npos && s[i] != ' ') {
            push(space, atSpace);
            i = from = space + 1;
            w = 0;
            space = std::string::npos;
            w += glyph(f, px, s[i], em).advance;
        }
    }
    push(s.size(), w);
    return widest;
}

static std::vector<unsigned> codepoints(const std::string& utf8) {
    std::vector<unsigned> s;
    std::u16string u = toUtf16(utf8);
    for (size_t i = 0; i < u.size(); ++i) {
        if (u[i] == '\r') continue;
        if (u[i] >= 0xD800 && u[i] < 0xDC00 && i + 1 < u.size()) { s.push_back(0x10000 + ((u[i] - 0xD800) << 10) + (u[i + 1] - 0xDC00)); ++i; }
        else s.push_back(u[i]);
    }
    return s;
}

void SoftCanvas::text(Font f, const std::string& utf8, Rect box, float size, Colour c, Align align) {
    setText(f, utf8, box, size, align, nullptr, c.a, &c);
}

void SoftCanvas::setText(Font f, const std::string& utf8, Rect box, float size, Align align, Stamp* out, float alpha, const Colour* ink) {
    std::vector<unsigned> s = codepoints(utf8);
    if (s.empty()) return;
    if (glyphs_.size() > 6000) glyphs_.clear();
    float bw = box.w * scale_, bh = box.h * scale_;
    int px = std::max(10, (int)(size * scale_));
    std::vector<Line> lines;
    float widest;
    for (;; px = std::max(10, px * 9 / 10)) {
        widest = wrap(f, px, s, bw, lines);
        if ((widest <= bw && lines.size() * px * 1.1f <= bh) || px <= 10) break;
    }
    const float lh = px * 1.1f, left = out ? 0 : box.x * scale_;
    float y = (out ? 0 : box.y * scale_) + (bh - lh * lines.size()) / 2 + px * 0.82f;
    if (out) {
        const float spare = align == Align::Centre ? std::min(0.f, (bw - widest) / 2) : 0;
        out->x = (int)std::floor(spare) - px;
        out->y = (int)std::floor(y - px * 0.82f) - px;
        out->w = std::min(4096, (int)std::ceil(std::max(bw, widest)) + 2 * px + 2);
        out->h = std::min(4096, (int)std::ceil(lh * lines.size()) + 2 * px + 2);
        out->px.assign((size_t)out->w * out->h, 0);
    }
    const unsigned r = ink ? byte(ink->r) : 0, g = ink ? byte(ink->g) : 0, b = ink ? byte(ink->b) : 0, a = ink ? byte(ink->a) : 0;
    const float holeX = out ? std::round(box.x * scale_) : 0, holeY = out ? std::round(box.y * scale_) : 0;
    for (auto& l : lines) {
        float x = left + (align == Align::Centre ? (bw - l.width) / 2 : 0);
        for (size_t i = l.from; i < l.to; ++i) {
            const Glyph& q = glyph(f, px, s[i]);
            if (s[i] == kEatenChar) {
                Rect hole{(x + holeX) / scale_, (y + holeY - px * 0.72f) / scale_, q.advance / scale_, px * 0.8f / scale_};
                if (!sprite("concealHole_medium1", hole, {1, 1, 1, alpha})) round(hole, 100, {0.1f, 0.08f, 0.12f, 0.8f * alpha});
            }
            int ox = (int)std::lround(x) + q.x, oy = (int)std::lround(y) + q.y;
            if (out) {
                ox -= out->x; oy -= out->y;
                for (int j = std::max(0, -oy); j < q.h && oy + j < out->h; ++j)
                    for (int k = std::max(0, -ox); k < q.w && ox + k < out->w; ++k) {
                        uint32_t& d = out->px[(size_t)(oy + j) * out->w + ox + k];
                        d = std::max(d, (uint32_t)q.a[(size_t)j * q.w + k] << 24 | 0xFFFFFF);
                    }
            } else if (ink)
                for (int j = std::max(0, -oy); j < q.h && oy + j < h_; ++j)
                    for (int k = std::max(0, -ox); k < q.w && ox + k < w_; ++k)
                        if (unsigned v = q.a[(size_t)j * q.w + k]) blend(ox + k, oy + j, r, g, b, v * a / 255);
            x += q.advance;
        }
        y += lh;
    }
}

// --- widgets of the original screens ----------------------------------------


void SoftCanvas::clip(const Rect* r) {
    cx0_ = r ? std::clamp((int)std::lround(r->x * scale_), 0, w_) : 0;
    cy0_ = r ? std::clamp((int)std::lround(r->y * scale_), 0, h_) : 0;
    cx1_ = r ? std::clamp((int)std::lround((r->x + r->w) * scale_), cx0_, w_) : w_;
    cy1_ = r ? std::clamp((int)std::lround((r->y + r->h) * scale_), cy0_, h_) : h_;
}

static uint32_t pack(const float c[4]) {    // 0..1, straight alpha
    return byte(c[3]) << 24 | byte(c[2]) << 16 | byte(c[1]) << 8 | byte(c[0]);
}

// Turns around the centre and the pattern of the rays at a point given in units from it.
static float rayPhase(const Material& m, float x, float y, float half) {
    float p = std::atan2(y, x) / 6.2831853f * m.segments;
    if (m.curve != 0) {
        float r = std::hypot(x, y) / half;
        p += m.curve * (r + m.twist * (std::pow(std::max(r, 1e-4f), 0.33f) - 1) / 0.33f) / 6.2831853f;
    }
    return p - std::floor(p);
}

void SoftCanvas::rows(int count, int width, const std::function<void(int from, int to)>& work) const {
    if (!parallel || count * width < 20000) { work(0, count); return; }
    // Narrow strips, since the busy rows usually lie together.
    std::atomic<int> next{0};
    parallel(3, [&](int) { for (int y; (y = next.fetch_add(16)) < count;) work(y, std::min(count, y + 16)); });
}

// Big rays turn all the time: the angle of every pixel is kept, so a frame costs one lookup per pixel.
bool SoftCanvas::rays(const Widget& w, const Affine& m, Colour t) {
    float ox, oy;
    m.at(w.left() + w.centreX * w.w, w.bottom() + w.centreY * w.h, ox, oy);
    ox *= scale_; oy *= scale_;
    const float unit = std::hypot(m.a, m.b) * scale_, turn = std::atan2(-m.b, m.a), half = std::max(1.f, std::max(w.w, w.h) / 2);
    if (std::fabs(m.a * m.c + m.b * m.d) > 1e-3f || unit <= 0) return false;
    auto it = std::find_if(rayMaps_.begin(), rayMaps_.end(), [&](const RayMap& r) {
        return std::fabs(r.x - ox) < 0.05f && std::fabs(r.y - oy) < 0.05f && std::fabs(r.turn - turn) < 1e-4f && (w.material.curve == 0 || std::fabs(r.unit - unit * half) < 0.05f) && r.w == w_ && r.h == h_
            && r.look.segments == w.material.segments && r.look.curve == w.material.curve && r.look.twist == w.material.twist;
    });
    if (it == rayMaps_.end()) {
        if (rayMaps_.size() >= 6) rayMaps_.pop_back();
        rayMaps_.push_front({ox, oy, turn, unit * half, w_, h_, w.material, {}, {}});
        RayMap& r = rayMaps_.front();
        r.phase.resize((size_t)w_ * h_);
        r.slope.resize((size_t)w_ * h_);
        const float cs = std::cos(turn), sn = std::sin(turn);
        rows(h_, w_, [&](int from, int to) { for (int y = from; y < to; ++y)
            for (int x = 0; x < w_; ++x) {
                float dx = (x + 0.5f - ox) / unit, dy = -(y + 0.5f - oy) / unit;
                float lx = dx * cs + dy * sn, ly = -dx * sn + dy * cs, d = std::hypot(dx, dy) * unit;
                size_t i = (size_t)y * w_ + x;
                r.phase[i] = (uint16_t)(rayPhase(w.material, lx, ly, half) * 65535);
                // Change of the phase over one pixel, for smooth edges.
                float grad = w.material.segments / (6.2831853f * std::max(d, 0.5f)) + std::fabs(w.material.curve) / (6.2831853f * half * unit);
                r.slope[i] = (uint16_t)std::clamp(1 / std::max(grad, 1e-6f), 1.f, 65535.f);     // pixels per pair of rays
            } });
        it = rayMaps_.begin();
    } else if (it != rayMaps_.begin()) rayMaps_.splice(rayMaps_.begin(), rayMaps_, it);
    const RayMap& r = *it;
    const unsigned a[3] = {byte(w.material.a.r * t.r), byte(w.material.a.g * t.g), byte(w.material.a.b * t.b)};
    const unsigned b[3] = {byte(w.material.b.r * t.r), byte(w.material.b.g * t.g), byte(w.material.b.b * t.b)};
    uint32_t mix[257];
    for (unsigned k = 0; k <= 256; ++k) {
        uint32_t c[3];
        for (int i = 0; i < 3; ++i) c[i] = (a[i] * (256 - k) + b[i] * k) >> 8;
        mix[k] = 0xFF000000u | c[2] << 16 | c[1] << 8 | c[0];
    }
    float bx0 = 1e9f, by0 = 1e9f, bx1 = -1e9f, by1 = -1e9f;
    for (int i = 0; i < 4; ++i) {
        float x, y;
        m.at(w.left() + (i & 1) * w.w, w.bottom() + (i >> 1) * w.h, x, y);
        bx0 = std::min(bx0, x * scale_); bx1 = std::max(bx1, x * scale_); by0 = std::min(by0, y * scale_); by1 = std::max(by1, y * scale_);
    }
    const int left = std::max(cx0_, (int)std::lround(bx0)), right = std::min(cx1_, (int)std::lround(bx1));
    const int y0 = std::max(cy0_, (int)std::lround(by0)), y1 = std::min(cy1_, (int)std::lround(by1));
    const unsigned shift = (unsigned)((w.phase - std::floor(w.phase)) * 65536) & 65535, alpha = byte(t.a);
    const float rim = w.material.segments <= 0 && w.outer < 1.4f ? w.outer * half * unit : 0;      // of rings that still grow
    for (int y = y0; y < y1; ++y) {
        int x0 = left, x1 = right;
        if (rim > 0) {
            const float up = y + 0.5f - oy, side = rim * rim - up * up;
            if (side <= 0) continue;
            x0 = std::max(x0, (int)std::lround(ox - std::sqrt(side)));
            x1 = std::min(x1, (int)std::lround(ox + std::sqrt(side)));
        }
        const uint16_t *p = &r.phase[(size_t)y * w_], *s = &r.slope[(size_t)y * w_];
        uint32_t* d = px_ + (size_t)y * stride_;
        for (int x = x0; x < x1; ++x) {
            int f = (int)((p[x] + shift) & 65535);                  // B fills the upper half
            int e = f < 16384 ? -f : f < 49152 ? f - 32768 : 65536 - f;     // distance to the nearest edge, positive inside B
            int k = std::clamp(128 + (int)(((int64_t)e * s[x]) >> 8), 0, 256);
            uint32_t c = mix[k];
            if (alpha >= 255) d[x] = c;
            else blend(x, y, c & 255, c >> 8 & 255, c >> 16 & 255, alpha);
        }
    }
    return true;
}

// Picks the source position for a distance along a nine-slice picture.
static float slice(float p, float full, float a, float b, float len) {
    float k = std::min(1.f, full / std::max(1.f, a + b));       // borders shrink with a small picture
    if (p < a * k) return p / k;
    if (p > full - b * k) return len - (full - p) / k;
    float mid = full - (a + b) * k, src = len - a - b;
    return mid <= 0 ? a : src < 1 ? a + 0.5f * src : a + (p - a * k) * src / mid;
}

void SoftCanvas::rasterise(const Widget& w, const Affine& m, Colour t, Stamp& s) {
    const Image* im = nullptr;
    const Sprite* sp = nullptr;
    bool glitter = w.material.kind == Material::Glitter;
    if (w.kind == Widget::Sprite) {
        size_t colon = w.picture.find(':');
        sp = assets_.sprite(w.picture.substr(colon == std::string::npos ? 0 : colon + 1));
        im = sp ? load(assets_.atlases()[sp->atlas]) : nullptr;
        if (!im || sp->x + sp->tw > im->w || sp->y + sp->th > im->h) return;
        glitter = w.picture.compare(0, 14, "GUIKipGlitter:") == 0;
    } else if (w.material.kind == Material::Plain || glitter) {
        if (!w.picture.empty()) {
            im = load(w.picture.find_first_of("/:") == std::string::npos ? "tex/" + w.picture + ".png" : w.picture);
            if (!im) return;
        } else if (glitter) return;
    }
    const Image* sparkle = glitter ? load("tex/glitter.png") : nullptr;
    const Image* mask = w.mask.empty() ? nullptr : load("tex/" + w.mask + ".png");
    const float det = m.a * m.d - m.b * m.c;
    if (std::fabs(det) < 1e-9f || w.w <= 0 || w.h <= 0) return;
    const float l = w.left(), top = w.bottom() + w.h, unit = std::hypot(m.a, m.b) * scale_, unitY = std::hypot(m.c, m.d) * scale_;
    // Pictures drawn much smaller than they are get averaged over the pixel.
    float srcW = sp ? sp->w + sp->pl + sp->pr : im ? im->w : w.w, srcH = sp ? sp->h + sp->pt + sp->pb : im ? im->h : w.h;
    const bool sliced = sp && (w.type == Widget::Sliced || w.type == Widget::RoundedSliced || w.type == Widget::Advanced) && (sp->bl | sp->br | sp->bt | sp->bb);
    const float shrink = im && !sliced && w.type != Widget::Tiled ? std::max(srcW * (sp ? sp->kx : 1) / (w.w * unit), srcH * (sp ? sp->ky : 1) / (w.h * unitY)) : 1;
    const bool cut = w.type == Widget::Rounded || w.type == Widget::RoundedSliced || w.type == Widget::Ring || (m.b != 0 && m.a != 0 && w.kind == Widget::Sprite);
    const int taps = std::clamp((int)std::ceil(std::max(shrink - 0.35f, cut ? 2.f : 1.f)), 1, 4);
    rows(s.h, s.w, [&](int from, int to) { for (int y = from; y < to; ++y)
        for (int x = 0; x < s.w; ++x) {
            float sum[4] = {};
            for (int k = 0; k < taps * taps; ++k) {
                float X = (s.x + x + (k % taps + 0.5f) / taps) / scale_, Y = (s.y + y + (k / taps + 0.5f) / taps) / scale_;
                float lx = (m.d * X - m.c * Y) / det, ly = (-m.b * X + m.a * Y) / det;
                float u = (lx - l) / w.w, v = (top - ly) / w.h, a = 1;
                if (u < 0 || v < 0 || u >= 1 || v >= 1) continue;
                if (w.type == Widget::Rounded || w.type == Widget::RoundedSliced) {
                    float R = std::min({w.radius, w.w / 2, w.h / 2});
                    float ax = std::max(std::fabs(u - 0.5f) * w.w - (w.w / 2 - R), 0.f), ay = std::max(std::fabs(v - 0.5f) * w.h - (w.h / 2 - R), 0.f);
                    if (std::hypot(ax, ay) > R) continue;
                }
                if (w.type == Widget::Ring || w.type == Widget::Fan) {
                    float r = std::hypot(u - 0.5f, v - 0.5f) * 2;
                    if (r > w.outer || r < w.inner) continue;
                }
                if (w.type == Widget::Filled && w.fill < 1) {
                    float f = w.fillDirection == 0 ? u : w.fillDirection == 1 ? 1 - v : std::atan2(u - 0.5f, 0.5f - v) / 6.2831853f;
                    f -= std::floor(f);
                    if (w.fillInvert) f = 1 - f;
                    if (f > w.fill) continue;
                }
                float mu = u, mv = v;
                if (w.flip & 1) u = 1 - u;
                if (w.flip & 2) v = 1 - v;
                float c[4] = {1, 1, 1, 1};
                if (w.material.kind == Material::Rays) {
                    float p = rayPhase(w.material, (mu - w.centreX) * w.w, (1 - mv - w.centreY) * w.h, std::max(1.f, std::max(w.w, w.h) / 2)) + w.phase;
                    const Colour& q = p - std::floor(p) > 0.5f ? w.material.b : w.material.a;
                    c[0] = q.r; c[1] = q.g; c[2] = q.b; c[3] = q.a;
                } else if (w.material.kind == Material::Circle) {
                    const Material& q = w.material;
                    float ky = std::max(1.f, 1 + q.stretch) / std::max(1.f, 1 - q.stretch);
                    float r = std::hypot(u - q.x, (1 - v - q.y) * ky), e = 0.7f / (w.w * unit);
                    float k1 = std::clamp((r - q.inner + e) / (2 * e), 0.f, 1.f), k2 = std::clamp((r - q.outer + e) / (2 * e), 0.f, 1.f);
                    const float A[4] = {q.a.r, q.a.g, q.a.b, q.a.a}, B[4] = {q.b.r, q.b.g, q.b.b, q.b.a}, C[4] = {q.c.r, q.c.g, q.c.b, q.c.a};
                    for (int i = 0; i < 4; ++i) c[i] = (A[i] * (1 - k1) + B[i] * k1) * (1 - k2) + C[i] * k2;
                } else if (im) {
                    if (sp) {
                        float px, py;
                        if (sliced) {
                            px = slice(u * w.w, w.w, (float)sp->bl, (float)sp->br, (float)sp->w);
                            const float along = u * w.w - sp->bl, middle = (float)(sp->w - sp->bl - sp->br);
                            // The advanced type repeats the middle part instead of stretching it.
                            if (w.type == Widget::Advanced && middle > 1 && along > 0 && along < w.w - sp->bl - sp->br) px = sp->bl + std::fmod(along, middle);
                            py = slice(v * w.h, w.h, (float)sp->bt, (float)sp->bb, (float)sp->h);
                        } else if (w.type == Widget::Tiled) {
                            px = std::fmod(u * w.w, (float)sp->w); py = std::fmod(v * w.h, (float)sp->h);
                        } else {
                            px = u * srcW - sp->pl; py = v * srcH - sp->pt;
                            if (px < 0 || py < 0 || px > sp->w || py > sp->h) continue;
                        }
                        // Stay inside the sprite, its neighbours in the atlas must not bleed in.
                        px = sp->x + std::clamp(px * sp->kx, 0.5f, std::max(0.5f, sp->tw - 0.5f));
                        py = sp->y + std::clamp(py * sp->ky, 0.5f, std::max(0.5f, sp->th - 0.5f));
                        sample(im->px.data(), im->w, im->h, px, py, c);
                    } else sample(im->px.data(), im->w, im->h, u * im->w, v * im->h, c);
                    for (int i = 0; i < 4; ++i) c[i] /= 255;
                    if (sparkle) {
                        // The grain keeps its size, whatever it covers.
                        int gx = (int)(lx + 4096) & 1023, gy = (int)(ly + 4096) & 1023;
                        uint32_t q = sparkle->px[(size_t)(gy % sparkle->h) * sparkle->w + gx % sparkle->w];
                        float k = 0.62f + 1.1f * ((q & 255) + (q >> 8 & 255) + (q >> 16 & 255)) / 765 * 0.62f;
                        for (int i = 0; i < 3; ++i) c[i] = std::min(1.f, c[i] * k);
                    }
                }
                if (w.grey) { float g = 0.3f * c[0] + 0.59f * c[1] + 0.11f * c[2]; c[0] = c[1] = c[2] = g; }
                if (mask) {
                    float q[4];
                    sample(mask->px.data(), mask->w, mask->h, mu * mask->w, mv * mask->h, q);
                    a *= q[3] / 255;
                }
                if (w.light && !w.adds) c[0] = c[1] = c[2] = 1;
                a *= c[3];
                sum[0] += c[0] * a; sum[1] += c[1] * a; sum[2] += c[2] * a; sum[3] += a;
            }
            if (sum[3] <= 0) continue;
            float o[4] = {sum[0] / sum[3] * t.r, sum[1] / sum[3] * t.g, sum[2] / sum[3] * t.b, sum[3] / (taps * taps)};
            s.px[(size_t)y * s.w + x] = pack(o);
        } });
}

static std::string plain(const std::string& t) {        // drops NGUI's [colour] and [b] marks
    std::string o;
    for (size_t i = 0; i < t.size(); ++i) {
        if (t[i] == '[') {
            size_t e = t.find(']', i);
            if (e != std::string::npos && e - i >= 2 && e - i <= 9 && t.find_first_not_of("0123456789abcdefABCDEF/-usibc", i + 1) >= e) { i = e; continue; }
        }
        o += t[i];
    }
    return o;
}

std::vector<ICanvas::Letter> SoftCanvas::letters(const Widget& w) {
    std::vector<Letter> out;
    const std::vector<unsigned> s = codepoints(plain(w.text));
    if (s.empty()) return out;
    // Laid out like rasteriseLabel() does it, at the resting size of the screen.
    const float k = rules::kUnit * scale_, bw = w.w * k, bh = w.h * k;
    int px = std::max(6, (int)std::lround(w.size * k));
    std::vector<Line> lines;
    float lh;
    for (;; --px) {
        lh = px + w.spacing * k;
        const float widest = wrap(Font::Title, px, s, w.overflow == 2 ? 1e9f : bw + 0.5f, lines, true);
        if (w.overflow == 2 || px <= 6) break;
        const bool wide = widest > bw + 1, many = w.lines && (int)lines.size() > w.lines;
        if (w.overflow == 0 && (wide || many || lines.size() * lh > bh + 0.15f * px)) continue;
        if (w.overflow == 3 && many) continue;
        break;
    }
    const float left = w.left() * k + bw / 2;
    float y = (w.bottom() + w.h / 2) * k + lines.size() * lh / 2 - lh / 2;
    for (auto& l : lines) {
        float x = left - l.width / 2;
        for (size_t i = l.from; i < l.to; ++i) {
            const float wide = glyph(Font::Title, px, s[i], true).advance;
            if (s[i] > ' ') {
                std::string one;
                const unsigned c = s[i];
                if (c < 0x80) one += (char)c;
                else if (c < 0x800) { one += (char)(0xC0 | c >> 6); one += (char)(0x80 | (c & 63)); }
                else { one += (char)(0xE0 | c >> 12); one += (char)(0x80 | (c >> 6 & 63)); one += (char)(0x80 | (c & 63)); }
                out.push_back({one, (x + wide / 2) / k, y / k, (int)std::lround(px / k)});
            }
            x += wide;
        }
        y -= lh;
    }
    return out;
}

void SoftCanvas::rasteriseLabel(const Widget& w, const Affine& m, Colour t, Stamp& out) {
    std::vector<unsigned> s = codepoints(plain(w.text));
    if (s.empty()) return;
    if (glyphs_.size() > 6000) glyphs_.clear();
    const float kx = std::hypot(m.a, m.b) * scale_, ky = std::hypot(m.c, m.d) * scale_;
    if (kx <= 0 || ky <= 0) return;
    const float bw = w.w * kx, bh = w.h * ky;
    int px = std::max(6, (int)std::lround(w.size * ky));
    std::vector<Line> lines;
    float lh, widest;
    for (;; --px) {
        lh = px + w.spacing * ky;
        widest = wrap(Font::Title, px, s, w.overflow == 2 ? 1e9f : bw + 0.5f, lines, true);
        if (w.overflow == 2 || px <= 6) break;
        bool wide = widest > bw + 1, many = w.lines && (int)lines.size() > w.lines;
        if (w.overflow == 0 && (wide || many || lines.size() * lh > bh + 0.15f * px)) continue;
        if (w.overflow == 3 && many) continue;
        break;
    }
    const int col = w.pivot % 3, row = w.pivot / 3;
    const float th = lines.size() * lh;
    int align = w.align ? w.align : col + 1;
    if (align > 3) align = 2;
    const float x0 = -col * 0.5f * bw, y0 = row == 0 ? 0 : row == 1 ? -th / 2 : -th;    // pixels from the pivot, y down
    const float edge = w.effect ? std::max(std::fabs(w.effectX), std::fabs(w.effectY)) * ky : 0, pad = px * 0.4f + edge + 2;
    // The text is set level and then, when needed, turned.
    Stamp flat;
    flat.x = (int)std::floor(std::min(x0, w.overflow == 2 ? -col * 0.5f * widest : x0) - pad);
    flat.y = (int)std::floor(y0 - pad);
    flat.w = (int)std::ceil(std::max(bw, widest) + 2 * pad) + 1;
    flat.h = (int)std::ceil(th + 2 * pad) + 1;
    if (flat.w > 4096 || flat.h > 4096) return;
    std::vector<uint8_t> cover((size_t)flat.w * flat.h);
    struct Hole { float x, y, w, h; };
    std::vector<Hole> holes;
    const Glyph& bracket = glyph(Font::Title, px, ')', true);
    const float middle = bracket.y + bracket.h / 2.f;
    float y = y0 + lh / 2 - middle;
    for (auto& l : lines) {
        float x = align == 1 ? x0 : align == 3 ? x0 + bw - l.width : x0 + (bw - l.width) / 2;
        if (w.overflow == 2) x = -col * 0.5f * widest + (align == 1 ? 0 : align == 3 ? widest - l.width : (widest - l.width) / 2);
        for (size_t i = l.from; i < l.to; ++i) {
            const Glyph& q = glyph(Font::Title, px, s[i], true);
            if (s[i] == kEatenChar) holes.push_back({x, y - px * 0.72f, q.advance, px * 0.8f});
            int ox = (int)std::lround(x) + q.x - flat.x, oy = (int)std::lround(y) + q.y - flat.y;
            for (int j = std::max(0, -oy); j < q.h && oy + j < flat.h; ++j)
                for (int k = std::max(0, -ox); k < q.w && ox + k < flat.w; ++k) {
                    uint8_t& d = cover[(size_t)(oy + j) * flat.w + ox + k];
                    d = std::max(d, q.a[(size_t)j * q.w + k]);
                }
            x += q.advance;
        }
        y += lh;
    }
    flat.px.assign(cover.size(), 0);
    const float ink[3] = {t.r, t.g, t.b}, rim[3] = {w.effectColour.r, w.effectColour.g, w.effectColour.b};
    auto at = [&](int x, int y) { return x < 0 || y < 0 || x >= flat.w || y >= flat.h ? 0.f : cover[(size_t)y * flat.w + x] / 255.f; };
    const int ex = (int)std::lround(w.effectX * kx), ey = (int)std::lround(w.effectY * ky);
    for (int j = 0; j < flat.h; ++j)
        for (int i = 0; i < flat.w; ++i) {
            float a = at(i, j), e = 0;
            if (w.effect == 1) e = at(i - ex, j - ey);
            else if (w.effect >= 2) for (int k = 0; k < 9; ++k) e = std::max(e, at(i + (k % 3 - 1) * ex, j + (k / 3 - 1) * ey));
            e *= w.effectColour.a * (1 - a);
            if (a + e <= 0) continue;
            float o[4];
            for (int c = 0; c < 3; ++c) o[c] = (ink[c] * a + rim[c] * e) / (a + e);
            o[3] = a + e;
            flat.px[(size_t)j * flat.w + i] = pack(o);
        }
    const Sprite* hole = holes.empty() ? nullptr : assets_.sprite("concealHole_medium1");
    const Image* im = hole ? load(assets_.atlases()[hole->atlas]) : nullptr;
    for (auto& h : holes)
        for (int j = (int)h.y; j < h.y + h.h; ++j)
            for (int i = (int)h.x; i < h.x + h.w; ++i) {
                int fx = i - flat.x, fy = j - flat.y;
                if (fx < 0 || fy < 0 || fx >= flat.w || fy >= flat.h) continue;
                float u = std::clamp((i + 0.5f - h.x) / h.w, 0.f, 1.f), v = std::clamp((j + 0.5f - h.y) / h.h, 0.f, 1.f), c[4] = {26, 20, 30, 0};
                if (im) sample(im->px.data(), im->w, im->h, hole->x + u * hole->tw, hole->y + v * hole->th, c);
                else if (std::hypot(u - 0.5f, v - 0.5f) < 0.5f) c[3] = 204;
                for (float& q : c) q /= 255;
                if (c[3] > 0) flat.px[(size_t)fy * flat.w + fx] = pack(c);
            }
    if (std::fabs(m.b) < 1e-4f && std::fabs(m.c) < 1e-4f && m.a > 0 && m.d < 0) { out = std::move(flat); return; }
    const float det = m.a * m.d - m.b * m.c;
    for (int j = 0; j < out.h; ++j)
        for (int i = 0; i < out.w; ++i) {
            float X = (out.x + i + 0.5f) / scale_, Y = (out.y + j + 0.5f) / scale_;
            float fx = (m.d * X - m.c * Y) / det * kx - flat.x, fy = -(-m.b * X + m.a * Y) / det * ky - flat.y, c[4];
            if (fx < 0 || fy < 0 || fx >= flat.w || fy >= flat.h) continue;
            sample(flat.px.data(), flat.w, flat.h, fx, fy, c);
            for (float& q : c) q /= 255;
            out.px[(size_t)j * out.w + i] = pack(c);
        }
}

static void bounds(const Widget& w, const Affine& m, float scale, float& x0, float& y0, float& x1, float& y1) {
    x0 = y0 = 1e9f; x1 = y1 = -1e9f;
    for (int i = 0; i < 4; ++i) {
        float x = w.left() + (i & 1) * w.w, y = w.bottom() + (i >> 1) * w.h, X = (m.a * x + m.c * y) * scale, Y = (m.b * x + m.d * y) * scale;
        x0 = std::min(x0, X); x1 = std::max(x1, X); y0 = std::min(y0, Y); y1 = std::max(y1, Y);
    }
}

bool SoftCanvas::huge(const Widget& w, const Affine& m) const {
    float x0, y0, x1, y1;
    bounds(w, m, scale_, x0, y0, x1, y1);
    return x1 - x0 > w_ + 400 || y1 - y0 > h_ + 400;
}

void SoftCanvas::prepare(const Widget& w, const Affine& m, Colour t, Stamp& s, bool cut) {
    float x0, y0, x1, y1;
    bounds(w, m, scale_, x0, y0, x1, y1);
    s.x = (int)std::floor(x0 + 0.01f); s.y = (int)std::floor(y0 + 0.01f);
    s.w = (int)std::ceil(x1 - 0.01f) - s.x; s.h = (int)std::ceil(y1 - 0.01f) - s.y;
    if (cut && huge(w, m)) {
        const int offX = (int)std::lround(m.tx * scale_), offY = (int)std::lround(m.ty * scale_);
        int r = std::min(s.x + s.w, w_ - offX), b = std::min(s.y + s.h, h_ - offY);
        s.x = std::max(s.x, -offX); s.y = std::max(s.y, -offY);
        s.w = std::max(0, r - s.x); s.h = std::max(0, b - s.y);
    }
    s.px.assign((size_t)std::max(0, s.w) * std::max(0, s.h), 0);
    if (w.kind == Widget::Label) rasteriseLabel(w, m, t, s);
    else rasterise(w, m, t, s);
}

void SoftCanvas::widget(const Widget& w, const Affine& m, Colour t) {
    if (w.kind <= Widget::Area || t.a <= 0.003f || (w.kind == Widget::Label && w.text.empty()) || live(w, m, t)) return;
    if (w.kind == Widget::Texture && w.material.kind == Material::Rays && w.w * std::hypot(m.a, m.b) >= 1500 && rays(w, m, t)) return;
    char look[420];
    const Material& q = w.material;
    snprintf(look, sizeof look, "%d %.1f %.1f %d|%d %d %d %.3f %d %.1f %.3f %.3f %.3f %.3f|%d %.2f %.2f %.2f %.3f|%d %d|%d %d %d %d %.1f %d|%.4f %.4f %.4f %.4f|%.3f %.3f %.3f|",
             w.kind, w.w, w.h, w.pivot, w.type, w.flip, w.fillDirection, w.fill, w.fillInvert, w.radius, w.inner, w.outer, w.centreX, w.centreY,
             q.kind, q.inner, q.outer, q.curve, q.kind == Material::Rays ? w.phase - std::floor(w.phase) : q.x + q.y * 10 + q.stretch * 100 + q.segments, w.grey, w.light + 2 * w.adds,
             w.size, w.align, w.overflow, w.lines, w.spacing, w.effect, m.a, m.b, m.c, m.d, t.r, t.g, t.b);
    std::string key = look;
    if (q.kind == Material::Rays || q.kind == Material::Circle || w.effect) {
        snprintf(look, sizeof look, "%.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f|", q.a.r, q.a.g, q.a.b, q.a.a, q.b.r, q.b.g, q.b.b, q.b.a, q.c.a,
                 w.effectColour.r + w.effectX * 10, w.effectColour.g + w.effectY * 10, w.effectColour.b + w.effectColour.a * 10);
        key += look;
    }
    key += w.kind == Widget::Label ? w.text : w.picture + "|" + w.mask;
    const int offX = (int)std::lround(m.tx * scale_), offY = (int)std::lround(m.ty * scale_);
    // Of a widget much larger than the screen only the visible part is made, for its present place.
    if (huge(w, m)) key += "@" + std::to_string(offX) + "," + std::to_string(offY);
    auto it = sheets_.find(key);
    if (it == sheets_.end()) {
        Sheet s;
        prepare(w, m, t, s);
        measureRows(s);
        const size_t bytes = s.px.size() * 4;
        while (sheetBytes_ + bytes > sheetBudget && !sheetUse_.empty()) {
            auto old = sheets_.find(sheetUse_.back());
            sheetBytes_ -= old->second.px.size() * 4;
            sheets_.erase(old);
            sheetUse_.pop_back();
        }
        sheetUse_.push_front(key);
        s.use = sheetUse_.begin();
        sheetBytes_ += bytes;
        it = sheets_.emplace(key, std::move(s)).first;
    }
    const Sheet& s = it->second;
    sheetUse_.splice(sheetUse_.begin(), sheetUse_, s.use);
    const int ox = (int)std::lround(m.tx * scale_) + s.x, oy = (int)std::lround(m.ty * scale_) + s.y;
    const unsigned alpha = byte(t.a);
    for (int y = std::max(0, cy0_ - oy); y < s.h && oy + y < cy1_; ++y) {
        const uint32_t* row = &s.px[(size_t)y * s.w];
        uint32_t* to = px_ + (size_t)(oy + y) * stride_ + ox;
        const Span& r = s.rows[y];
        const int from = std::max(r.from, cx0_ - ox), end = std::min(r.to, cx1_ - ox);
        if (w.light) {
            for (int x = from; x < end; ++x) {
                uint32_t p = row[x], d = to[x];
                unsigned a = (p >> 24) * alpha / 255;
                if (!a) continue;
                unsigned cr = std::min<uint32_t>(255, (d & 255) + (p & 255) * a / 255), cg = std::min<uint32_t>(255, (d >> 8 & 255) + (p >> 8 & 255) * a / 255);
                unsigned cb = std::min<uint32_t>(255, (d >> 16 & 255) + (p >> 16 & 255) * a / 255);
                to[x] = 0xFF000000u | cb << 16 | cg << 8 | cr;
            }
            continue;
        }
        const int solid = alpha >= 255 ? std::max(from, r.solidFrom) : end, solidEnd = std::min(end, r.solidTo);
        for (int x = from; x < end; ++x) {
            if (x == solid && solidEnd > x) { memcpy(to + x, row + x, (size_t)(solidEnd - x) * 4); x = solidEnd - 1; continue; }
            uint32_t p = row[x];
            unsigned a = alpha >= 255 ? p >> 24 : (p >> 24) * alpha / 255;
            if (a) blend(ox + x, oy + y, p & 255, p >> 8 & 255, p >> 16 & 255, a);
        }
    }
}

} // namespace kip
