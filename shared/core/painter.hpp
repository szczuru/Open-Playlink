// Pictures, boxes and texts under any affine movement, cut to rectangles, for a graphics chip that knows only triangles.
#pragma once
#include "program.hpp"

#include <map>
#include <unordered_map>

namespace playlink {

struct Vec { float x = 0, y = 0; };
struct Rect { float x = 0, y = 0, w = 0, h = 0; float right() const { return x + w; } float bottom() const { return y + h; } };

// x' = a x + c y + tx, y' = b x + d y + ty
struct Matrix {
    float a = 1, b = 0, c = 0, d = 1, tx = 0, ty = 0;
    Vec operator()(float x, float y) const { return {a * x + c * y + tx, b * x + d * y + ty}; }
    Matrix operator*(const Matrix& m) const {               // m first
        return {a * m.a + c * m.b, b * m.a + d * m.b, a * m.c + c * m.d, b * m.c + d * m.d, a * m.tx + c * m.ty + tx, b * m.tx + d * m.ty + ty};
    }
    bool invert(Matrix& out) const;
    static Matrix move(float x, float y) { return {1, 0, 0, 1, x, y}; }
    static Matrix scale(float x, float y) { return {x, 0, 0, y, 0, 0}; }
    static Matrix turn(float radians);
};

struct Picture { int texture = 0, w = 0, h = 0; };

inline uint32_t rgba(float r, float g, float b, float a) {
    auto n = [](float v) { return (uint32_t)((v < 0 ? 0 : v > 1 ? 1 : v) * 255 + 0.5f); };
    return n(r) | n(g) << 8 | n(b) << 16 | n(a) << 24;
}
uint32_t faded(uint32_t colour, float alpha);

enum class Align { Left, Centre, Right };

class Painter {
public:
    // `pictures` is the folder of the pictures, whose names are used without an extension or path when `exact` is empty.
    Painter(Gpu& gpu, std::string pictures, size_t memory);
    ~Painter();

    void begin(int width, int height);
    void end() { flush(); }

    Picture picture(const std::string& name);               // read when needed; the ones unused for longest make room
    Picture keep(const std::string& name, int w, int h, const uint32_t* px);        // made by the program
    // Reads it on another thread, so that no frame has to wait for the disk and for unpacking.
    void preload(const std::string& name) { ask(name, false); }
    bool ready(const std::string& name);                    // true: `picture` will not wait. Otherwise begins to read it.
    bool loading() const;

    void clip(const Rect& r);                               // within the current one, in pixels of the screen
    void unclip();
    Rect clipped() const { return clips_.empty() ? Rect{0, 0, width_, height_} : clips_.back(); }

    void image(const Picture& p, const Matrix& m, const Rect& to, uint32_t tint = 0xFFFFFFFF, const Rect& from = {0, 0, 1, 1}, bool light = false);
    void fill(const Matrix& m, const Rect& to, uint32_t colour) { image(white(), m, to, colour); }
    // Any triangles in pixels of the screen, three corners each, covered with parts of one picture.
    void triangles(const Picture& p, const Gpu::Vertex* corners, int count, uint32_t tint = 0xFFFFFFFF, bool light = false);
    // Corners keep their size: `margin` is left, top, right, bottom as parts of the picture, w and h its size on the screen.
    void box(const Picture& p, const Matrix& m, const Rect& to, const float margin[4], float w, float h, uint32_t tint, bool middle = true);

    // A ring with soft edges, of so many straight pieces.
    void band(const Matrix& m, float cx, float cy, float inner, float outer, int pieces, uint32_t colour);
    // Part of a picture, uncovered around a corner (method 2), the middle of a side (3) or the middle (4), like Unity's filled images.
    void pie(const Picture& p, const Matrix& m, const Rect& to, int method, int origin, float amount, bool clockwise, uint32_t tint);

    // --- texts; sizes are heights of the letter box in units of the matrix ---
    int font(const std::string& file, int fallback = -1);   // number of a font; `fallback` has the letters that this one lacks
    // Letters kept as distances from their edges, as TextMeshPro does. `thicker` moves the edge, `softer` blurs it; both in parts of the distances.
    int distanceFont(const std::string& file, int fallback = -1, float thicker = 0, float softer = 0);
    bool distances(int font);
    float lineStep(int font, float size);                   // from one line to the next
    float unit(int font);                                   // what the maker of the font calls one, in parts of the size
    struct Line { std::u32string text; float width = 0; bool cut = false; };       // cut: within a word
    std::vector<Line> lay(int font, float size, const std::string& text, float wrap = 0);
    float ascent(int font, float size), lineHeight(int font, float size);
    void line(int font, float size, const std::u32string& text, const Matrix& m, float x, float baseline, uint32_t colour);
    // What stands between these two letters of the private area is drawn with `accent`, unless that is 0. They take no room.
    static constexpr char32_t kAccent = 0xF0001, kNormal = 0xF0000;
    uint32_t accent = 0;
    bool accented = false;                                  // set by them; to be cleared before a text of several lines
    // All lines within `to`, from its top.
    void text(int font, float size, const std::string& text, const Matrix& m, const Rect& to, uint32_t colour, Align align = Align::Left, bool wrap = true);
    Vec measure(int font, float size, const std::string& text, float wrap = 0);

private:
    struct Stored { Picture p; long used = 0; bool kept = false; };
    struct Font;
    struct Loader;
    struct Glyph { int page = -1; float u0 = 0, v0 = 0, u1 = 0, v1 = 0, x = 0, y = 0, w = 0, h = 0; };
    struct Page { int texture = 0, x = 1, y = 1, row = 0; };
    Picture white();
    void ask(const std::string& name, bool now);
    Picture store(const std::string& name, int w, int h, const uint32_t* px);
    void quad(int texture, const Matrix& m, const Rect& to, const Rect& from, uint32_t tint, bool light);
    void shape(int texture, const Gpu::Vertex* corners, int n, uint32_t tint, bool light);
    void flush();
    void makeRoom(size_t bytes);
    Font* use(int& font, char32_t c);
    float advance(int font, char32_t c);
    const Glyph& glyph(int font, char32_t c, int px);

    Gpu& gpu_;
    std::string folder_;
    size_t memory_, used_ = 0;
    float width_ = 0, height_ = 0;
    long frame_ = 0;
    std::map<std::string, Stored> pictures_;
    std::unique_ptr<Loader> loader_;
    std::vector<Rect> clips_;
    std::vector<Gpu::Vertex> batch_;
    int texture_ = 0, white_ = 0, edge_ = 0;
    uint32_t tint_ = 0;
    bool light_ = false;
    std::vector<std::unique_ptr<Font>> fonts_;
    std::vector<Page> pages_;
    std::unordered_map<uint64_t, Glyph> glyphs_;
};

} // namespace playlink
