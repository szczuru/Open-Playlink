#include "painter.hpp"
#include "thread.hpp"

#include "../../apps/knowledge-is-power/port/core/text.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <set>
#include <sys/stat.h>

#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_NO_FAILURE_STRINGS
#define STBI_NO_THREAD_LOCALS
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wunused-value"
#endif
#include "../../apps/knowledge-is-power/port/third_party/stb_image.h"
#include "../../apps/knowledge-is-power/port/third_party/stb_truetype.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace playlink {

bool readFile(const std::string& path, std::vector<uint8_t>& out) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    out.resize(n > 0 ? (size_t)n : 0);
    const bool ok = n >= 0 && fread(out.data(), 1, out.size(), f) == out.size();
    fclose(f);
    return ok;
}

std::vector<std::string> jsonKeys(const std::string& path) {
    std::vector<std::string> keys;
    std::vector<uint8_t> b;
    if (!readFile(path, b)) return keys;
    int deep = 0;
    for (size_t i = 0; i < b.size(); ++i) {
        if (b[i] == '{' || b[i] == '[') ++deep;
        else if (b[i] == '}' || b[i] == ']') --deep;
        else if (b[i] == '"') {
            const size_t from = ++i;
            while (i < b.size() && b[i] != '"') i += b[i] == '\\' ? 2 : 1;
            size_t next = i + 1;
            while (next < b.size() && (b[next] == ' ' || b[next] == '\n' || b[next] == '\r' || b[next] == '\t')) ++next;
            if (deep == 1 && next < b.size() && b[next] == ':') keys.emplace_back(b.begin() + (long)from, b.begin() + (long)std::min(i, b.size()));
        }
    }
    return keys;
}

bool writeFile(const std::string& path, const std::string& text) {
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) {
        const std::string folder = path.substr(0, path.find_last_of('/'));
#ifdef _WIN32
        mkdir(folder.c_str());
#else
        mkdir(folder.c_str(), 0777);
#endif
        f = fopen(path.c_str(), "wb");
    }
    if (!f) return false;
    const bool ok = fwrite(text.data(), 1, text.size(), f) == text.size();
    return fclose(f) == 0 && ok;
}

bool Matrix::invert(Matrix& o) const {
    const float det = a * d - b * c;
    if (std::fabs(det) < 1e-9f) return false;
    o = {d / det, -b / det, -c / det, a / det, 0, 0};
    o.tx = -(o.a * tx + o.c * ty);
    o.ty = -(o.b * tx + o.d * ty);
    return true;
}

Matrix Matrix::turn(float r) { const float c = std::cos(r), s = std::sin(r); return {c, s, -s, c, 0, 0}; }

uint32_t faded(uint32_t colour, float alpha) {
    alpha = std::clamp(alpha, 0.f, 1.f);
    return (colour & 0xFFFFFF) | (uint32_t)((colour >> 24) * alpha + 0.5f) << 24;
}

// --- pictures ---------------------------------------------------------------

struct Distances {
    struct Letter { uint32_t c; float x, y, w, h, left, up, step; };
    std::vector<Letter> letters;
    std::vector<uint8_t> px;
    int w = 0, h = 0;
    float size = 1, spread = 1, up = 1, down = 0, step = 1;
    bool read(const std::string& path) {
        std::vector<uint8_t> f;
        if (!readFile(path, f) || f.size() < 32 || std::memcmp(f.data(), "SDF1", 4)) return false;
        int32_t n[2];
        float v[5];
        std::memcpy(n, f.data() + 4, 8);
        std::memcpy(v, f.data() + 12, 20);
        static_assert(sizeof(Letter) == 32, "as in the file");
        if (n[0] < 0 || n[1] < 0 || (uint64_t)n[0] * 32 + (uint64_t)n[1] + 32 > f.size() || v[0] <= 0) return false;
        size = v[0]; spread = v[1]; up = v[2]; down = v[3]; step = v[4];
        letters.resize((size_t)n[0]);
        if (n[0]) std::memcpy(letters.data(), f.data() + 32, (size_t)n[0] * 32);
        int kind = 0;
        uint8_t* p = stbi_load_from_memory(f.data() + 32 + n[0] * 32, n[1], &w, &h, &kind, 1);
        if (!p) return false;
        px.assign(p, p + (size_t)w * h);
        stbi_image_free(p);
        return true;
    }
    const Letter* find(char32_t c) const {
        const auto i = std::lower_bound(letters.begin(), letters.end(), c, [](const Letter& l, char32_t v) { return l.c < v; });
        return i != letters.end() && i->c == c ? &*i : nullptr;
    }
    float at(float x, float y) const {
        x = std::clamp(x - 0.5f, 0.f, (float)w - 1.001f);
        y = std::clamp(y - 0.5f, 0.f, (float)h - 1.001f);
        const int i = (int)x, j = (int)y;
        const float a = x - (float)i, b = y - (float)j;
        const uint8_t *p = &px[(size_t)j * w + i], *q = p + w;
        return ((p[0] * (1 - a) + p[1] * a) * (1 - b) + (q[0] * (1 - a) + q[1] * a) * b) / 255;
    }
};

