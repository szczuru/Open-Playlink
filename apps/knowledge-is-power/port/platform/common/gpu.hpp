// What a graphics chip has to do for GpuCanvas: keep pictures and draw triangles covered with them.
#pragma once
#include <cstdint>

namespace kip {

struct Gpu {
    struct Vertex { float x, y, u, v; };        // pixels of the canvas; 0..1 of the picture
    virtual ~Gpu() = default;
    // Where the next triangles go, on a device with two screens: 0 = the upper one, 1 = the lower one.
    virtual void screen(int) {}
    // Pixels are RGBA8888 with straight alpha, stride in pixels. Returns 0 when there is no memory left.
    virtual int create(int w, int h, const uint32_t* px, int stride) = 0;
    virtual void update(int texture, int x, int y, int w, int h, const uint32_t* px, int stride) = 0;
    virtual void release(int texture) = 0;      // only between frames or for pictures the current frame has not used
    // Smooth sampling, clamped to the edge. `light` adds to what lies below instead of covering it.
    virtual void triangles(int texture, const Vertex* v, int count, uint32_t tint, bool light) = 0;
};

} // namespace kip
