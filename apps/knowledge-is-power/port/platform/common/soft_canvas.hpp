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
    virtual void preload(const std::vector<std::string>& more);     // these too, on several cores
    void preload();                                             // unpacks the atlases, so that no screen has to wait for them
    // Forgets pictures that were not used lately while there are more than imageBudget bytes of them.
    // Call between frames.
    virtual void trim();
    virtual void resume() {}                                    // instead of trim(): another picture of the same frame
    virtual void finish() {}                                    // the picture is complete
    size_t imageBudget = SIZE_MAX, sheetBudget = 64u << 20;     // bytes; for platforms with little memory
    void addFallbackFont(const uint8_t* data, size_t size);     // data must stay alive
    // For a device with two screens of different widths: the next pictures go to one that wide. Needs a finish() before.
    void view(int width) { w_ = width; clip(nullptr); }
    // A font of the system that is no TrueType file, for letters that the others lack. Coverage in rows, `line` pixels from line to line.
    struct SystemGlyph { int w = 0, h = 0, left = 0, top = 0; float advance = 0, line = 1; std::vector<uint8_t> a; };     // top: from the base line, down
    std::function<bool(unsigned cp, SystemGlyph& out)> systemGlyph;
    void setTarget(uint32_t* pixels, int stride) { px_ = pixels; stride_ = stride; }    // stride in pixels
    virtual void putImage(const std::string& name, const wire::Bytes& encoded);                 // e.g. portraits from the console

    // Runs work(0..parts-1), if possible on several cores; set by the platform.
    std::function<void(int parts, const std::function<void(int)>& work)> parallel;

    // Draws a square picture off screen and returns it as a JPEG.
    virtual wire::Bytes jpeg(int size, const std::function<void(ICanvas&)>& draw, int quality = 75);        // 75 is that of the original
    // A picture made by the port. Under the same name and size it replaces the last one, which only kLivePicture may do often.
    void setPicture(const std::string& name, int w, int h, const std::vector<uint32_t>& px);
    const std::vector<uint32_t>* picture(const std::string& name, int& w, int& h);     // its pixels, or null
    void dropPicture(const std::string& name) { images_.erase(name); }

    void clear(Colour c) override;
    void round(Rect r, float radius, Colour c) override;
    void line(float x0, float y0, float x1, float y1, float width, Colour c) override;
    bool sprite(const char* name, Rect r, Colour tint) override;
    bool image(const std::string& name, Rect r, Colour tint) override;
    bool place(const std::string& name, const Quad& q, Colour tint, const WipeTable* wiped, const std::string& face) override;
    void text(Font f, const std::string& s, Rect box, float size, Colour c, Align a) override;
    void widget(const Widget& w, const Affine& m, Colour tint) override;
    std::vector<Letter> letters(const Widget& label) override;
    bool triangles(const std::string& name, const Corner* corners, int count, Colour tint) override;
    void clip(const Rect* r) override;

protected:
    struct Image { int w = 0, h = 0; std::vector<uint32_t> px; unsigned used = 0, id = 0, version = 0; };
    struct Span { int from, solidFrom, solidTo, to; };      // visible part of a row and its longest opaque run
    struct Stamp { int x = 0, y = 0, w = 0, h = 0; std::vector<uint32_t> px; std::vector<Span> rows; };    // a placed picture in screen pixels
    struct Face { wire::Bytes data; std::unique_ptr<stbtt_fontinfo> info; };
    struct Glyph { int w = 0, h = 0, x = 0, y = 0; float advance = 0; std::vector<uint8_t> a; };
    struct Line { size_t from, to; float width; };
    struct Sheet : Stamp { std::list<std::string>::iterator use; };     // a rasterised widget, relative to its origin
    struct RayMap { float x, y, turn, unit; int w, h; Material look; std::vector<uint16_t> phase, slope; };

    const Image* load(const std::string& name);
    static Image decode(const wire::Bytes& data);
    Image open(const std::string& name) const;
    Stamp stamp(const Image& im, const Quad& q, Colour tint, const Image* face) const;
    virtual void blit(const Image& im, float sx, float sy, float sw, float sh, Rect r, Colour tint);
    void blend(int x, int y, unsigned r, unsigned g, unsigned b, unsigned a);
    bool systemLetter(unsigned cp, int px, Glyph& out) const;
    bool addFace(Face& f, const uint8_t* data, size_t size);
    const Glyph& glyph(Font f, int px, unsigned cp, bool em = false);
    float wrap(Font f, int px, const std::vector<unsigned>& s, float width, std::vector<Line>& out, bool em = false);

    void rows(int count, int width, const std::function<void(int from, int to)>& work) const;
    // Sets the text into a white picture relative to the corner of the box, or without one into the canvas.
    // The holes of eaten letters always go to the canvas.
    void setText(Font f, const std::string& s, Rect box, float size, Align a, Stamp* out, float alpha, const Colour* ink = nullptr);
    bool live(const Widget& w, const Affine& m, Colour tint);      // draws kLivePicture
    bool huge(const Widget& w, const Affine& m) const;
    // The picture of a widget relative to its origin; of a huge one only the part on the screen, if `cut`.
    void prepare(const Widget& w, const Affine& m, Colour tint, Stamp& out, bool cut = true);
    void rasterise(const Widget& w, const Affine& m, Colour tint, Stamp& out);
    void rasteriseLabel(const Widget& w, const Affine& m, Colour tint, Stamp& out);
    bool rays(const Widget& w, const Affine& m, Colour tint);
    static void measureRows(Stamp& s);

    Assets& assets_;
    int w_, h_, stride_ = 0;
    float scale_;
    uint32_t* px_ = nullptr;
    std::map<std::string, Image> images_;
    unsigned frame_ = 0, imageId_ = 0;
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