struct Painter::Font {
    std::string file; std::vector<uint8_t> data; stbtt_fontinfo info{}; int fallback = -1; bool loaded = false, good = false; float em = 1, up = 0.9f, down = 0.2f;
    bool distant = false;
    float thicker = 0, softer = 0;
    std::shared_ptr<Distances> far;
};

struct Unpacked {
    std::string name;
    int w = 0, h = 0;
    uint8_t* px = nullptr;
    void read(const std::string& folder) {
        std::vector<uint8_t> file;
        int n = 0;
        if (readFile(folder + name, file)) px = stbi_load_from_memory(file.data(), (int)file.size(), &w, &h, &n, 4);
    }
};

struct Painter::Loader {
    explicit Loader(std::string f) : folder(std::move(f)) { working = thread.start([](void* p) { ((Loader*)p)->run(); }, this); }
    ~Loader() {
        lock.lock();
        stop = true;
        lock.unlock();
        room.add();
        work.add();
        thread.join();
        for (auto& u : done) stbi_image_free(u.px);
    }
    void run() {
        for (;;) {
            room.take();            // unpacked pictures take a lot of memory: only a few may wait
            work.take();
            Unpacked u;
            lock.lock();
            const bool end = stop;
            if (!end) { u.name = wanted.front(); wanted.pop_front(); }
            lock.unlock();
            if (end) return;
            u.read(folder);
            lock.lock();
            done.push_back(u);
            lock.unlock();
        }
    }
    void want(const std::string& name, bool now) {
        if (!asked.insert(name).second) return;
        lock.lock();
        if (now) wanted.push_front(name); else wanted.push_back(name);
        lock.unlock();
        work.add();
    }
    bool take(Unpacked& u) {
        lock.lock();
        const bool any = !done.empty();
        if (any) { u = done.front(); done.pop_front(); }
        lock.unlock();
        if (!any) return false;
        room.add();
        asked.erase(u.name);
        return true;
    }
    const std::string folder;
    std::set<std::string> asked;            // only used by the main thread
    Lock lock;
    Counter room{3}, work{0};
    std::deque<std::string> wanted;
    std::deque<Unpacked> done;
    bool stop = false, working = false;
    Background thread;
};

Painter::Painter(Gpu& gpu, std::string pictures, size_t memory) : gpu_(gpu), folder_(std::move(pictures)), memory_(memory) {}
Painter::~Painter() {
    loader_.reset();
    for (auto& p : pictures_) if (p.second.p.texture) gpu_.release(p.second.p.texture);
    for (auto& p : pages_) gpu_.release(p.texture);
    if (white_) gpu_.release(white_);
    if (edge_) gpu_.release(edge_);
}

