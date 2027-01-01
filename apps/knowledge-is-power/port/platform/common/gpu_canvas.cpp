#include "gpu_canvas.hpp"

#include <chrono>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace kip {

static unsigned byte(float v) { return (unsigned)(std::clamp(v, 0.f, 1.f) * 255 + 0.5f); }
static uint32_t rgba(Colour c) { return byte(c.a) << 24 | byte(c.b) << 16 | byte(c.g) << 8 | byte(c.r); }

namespace {
// Keys are raw numbers: printing them for every widget of every frame would take longer than drawing.
struct Key {
    std::string s;
    explicit Key(char kind) { s.reserve(160); s += kind; }
    Key& operator<<(int v) { s.append((const char*)&v, sizeof v); return *this; }
    Key& operator<<(const std::string& t) { *this << (int)t.size(); s += t; return *this; }
    Key& operator<<(Colour c) { return *this << (int)rgba(c); }
    Key& real(float v, float steps) { return *this << (int)std::lround(v * steps); }
};
}

// How many texels a part of a picture gets when it is made smaller by a whole number.
static int texels(int length, int step) { return (length + step - 1) / step; }

GpuCanvas::~GpuCanvas() { forget(); }

// --- pictures in graphics memory --------------------------------------------

int GpuCanvas::upload(int w, int h, const uint32_t* px, int stride) {
    if (w <= 0 || h <= 0 || w > largestSide || h > largestSide) return 0;
    const size_t size = (size_t)((w + 7) & ~7) * h * 4;
    for (;;) {
        if (bytes_ + size <= textureBudget)
            if (int id = gpu_.create(w, h, px, stride)) { bytes_ += size; return id; }
        // The least recently used one goes; what this frame has drawn is still needed.
        auto oldest = textures_.end();
        for (auto i = textures_.begin(); i != textures_.end(); ++i)
            if (i->second.id && i->second.used != frame_ && (oldest == textures_.end() || frame_ - i->second.used > frame_ - oldest->second.used)) oldest = i;
        auto piece = placed_.end();
        for (auto i = placed_.begin(); i != placed_.end(); ++i)
            if (i->second.t.used != frame_ && (piece == placed_.end() || frame_ - i->second.t.used > frame_ - piece->second.t.used)) piece = i;
        auto drop = [&](const Texture& t) { if (t.id) { gpu_.release(t.id); bytes_ -= (size_t)((t.w + 7) & ~7) * t.h * 4; } };
        if (piece != placed_.end() && (oldest == textures_.end() || frame_ - piece->second.t.used > frame_ - oldest->second.used)) { drop(piece->second.t); placed_.erase(piece); }
        else if (oldest != textures_.end()) { drop(oldest->second); textures_.erase(oldest); }
        else return 0;
    }
}

GpuCanvas::Texture* GpuCanvas::find(const std::string& key) {
    auto it = textures_.find(key);
    if (it == textures_.end()) return nullptr;
    it->second.used = frame_;
    return &it->second;
}

const GpuCanvas::Texture& GpuCanvas::keep(const std::string& key, Texture t) {
    t.used = frame_;
    return textures_[key] = t;
}

// Uploads the visible part. `bleed` prepares it for being scaled or turned: a clear rim, and clear pixels in the
// colour of their neighbours, since smooth sampling mixes them in.
GpuCanvas::Texture GpuCanvas::trimmed(Stamp& s, bool bleed) {
    int x0 = s.w, x1 = 0, y0 = s.h, y1 = 0;
    for (int y = 0; y < s.h; ++y) {
        const uint32_t* row = &s.px[(size_t)y * s.w];
        int a = 0, b = s.w;
        while (a < b && !(row[a] >> 24)) ++a;
        if (a == b) continue;
        while (!(row[b - 1] >> 24)) --b;
        x0 = std::min(x0, a); x1 = std::max(x1, b); y0 = std::min(y0, y); y1 = y + 1;
    }
    Texture t;
    if (x0 >= x1) return t;
    t.x = s.x + x0; t.y = s.y + y0; t.w = x1 - x0; t.h = y1 - y0;
    if (!bleed) { t.id = upload(t.w, t.h, &s.px[(size_t)y0 * s.w + x0], s.w); return t; }
    const int w = t.w + 2, h = t.h + 2;
    std::vector<uint32_t> px((size_t)w * h);
    for (int y = 0; y < t.h; ++y) memcpy(&px[(size_t)(y + 1) * w + 1], &s.px[(size_t)(y0 + y) * s.w + x0], (size_t)t.w * 4);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            uint32_t& p = px[(size_t)y * w + x];
            if (p >> 24) continue;
            for (int j = std::max(0, y - 1); j <= std::min(h - 1, y + 1) && !p; ++j)
                for (int i = std::max(0, x - 1); i <= std::min(w - 1, x + 1); ++i)
                    if (uint32_t q = px[(size_t)j * w + i]; q >> 24) { p = q & 0xFFFFFF; break; }
        }
    --t.x; --t.y; t.w = w; t.h = h;
    t.id = upload(w, h, px.data(), w);
    return t;
}

void GpuCanvas::forget() {
    for (auto& t : textures_) if (t.second.id) gpu_.release(t.second.id);
    for (auto& p : placed_) if (p.second.t.id) gpu_.release(p.second.t.id);
    textures_.clear();
    placed_.clear();
    batch_.clear();
    bytes_ = 0;
}

void GpuCanvas::trim() {
    spent_ = 0;
    SoftCanvas::trim();
    if (frame_ % 128) return;
    for (auto i = seen_.begin(); i != seen_.end();) i = frame_ - i->second > 60 ? seen_.erase(i) : std::next(i);
    for (auto i = still_.begin(); i != still_.end();) i = frame_ - i->second.last > 2 ? still_.erase(i) : std::next(i);
    rayMeshes_.remove_if([&](const RayMesh& r) { return frame_ - r.used > 60; });
}

void GpuCanvas::putImage(const std::string& name, const wire::Bytes& encoded) {
    SoftCanvas::putImage(name, encoded);
    // Only what was made of the old picture goes.
    auto drop = [&](const Texture& t) { if (t.id) { gpu_.release(t.id); bytes_ -= (size_t)((t.w + 7) & ~7) * t.h * 4; } };
    for (auto i = textures_.begin(); i != textures_.end();)
        if (i->first.find(name) != std::string::npos) { drop(i->second); i = textures_.erase(i); } else ++i;
    for (auto i = placed_.begin(); i != placed_.end();)
        if (i->first.find(name) != std::string::npos) { drop(i->second.t); i = placed_.erase(i); } else ++i;
}

wire::Bytes GpuCanvas::jpeg(int size, const std::function<void(ICanvas&)>& draw, int quality) {
    soft_ = true;
    wire::Bytes out = SoftCanvas::jpeg(size, draw, quality);
    soft_ = false;
    return out;
}

// --- triangles --------------------------------------------------------------

// Cuts a convex shape to a box; returns the number of corners left. `out` needs room for count + 4.
static int cut(const Gpu::Vertex* in, int count, Gpu::Vertex* out, float x0, float y0, float x1, float y1) {
    Gpu::Vertex a[24], b[24];
    std::copy_n(in, count, a);
    for (int side = 0; side < 4 && count; ++side) {
        auto inside = [&](const Gpu::Vertex& p) { return side == 0 ? p.x - x0 : side == 1 ? x1 - p.x : side == 2 ? p.y - y0 : y1 - p.y; };
        int n = 0;
        for (int i = 0; i < count; ++i) {
            const Gpu::Vertex &p = a[i], &q = a[(i + 1) % count];
            const float dp = inside(p), dq = inside(q);
            if (dp >= 0) b[n++] = p;
            if ((dp >= 0) != (dq >= 0)) {
                const float k = dp / (dp - dq);
                b[n++] = {p.x + (q.x - p.x) * k, p.y + (q.y - p.y) * k, p.u + (q.u - p.u) * k, p.v + (q.v - p.v) * k};
            }
        }
        std::copy_n(b, count = n, a);
    }
    std::copy_n(a, count, out);
    return count;
}

void GpuCanvas::flush() {
    if (!batch_.empty()) gpu_.triangles(batchTexture_, batch_.data(), (int)batch_.size(), batchTint_, batchLight_);
    batch_.clear();
}

