#include "paint.hpp"

#include <algorithm>
#include <cmath>

namespace kip {

// Positions, sizes and colours of the prefab "PaintTemplateLayoutContainer" (2047 x 1154 units).
#ifdef KIP_DECADES
const PaintLayout kPaintLayoutTable[rules::kPaintLayouts] = {
    {{0.82f, 1, 0.25f, 1},
     {{"splat_3", -518, 267, 1118, 596, -1.4f, -1, 1, 1, false}, {"splat_1", 492, 270, 1100, 630, -2.2f, 1, -1, 2, false},
      {"splat_4", -531, -318, 1056, 584, -15.4f, -1, 1, 4, false}, {"splat_2", 439, -292, 1028, 588, -4.8f, -1, -1, 8, false}},
     {{"bit_2", 958, -462, 170, 152, -32.5f, -1, 1, 8, false}, {"bit_4", -63, -29, 253, 195, -9.4f, 1, 1, 4, true}}},
    {{0.3f, 1, 0.45f, 1},
     {{"splat_4", -488, 286, 998, 592, 0, 1, -1, 1, false}, {"splat_2", 466, 280, 1022, 562, -1.7f, -1, 1, 2, false},
      {"splat_3", -538, -284, 1138, 628, -1.9f, 1, -1, 4, false}, {"splat_1", 553, -276, 1142, 638, -3.2f, -1, 1, 8, false}},
     {{"bit_4", -42, 78, 246, 195, -5.5f, -1, 1, 3, true}, {"bit_1", 917, 532, 226, 190, 0, -1, -1, 2, false}}},
    {{0.31f, 1, 0.29f, 1},
     {{"splat_1", -522, 286, 1084, 644, -7.4f, 1, 1, 1, false}, {"splat_4", 521, 263, 1046, 612, 2.5f, 1, 1, 2, false},
      {"splat_2", -509, -272, 1054, 580, 2.2f, -1, 1, 4, false}, {"splat_3", 525, -301, 1084, 600, -2.2f, -1, 1, 8, false}},
     {{"bit_4", 33, 37, 195, 195, 45, 1, 1, 2, true}, {"bit_2", -923, -30, 168, 160, 67.7f, 1, 1, 4, false}}},
    {{0.6f, 1, 0.28f, 1},
     {{"splat_2", -486, 262, 1054, 586, 3.4f, 1, -1, 1, false}, {"splat_3", 482, 283, 1074, 580, 4.6f, 1, -1, 2, false},
      {"splat_1", -565, -300, 960, 586, -8.5f, -1, -1, 4, false}, {"splat_4", 499, -280, 1036, 608, 16, -1, -1, 8, false}},
     {{"bit_1", -738, 498, 152, 154, -124.9f, 1, 1, 1, false}, {"bit_4", -4, -88, 243, 196, 2.5f, -1, 1, 5, true}}},
    {{0.42f, 1, 0.71f, 1},
     {{"splat_4", -492, 274, 982, 590, 1.2f, 1, 1, 1, false}, {"splat_1", 492, 269, 1136, 656, -2.3f, 1, 1, 2, false},
      {"splat_3", -500, -282, 1052, 590, 6.5f, -1, -1, 4, false}, {"splat_2", 481, -282, 1040, 588, 0, -1, 1, 8, false}},
     {{"bit_4", -13, -96, 235, 195, 7.9f, 1, 1, 12, true}, {"bit_2", -65, 506, 194, 166, -167.2f, 1, 1, 1, false}}},
};
#else
const PaintLayout kPaintLayoutTable[rules::kPaintLayouts] = {
    {{0.82f, 1, 0.25f, 1},
     {{"splat_3", -518, 267, 1118, 596, -1.4f, -1, 1, 1, false}, {"splat_1", 492, 270, 1100, 630, -2.2f, 1, -1, 2, false},
      {"splat_4", -528, -305, 986, 584, -15.4f, -1, 1, 4, false}, {"splat_2", 439, -292, 1028, 588, -4.8f, -1, -1, 8, false}},
     {{"bit_2", 958, -462, 170, 152, -32.5f, -1, 1, 8, false}, {"bit_4", 14, 3, 308, 314, -9.4f, 1, 1, 4, true}}},
    {{0.3f, 1, 0.45f, 1},
     {{"splat_4", -488, 286, 998, 592, 0, 1, -1, 1, false}, {"splat_2", 466, 280, 1022, 562, -1.7f, -1, 1, 2, false},
      {"splat_3", -557, -283, 1176, 628, -1.9f, 1, -1, 4, false}, {"splat_1", 553, -276, 1142, 638, -3.2f, -1, 1, 8, false}},
     {{"bit_4", -55, 89, 306, 282, -5.5f, -1, 1, 3, true}, {"bit_1", 917, 532, 226, 190, 0, -1, -1, 2, false}}},
    {{0.31f, 1, 0.29f, 1},
     {{"splat_1", -522, 286, 1084, 644, -7.4f, 1, 1, 1, false}, {"splat_4", 521, 263, 1046, 612, 2.5f, 1, 1, 2, false},
      {"splat_2", -509, -272, 1054, 580, 2.2f, -1, 1, 4, false}, {"splat_3", 525, -301, 1084, 600, -2.2f, -1, 1, 8, false}},
     {{"bit_4", 42, 47, 256, 270, 45, 1, 1, 2, true}, {"bit_2", -923, -30, 168, 160, 67.7f, 1, 1, 4, false}}},
    {{0.6f, 1, 0.28f, 1},
     {{"splat_2", -486, 262, 1054, 586, 3.4f, 1, -1, 1, false}, {"splat_3", 482, 283, 1074, 580, 4.6f, 1, -1, 2, false},
      {"splat_1", -522, -306, 1104, 664, -8.5f, -1, -1, 4, false}, {"splat_4", 492, -264, 984, 596, 16, -1, -1, 8, false}},
     {{"bit_1", -837, 530, 186, 176, -124.9f, 1, 1, 1, false}, {"bit_4", 2, -115, 268, 300, 2.5f, -1, 1, 5, true}}},
    {{0.42f, 1, 0.71f, 1},
     {{"splat_4", -492, 274, 982, 590, 1.2f, 1, 1, 1, false}, {"splat_1", 492, 269, 1136, 656, -2.3f, 1, 1, 2, false},
      {"splat_3", -500, -282, 1052, 590, 6.5f, -1, -1, 4, false}, {"splat_2", 481, -282, 1040, 588, 0, -1, 1, 8, false}},
     {{"bit_4", -118, -64, 270, 322, 7.9f, 1, 1, 12, true}, {"bit_2", -65, 506, 194, 166, -167.2f, 1, 1, 1, false}}},
};
#endif

Quad PaintPiece::corners() const {
    constexpr float top = 110, height = 1152 - top, squash = height / 1154;     // the container follows the area's height only
    float a = angle * 3.14159265f / 180, c = std::cos(a), s = std::sin(a);
    // Corner and edges in the container (y up), then squashed and flipped to the canvas (y down).
    float rx = w * flipX * c, ry = w * flipX * s, dx = h * flipY * s, dy = -h * flipY * c;
    float cx = x - (rx + dx) / 2, cy = y - (ry + dy) / 2;
    using rules::kUnit;
    return {960 + cx * kUnit, (top + height / 2 - cy * squash) * kUnit, rx * kUnit, -ry * squash * kUnit, dx * kUnit, -dy * squash * kUnit};
}

bool Quad::locate(float px, float py, float& u, float& v) const {
    float det = ux * vy - uy * vx;
    if (std::fabs(det) < 1e-6f) return false;
    px -= x;
    py -= y;
    u = (px * vy - py * vx) / det;
    v = (py * ux - px * uy) / det;
    return true;
}

bool WipeTable::stroke(const Quad& q, float x0, float y0, float x1, float y1) {
    float u0, v0, u1, v1;
    if (!q.locate(x0, y0, u0, v0) || !q.locate(x1, y1, u1, v1)) return false;
    // The original derives the brush from the diagonal of the splat, so it is about 160 px on a big one.
    float diagonal = std::hypot(q.ux + q.vx, q.uy + q.vy);
    float ru = rules::kPaintBrush * 1080 * 1.41421356f / diagonal / 2048;
    float rv = ru * std::hypot(q.ux, q.uy) / std::hypot(q.vx, q.vy);
    if (std::max(u0, u1) < -ru || std::min(u0, u1) > 1 + ru || std::max(v0, v1) < -rv || std::min(v0, v1) > 1 + rv) return false;
    float du = u1 - u0, dv = v1 - v0, length = std::hypot(du, dv);
    if (length > 0) { du /= length; dv /= length; }
    bool any = false;
    for (int y = 0; y < n_; ++y)
        for (int x = 0; x < n_; ++x) {
            uint8_t& cell = cells_[(size_t)y * n_ + x];
            if (cell) continue;
            float pu = (x + 0.5f) / n_ - u0, pv = (y + 0.5f) / n_ - v0, t = std::clamp(pu * du + pv * dv, 0.f, length);
            float eu = (pu - du * t) / ru, ev = (pv - dv * t) / rv;
            if (eu * eu + ev * ev <= 1) { cell = 1; ++count_; any = true; }
        }
    return any;
}

} // namespace kip