void Painter::begin(int w, int h) {
    width_ = (float)w;
    height_ = (float)h;
    ++frame_;
    clips_.clear();
    batch_.clear();
    Unpacked u;
    if (loader_ && loader_->take(u)) {      // one in each frame: they have to be copied for the graphics chip
        if (!pictures_.count(u.name)) store(u.name, u.w, u.h, (const uint32_t*)u.px);
        stbi_image_free(u.px);
    }
    if (pages_.size() > 8) {            // letters of sizes that are long gone
        for (auto& p : pages_) gpu_.release(p.texture);
        pages_.clear();
        glyphs_.clear();
    }
}

void Painter::makeRoom(size_t bytes) {
    while (memory_ && used_ + bytes > memory_) {
        auto oldest = pictures_.end();
        for (auto i = pictures_.begin(); i != pictures_.end(); ++i)
            if (i->second.p.texture && !i->second.kept && i->second.used < frame_ - 2 && (oldest == pictures_.end() || i->second.used < oldest->second.used)) oldest = i;
        if (oldest == pictures_.end()) return;
        gpu_.release(oldest->second.p.texture);
        used_ -= (size_t)oldest->second.p.w * oldest->second.p.h * 4;
        pictures_.erase(oldest);
    }
}

Picture Painter::picture(const std::string& name) {
    if (name.empty()) return white();
    auto found = pictures_.find(name);
    if (found != pictures_.end()) { found->second.used = frame_; return found->second.p; }
    Unpacked u;
    u.name = name;
    u.read(folder_);
    const Picture p = store(name, u.w, u.h, (const uint32_t*)u.px);
    stbi_image_free(u.px);
    return p;
}

Picture Painter::store(const std::string& name, int w, int h, const uint32_t* px) {
    Stored s;
    s.used = frame_;
    if (px) {
        makeRoom((size_t)w * h * 4);
        s.p = {gpu_.create(w, h, px, w), w, h};
        if (s.p.texture) used_ += (size_t)w * h * 4;
    }
    return pictures_[name] = s, s.p;
}

void Painter::ask(const std::string& name, bool now) {
    if (name.empty() || pictures_.count(name)) return;
    if (!loader_) loader_ = std::make_unique<Loader>(folder_);
    if (loader_->working) loader_->want(name, now); else picture(name);
}

bool Painter::ready(const std::string& name) {
    if (name.empty() || pictures_.count(name)) return true;
    ask(name, true);                // before those that nobody sees yet
    return false;
}

bool Painter::loading() const { return loader_ && !loader_->asked.empty(); }

Picture Painter::keep(const std::string& name, int w, int h, const uint32_t* px) {
    auto& s = pictures_[name];
    if (s.p.texture) { flush(); gpu_.release(s.p.texture); used_ -= (size_t)s.p.w * s.p.h * 4; }
    s = {};
    s.p = {gpu_.create(w, h, px, w), w, h};
    if (s.p.texture) used_ += (size_t)w * h * 4;
    s.kept = true;
    return s.p;
}

Picture Painter::white() {
    if (!white_) { uint32_t px[64]; std::fill_n(px, 64, 0xFFFFFFFFu); white_ = gpu_.create(8, 8, px, 8); }
    return {white_, 8, 8};
}

// --- triangles --------------------------------------------------------------

void Painter::clip(const Rect& r) {
    const Rect o = clipped();
    Rect n;
    n.x = std::max(o.x, r.x);
    n.y = std::max(o.y, r.y);
    n.w = std::max(0.f, std::min(o.right(), r.right()) - n.x);
    n.h = std::max(0.f, std::min(o.bottom(), r.bottom()) - n.y);
    clips_.push_back(n);
}

void Painter::unclip() { if (!clips_.empty()) clips_.pop_back(); }

void Painter::flush() {
    if (!batch_.empty()) gpu_.triangles(texture_, batch_.data(), (int)batch_.size(), tint_, light_);
    batch_.clear();
}

void Painter::quad(int texture, const Matrix& m, const Rect& to, const Rect& from, uint32_t tint, bool light) {
    if (!texture || !(tint >> 24) || to.w == 0 || to.h == 0) return;
    Gpu::Vertex v[4];
    for (int i = 0; i < 4; ++i) {
        const float px = i == 1 || i == 2, py = i > 1;
        const Vec p = m(to.x + px * to.w, to.y + py * to.h);
        v[i] = {p.x, p.y, from.x + px * from.w, from.y + py * from.h};
    }
    shape(texture, v, 4, tint, light);
}

