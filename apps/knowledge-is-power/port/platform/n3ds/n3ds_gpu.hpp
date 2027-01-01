// The graphics chip of the 3DS (PICA200) for GpuCanvas, through citro3d. What is drawn is only written down first and
// goes to the chip in finish(), so the processor prepares a frame while the chip still draws the last one.
#pragma once
#include "../common/gpu.hpp"

#include <3ds.h>
#include <citro3d.h>
#include <unordered_map>
#include <vector>

class N3dsGpu : public kip::Gpu {
public:
    static constexpr int kTop = 400, kBottom = 320, kHigh = 240, kLargest = 1024;

    bool start(size_t pictures);        // bytes of memory for pictures at most
    void stop();
    void finish();                      // shows what was drawn since the last time; a screen with nothing new stays as it is
    bool deep = false;                  // the upper screen in 3D: the turning rays lie behind everything else

    void screen(int i) override { now_ = i; lists_[i].clear(); }
    int create(int w, int h, const uint32_t* px, int stride) override;
    void update(int id, int x, int y, int w, int h, const uint32_t* px, int stride) override;
    void release(int id) override;
    void triangles(int id, const Vertex* v, int count, uint32_t tint, bool light) override;

private:
    struct Picture { C3D_Tex tex; int w, h; };
    struct Draw { C3D_Tex tex; int first, count; uint32_t tint; bool light, back; };
    static constexpr int kCorners = 48 * 1024;      // for both screens in one frame

    static void put(Picture& p, int x, int y, int w, int h, const uint32_t* px, int stride);
    void settle();                                  // throws the old pictures away
    void play(C3D_RenderTarget* target, const std::vector<Draw>& list, int width, float shift);

    C3D_RenderTarget* targets_[3] = {};             // upper for the left eye, lower, upper for the right eye
    DVLB_s* code_ = nullptr;
    shaderProgram_s program_;
    int projection_ = 0, now_ = 0, last_ = 0, turn_ = 0, used_ = 0;
    Vertex* corners_[2] = {};
    std::vector<Draw> lists_[2];
    std::unordered_map<int, Picture> pictures_;
    std::vector<C3D_Tex> old_;                      // the chip may still read them
    size_t room_ = 0, taken_ = 0;
};