void GpuCanvas::polygon(int texture, const Vertex* v, int count, uint32_t tint, bool light) {
    if (!texture || count < 3 || !(tint >> 24)) return;
    float x0 = v[0].x, x1 = x0, y0 = v[0].y, y1 = y0;
    for (int i = 1; i < count; ++i) { x0 = std::min(x0, v[i].x); x1 = std::max(x1, v[i].x); y0 = std::min(y0, v[i].y); y1 = std::max(y1, v[i].y); }
    if (x1 <= cx0_ || y1 <= cy0_ || x0 >= cx1_ || y0 >= cy1_) return;
    Vertex part[24];
    if (x0 < cx0_ || y0 < cy0_ || x1 > cx1_ || y1 > cy1_) {
        count = cut(v, count, part, (float)cx0_, (float)cy0_, (float)cx1_, (float)cy1_);
        v = part;
    }
    if (texture != batchTexture_ || tint != batchTint_ || light != batchLight_ || batch_.size() > 24000) flush();
    batchTexture_ = texture; batchTint_ = tint; batchLight_ = light;
    for (int i = 2; i < count; ++i) { batch_.push_back(v[0]); batch_.push_back(v[i - 1]); batch_.push_back(v[i]); }
}

void GpuCanvas::quad(const Texture& t, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, uint32_t tint, bool light) {
    if (x0 >= x1 || y0 >= y1) return;
    const Vertex v[4] = {{x0, y0, u0, v0}, {x1, y0, u1, v0}, {x1, y1, u1, v1}, {x0, y1, u0, v1}};
    polygon(t.id, v, 4, tint, light);
}

// --- plain shapes -----------------------------------------------------------

const GpuCanvas::Texture& GpuCanvas::white() {
    static const std::string key = "white";
    if (const Texture* t = find(key)) return *t;
    const std::vector<uint32_t> px(64, 0xFFFFFFFF);
    Texture t;
    t.w = t.h = 8;
    t.id = upload(8, 8, px.data(), 8);
    return keep(key, t);
}

// A white disc with a clear rim of one pixel: corners, dots and the ends of lines are cut from it.
const GpuCanvas::Texture& GpuCanvas::disc(int radius) {
    const std::string key = (Key('d') << radius).s;
    if (const Texture* t = find(key)) return *t;
    Texture t;
    t.w = t.h = 2 * radius + 2;
    std::vector<uint32_t> px((size_t)t.w * t.h);
    for (int y = 0; y < t.h; ++y)
        for (int x = 0; x < t.w; ++x) {
            float d = std::hypot(x + 0.5f - radius - 1, y + 0.5f - radius - 1) - radius;
            px[(size_t)y * t.w + x] = byte(0.5f - d) << 24 | 0xFFFFFF;
        }
    t.id = upload(t.w, t.h, px.data(), t.w);
    return keep(key, t);
}

void GpuCanvas::clear(Colour c) {
    if (soft_) return SoftCanvas::clear(c);
    c.a = 1;
    quad(white(), 0, 0, (float)w_, (float)h_, 0.5f, 0.5f, 0.5f, 0.5f, rgba(c));
}

void GpuCanvas::round(Rect r, float radius, Colour c) {
    if (soft_) return SoftCanvas::round(r, radius, c);
    const float x = r.x * scale_, y = r.y * scale_, w = r.w * scale_, h = r.h * scale_, R = std::min({radius * scale_, w / 2, h / 2});
    if (w <= 0 || h <= 0) return;
    if (R < 1) return quad(white(), std::round(x), std::round(y), std::round(x + w), std::round(y + h), 0.5f, 0.5f, 0.5f, 0.5f, rgba(c));
    const Texture& t = disc(std::clamp((int)std::ceil(R), 1, 180));
    const float rim = R / (t.w / 2 - 1);
    const float xs[4] = {x - rim, x + R, x + w - R, x + w + rim}, ys[4] = {y - rim, y + R, y + h - R, y + h + rim}, us[4] = {0, 0.5f, 0.5f, 1};
    for (int j = 0; j < 3; ++j)
        for (int i = 0; i < 3; ++i) quad(t, xs[i], ys[j], xs[i + 1], ys[j + 1], us[i], us[j], us[i + 1], us[j + 1], rgba(c));
}

void GpuCanvas::line(float ax, float ay, float bx, float by, float width, Colour c) {
    if (soft_) return SoftCanvas::line(ax, ay, bx, by, width, c);
    ax *= scale_; ay *= scale_; bx *= scale_; by *= scale_;
    const float R = std::max(0.5f, width * scale_ / 2), len = std::hypot(bx - ax, by - ay);
    const float dx = len > 1e-3f ? (bx - ax) / len : 1, dy = len > 1e-3f ? (by - ay) / len : 0;
    const Texture& t = disc(std::clamp((int)std::ceil(R), 1, 180));
    const float reach = R + R / (t.w / 2 - 1);
    const float along[4] = {-reach, 0, len, len + reach}, us[4] = {0, 0.5f, 0.5f, 1};
    for (int i = 0; i < 3; ++i) {
        Vertex v[4];
        for (int k = 0; k < 4; ++k) {
            const int end = i + (k == 1 || k == 2);
            const float side = k < 2 ? -reach : reach;
            v[k] = {ax + dx * along[end] - dy * side, ay + dy * along[end] + dx * side, us[end], k < 2 ? 0.f : 1.f};
        }
        polygon(t.id, v, 4, rgba(c), false);
    }
}

// --- pictures ---------------------------------------------------------------

void GpuCanvas::blit(const Image& im, float sx, float sy, float sw, float sh, Rect r, Colour tint) {
    if (soft_) return SoftCanvas::blit(im, sx, sy, sw, sh, r, tint);
    const float x0 = std::round(r.x * scale_), y0 = std::round(r.y * scale_), x1 = std::round((r.x + r.w) * scale_), y1 = std::round((r.y + r.h) * scale_);
    const int w = (int)sw, h = (int)sh;
    if (x0 >= x1 || y0 >= y1 || w < 1 || h < 1) return;
    // Much smaller than the source: neighbours are averaged first, which looks better and saves memory.
    const int step = std::clamp((int)std::min(sw / (x1 - x0), sh / (y1 - y0)), 1, 8);
    const std::string key = (Key('b') << (int)im.id << (int)sx << (int)sy << w << h << step).s;
    Texture* t = find(key);
    if (t && t->id && t->version != im.version && step == 1) {       // the camera has a new picture
        gpu_.update(t->id, 0, 0, w, h, &im.px[(size_t)(int)sy * im.w + (int)sx], im.w);
        t->version = im.version;
    }
    if (!t) {
        Texture n;
        n.version = im.version;
        const uint32_t* from = &im.px[(size_t)(int)sy * im.w + (int)sx];
        n.w = (w + step - 1) / step; n.h = (h + step - 1) / step;
        if (step == 1) n.id = upload(w, h, from, im.w);
        else {
            std::vector<uint32_t> px((size_t)n.w * n.h);
            for (int y = 0; y < n.h; ++y)
                for (int x = 0; x < n.w; ++x) {
                    unsigned sum[4] = {}, count = 0;
                    for (int j = y * step; j < std::min(h, (y + 1) * step); ++j)
                        for (int i = x * step; i < std::min(w, (x + 1) * step); ++i, ++count) {
                            const uint32_t p = from[(size_t)j * im.w + i], a = p >> 24;
                            sum[0] += (p & 255) * a; sum[1] += (p >> 8 & 255) * a; sum[2] += (p >> 16 & 255) * a; sum[3] += a;
                        }
                    const unsigned a = std::max(1u, sum[3]);
                    px[(size_t)y * n.w + x] = sum[3] / count << 24 | sum[2] / a << 16 | sum[1] / a << 8 | sum[0] / a;
                }
            n.id = upload(n.w, n.h, px.data(), n.w);
        }
        keep(key, n);
        t = find(key);
    }
    quad(*t, x0, y0, x1, y1, 0, 0, sw / step / t->w, sh / step / t->h, rgba(tint));
}