void Painter::shape(int texture, const Gpu::Vertex* corners, int n, uint32_t tint, bool light) {
    using V = Gpu::Vertex;
    V poly[12];
    std::copy_n(corners, n, poly);
    const Rect c = clipped();
    if (c.w <= 0 || c.h <= 0) return;
    float x0 = poly[0].x, x1 = x0, y0 = poly[0].y, y1 = y0;
    for (int i = 1; i < n; ++i) { x0 = std::min(x0, poly[i].x); x1 = std::max(x1, poly[i].x); y0 = std::min(y0, poly[i].y); y1 = std::max(y1, poly[i].y); }
    if (x1 <= c.x || y1 <= c.y || x0 >= c.right() || y0 >= c.bottom()) return;
    if (x0 < c.x || y0 < c.y || x1 > c.right() || y1 > c.bottom()) {
        for (int side = 0; side < 4 && n > 2; ++side) {
            auto inside = [&](const V& v) { return side == 0 ? v.x - c.x : side == 1 ? c.right() - v.x : side == 2 ? v.y - c.y : c.bottom() - v.y; };
            V out[12];
            int k = 0;
            for (int i = 0; i < n; ++i) {
                const V &p = poly[i], &q = poly[(i + 1) % n];
                const float a = inside(p), b = inside(q);
                if (a >= 0) out[k++] = p;
                if ((a >= 0) != (b >= 0)) {
                    const float t = a / (a - b);
                    out[k++] = {p.x + (q.x - p.x) * t, p.y + (q.y - p.y) * t, p.u + (q.u - p.u) * t, p.v + (q.v - p.v) * t};
                }
            }
            std::copy_n(out, n = k, poly);
        }
        if (n < 3) return;
    }
    if (texture != texture_ || tint != tint_ || light != light_ || batch_.size() > 3000) flush();
    texture_ = texture;
    tint_ = tint;
    light_ = light;
    for (int i = 1; i + 1 < n; ++i) { batch_.push_back(poly[0]); batch_.push_back(poly[i]); batch_.push_back(poly[i + 1]); }
}

void Painter::triangles(const Picture& p, const Gpu::Vertex* v, int count, uint32_t tint, bool light) {
    if (!p.texture || count < 3) return;
    count -= count % 3;
    const Rect c = clipped();
    float x0 = v[0].x, x1 = x0, y0 = v[0].y, y1 = y0;
    for (int i = 1; i < count; ++i) { x0 = std::min(x0, v[i].x); x1 = std::max(x1, v[i].x); y0 = std::min(y0, v[i].y); y1 = std::max(y1, v[i].y); }
    if (!(x0 >= c.x && y0 >= c.y && x1 <= c.right() && y1 <= c.bottom())) {
        for (int i = 0; i < count; i += 3) shape(p.texture, v + i, 3, tint, light);
        return;
    }
    // Nothing has to be cut, so whole pieces go at once.
    for (int i = 0; i < count; i += 999) {
        if (p.texture != texture_ || tint != tint_ || light != light_ || batch_.size() > 3000) flush();
        texture_ = p.texture;
        tint_ = tint;
        light_ = light;
        batch_.insert(batch_.end(), v + i, v + std::min(count, i + 999));
    }
}

void Painter::image(const Picture& p, const Matrix& m, const Rect& to, uint32_t tint, const Rect& from, bool light) { quad(p.texture, m, to, from, tint, light); }

