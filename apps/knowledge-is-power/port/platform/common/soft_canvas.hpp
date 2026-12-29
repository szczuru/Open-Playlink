// Software renderer: draws into any RGBA8888 buffer, so every platform can start without GPU code.
#pragma once
#include "../../core/assets.hpp"

#include <functional>
#include <list>
#include <memory>
#include <unordered_map>

struct stbtt_fontinfo;

namespace kip {

class SoftCanvas : public ICanvas {
public:
    SoftCanvas(Assets& assets, int width, int height);
    ~SoftCanvas() override;

    void loadFonts();                                           // after Assets::load
    void preload();                                             // unpacks the atlases, so that no screen has to wait for them
    void addFallbackFont(const uint8_t* data, size_t size);     // data must stay alive
    void setTarget(uint32_t* pixels, int stride) { px_ = pixels; stride_ = stride; }    // stride in pixels
    void putImage(const std::string& name, const wire::Bytes& encoded);                 // e.g. portraits from the console

    // Runs work(0..parts-1), if possible on several cores; set by the platform.
    std::function<void(int parts, const std::function<void(int)>& work)> parallel;

    // Draws a square picture off screen and returns it as a JPEG.
    wire::Bytes jpeg(int size, const std::function<void(ICanvas&)>& draw);

    void clear(Colour c) override;
    void round(Rect r, float radius, Colour c) override;
    void line(float x0, float y0, float x1, float y1, float width, Colour c) override;
    bool sprite(const char* name, Rect r, Colour tint) override;
    bool image(const std::string& name, Rect r, Colour tint) override;
    bool place(const std::string& name, const Quad& q, Colour tint, const WipeTable* wiped, const std::string& face) override;
    void text(Font f, const std::string& s, Rect box, float size, Colour c, Align a) override;
    void widget(const Widget& w, const Affine& m, Colour tint) override;
    void clip(const Rect* r) override;

private:
    struct Image { int w = 0, h = 0; std::vector<uint32_t> px; };
    struct Span { int from, solidFrom, solidTo, to; };      // visible part of a row and its longest opaque run
    struct Stamp { int x = 0, y = 0, w = 0, h = 0; std::vector<uint32_t> px; std::vector<Span> rows; };    // a placed picture in screen pixels
    struct Face { wire::Bytes data; std::unique_ptr<stbtt_fontinfo> info; };
    struct Glyph { int w = 0, h = 0, x = 0, y = 0; float advance = 0; std::vector<uint8_t> a; };
    struct Line { size_t from, to; float width; };
    struct Sheet : Stamp { std::list<std::string>::iterator use; };     // a rasterised widget, relative to its origin
    struct RayMap { float x, y, turn, unit; int w, h; Material look; std::vector<uint16_t> phase, slope; };

    const Image* load(const std::string& name);
    static Image decode(const wire::Bytes& data);
    Stamp stamp(const Image& im, const Quad& q, Colour tint, const Image* face) const;
    void blit(const Image& im, float sx, float sy, float sw, float sh, Rect r, Colour tint);
    void blend(int x, int y, unsigned r, unsigned g, unsigned b, unsigned a);
    bool addFace(Face& f, const uint8_t* data, size_t size);
    const Glyph& glyph(Font f, int px, unsigned cp, bool em = false);
    float wrap(Font f, int px, const std::vector<unsigned>& s, float width, std::vector<Line>& out, bool em = false);

    void rows(int count, int width, const std::function<void(int from, int to)>& work) const;
    void rasterise(const Widget& w, const Affine& m, Colour tint, Stamp& out);
    void rasteriseLabel(const Widget& w, const Affine& m, Colour tint, Stamp& out);
    bool rays(const Widget& w, const Affine& m, Colour tint);
    static void measureRows(Stamp& s);

    Assets& assets_;
    int w_, h_, stride_ = 0;
    float scale_;
    uint32_t* px_ = nullptr;
    std::map<std::string, Image> images_;
    std::map<std::string, Stamp> stamps_;
    std::unordered_map<std::string, Sheet> sheets_;
    std::list<std::string> sheetUse_;       // most recent first
    size_t sheetBytes_ = 0;
    std::list<RayMap> rayMaps_;
    int cx0_ = 0, cy0_ = 0, cx1_ = 0, cy1_ = 0;     // clip in pixels
    Face faces_[2];
    std::vector<Face> fallback_;
    std::unordered_map<uint64_t, Glyph> glyphs_;
};

} // namespace kip