// Brings the picture up to date with the cells that were wiped since the last frame.
void GpuCanvas::wipe(Placed& p, const WipeTable& w) {
    const int n = w.size();
    int x0 = n, y0 = n, x1 = -1, y1 = -1;
    p.clean.resize((size_t)n * n);
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x) {
            uint8_t& c = p.clean[(size_t)y * n + x];
            if ((c != 0) == w.clean(x, y)) continue;
            c = w.clean(x, y);
            x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y);
        }
    if (x1 < 0) return;
    // Every cell is averaged with its neighbours, so that the wiped edge is smooth; it reaches two cells further.
    const Stamp& s = p.s;
    const int fx = std::clamp((x0 - 2) * s.w / n, 0, s.w), tx = std::clamp((x1 + 3) * s.w / n + 1, 0, s.w);
    const int fy = std::clamp((y0 - 2) * s.h / n, 0, s.h), ty = std::clamp((y1 + 3) * s.h / n + 1, 0, s.h);
    if (fx >= tx || fy >= ty) return;
    std::vector<float> cover((size_t)n * n);
    for (int y = std::max(0, y0 - 4); y <= std::min(n - 1, y1 + 4); ++y)
        for (int x = std::max(0, x0 - 4); x <= std::min(n - 1, x1 + 4); ++x) {
            int left = 0;
            for (int j = -1; j <= 1; ++j)
                for (int i = -1; i <= 1; ++i) left += !p.clean[(size_t)std::clamp(y + j, 0, n - 1) * n + std::clamp(x + i, 0, n - 1)];
            cover[(size_t)y * n + x] = left / 9.f;
        }
    const int wide = tx - fx;
    std::vector<uint32_t> out((size_t)wide * (ty - fy));
    rows(ty - fy, wide, [&](int from, int to) { for (int row = from; row < to; ++row) {
        const int y = fy + row;
        const float cv = std::clamp((y + 0.5f) * n / s.h - 0.5f, 0.f, n - 1.f);
        const int iv = (int)cv, iv1 = std::min(iv + 1, n - 1);
        const float fv = cv - iv;
        for (int x = fx; x < tx; ++x) {
            uint32_t c = s.px[(size_t)y * s.w + x];
            if (!(c >> 24)) continue;
            const float cu = std::clamp((x + 0.5f) * n / s.w - 0.5f, 0.f, n - 1.f);
            const int iu = (int)cu, iu1 = std::min(iu + 1, n - 1);
            const float fu = cu - iu, *a = &cover[(size_t)iv * n], *b = &cover[(size_t)iv1 * n];
            const float k = (a[iu] * (1 - fu) + a[iu1] * fu) * (1 - fv) + (b[iu] * (1 - fu) + b[iu1] * fu) * fv;
            if (k <= 0.35f) c &= 0xFFFFFF;
            else if (k < 0.85f) {       // a darker rim gives the gloop some thickness
                const unsigned shade = (unsigned)(150 + (k - 0.35f) * 210), alpha = (unsigned)((c >> 24) * std::min(1.f, (k - 0.35f) * 8));
                c = alpha << 24 | ((c >> 16 & 255) * shade >> 8) << 16 | ((c >> 8 & 255) * shade >> 8) << 8 | (c & 255) * shade >> 8;
            }
            out[(size_t)row * wide + x - fx] = c;
        }
    } });
    gpu_.update(p.t.id, fx, fy, wide, ty - fy, out.data(), wide);
}

bool GpuCanvas::place(const std::string& name, const Quad& q, Colour tint, const WipeTable* wiped, const std::string& face) {
    if (soft_) return SoftCanvas::place(name, q, tint, wiped, face);
    // Kept level and in its size on the screen; the chip turns it.
    const float lu = std::hypot(q.ux, q.uy) * scale_, lv = std::hypot(q.vx, q.vy) * scale_;
    const float k = std::min({1.f, w_ / std::max(lu, 1.f), h_ / std::max(lv, 1.f)});
    const int w = std::max(1, (int)std::lround(lu * k)), h = std::max(1, (int)std::lround(lv * k));
    const std::string key = (Key(wiped ? 'w' : 'p') << name << face << w << h << (wiped ? Key(' ').real(q.x, 10).real(q.y, 10).s : std::string())).s;
    auto it = placed_.find(key);
    if (it == placed_.end()) {
        const Image* im = load(name);
        if (!im) return false;
        Placed p;
        if (face.empty()) {
            Cells c{im, {0, 0, im->w, im->w}, {0, 0, im->h, im->h}, 1, {}, {}, {0, 0, 1, 1}, {0, 0, 1, 1}};
            while (c.step < 16 && std::min((float)im->w / w, (float)im->h / h) > c.step * 1.6f) c.step *= 2;
            c.us[1][1] = (float)texels(im->w, c.step); c.vs[1][1] = (float)texels(im->h, c.step);
            Pixels q = scaled(c, w, h, 0, nullptr);
            p.s.w = q.w; p.s.h = q.h;
            p.s.px = std::move(q.px);
        } else p.s = stamp(*im, Quad::box(0, 0, (w - 0.01f) / scale_, (h - 0.01f) / scale_), {}, load(face));
        p.t.w = p.s.w; p.t.h = p.s.h;
        p.t.id = upload(p.s.w, p.s.h, p.s.px.data(), p.s.w);
        p.s.rows = {};
        if (!wiped) p.s.px = {};
        if (!p.t.id) return true;
        it = placed_.emplace(key, std::move(p)).first;
    }
    Placed& p = it->second;
    p.t.used = frame_;
    if (wiped) wipe(p, *wiped);
    const float x = q.x * scale_, y = q.y * scale_, ux = q.ux * scale_, uy = q.uy * scale_, vx = q.vx * scale_, vy = q.vy * scale_;
    const Vertex v[4] = {{x, y, 0, 0}, {x + ux, y + uy, 1, 0}, {x + ux + vx, y + uy + vy, 1, 1}, {x + vx, y + vy, 0, 1}};
    polygon(p.t.id, v, 4, rgba(tint), false);
    return true;
}

bool GpuCanvas::triangles(const std::string& name, const Corner* c, int count, Colour tint) {
    if (soft_) return SoftCanvas::triangles(name, c, count, tint);
    const std::string key = (Key('m') << name).s;
    const Texture* t = find(key);
    if (!t) {
        const Image* im = load(name);
        if (!im) return false;
        Texture n;
        n.w = im->w; n.h = im->h;
        n.id = upload(n.w, n.h, im->px.data(), n.w);
        t = &keep(key, n);
    }
    for (int i = 0; i + 2 < count; i += 3) {
        const Vertex v[3] = {{c[i].x * scale_, c[i].y * scale_, c[i].u, c[i].v}, {c[i + 1].x * scale_, c[i + 1].y * scale_, c[i + 1].u, c[i + 1].v},
                             {c[i + 2].x * scale_, c[i + 2].y * scale_, c[i + 2].u, c[i + 2].v}};
        polygon(t->id, v, 3, rgba(tint), false);
    }
    return true;
}

// --- text -------------------------------------------------------------------

void GpuCanvas::text(Font f, const std::string& utf8, Rect box, float size, Colour c, Align align) {
    if (soft_) return SoftCanvas::text(f, utf8, box, size, c, align);
    if (utf8.empty()) return;
    const std::string key = (Key('t') << (int)f << (int)align << utf8).real(box.w * scale_, 16).real(box.h * scale_, 16).real(size, 16).s;
    const Texture* t = find(key);
    const bool eaten = utf8.find("\xEE\x80\x80") != std::string::npos;      // kEatenChar
    if (!t || eaten) {
        Stamp s;
        setText(f, utf8, box, size, align, t ? nullptr : &s, c.a);          // draws the holes itself
        if (!t) t = &keep(key, trimmed(s, false));
    }
    const float x = std::round(box.x * scale_) + t->x, y = std::round(box.y * scale_) + t->y;
    quad(*t, x, y, x + t->w, y + t->h, 0, 0, 1, 1, rgba(c));
}

// --- widgets of the original screens ----------------------------------------