void Painter::box(const Picture& p, const Matrix& m, const Rect& to, const float margin[4], float w, float h, uint32_t tint, bool middle) {
    // Too small for its corners: they shrink together.
    const float left = margin[0] * w, right = margin[2] * w, top = margin[1] * h, bottom = margin[3] * h;
    const float kx = left + right > to.w ? to.w / (left + right) : 1, ky = top + bottom > to.h ? to.h / (top + bottom) : 1;
    const float x[4] = {to.x, to.x + left * kx, to.right() - right * kx, to.right()}, y[4] = {to.y, to.y + top * ky, to.bottom() - bottom * ky, to.bottom()};
    const float u[4] = {0, margin[0], 1 - margin[2], 1}, v[4] = {0, margin[1], 1 - margin[3], 1};
    for (int j = 0; j < 3; ++j)
        for (int i = 0; i < 3; ++i)
            if (middle || i != 1 || j != 1) quad(p.texture, m, {x[i], y[j], x[i + 1] - x[i], y[j + 1] - y[j]}, {u[i], v[j], u[i + 1] - u[i], v[j + 1] - v[j]}, tint, false);
}

void Painter::band(const Matrix& m, float cx, float cy, float inner, float outer, int pieces, uint32_t colour) {
    if (outer <= 0 || !(colour >> 24)) return;
    static constexpr int kSteps = 16;
    if (!edge_) {
        uint32_t px[kSteps * 4];
        for (int i = 0; i < kSteps * 4; ++i) px[i] = 0xFFFFFF | (uint32_t)((i % kSteps) * 255 / (kSteps - 1)) << 24;
        edge_ = gpu_.create(kSteps, 4, px, kSteps);
    }
    const float unit = 1 / std::max(0.01f, std::sqrt(std::fabs(m.a * m.d - m.b * m.c))), none = 0.5f / kSteps, full = 1 - none;
    const float half = std::min(unit / 2, (outer - inner) / 4);
    const float radius[4] = {std::max(0.f, inner - half), inner + half, outer - half, outer + half}, shade[4] = {none, full, full, none};
    for (int strip = 0; strip < 3; ++strip) {
        Vec a, b;
        for (int i = 0; i <= pieces; ++i) {
            const float angle = 6.2831853f * (float)i / (float)pieces, c = std::cos(angle), s = std::sin(angle);
            const Vec p = m(cx + c * radius[strip], cy + s * radius[strip]), q = m(cx + c * radius[strip + 1], cy + s * radius[strip + 1]);
            const Gpu::Vertex v[4] = {{a.x, a.y, shade[strip], 0.5f}, {b.x, b.y, shade[strip + 1], 0.5f}, {q.x, q.y, shade[strip + 1], 0.5f}, {p.x, p.y, shade[strip], 0.5f}};
            if (i) shape(edge_, v, 4, colour, false);
            a = p; b = q;
        }
    }
}

// Angles are measured in the picture stretched to a square, as Unity does; y goes up here.
void Painter::pie(const Picture& p, const Matrix& m, const Rect& to, int method, int origin, float amount, bool clockwise, uint32_t tint) {
    if (!p.texture || amount <= 0) return;
    static const float pivots[3][4][2] = {{{0, 0}, {0, 1}, {1, 1}, {1, 0}}, {{0.5f, 0}, {0, 0.5f}, {0.5f, 1}, {1, 0.5f}}, {{0.5f, 0.5f}, {0.5f, 0.5f}, {0.5f, 0.5f}, {0.5f, 0.5f}}};
    // Where it begins when it goes clockwise, in quarters of a circle clockwise from the top.
    static const int begins[3][4] = {{0, 1, 2, 3}, {3, 0, 1, 2}, {2, 1, 0, 3}};
    const int kind = std::clamp(method - 2, 0, 2), o = origin & 3;
    const float cx = pivots[kind][o][0], cy = pivots[kind][o][1], quarter = 1.5707963f, all = quarter * (float)(1 << kind), sweep = all * std::min(amount, 1.f);
    const float first = quarter * (float)begins[kind][o] + (clockwise ? 0 : all - sweep);
    auto corner = [&](float angle) {
        const float dx = std::sin(angle), dy = std::cos(angle);
        const float tx = std::fabs(dx) < 1e-5f ? 9 : (dx > 0 ? 1 - cx : cx) / std::fabs(dx), ty = std::fabs(dy) < 1e-5f ? 9 : (dy > 0 ? 1 - cy : cy) / std::fabs(dy), t = std::min(tx, ty);
        return Vec{cx + dx * t, cy + dy * t};
    };
    auto vertex = [&](const Vec& v) { const Vec q = m(to.x + v.x * to.w, to.y + (1 - v.y) * to.h); return Gpu::Vertex{q.x, q.y, v.x, 1 - v.y}; };
    // Cut at the corners of the square: between them the edge is straight.
    std::vector<float> cuts{first, first + sweep};
    for (int i = 0; i < 4; ++i) {
        const float x = (float)(i == 1 || i == 2) - cx, y = (float)(i > 1) - cy;
        if (std::fabs(x) + std::fabs(y) < 1e-5f) continue;
        for (float angle = std::atan2(x, y) - 4 * quarter; angle < first + sweep; angle += 4 * quarter) if (angle > first) cuts.push_back(angle);
    }
    std::sort(cuts.begin(), cuts.end());
    for (size_t i = 1; i < cuts.size(); ++i) {
        const Gpu::Vertex v[3] = {vertex({cx, cy}), vertex(corner(cuts[i - 1])), vertex(corner(cuts[i]))};
        shape(p.texture, v, 3, tint, false);
    }
}

