// The sheet that the player draws on: a photo and the ink above it, three steps back.
#pragma once
#include <cstdint>
#include <vector>

namespace thatsyou {

struct Canvas {
    static constexpr int kW = 480, kH = 640, kSteps = 3;
    enum Tool { Pan = 0, Brush = 1, Eraser = 2, Spray = 3 };

    void begin(const std::vector<uint32_t>& paper);         // kW x kH; empty: white
    void paper(const std::vector<uint32_t>& paper);         // the photo has come later; the ink stays
    void colour(uint32_t rgb) { rgb_ = rgb; }               // 0xBBGGRR
    // Positions are parts of the sheet from its top left corner; `size` is what the original calls the size of the tool, already divided by the zoom.
    void down(Tool t, float x, float y, float size, float zoom);
    void move(float x, float y, float dt);
    void up() { drawing_ = false; }
    bool drawing() const { return drawing_; }
    bool undo();
    int steps() const { return (int)before_.size(); }
    bool touched() const { return touched_; }

    const std::vector<uint32_t>& picture() const { return out_; }
    // What has changed since the last call.
    bool changed(int& x, int& y, int& w, int& h);

private:
    void stamp(float x, float y);
    void spray(float x, float y);
    void compose(int x0, int y0, int x1, int y1);

    std::vector<uint32_t> paper_, ink_, out_;               // ink: colours already multiplied by the alpha
    std::vector<std::vector<uint32_t>> before_;
    std::vector<uint8_t> shape_;
    int side_ = 0;
    Tool tool_ = Brush;
    uint32_t rgb_ = 0;
    float size_ = 0, zoom_ = 1, x_ = 0, y_ = 0, wait_ = 0;
    bool drawing_ = false, touched_ = false;
    int dirty_[4] = {kW, kH, 0, 0};
    uint32_t dice_ = 12345;
};

} // namespace thatsyou