// Rays and spirals: rings of small tiles over a picture of stripes, which moves when the rays turn. A row of that
// picture has edges as soft as they need to be where a pair of rays is so many pixels wide.
bool GpuCanvas::turning(const Widget& w, const Affine& m, Colour tint) {
    constexpr int kPair = 256, kPairs = 4, kRows = 8;
    const Material& q = w.material;
    const float unit = std::hypot(m.a, m.b) * scale_, half = std::max(1.f, std::max(w.w, w.h) / 2);
    const bool big = w.w * std::hypot(m.a, m.b) >= 1500;        // fills the screen, whatever its type
    if (unit <= 0 || !w.mask.empty() || (q.segments <= 0 && q.curve == 0) || (!big && (w.type != Widget::Fan || w.centreX != 0.5f || w.centreY != 0.5f || w.w != w.h))) return false;

    const std::string stripes = (Key('s') << q.a << q.b).s;
    const Texture* t = find(stripes);
    if (!t) {
        std::vector<uint32_t> px((size_t)kPair * kPairs * kRows);
        const uint32_t a = rgba(q.a), b = rgba(q.b);
        for (int y = 0; y < kRows; ++y)
            for (int x = 0; x < kPair; ++x) {
                const float at = (x + 0.5f) / kPair, d = at < 0.25f ? -at : at < 0.75f ? at - 0.5f : 1 - at;     // B fills the upper half
                const float k = std::clamp(0.5f + d * (float)(2 << y), 0.f, 1.f);
                uint32_t c = 0;
                for (int i = 0; i < 32; i += 8) c |= (uint32_t)((a >> i & 255) * (1 - k) + (b >> i & 255) * k + 0.5f) << i;
                for (int i = 0; i < kPairs; ++i) px[(size_t)(y * kPairs + i) * kPair + x] = c;
            }
        Texture n;
        n.w = kPair * kPairs; n.h = kRows;
        n.id = upload(n.w, n.h, px.data(), n.w);
        t = &keep(stripes, n);
    }

    Key key('r');
    key.real(m.a, 1e4f).real(m.b, 1e4f).real(m.c, 1e4f).real(m.d, 1e4f).real(m.tx, 20).real(m.ty, 20).real(w.w, 10).real(w.h, 10) << w.pivot;
    key.real(w.centreX, 1000).real(w.centreY, 1000).real(w.inner, 1000).real(w.outer, 1000).real(q.segments, 100).real(q.curve, 1000).real(q.twist, 1000)
        << cx0_ << cy0_ << cx1_ << cy1_;
    auto mesh = std::find_if(rayMeshes_.begin(), rayMeshes_.end(), [&](const RayMesh& r) { return r.key == key.s; });
    if (mesh == rayMeshes_.end()) {
        if (rayMeshes_.size() >= 8) rayMeshes_.pop_back();
        rayMeshes_.push_front({key.s, {}, frame_});
        mesh = rayMeshes_.begin();
        const float cx = w.left() + w.centreX * w.w, cy = w.bottom() + w.centreY * w.h;
        float bx0 = (float)cx0_, by0 = (float)cy0_, bx1 = (float)cx1_, by1 = (float)cy1_, reach = half * w.outer, from = half * w.inner;
        if (big) {
            // As far as the furthest corner of the screen; only the part inside the widget shows.
            float ox, oy, x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
            m.at(cx, cy, ox, oy);
            for (int i = 0; i < 4; ++i) {
                float x, y;
                m.at(w.left() + (i & 1) * w.w, w.bottom() + (i >> 1) * w.h, x, y);
                x0 = std::min(x0, x * scale_); x1 = std::max(x1, x * scale_); y0 = std::min(y0, y * scale_); y1 = std::max(y1, y * scale_);
            }
            bx0 = std::max(bx0, std::round(x0)); by0 = std::max(by0, std::round(y0)); bx1 = std::min(bx1, std::round(x1)); by1 = std::min(by1, std::round(y1));
            from = reach = 0;
            for (int i = 0; i < 4; ++i) reach = std::max(reach, std::hypot((i & 1 ? bx1 : bx0) - ox * scale_, (i >> 1 ? by1 : by0) - oy * scale_) / unit);
            reach *= 1.01f;             // the rim is made of straight pieces
            if (q.segments <= 0) reach = std::min(reach, half * w.outer);
        }
        // A small screen shows no difference with fewer tiles, and every corner costs its processor time.
        const bool small = h_ <= 300;
        const int around = std::clamp((int)std::ceil(q.segments * (small ? 1 : 2)), small ? 32 : big && q.segments > 0 ? 48 : 96, small ? 96 : 192);
        const int rings = q.curve != 0 ? (small ? 18 : 32) : small ? 7 : 10;
        auto corner = [&](int ring, int step, float base) {
            const float r = from + (reach - from) * std::pow((float)ring / rings, 1.5f), angle = step * 6.2831853f / around;
            Vertex v;
            m.at(cx + r * std::cos(angle), cy + r * std::sin(angle), v.x, v.y);
            v.x *= scale_; v.y *= scale_;
            v.u = step * q.segments / around - base;
            const float k = r / half;
            if (q.curve != 0) v.u += q.curve * (k + q.twist * (std::pow(std::max(k, 1e-4f), 0.33f) - 1) / 0.33f) / 6.2831853f;
            const float change = q.segments / (6.2831853f * std::max(r * unit, 0.5f)) + std::fabs(q.curve) / (6.2831853f * half * unit);
            v.v = (std::clamp(std::log2(1 / change) - 1, 0.f, kRows - 1.f) + 0.5f) / kRows;
            return v;
        };
        for (int i = 0; i < rings; ++i)
            for (int j = 0; j < around; ++j) {
                Vertex v[4] = {corner(i, j, 0), corner(i + 1, j, 0), corner(i + 1, j + 1, 0), corner(i, j + 1, 0)};
                const float base = std::floor(std::min({v[0].u, v[1].u, v[2].u, v[3].u}));
                for (Vertex& p : v) p.u -= base;
                Vertex part[24];
                const int n = cut(v, 4, part, bx0, by0, bx1, by1);
                for (int k = 2; k < n; ++k) for (int p : {0, k - 1, k}) mesh->v.push_back(part[p]);
            }
    }
    mesh->used = frame_;
    flush();
    batch_ = mesh->v;
    const float shift = w.phase - std::floor(w.phase);
    for (Vertex& v : batch_) v.u = (v.u + shift) / kPairs;
    batchTexture_ = t->id; batchTint_ = rgba(tint); batchLight_ = false;
    if (!t->id) batch_.clear();
    return true;
}

// The part of a picture, cut into up to nine cells that are made smaller one by one, so that a border never mixes
// with the middle that is stretched.
GpuCanvas::Pixels GpuCanvas::shrunk(const Cells& c) const {
    const Image& im = *c.im;
    const int step = c.step;
    auto cuts = [&](const int at[4]) {
        std::vector<int> out;
        for (int i = 0; i < 3; ++i)
            for (int n = texels(at[i + 1] - at[i], step), k = 0; k < n; ++k) out.push_back(at[i] + (at[i + 1] - at[i]) * k / n);
        out.push_back(at[3]);
        return out;
    };
    const std::vector<int> xs = cuts(c.x), ys = cuts(c.y);
    Pixels p;
    p.w = (int)xs.size() - 1; p.h = (int)ys.size() - 1;
    p.px.resize((size_t)p.w * p.h);
    rows(p.h, p.w * step * step, [&](int from, int to) { for (int j = from; j < to; ++j) {
        uint32_t* out = &p.px[(size_t)j * p.w];
        if (step == 1) { memcpy(out, &im.px[(size_t)ys[j] * im.w + xs[0]], (size_t)p.w * 4); continue; }
        for (int i = 0; i < p.w; ++i) {
            unsigned r = 0, g = 0, b = 0, a = 0, count = 0;
            for (int v = ys[j]; v < ys[j + 1]; ++v)
                for (int u = xs[i]; u < xs[i + 1]; ++u, ++count) {
                    const uint32_t q = im.px[(size_t)v * im.w + u], k = q >> 24;
                    r += (q & 255) * k; g += (q >> 8 & 255) * k; b += (q >> 16 & 255) * k; a += k;
                }
            out[i] = a ? (a / count) << 24 | (b / a) << 16 | (g / a) << 8 | r / a : 0;
        }
    } });
    return p;
}