// --- texts ------------------------------------------------------------------

static constexpr int kPage = 512;

int Painter::font(const std::string& file, int fallback) {
    auto f = std::make_unique<Font>();
    f->file = file;
    f->fallback = fallback;
    fonts_.push_back(std::move(f));
    return (int)fonts_.size() - 1;
}

// The font that has the letter; big ones for other scripts are read only when such a letter turns up.
Painter::Font* Painter::use(int& font, char32_t c) {
    Font* first = nullptr;
    int number = -1;
    for (int i = font; i >= 0 && i < (int)fonts_.size(); i = fonts_[i]->fallback) {
        Font& f = *fonts_[i];
        if (!f.loaded && f.distant) {
            f.loaded = true;
            for (auto& o : fonts_) if (o->far && o->file == f.file) f.far = o->far;        // the same letters with another edge
            if (!f.far) { f.far = std::make_shared<Distances>(); if (!f.far->read(f.file)) f.far.reset(); }
            f.good = f.far != nullptr;
            if (f.good) { f.up = f.far->up; f.down = f.far->down; }
        }
        if (!f.loaded) {
            f.loaded = true;
            f.good = readFile(f.file, f.data) && stbtt_InitFont(&f.info, f.data.data(), 0);
            if (f.good) {
                int up, down, gap;
                stbtt_GetFontVMetrics(&f.info, &up, &down, &gap);
                f.em = stbtt_ScaleForMappingEmToPixels(&f.info, 1);
                f.up = up * f.em;
                f.down = -down * f.em;
            }
        }
        if (!f.good) continue;
        if (!first) { first = &f; number = i; }
        if (f.far ? f.far->find(c) != nullptr : stbtt_FindGlyphIndex(&f.info, (int)c) != 0) { font = i; return &f; }
    }
    if (first) font = number;
    return first;
}

float Painter::ascent(int font, float size) { Font* f = use(font, 'x'); return (f ? f->up : 0.9f) * size; }
float Painter::lineHeight(int font, float size) { Font* f = use(font, 'x'); return (f ? f->up + f->down : 1.1f) * size; }
float Painter::lineStep(int font, float size) { Font* f = use(font, 'x'); return f && f->far ? f->far->step * size : lineHeight(font, size); }
float Painter::unit(int font) { Font* f = use(font, 'x'); return f && f->far ? 1 / f->far->size : 0.01f; }
bool Painter::distances(int font) { return font >= 0 && font < (int)fonts_.size() && fonts_[(size_t)font]->distant; }

int Painter::distanceFont(const std::string& file, int fallback, float thicker, float softer) {
    const int n = font(file, fallback);
    Font& f = *fonts_[(size_t)n];
    f.distant = true;
    f.thicker = thicker;
    f.softer = softer;
    return n;
}

float Painter::advance(int font, char32_t c) {
    if (c == kAccent || c == kNormal) return 0;
    Font* f = use(font, c);
    if (!f) return 0;
    if (f->far) { const Distances::Letter* l = f->far->find(c); return l ? l->step : 0; }
    int step, bearing;
    stbtt_GetCodepointHMetrics(&f->info, (int)c, &step, &bearing);
    return step * f->em;
}

