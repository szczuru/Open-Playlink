#pragma once
#include "../platform/common/photo.hpp"

using namespace kip;

struct TestCamera : Camera {        // a face that looks to its left, on a background that changes from left to right
    bool on = false, broken = false;
    int starts = 0;
    void start() override { on = true; ++starts; }
    void stop() override { on = false; }
    bool failed() override { return broken; }
    bool frame(std::vector<uint32_t>& px) override {
        if (!on || broken) return false;
        px.resize((size_t)kSize * kSize);
        for (int y = 0; y < kSize; ++y)
            for (int x = 0; x < kSize; ++x) {
                auto dot = [&](int cx, int cy, int rx, int ry) { float a = (x - cx) / (float)rx, b = (y - cy) / (float)ry; return a * a + b * b < 1; };
                uint32_t c = 0x604020u + (uint32_t)(x / 4) * 0x000101u;
                if (dot(240, 250, 130, 170)) c = 0x90B8E8u;
                if (dot(210, 210, 16, 20) || dot(310, 210, 16, 20) || dot(260, 330, 60, 14)) c = 0x202040u;
                px[(size_t)y * kSize + x] = c;      // cameras may leave the alpha at zero
            }
        if (filter) filter(px);
        return true;
    }
};