// Clear pixels take the colour of a neighbour, since smooth sampling mixes them in.
void GpuCanvas::polish(Texture& t, std::vector<uint32_t>& px) const {
    auto rim = [&](int i, int j) { return px[(size_t)j * t.w + i] >> 24 > 8; };
    for (int i = 0; i < t.w && !t.sharp; ++i) t.sharp = rim(i, 0) || rim(i, t.h - 1);
    for (int j = 0; j < t.h && !t.sharp; ++j) t.sharp = rim(0, j) || rim(t.w - 1, j);
    t.flat = std::all_of(px.begin(), px.end(), [&](uint32_t p) { return p == 0xFFFFFFFFu; });
    for (int j = 0; j < t.h; ++j)
        for (int i = 0; i < t.w; ++i) {
            uint32_t* p = &px[(size_t)j * t.w + i];
            if (*p >> 24) continue;
            *p = 0;
            const uint32_t near[4] = {i ? p[-1] : 0, i + 1 < t.w ? p[1] : 0, j ? p[-t.w] : 0, j + 1 < t.h ? p[t.w] : 0};
            for (uint32_t q : near) if (q >> 24) { *p = q & 0xFFFFFF; break; }
        }
}

// Such a part for the chip. This only copies or averages: the chip does the rest. The corners can be rounded by
// so much of the width and of the height. The rim is a line of clear texels all around.
const GpuCanvas::Texture& GpuCanvas::source(const Cells& c, bool light, float roundX, float roundY, bool rim) {
    Key key('q');
    key << (int)c.im->id << c.step << (int)light;
    for (int i = 0; i < 4; ++i) key << c.x[i] << c.y[i];
    key.real(roundX, 1000).real(roundY, 1000) << (int)rim;
    Texture* old = find(key.s);
    if (old && old->version == c.im->version) return *old;
    Pixels p = shrunk(c);
    if (rim) {
        Pixels wide;
        wide.w = p.w + 2; wide.h = p.h + 2;
        wide.px.resize((size_t)wide.w * wide.h);
        for (int j = 0; j < p.h; ++j) memcpy(&wide.px[(size_t)(j + 1) * wide.w + 1], &p.px[(size_t)j * p.w], (size_t)p.w * 4);
        p = std::move(wide);
    }
    Texture t;
    t.version = c.im->version;
    t.w = p.w; t.h = p.h;
    if (light) for (uint32_t& q : p.px) if (q >> 24) q |= 0xFFFFFF;
    if (roundX > 0 && roundY > 0) {
        const float rx = roundX * t.w, ry = roundY * t.h, r = std::min(rx, ry);
        for (int j = 0; j < t.h; ++j) {
            const float dy = std::max(0.f, std::fabs(j + 0.5f - t.h / 2.f) - (t.h / 2.f - ry)) / ry;
            for (int i = 0; i < t.w; ++i) {
                const float dx = std::max(0.f, std::fabs(i + 0.5f - t.w / 2.f) - (t.w / 2.f - rx)) / rx;
                if (dx == 0 && dy == 0) continue;
                const float cover = std::clamp((1 - std::sqrt(dx * dx + dy * dy)) * r, 0.f, 1.f);
                uint32_t& q = p.px[(size_t)j * t.w + i];
                q = (q & 0xFFFFFF) | (uint32_t)((q >> 24) * cover) << 24;
            }
        }
    }
    polish(t, p.px);
    if (light) for (uint32_t& q : p.px) q |= 0xFFFFFF;
    if (old && old->id && old->w == t.w && old->h == t.h) {
        gpu_.update(old->id, 0, 0, t.w, t.h, p.px.data(), t.w);
        old->version = t.version;
        return *old;
    }
    t.id = upload(t.w, t.h, p.px.data(), t.w);
    return keep(key.s, t);
}

void GpuCanvas::findGrain() {
    if (!grain_.empty()) return;
    const Image* s = load("tex/glitter.png");
    grain_.assign(1024 * 1024, 128);
    if (!s) return;
    uint8_t shine[766];
    for (int i = 0; i < 766; ++i) shine[i] = (uint8_t)(128 * (0.62f + 1.1f * i / 765 * 0.62f) + 0.5f);
    for (int y = 0; y < 1024; ++y)
        for (int x = 0; x < 1024; ++x) {
            const uint32_t q = s->px[(size_t)(y % s->h) * s->w + x % s->w];
            grain_[(size_t)y * 1024 + x] = shine[(q & 255) + (q >> 8 & 255) + (q >> 16 & 255)];
        }
}

void GpuCanvas::preload(const std::vector<std::string>& more) {
    SoftCanvas::preload(more);
    findGrain();
}

// Such a part in a given size, sprinkled with glitter if there is a grain.
GpuCanvas::Pixels GpuCanvas::scaled(const Cells& c, int width, int height, int flip, const Grain* grain) const {
    const Pixels p = shrunk(c);
    struct At { int a, b, k, grain, next; };      // two texels, their mix, and the grain at the start and half a pixel later
    auto line = [&](int count, const float on[4], const float uv[3][2], int size, float start, float unit, bool flip) {
        std::vector<At> out((size_t)count);
        for (int i = 0; i < count; ++i) {
            float f = (i + 0.5f) / count;
            const int g = (int)std::floor(start + unit * (i + 0.25f)) & 1023, h = (int)std::floor(start + unit * (i + 0.75f)) & 1023;
            if (flip) f = 1 - f;
            if (f < on[0] || f > on[3]) { out[i] = {-1, 0, 0, g, h}; continue; }
            int cell = f < on[1] ? 0 : f < on[2] ? 1 : 2;
            if (on[cell + 1] - on[cell] < 1e-6f) cell = 1;
            const float t = std::clamp(uv[cell][0] + (uv[cell][1] - uv[cell][0]) * (f - on[cell]) / std::max(1e-6f, on[cell + 1] - on[cell]) - 0.5f, 0.f, size - 1.f);
            out[i] = {(int)t, std::min((int)t + 1, size - 1), (int)((t - (int)t) * 256), g, h};
        }
        return out;
    };
    Pixels out;
    out.w = width; out.h = height;
    const auto cols = line(width, c.px, c.us, p.w, grain ? grain->x : 0, grain ? grain->w / width : 0, flip & 1);
    const auto lines = line(height, c.py, c.vs, p.h, grain ? grain->y : 0, grain ? grain->h / height : 0, flip & 2);
    out.px.resize((size_t)width * height);
    rows(height, width, [&](int from, int to) { for (int j = from; j < to; ++j) {
        const At& y = lines[j];
        if (y.a < 0) continue;
        const uint32_t *top = &p.px[(size_t)y.a * p.w], *low = &p.px[(size_t)y.b * p.w];
        const uint8_t *g0 = grain ? &grain_[(size_t)y.grain * 1024] : nullptr, *g1 = grain ? &grain_[(size_t)y.next * 1024] : nullptr;
        for (int i = 0; i < width; ++i) {
            const At& x = cols[i];
            if (x.a < 0) continue;
            const uint32_t q[4] = {top[x.a], top[x.b], low[x.a], low[x.b]};
            if (!((q[0] | q[1] | q[2] | q[3]) >> 24)) continue;
            uint32_t r, g, b, a;
            if (q[0] == q[1] && q[0] == q[2] && q[0] == q[3]) { r = q[0] & 255; g = q[0] >> 8 & 255; b = q[0] >> 16 & 255; a = q[0] >> 24; }
            else {
                const unsigned k3 = (unsigned)(x.k * y.k) >> 8, k1 = x.k - k3, k2 = y.k - k3, k[4] = {256 - k1 - k2 - k3, k1, k2, k3};
                unsigned sum[4] = {};
                for (int n = 0; n < 4; ++n) {
                    const unsigned m = k[n] * (q[n] >> 24);
                    sum[0] += (q[n] & 255) * m; sum[1] += (q[n] >> 8 & 255) * m; sum[2] += (q[n] >> 16 & 255) * m; sum[3] += m;
                }
                if (sum[3] < 256) continue;
                r = sum[0] / sum[3]; g = sum[1] / sum[3]; b = sum[2] / sum[3]; a = sum[3] >> 8;
            }
            uint32_t& to = out.px[(size_t)j * width + i];
            if (!grain) { to = a << 24 | b << 16 | g << 8 | r; continue; }
            const unsigned shine = g0[x.grain] + g0[x.next] + g1[x.grain] + g1[x.next];
            to = a << 24 | std::min<uint32_t>(255, b * shine >> 9) << 16 | std::min<uint32_t>(255, g * shine >> 9) << 8 | std::min<uint32_t>(255, r * shine >> 9);
        }
    } });
    return out;
}

// Counts the time that a frame spends on making pictures.
struct GpuCanvas::Work {
    explicit Work(double& to) : to_(to) {}
    ~Work() { to_ += std::chrono::duration<double>(std::chrono::steady_clock::now() - from_).count(); }
private:
    double& to_;
    std::chrono::steady_clock::time_point from_ = std::chrono::steady_clock::now();
};