static std::u32string decode(const std::string& s) {
    std::u32string out;
    const std::u16string u = kip::toUtf16(s);
    for (size_t i = 0; i < u.size(); ++i) {
        char32_t c = u[i];
        if (c >= 0xD800 && c < 0xDC00 && i + 1 < u.size()) c = 0x10000 + ((c - 0xD800) << 10) + (u[++i] - 0xDC00);
        if (c != '\r') out.push_back(c);
    }
    return out;
}

static bool broad(char32_t c) { return (c >= 0x2E80 && c < 0xA4D0) || (c >= 0xF900 && c < 0xFB00) || (c >= 0xFF00 && c < 0xFFE0) || c >= 0x20000; }

std::vector<Painter::Line> Painter::lay(int font, float size, const std::string& text, float wrap) {
    std::vector<Line> lines;
    Line now;
    size_t space = 0;               // letters up to the last place where the line may break
    float width = 0, before = 0;    // the whole line; up to that place
    auto finish = [&] { now.width = width; lines.push_back(now); now = {}; width = 0; space = 0; };
    for (char32_t c : decode(text)) {
        if (c == '\n') { finish(); continue; }
        const float step = advance(font, c) * size;
        if (wrap > 0 && width + step > wrap + 0.01f && c != ' ' && !now.text.empty()) {
            if (broad(c)) { finish(); }
            else {
                if (!space) { space = now.text.size(); before = width; now.cut = true; }       // a word longer than the line
                std::u32string rest = now.text.substr(space);
                float restWidth = 0;
                for (char32_t r : rest) restWidth += advance(font, r) * size;
                now.text.resize(space);
                while (!now.text.empty() && now.text.back() == ' ') { now.text.pop_back(); before -= advance(font, ' ') * size; }
                width = before;
                finish();
                now.text = rest;
                width = restWidth;
            }
        }
        now.text.push_back(c);
        width += step;
        if (c == ' ' || c == '-' || broad(c)) { space = now.text.size(); before = width; }
    }
    finish();
    return lines;
}

const Painter::Glyph& Painter::glyph(int font, char32_t c, int px) {
    const uint64_t key = (uint64_t)c << 24 | (uint64_t)(font & 255) << 16 | (uint64_t)(px & 0xFFFF);
    auto found = glyphs_.find(key);
    if (found != glyphs_.end()) return found->second;
    Glyph g;
    Font* f = use(font, c);
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    const float scale = f ? f->em * px : 0;
    const Distances::Letter* letter = f && f->far ? f->far->find(c) : nullptr;
    const float texel = letter ? f->far->size / (float)px : 1;      // of the atlas in one pixel
    if (letter && letter->w > 0) {
        const float edge = std::min(f->far->spread - 1, f->far->spread * (std::max(0.f, f->thicker) + f->softer) * 2 + texel);
        x0 = (int)std::floor(letter->left * px - edge / texel); y0 = (int)std::floor(-letter->up * px - edge / texel);
        x1 = (int)std::ceil(letter->left * px + (letter->w + edge) / texel); y1 = (int)std::ceil(-letter->up * px + (letter->h + edge) / texel);
    } else if (f && !f->far) stbtt_GetCodepointBitmapBox(&f->info, (int)c, scale, scale, &x0, &y0, &x1, &y1);
    const int w = x1 - x0, h = y1 - y0;
    if (w > 0 && h > 0 && w < kPage - 2 && h < kPage - 2) {
        if (pages_.empty() || (pages_.back().x + w + 1 > kPage && pages_.back().y + pages_.back().row + h + 2 > kPage) || pages_.back().y + h + 1 > kPage) {
            std::vector<uint32_t> blank((size_t)kPage * kPage, 0x00FFFFFF);
            pages_.push_back({gpu_.create(kPage, kPage, blank.data(), kPage)});
        }
        Page& p = pages_.back();
        if (p.x + w + 1 > kPage) { p.x = 1; p.y += p.row + 1; p.row = 0; }
        std::vector<uint8_t> grey((size_t)w * h);
        if (letter) {
            float sharp = f->far->spread * 1.5f / texel;
            const float middle = 0.5f - f->thicker;
            sharp /= 1 + f->softer * sharp;
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x) {
                    const float u = ((float)(x0 + x) + 0.5f - letter->left * px) * texel, v = ((float)(y0 + y) + 0.5f + letter->up * px) * texel;
                    grey[(size_t)y * w + x] = (uint8_t)(std::clamp((f->far->at(letter->x + u, letter->y + v) - middle) * sharp + 0.5f, 0.f, 1.f) * 255 + 0.5f);
                }
        } else stbtt_MakeCodepointBitmap(&f->info, grey.data(), w, h, w, scale, scale, (int)c);
        std::vector<uint32_t> px32(grey.size());
        for (size_t i = 0; i < grey.size(); ++i) px32[i] = 0x00FFFFFF | (uint32_t)grey[i] << 24;
        if (p.texture) gpu_.update(p.texture, p.x, p.y, w, h, px32.data(), w);
        g.page = (int)pages_.size() - 1;
        g.u0 = (float)p.x / kPage; g.v0 = (float)p.y / kPage;
        g.u1 = (float)(p.x + w) / kPage; g.v1 = (float)(p.y + h) / kPage;
        g.x = (float)x0; g.y = (float)y0; g.w = (float)w; g.h = (float)h;
        p.x += w + 1;
        p.row = std::max(p.row, h);
    }
    return glyphs_[key] = g;
}

