// Puts the screens together on the graphics chip. The processor prepares every picture once, with the code of
// SoftCanvas, and then only says where it goes. What moves, turns, grows, fades or fills up needs no new picture.
#pragma once
#include "gpu.hpp"
#include "soft_canvas.hpp"

namespace kip {

class GpuCanvas : public SoftCanvas {
public:
    GpuCanvas(Assets& assets, int width, int height, Gpu& gpu) : SoftCanvas(assets, width, height), gpu_(gpu) {}
    ~GpuCanvas() override;

    size_t textureBudget = 48u << 20;           // bytes
    double makeBudget = 0;      // seconds: a frame that took longer to make its pictures leaves the others to the next one. 0: no limit

    int largestSide = 4096;     // of a picture

    void preload(const std::vector<std::string>& more) override;
    void trim() override;
    void resume() override { spent_ = 0; }
    void finish() override { flush(); }
    void putImage(const std::string& name, const wire::Bytes& encoded) override;
    wire::Bytes jpeg(int size, const std::function<void(ICanvas&)>& draw, int quality) override;

    void clear(Colour c) override;
    void round(Rect r, float radius, Colour c) override;
    void line(float x0, float y0, float x1, float y1, float width, Colour c) override;
    bool place(const std::string& name, const Quad& q, Colour tint, const WipeTable* wiped, const std::string& face) override;
    void text(Font f, const std::string& s, Rect box, float size, Colour c, Align a) override;
    void widget(const Widget& w, const Affine& m, Colour tint) override;
    bool triangles(const std::string& name, const Corner* corners, int count, Colour tint) override;

private:
    using Vertex = Gpu::Vertex;
    struct Texture { int id = 0, w = 0, h = 0, x = 0, y = 0; unsigned used = 0, version = 0; bool sharp = false, flat = false; };      // x, y: place relative to its origin
    struct Placed { Texture t; Stamp s; std::vector<uint8_t> clean; };                  // a picture that can be wiped
    struct RayMesh { std::string key; std::vector<Vertex> v; unsigned used; };
    struct Still { int frames; unsigned last; };

    void blit(const Image& im, float sx, float sy, float sw, float sh, Rect r, Colour tint) override;
    int upload(int w, int h, const uint32_t* px, int stride);
    const Texture& keep(const std::string& key, Texture t);
    Texture* find(const std::string& key);
    Texture trimmed(Stamp& s, bool bleed);
    const Texture& disc(int radius);
    const Texture& white();
    bool turning(const Widget& w, const Affine& m, Colour tint);
    bool direct(const Widget& w, const Affine& m, Colour tint);
    struct Cells { const Image* im; int x[4], y[4]; int step; float us[3][2], vs[3][2]; float px[4], py[4]; };     // see direct()
    struct Pixels { int w = 0, h = 0; std::vector<uint32_t> px; };
    Pixels shrunk(const Cells& c) const;
    const Texture& source(const Cells& c, bool light, float roundX, float roundY, bool rim = false);
    struct Grain { float x, y, w, h; };         // the part of the glitter below a picture, in units
    Pixels scaled(const Cells& c, int w, int h, int flip, const Grain* grain) const;
    const Texture& grained(const std::string& key, const Cells& c, const Widget& w, float sx, float sy);
    bool circle(const Widget& w, const Affine& m, Colour tint);
    void findGrain();
    void polish(Texture& t, std::vector<uint32_t>& px) const;
    void wipe(Placed& p, const WipeTable& w);
    void quad(const Texture& t, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, uint32_t tint, bool light = false);
    void polygon(int texture, const Vertex* v, int count, uint32_t tint, bool light);
    struct Work;
    bool late() const { return makeBudget > 0 && spent_ > makeBudget; }
    void flush();
    void forget();

    Gpu& gpu_;
    bool soft_ = false;         // drawing off screen, with the processor
    size_t bytes_ = 0;
    double spent_ = 0;          // seconds of this frame
    std::unordered_map<std::string, Texture> textures_;
    std::unordered_map<std::string, Placed> placed_;
    std::unordered_map<std::string, unsigned> seen_;        // look of a widget and the frame that showed it last
    std::unordered_map<std::string, Still> still_;
    std::list<RayMesh> rayMeshes_;
    std::vector<Vertex> batch_;
    std::vector<uint8_t> grain_;            // brightness of the glitter, 1024x1024, 128 = 1
    int batchTexture_ = 0;
    uint32_t batchTint_ = 0;
    bool batchLight_ = false;
};

} // namespace kip