// Glitter keeps the size of its grain, whatever it covers, so it needs a picture as large as on the screen.
const GpuCanvas::Texture& GpuCanvas::grained(const std::string& key, const Cells& c, const Widget& w, float sx, float sy) {
    if (Texture* t = find(key)) return *t;
    findGrain();
    const Grain grain{w.left() + 4096, 4096 - w.bottom() - w.h, w.w, w.h};
    Pixels p = scaled(c, std::max(1, (int)std::lround(w.w * sx)), std::max(1, (int)std::lround(w.h * sy)), w.flip, &grain);
    Texture t;
    t.w = p.w; t.h = p.h;
    polish(t, p.px);
    t.id = upload(t.w, t.h, p.px.data(), t.w);
    return keep(key, t);
}

// Circles and rings of up to three colours: a fan over a strip that has the colours from the centre outwards.
bool GpuCanvas::circle(const Widget& w, const Affine& m, Colour tint) {
    const Material& q = w.material;
    const bool ring = w.type == Widget::Ring;
    if (!w.mask.empty() || w.grey || w.light || w.flip || (w.type != Widget::Simple && w.type != Widget::Mesh && !ring)) return false;
    if (std::fabs(m.b) * w.w * scale_ > 0.5f && !ring) return false;
    const float ky = std::max(1.f, 1 + q.stretch) / std::max(1.f, 1 - q.stretch);
    if (ring && (q.x != 0.5f || q.y != 0.5f || ky != 1)) return false;
    // Everything is measured in widths, like in the original.
    float far = w.outer / 2;
    if (!ring) { far = 0; for (int i = 0; i < 4; ++i) far = std::max(far, std::hypot((i & 1) - q.x, ((i >> 1) - q.y) * ky)); }
    const float pixel = 1 / (w.w * std::hypot(m.a, m.b) * scale_);
    if (ring) far += pixel;
    constexpr int kSize = 1024;
    if (far <= 0 || far / pixel > 4 * kSize) return false;
    Key key('c');
    (key << q.a << q.b << q.c).real(q.inner, 1e4f).real(q.outer, 1e4f).real(far, 1e4f).real(ring ? w.inner : 0, 1e4f).real(pixel, 1e6f) << (int)ring;
    const Texture* t = find(key.s);
    if (!t) {
        std::vector<uint32_t> px(kSize * 2);
        for (int i = 0; i < kSize; ++i) {
            const float r = (i + 0.5f) / kSize * far, e = 0.7f * pixel;
            const float k1 = std::clamp((r - q.inner + e) / (2 * e), 0.f, 1.f), k2 = std::clamp((r - q.outer + e) / (2 * e), 0.f, 1.f);
            auto mix = [&](float a, float b, float c) { return (a * (1 - k1) + b * k1) * (1 - k2) + c * k2; };
            Colour c{mix(q.a.r, q.b.r, q.c.r), mix(q.a.g, q.b.g, q.c.g), mix(q.a.b, q.b.b, q.c.b), mix(q.a.a, q.b.a, q.c.a)};
            if (ring) c.a *= std::clamp((w.outer / 2 - r) / pixel + 0.5f, 0.f, 1.f) * (w.inner > 0 ? std::clamp((r - w.inner / 2) / pixel + 0.5f, 0.f, 1.f) : 1);
            px[i] = px[kSize + i] = rgba(c);
        }
        Texture n;
        n.w = kSize; n.h = 2;
        n.id = upload(kSize, 2, px.data(), kSize);
        t = &keep(key.s, n);
    }
    const int around = std::clamp((int)(std::sqrt(far / pixel) * 5), 24, 144);
    const float reach = far / std::cos(3.14159265f / around);      // so that the straight sides stay outside
    const float x0 = ring ? -9.f : 0.f, x1 = ring ? 9.f : 1.f;
    float rim[145][2];
    for (int i = 0; i < around; ++i) {
        const float angle = i * 6.2831853f / around;
        rim[i][0] = q.x + reach * std::cos(angle); rim[i][1] = q.y + reach * std::sin(angle) / ky;
    }
    rim[around][0] = rim[0][0]; rim[around][1] = rim[0][1];
    auto inside = [&](const Vertex& p) { return p.x >= x0 && p.x <= x1 && p.y >= x0 && p.y <= x1; };
    for (int i = 0; i < around; ++i) {
        Vertex v[3] = {{q.x, q.y, 0, 0.5f}, {rim[i][0], rim[i][1], 1, 0.5f}, {rim[i + 1][0], rim[i + 1][1], 1, 0.5f}}, part[24];
        int n = 3;
        if (inside(v[0]) && inside(v[1]) && inside(v[2])) std::copy(v, v + 3, part);
        else n = cut(v, 3, part, x0, x0, x1, x1);
        for (int k = 0; k < n; ++k) {
            const float x = w.left() + part[k].x * w.w, y = w.bottom() + part[k].y * w.h;
            m.at(x, y, part[k].x, part[k].y);
            part[k].x *= scale_; part[k].y *= scale_;
        }
        polygon(t->id, part, n, rgba(tint), false);
    }
    return true;
}