void Painter::line(int font, float size, const std::u32string& text, const Matrix& m, float x, float baseline, uint32_t colour) {
    // Letters are drawn at the size that they have on the screen, in coarser steps when they are large.
    const float real = size * std::sqrt(std::fabs(m.a * m.d - m.b * m.c));
    if (real < 1) return;
    int px = std::max(1, (int)(real + 0.5f));
    if (px > 60) px = (px + 2) / 4 * 4;
    if (px > 240) px = 240;
    const float k = size / px;
    // Upright letters stand on whole pixels.
    const bool upright = std::fabs(m.b) < 1e-4f && std::fabs(m.c) < 1e-4f && m.a > 0 && m.d > 0, exact = upright && std::fabs(real - px) < 0.51f;
    const uint32_t usual = colour;
    if (accented && accent) colour = accent;
    for (char32_t c : text) {
        if (c == kAccent || c == kNormal) { accented = c == kAccent; colour = accented && accent ? accent : usual; continue; }
        const Glyph g = glyph(font, c, px);
        if (g.page >= 0) {
            Rect to{x + g.x * k, baseline + g.y * k, g.w * k, g.h * k};
            if (exact) {
                const Vec p = m(x, baseline);
                const Matrix one = Matrix::move(std::floor(p.x + 0.5f), std::floor(p.y + 0.5f));
                quad(pages_[g.page].texture, one, {g.x, g.y, g.w, g.h}, {g.u0, g.v0, g.u1 - g.u0, g.v1 - g.v0}, colour, false);
            } else quad(pages_[g.page].texture, m, to, {g.u0, g.v0, g.u1 - g.u0, g.v1 - g.v0}, colour, false);
        }
        x += advance(font, c) * size;
    }
}

void Painter::text(int font, float size, const std::string& s, const Matrix& m, const Rect& to, uint32_t colour, Align align, bool wrap) {
    float y = to.y + ascent(font, size);
    const float step = lineHeight(font, size);
    for (auto& l : lay(font, size, s, wrap ? to.w : 0)) {
        const float free = to.w - l.width;
        line(font, size, l.text, m, to.x + (align == Align::Left ? 0 : align == Align::Centre ? free / 2 : free), y, colour);
        y += step;
    }
}

Vec Painter::measure(int font, float size, const std::string& s, float wrap) {
    Vec out;
    for (auto& l : lay(font, size, s, wrap)) { out.x = std::max(out.x, l.width); out.y += lineHeight(font, size); }
    return out;
}

} // namespace playlink
