// The front camera of a device, as the ports see it.
#pragma once
#include <cstdint>
#include <functional>
#include <vector>

namespace kip {

struct Camera {
    static constexpr int kSize = 480;       // the picture is a square of so many pixels, RGBA8888
    virtual ~Camera() = default;
    int live = kSize;                       // size of the picture on the screen; kSize / 2 for a slow processor
    std::function<void(std::vector<uint32_t>&)> filter;     // may make it smaller; set before start(); for every picture, on the camera's own thread
    virtual void start() = 0;               // must not wait for the device
    virtual void stop() = 0;
    virtual bool waiting() { return false; }                // the system is asking the player for permission
    virtual bool failed() = 0;              // there is no camera, or another app has it
    virtual bool frame(std::vector<uint32_t>& px) = 0;      // true if there is a new picture, not mirrored
};

} // namespace kip
