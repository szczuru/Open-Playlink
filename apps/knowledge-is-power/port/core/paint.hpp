// The gloop power play: five layouts of splats that together cover the whole answering area, and wiping them.
#pragma once
#include <cstdint>
#include <vector>

namespace kip {

struct Colour { float r = 1, g = 1, b = 1, a = 1; };

namespace rules {   // constants of the original game
constexpr float kUnit = 1920.f / 2048;          // one GUI unit of the original (2048 x 1152) on our canvas
constexpr float kTopBar = 110 * kUnit;          // the answering area is everything below
constexpr float kPaintBrush = 240.f;            // see WipeTable::stroke
constexpr int kPaintGrid = 64, kPaintBitGrid = 8;
constexpr float kPaintClearShare = 0.6f, kPaintBitClearShare = 0.95f;
constexpr int kPaintLayouts = 5;
}

// A picture placed on the canvas: its top left corner and the edges leading right and down.
struct Quad {
    float x = 0, y = 0, ux = 1, uy = 0, vx = 0, vy = 1;
    bool locate(float px, float py, float& u, float& v) const;      // canvas to 0..1 of the picture
    static Quad box(float x, float y, float w, float h) { return {x, y, w, 0, 0, h}; }
};

class WipeTable {   // which cells of a splat are already clean
public:
    explicit WipeTable(int n = rules::kPaintGrid) : n_(n), cells_((size_t)n * n) {}
    int size() const { return n_; }
    bool clean(int x, int y) const { return cells_[(size_t)y * n_ + x] != 0; }
    bool touched() const { return count_ > 0; }
    float share() const { return (float)count_ / (n_ * n_); }
    // Wipes everything within the brush between two canvas positions. False when nothing new came off.
    bool stroke(const Quad& q, float x0, float y0, float x1, float y1);
private:
    int n_, count_ = 0;
    std::vector<uint8_t> cells_;
};

struct PaintPiece {
    const char* picture;        // name in tex/
    float x, y, w, h, angle;    // centre from the middle of the answering area, y up, degrees
    int flipX, flipY;
    unsigned answers;           // bit mask of the answers it belongs to
    bool face;                  // shows the attacker
    Quad corners() const;
};
struct PaintLayout {
    Colour colour;
    PaintPiece answers[4];      // one big splat per answer
    PaintPiece bits[2];         // small ones between the answers and at the edge
};
extern const PaintLayout kPaintLayoutTable[rules::kPaintLayouts];

} // namespace kip
