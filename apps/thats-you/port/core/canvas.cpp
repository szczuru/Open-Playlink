#include "canvas.hpp"

#include <algorithm>
#include <cmath>

namespace thatsyou {

// The camera that draws the ink sees 8 units from top to bottom, and a stamp of the size 1 covers one of them.
constexpr float kUnits = 8, kScreen = 1163;                 // height of the sheet on the screen: distances between the stamps are measured there

static uint32_t times(uint32_t c, uint32_t a) {             // all four parts by a / 255
    uint32_t even = (c & 0xFF00FF) * a + 0x800080, odd = (c >> 8 & 0xFF00FF) * a + 0x800080;
    even = (even + (even >> 8 & 0xFF00FF)) >> 8 & 0xFF00FF;
    odd = (odd + (odd >> 8 & 0xFF00FF)) & 0xFF00FF00;
    return even | odd;
}

void Canvas::begin(const std::vector<uint32_t>& paper) {
    const size_t n = (size_t)kW * kH;
    paper_ = paper.size() == n ? paper : std::vector<uint32_t>(n, 0xFFFFFFFF);
    for (auto& p : paper_) p |= 0xFF000000;
    ink_.assign(n, 0);
    out_ = paper_;
    before_.clear();
    drawing_ = touched_ = false;
    dirty_[0] = dirty_[1] = 0; dirty_[2] = kW; dirty_[3] = kH;
}

void Canvas::paper(const std::vector<uint32_t>& paper) {
    if (paper.size() != (size_t)kW * kH || out_.empty()) return;
    paper_ = paper;
    for (auto& p : paper_) p |= 0xFF000000;
    compose(0, 0, kW, kH);
}

void Canvas::down(Tool t, float x, float y, float size, float zoom) {
    if (out_.empty() || t == Pan) return;
    if (before_.size() >= (size_t)kSteps) before_.erase(before_.begin());
    before_.push_back(ink_);
    tool_ = t;
    size_ = size;
    zoom_ = std::max(1.f, zoom);
    x_ = x; y_ = y;
    drawing_ = touched_ = true;
    wait_ = 0;
    // The shape of the stamp, one byte for each point.
    const float across = std::max(1.2f, size / kUnits * (float)kH), r = across * 0.5f;
    side_ = (int)std::ceil(across) + 2;
    shape_.assign((size_t)side_ * side_, 0);
    const float inner = t == Spray ? 0 : 0.85f, outer = t == Spray ? 1 : 0.9f, alpha = t == Spray ? 0.25f : 1, middle = (float)(side_ - 1) * 0.5f;
    // The curve of the spray: nothing at the edge, then almost straight up to the middle.
    auto soft = [](float in) {
        if (in <= 0.25f) return 0.f;
        const float s = (in - 0.25f) / 0.75f, s2 = s * s, s3 = s2 * s;
        return (s3 - 2 * s2 + s) * 0.75f * 1.26334f + 3 * s2 - 2 * s3 + (s3 - s2) * 0.75f * 1.35797f;
    };
    for (int j = 0; j < side_; ++j) for (int i = 0; i < side_; ++i) {
        const float d = std::hypot((float)i - middle, (float)j - middle) / r;
        // The edge is at least one point wide, so that thin lines are smooth.
        const float share = std::clamp((d - inner) / std::max(outer - inner, t == Spray ? 0.f : 1 / r), 0.f, 1.f);
        shape_[(size_t)j * side_ + i] = (uint8_t)(255 * alpha * (t == Spray ? soft(1 - share) : 1 - share) + 0.5f);
    }
    if (t == Spray) spray(x, y); else stamp(x, y);
}

void Canvas::move(float x, float y, float dt) {
    if (!drawing_) return;
    if (tool_ == Spray) {
        x_ = x; y_ = y;
        wait_ += dt;
        if (wait_ >= 1 / 30.f) { wait_ = 0; spray(x, y); }
        return;
    }
    // Stamps at equal distances along the way.
    const float step = std::max(size_ * 20 / kScreen, 0.6f / kH), dx = (x - x_) * (float)kW / kH, dy = y - y_, way = std::hypot(dx, dy);
    const int n = (int)(way / step);
    if (n < 1) return;
    const float sx = (x - x_) / way * step, sy = (y - y_) / way * step;
    for (int i = 0; i < n; ++i) stamp(x_ += sx, y_ += sy);
}

void Canvas::spray(float x, float y) {
    for (int i = 0; i < 3; ++i) {
        dice_ = dice_ * 1664525 + 1013904223;
        const float a = (float)(dice_ >> 16 & 1023) * 0.006136f, r = std::sqrt((float)(dice_ >> 6 & 1023) / 1023) * 5 / kScreen;
        stamp(x + std::cos(a) * r * (float)kH / kW, y + std::sin(a) * r);
    }
}

void Canvas::stamp(float cx, float cy) {
    const int left = (int)std::lround(cx * kW - (float)side_ * 0.5f), top = (int)std::lround(cy * kH - (float)side_ * 0.5f);
    const int x0 = std::max(0, left), y0 = std::max(0, top), x1 = std::min((int)kW, left + side_), y1 = std::min((int)kH, top + side_);
    if (x0 >= x1 || y0 >= y1) return;
    const uint32_t c = rgb_ | 0xFF000000;
    for (int y = y0; y < y1; ++y) {
        const uint8_t* s = &shape_[(size_t)(y - top) * side_ + (x0 - left)];
        uint32_t* p = &ink_[(size_t)y * kW + x0];
        for (int x = x0; x < x1; ++x, ++s, ++p) {
            if (!*s) continue;
            const uint32_t rest = *s == 255 ? 0 : times(*p, 255 - *s);
            *p = tool_ == Eraser ? rest : *s == 255 ? c : rest + times(c, *s);
        }
    }
    compose(x0, y0, x1, y1);
}

void Canvas::compose(int x0, int y0, int x1, int y1) {
    for (int y = y0; y < y1; ++y) {
        const size_t row = (size_t)y * kW;
        for (int x = x0; x < x1; ++x) {
            const uint32_t i = ink_[row + x], a = i >> 24;
            out_[row + x] = a == 255 ? i : !a ? paper_[row + x] : (i + times(paper_[row + x], 255 - a)) | 0xFF000000;
        }
    }
    dirty_[0] = std::min(dirty_[0], x0); dirty_[1] = std::min(dirty_[1], y0);
    dirty_[2] = std::max(dirty_[2], x1); dirty_[3] = std::max(dirty_[3], y1);
}

bool Canvas::undo() {
    if (before_.empty()) return false;
    ink_ = std::move(before_.back());
    before_.pop_back();
    drawing_ = false;
    compose(0, 0, kW, kH);
    return true;
}

bool Canvas::changed(int& x, int& y, int& w, int& h) {
    if (dirty_[0] >= dirty_[2] || out_.empty()) return false;
    x = dirty_[0]; y = dirty_[1]; w = dirty_[2] - x; h = dirty_[3] - y;
    dirty_[0] = kW; dirty_[1] = kH; dirty_[2] = dirty_[3] = 0;
    return true;
}

} // namespace thatsyou