// Plain pictures, stretched or not, are most of every screen. They go to the chip nearly as they are, so that a
// new screen does not have to wait for the processor.
bool GpuCanvas::direct(const Widget& w, const Affine& m, Colour tint) {
    if (w.kind != Widget::Sprite && w.kind != Widget::Texture) return false;
    if (w.kind == Widget::Texture && w.material.kind == Material::Circle) return circle(w, m, tint);
    const bool glitter = w.material.kind == Material::Glitter || (w.kind == Widget::Sprite && w.picture.compare(0, 14, "GUIKipGlitter:") == 0);
    const bool ring = w.type == Widget::Ring && w.kind == Widget::Sprite && !w.flip, rounded = w.type == Widget::Rounded && w.kind == Widget::Texture;
    const bool tiled = w.type == Widget::Tiled && w.kind == Widget::Sprite && !w.flip && !glitter, full = w.type == Widget::Filled && w.fill >= 1;
    if ((w.type != Widget::Simple && w.type != Widget::Sliced && w.type != Widget::Mesh && !ring && !rounded && !tiled && !full)
        || (w.material.kind != Material::Plain && !glitter) || !w.mask.empty() || w.grey || (glitter && (w.light || ring || rounded))) return false;
    const float kx = std::hypot(m.a, m.b) * scale_, ky = std::hypot(m.c, m.d) * scale_;
    if (kx <= 1e-5f || ky <= 1e-5f) return true;
    const bool turned = std::fabs(m.b) * w.w * scale_ > 0.5f || std::fabs(m.c) * w.h * scale_ > 0.5f;
    if (glitter && huge(w, m)) return false;

    Cells c{nullptr, {}, {}, 1, {}, {}, {0, 0, 1, 1}, {0, 0, 1, 1}};      // px, py: where the cuts lie on the widget, from the top left
    float shrink, cell[2] = {1, 1};      // size of a tile, units
    if (w.kind == Widget::Sprite) {
        const size_t colon = w.picture.find(':');
        const Sprite* s = assets_.sprite(w.picture.substr(colon == std::string::npos ? 0 : colon + 1));
        c.im = s ? load(assets_.atlases()[s->atlas]) : nullptr;
        if (!c.im || s->x + s->tw > c.im->w || s->y + s->th > c.im->h) return true;
        c.x[0] = c.x[1] = s->x; c.x[2] = c.x[3] = s->x + s->tw; c.y[0] = c.y[1] = s->y; c.y[2] = c.y[3] = s->y + s->th;
        if (w.type == Widget::Sliced && (s->bl | s->br | s->bt | s->bb)) {
            if (s->bl + s->br > s->w || s->bt + s->bb > s->h || s->tl + s->tr > s->tw || s->tt + s->tb > s->th) return false;
            c.x[1] += s->tl; c.x[2] -= s->tr; c.y[1] += s->tt; c.y[2] -= s->tb;
            const float fx = std::min(1.f, w.w / std::max(1, s->bl + s->br)), fy = std::min(1.f, w.h / std::max(1, s->bt + s->bb));
            c.px[1] = s->bl * fx / w.w; c.px[2] = 1 - s->br * fx / w.w; c.py[1] = s->bt * fy / w.h; c.py[2] = 1 - s->bb * fy / w.h;
            shrink = 1 / std::max(kx * fx / s->kx, ky * fy / s->ky);
        } else if (tiled) {
            cell[0] = (float)s->w; cell[1] = (float)s->h;
            shrink = 1 / std::max(kx / s->kx, ky / s->ky);
        } else {
            const float wide = (float)(s->w + s->pl + s->pr), high = (float)(s->h + s->pt + s->pb);
            c.px[0] = c.px[1] = s->pl / wide; c.px[2] = c.px[3] = (s->pl + s->w) / wide;
            c.py[0] = c.py[1] = s->pt / high; c.py[2] = c.py[3] = (s->pt + s->h) / high;
            shrink = std::min(wide * s->kx / (w.w * kx), high * s->ky / (w.h * ky));
        }
    } else {
        if (w.picture.empty()) return false;
        c.im = load(w.picture.find_first_of("/:") == std::string::npos ? "tex/" + w.picture + ".png" : w.picture);
        if (!c.im) return true;
        c.x[2] = c.x[3] = c.im->w; c.y[2] = c.y[3] = c.im->h;
        shrink = std::min(c.im->w / (w.w * kx), c.im->h / (w.h * ky));
    }
    // Glitter gets one picture for the usual size and a new one whenever it has grown or shrunk by a fifth.
    const float rest = rules::kUnit * scale_;
    auto level = [&](float k) { return rest * std::exp2(std::ceil(std::log2(k / rest) * 4 - 0.08f) / 4); };
    float sx = level(kx), sy = level(ky);
    if (glitter) {
        while (sx * w.w > 2048 || sy * w.h > 2048 || sx * w.w * sy * w.h > 1.2e6f) { sx /= 2; sy /= 2; }
        shrink /= std::max(sx / kx, sy / ky);
    }
    while (c.step < 16 && shrink > c.step * 1.6f) c.step *= 2;

    // Texels of every cell. A stretched middle starts and ends in the centres of its texels, away from the borders.
    auto spans = [&](const int at[4], const float on[4], float size, float out[3][2]) {
        float from = 0;
        for (int i = 0; i < 3; ++i) {
            const int n = texels(at[i + 1] - at[i], c.step);
            const float inset = i == 1 && n > 0 && (at[1] > at[0] || at[2] < at[3]) && (on[2] - on[1]) * size > n * 1.5f ? 0.5f : 0;
            out[i][0] = from + inset; out[i][1] = from + n - inset;
            from += n;
        }
    };
    spans(c.x, c.px, w.w * kx, c.us);
    spans(c.y, c.py, w.h * ky, c.vs);

    const Texture* t;
    if (glitter) {
        Key key('g');
        key << w.picture << w.type << w.pivot << w.flip;
        key.real(w.w, 10).real(w.h, 10).real(sx, 1e4f).real(sy, 1e4f);
        if (late() && !find(key.s)) return true;
        Work work(spent_);
        t = &grained(key.s, c, w, sx, sy);
    } else t = &source(c, w.light && !w.adds, rounded ? std::min(0.5f, w.radius / w.w) : 0, rounded ? std::min(0.5f, w.radius / w.h) : 0);
    if (!t->id) return true;
    if (turned && t->sharp && !t->flat) {       // needs smooth edges, which the chip only makes with a clear rim around the picture
        if (ring || rounded || tiled || glitter) return false;
        t = &source(c, w.light && !w.adds, 0, 0, true);
        if (!t->id) return true;
        for (int i = 0; i < 3; ++i) for (int k = 0; k < 2; ++k) { ++c.us[i][k]; ++c.vs[i][k]; }
        auto widen = [](float on[4], float uv[3][2]) {          // half a texel over each end
            int a = 0, b = 2;
            while (a < 2 && on[a + 1] - on[a] <= 1e-6f) ++a;
            while (b > 0 && on[b + 1] - on[b] <= 1e-6f) --b;
            const float first = (on[a + 1] - on[a]) / std::max(1.f, uv[a][1] - uv[a][0]) / 2, last = (on[b + 1] - on[b]) / std::max(1.f, uv[b][1] - uv[b][0]) / 2;
            for (int i = 0; i <= a; ++i) on[i] -= first;
            for (int i = b + 1; i < 4; ++i) on[i] += last;
            uv[a][0] -= 0.5f; uv[b][1] += 0.5f;
        };
        widen(c.px, c.us);
        widen(c.py, c.vs);
    }

    // What stands still sits on whole pixels like its neighbours; what moves goes smoothly.
    Key place('@');
    (place << w.picture).real(w.w, 10).real(w.h, 10).real(m.tx * scale_, 16).real(m.ty * scale_, 16);
    auto seen = seen_.find(place.s);
    const bool still = seen != seen_.end() && frame_ - seen->second <= 1;
    if (seen == seen_.end()) seen_.emplace(place.s, frame_); else seen->second = frame_;
    const float ox = still ? std::round(m.tx * scale_) : m.tx * scale_, oy = still ? std::round(m.ty * scale_) : m.ty * scale_;
    auto corner = [&](float X, float Y, float u, float v) {         // X, Y: 0..1 of the widget from the top left
        const float lx = w.left() + X * w.w, ly = w.bottom() + (1 - Y) * w.h;
        return Vertex{(m.a * lx + m.c * ly) * scale_ + ox, (m.b * lx + m.d * ly) * scale_ + oy, u, v};
    };
    const uint32_t shade = rgba(tint);

    if (turned && t->flat) {            // one plain colour: a rim of one pixel fades out
        static const std::string soft = "soft";
        const Texture* d = find(soft);
        if (!d) {
            uint32_t px[16];
            for (int i = 0; i < 16; ++i) px[i] = (i % 4 % 3 && i / 4 % 3 ? 0xFF000000u : 0) | 0xFFFFFF;
            Texture n;
            n.w = n.h = 4;
            n.id = upload(4, 4, px, 4);
            d = &keep(soft, n);
        }
        const float ex = 0.5f / (w.w * kx), ey = 0.5f / (w.h * ky);
        const float X[4] = {-ex, ex, 1 - ex, 1 + ex}, Y[4] = {-ey, ey, 1 - ey, 1 + ey}, U[4] = {0.125f, 0.375f, 0.625f, 0.875f};
        for (int j = 0; j < 3; ++j)
            for (int i = 0; i < 3; ++i) {
                const Vertex v[4] = {corner(X[i], Y[j], U[i], U[j]), corner(X[i + 1], Y[j], U[i + 1], U[j]), corner(X[i + 1], Y[j + 1], U[i + 1], U[j + 1]), corner(X[i], Y[j + 1], U[i], U[j + 1])};
                polygon(d->id, v, 4, shade, w.light);
            }
        return true;
    }
    if (glitter) {
        const Vertex v[4] = {corner(0, 0, 0, 0), corner(1, 0, 1, 0), corner(1, 1, 1, 1), corner(0, 1, 0, 1)};
        polygon(t->id, v, 4, shade, false);
        return true;
    }
    if (tiled) {                // from the top left; the last ones are cut
        const float tw = cell[0] / w.w, th = cell[1] / w.h;
        for (int j = 0; j * th < 1; ++j)
            for (int i = 0; i * tw < 1; ++i) {
                const float x0 = i * tw, y0 = j * th, x1 = std::min(1.f, x0 + tw), y1 = std::min(1.f, y0 + th), u = (x1 - x0) / tw, v = (y1 - y0) / th;
                const Vertex q[4] = {corner(x0, y0, 0, 0), corner(x1, y0, u, 0), corner(x1, y1, u, v), corner(x0, y1, 0, v)};
                polygon(t->id, q, 4, shade, w.light);
            }
        return true;
    }
    if (ring) {
        constexpr int kAround = 96;
        auto on = [&](float r, int i) {
            const float X = 0.5f + r / 2 * std::cos(i * 6.2831853f / kAround), Y = 0.5f + r / 2 * std::sin(i * 6.2831853f / kAround);
            return corner(X, Y, (X - c.px[0]) / (c.px[3] - c.px[0]), (Y - c.py[0]) / (c.py[3] - c.py[0]));
        };
        for (int i = 0; i < kAround; ++i) {
            const Vertex v[4] = {on(w.inner, i), on(w.outer, i), on(w.outer, i + 1), on(w.inner, i + 1)};
            polygon(t->id, v, 4, shade, w.light);
        }
        return true;
    }
    for (int j = 0; j < 3; ++j) {
        if (c.py[j + 1] - c.py[j] <= 1e-6f) continue;
        for (int i = 0; i < 3; ++i) {
            if (c.px[i + 1] - c.px[i] <= 1e-6f) continue;
            Vertex v[4];
            for (int k = 0; k < 4; ++k) {
                const int right = k == 1 || k == 2, low = k >= 2;
                const float X = c.px[i + right], Y = c.py[j + low];
                v[k] = corner(w.flip & 1 ? 1 - X : X, w.flip & 2 ? 1 - Y : Y, c.us[i][right] / t->w, c.vs[j][low] / t->h);
            }
            polygon(t->id, v, 4, shade, w.light);
        }
    }
    return true;
}

void GpuCanvas::widget(const Widget& w, const Affine& m, Colour tint) {
    if (soft_) return SoftCanvas::widget(w, m, tint);
    if (w.kind <= Widget::Area || tint.a <= 0.003f || w.w <= 0 || w.h <= 0 || (w.kind == Widget::Label && w.text.empty()) || live(w, m, tint)) return;
    const Material& q = w.material;
    const bool label = w.kind == Widget::Label;
    if (w.kind == Widget::Texture && q.kind == Material::Rays && turning(w, m, tint)) return;
    if (direct(w, m, tint)) return;

    // The chip colours the picture, unless only a part of it takes the colour.
    const bool fixed = label && (w.effect || w.text.find("\xEE\x80\x80") != std::string::npos);
    const Colour ink = fixed ? Colour{tint.r, tint.g, tint.b, 1} : Colour{};
    const uint32_t shade = fixed ? rgba({1, 1, 1, tint.a}) : rgba(tint);
    const bool filling = !label && w.type == Widget::Filled && w.fill < 1;

    Key look('l');
    look << (int)w.kind << w.pivot << (w.grey | w.light << 1 | w.adds << 2);
    look.real(w.w, 10).real(w.h, 10);
    if (label) {
        look << w.text << w.size << w.align << w.overflow << w.lines << w.effect;
        look.real(w.spacing, 10);
        if (w.effect) (look << w.effectColour).real(w.effectX, 100).real(w.effectY, 100);
        if (fixed) look << ink;
    } else {
        look << w.picture << w.mask << w.type << w.flip << (int)q.kind;
        look.real(w.radius, 10).real(w.inner, 1000).real(w.outer, 1000);
        if (q.kind == Material::Circle) (look << q.a << q.b << q.c).real(q.inner, 1000).real(q.outer, 1000).real(q.stretch, 1000).real(q.x, 1000).real(q.y, 1000);
        if (q.kind == Material::Rays) (look << q.a << q.b).real(q.segments, 100).real(q.curve, 1000).real(q.twist, 1000).real(w.phase - std::floor(w.phase), 256).real(w.centreX, 1000).real(w.centreY, 1000);
    }

    const float kx = std::hypot(m.a, m.b) * scale_, ky = std::hypot(m.c, m.d) * scale_;
    if (kx <= 1e-5f || ky <= 1e-5f) return;
    const float offX = std::round(m.tx * scale_), offY = std::round(m.ty * scale_);
    auto seen = seen_.find(look.s);
    const bool known = seen != seen_.end(), fresh = seen == seen_.end() || frame_ - seen->second > 30;
    if (seen == seen_.end()) seen_.emplace(look.s, frame_); else seen->second = frame_;

    if (!filling) {
        // Standing still: made for exactly these pixels.
        Key exact('e');
        exact << look.s;
        exact.real(m.a, 1e4f).real(m.b, 1e4f).real(m.c, 1e4f).real(m.d, 1e4f);
        if (huge(w, m)) exact << (int)offX << (int)offY;
        const Texture* t = find(exact.s);
        if (!t) {
            bool make = fresh;
            if (!fresh) {
                Still& s = still_.emplace(exact.s, Still{0, frame_}).first->second;
                if (frame_ - s.last > 1) s.frames = 0;
                if (s.last != frame_) ++s.frames;
                s.last = frame_;
                if ((make = s.frames >= 8)) still_.erase(exact.s);
            }
            if (make && late()) {               // the next frame makes it, as if it were new there
                if (fresh) { if (known) seen_[look.s] = frame_ - 1000; else seen_.erase(look.s); return; }
                still_[exact.s] = {8, frame_};
                make = false;
            }
            if (make) {
                Work work(spent_);
                Stamp s;
                prepare(w, m, ink, s);
                t = &keep(exact.s, trimmed(s, false));
            }
        }
        if (t) return quad(*t, offX + t->x, offY + t->y, offX + t->x + t->w, offY + t->y + t->h, 0, 0, 1, 1, shade, w.light);
    }

    // Moving: one level picture, never smaller than on the screen, serves until the size has doubled.
    const float rest = rules::kUnit * scale_;
    auto level = [&](float k) { return rest * std::exp2(std::ceil(std::log2(k / rest) - 0.02f)); };
    float sx = level(kx), sy = level(ky);
    if (label) sx = sy = std::max(sx, sy);
    while (sx * w.w > 2048 || sy * w.h > 2048 || sx * w.w * sy * w.h > 1.2e6f) { sx /= 2; sy /= 2; }
    Key moving('m');
    moving << look.s;
    moving.real(sx, 1e4f).real(sy, 1e4f);
    const Texture* t = find(moving.s);
    if (!t) {
        if (late()) return;
        Work work(spent_);
        Widget whole = w;
        whole.fill = 1;
        Stamp s;
        prepare(whole, {sx / scale_, 0, 0, -sy / scale_, 0, 0}, ink, s, false);
        t = &keep(moving.s, trimmed(s, true));
    }
    if (!t->id) return;
    const Texture& p = *t;
    auto put = [&](Vertex* v, int count) {      // x, y: units of the widget
        for (int i = 0; i < count; ++i) {
            const float x = v[i].x, y = v[i].y;
            v[i].u = (x * sx - p.x) / p.w;
            v[i].v = (-y * sy - p.y) / p.h;
            m.at(x, y, v[i].x, v[i].y);
            v[i].x *= scale_; v[i].y *= scale_;
        }
        polygon(p.id, v, count, shade, w.light);
    };
    const float l = p.x / sx, r = (p.x + p.w) / sx, top = -p.y / sy, bottom = -(p.y + p.h) / sy;
    if (!filling) {
        Vertex v[4] = {{l, top, 0, 0}, {r, top, 0, 0}, {r, bottom, 0, 0}, {l, bottom, 0, 0}};
        return put(v, 4);
    }
    const float fill = std::clamp(w.fill, 0.f, 1.f), from = w.fillInvert ? 1 - fill : 0, to = w.fillInvert ? 1 : fill;
    if (w.fillDirection <= 1) {                 // from the left or from below
        const float x0 = w.left() + w.w * from, x1 = w.left() + w.w * to, y0 = w.bottom() + w.h * from, y1 = w.bottom() + w.h * to;
        const bool across = w.fillDirection == 0;
        const float L = across ? std::max(l, x0) : l, R = across ? std::min(r, x1) : r, T = across ? top : std::min(top, y1), B = across ? bottom : std::max(bottom, y0);
        if (L >= R || B >= T) return;
        Vertex v[4] = {{L, T, 0, 0}, {R, T, 0, 0}, {R, B, 0, 0}, {L, B, 0, 0}};
        return put(v, 4);
    }
    for (int i = 0; i < 4; ++i) {               // clockwise from the top, a quarter at a time
        const float a = from + (to - from) * i / 4 * 1.f, b = from + (to - from) * (i + 1) / 4;
        if (a >= b) continue;
        Vertex v[24] = {{0.5f, 0.5f, 0, 0}};
        for (int k = 0; k < 3; ++k) {
            const float angle = (a + (b - a) * k / 2) * 6.2831853f;
            v[k + 1] = {0.5f + 2 * std::sin(angle), 0.5f - 2 * std::cos(angle), 0, 0};
        }
        Vertex part[24];
        const int n = cut(v, 4, part, 0, 0, 1, 1);
        for (int k = 0; k < n; ++k) { part[k].x = w.left() + part[k].x * w.w; part[k].y = w.bottom() + (1 - part[k].y) * w.h; }
        put(part, n);
    }
}

} // namespace kip
