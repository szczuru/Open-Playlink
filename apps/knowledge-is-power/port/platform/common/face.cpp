#include "face.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace kip {

namespace {
constexpr int kWindow = 32;                 // the detector looks at squares of that size
constexpr int kLook = 144;                  // the picture is made that small before it looks for a face
constexpr int kCheck = 12;                  // pictures between two looks at a face that is being followed

int nearest(float v) { return (int)(v + 16384.5f) - 16384; }     // much faster than lround() on the Vita

struct Reader {
    const uint8_t* p; size_t left; bool good = true;
    const uint8_t* take(size_t n) {
        if (n > left) { good = false; return nullptr; }
        const uint8_t* at = p;
        p += n; left -= n;
        return at;
    }
    template <class T> T get() { T v{}; if (auto* at = take(sizeof v)) memcpy(&v, at, sizeof v); return v; }
};
}

bool FaceFinder::load(wire::Bytes data) {
    data_ = std::move(data);
    Reader in{data_.data(), data_.size()};
    const uint8_t* magic = in.take(4);
    if (!magic || memcmp(magic, "KFD1", 4)) return false;
    for (uint32_t i = 0, n = in.get<uint32_t>(); i < n && in.good; ++i) {
        const int id = in.get<int32_t>();
        places_[id] = in.get<Vec3>();
    }
    const uint32_t size = in.get<uint32_t>();
    Reader det{in.take(size), size};
    if (!in.good) return false;
    for (uint32_t i = 0, n = det.get<uint32_t>(); i < n && det.good; ++i) {
        Stage s{det.get<float>(), (int)weak_.size(), 0};
        for (uint32_t k = 0, m = det.get<uint32_t>(); k < m && det.good; ++k) weak_.push_back(det.get<Weak>());
        s.to = (int)weak_.size();
        stages_.push_back(s);
    }
    const uint32_t cascades = in.get<uint32_t>();
    trees_ = in.get<int32_t>();
    pixels_ = in.get<int32_t>();
    mean_.resize(kPoints * 2);
    for (float& v : mean_) v = in.get<float>();
    static_assert(sizeof(Weak) == 44 && sizeof(Pixel) == 12 && sizeof(Tree) == 572, "as written by props.py");
    if (!in.good || !det.good || stages_.empty() || trees_ <= 0 || pixels_ <= 0 || cascades > 64) return false;
    for (const Weak& w : weak_)
        if (!w.w || !w.h || w.x + 3 * w.w > kWindow || w.y + 3 * w.h > kWindow) return false;
    for (uint32_t c = 0; c < cascades; ++c) {
        const uint8_t* at = in.take((size_t)pixels_ * sizeof(Pixel) + (size_t)trees_ * sizeof(Tree));
        if (!at) return false;
        for (int i = 0; i < pixels_; ++i)
            if (reinterpret_cast<const Pixel*>(at)[i].near >= (uint32_t)kPoints) return false;
        const Tree* t = reinterpret_cast<const Tree*>(at + (size_t)pixels_ * sizeof(Pixel));
        for (int i = 0; i < trees_; ++i)
            for (uint16_t p : t[i].pixels) if (p >= pixels_) return false;
        cascades_.push_back(at);
    }
    for (int i = 0; i < kPoints; ++i) if (!places_.count(i)) return false;
    return true;
}

Vec3 FaceFinder::place(int landmark) const {
    auto it = places_.find(landmark);
    return it == places_.end() ? Vec3{} : it->second;
}

// Local binary patterns, as in OpenCV: every cell around the middle one gives a bit.
bool FaceFinder::passes(const std::vector<uint32_t>& sums, int stride, int x, int y) const {
    const uint32_t* base = &sums[(size_t)y * stride + x];
    for (const Stage& s : stages_) {
        float total = 0;
        for (int i = s.from; i < s.to; ++i) {
            const Weak& w = weak_[i];
            const uint32_t *a = base + w.y * stride + w.x, *b = a + w.h * stride, *c = b + w.h * stride, *d = c + w.h * stride;
            const int w1 = w.w, w2 = 2 * w1, w3 = 3 * w1;
            auto cell = [](const uint32_t* top, const uint32_t* low, int l, int r) { return low[r] - low[l] - top[r] + top[l]; };
            const uint32_t mid = cell(b, c, w1, w2);
            const unsigned code = (cell(a, b, 0, w1) >= mid) << 7 | (cell(a, b, w1, w2) >= mid) << 6 | (cell(a, b, w2, w3) >= mid) << 5 |
                                  (cell(b, c, w2, w3) >= mid) << 4 | (cell(c, d, w2, w3) >= mid) << 3 | (cell(c, d, w1, w2) >= mid) << 2 |
                                  (cell(c, d, 0, w1) >= mid) << 1 | (cell(b, c, 0, w1) >= mid);
            total += w.set[code >> 5] >> (code & 31) & 1 ? w.in : w.out;
        }
        if (total < s.limit) return false;
    }
    return true;
}

bool FaceFinder::detect(Box& out, const Box* near) const {
    struct Hit { float x, y, size; int count; };
    std::vector<Hit> hits;
    std::vector<uint8_t> small;
    std::vector<uint32_t> sums;
    for (float m = kLook; m >= kWindow + 4; m /= 1.15f) {
        const float window = kWindow * (float)n_ / m;
        if (near && (window > 1.7f * near->size || near->size > 1.7f * window)) continue;
        const int side = (int)m, stride = side + 1;
        const float step = (float)n_ / side;
        sums.assign((size_t)stride * stride, 0);
        std::vector<int> from(side + 1);
        for (int i = 0; i <= side; ++i) from[i] = std::min(n_, (int)(i * step));
        for (int y = 0; y < side; ++y) {
            uint32_t row = 0;
            const int y0 = from[y], dy = std::max(1, (from[y + 1] - y0) / 2);
            for (int x = 0; x < side; ++x) {
                // Four pixels stand for the whole cell.
                const int x0 = from[x], dx = std::max(1, (from[x + 1] - x0) / 2);
                const int x1 = std::min(n_ - 1, x0 + dx), y1 = std::min(n_ - 1, y0 + dy);
                row += (grey_[(size_t)y0 * n_ + x0] + grey_[(size_t)y0 * n_ + x1] + grey_[(size_t)y1 * n_ + x0] + grey_[(size_t)y1 * n_ + x1] + 2) >> 2;
                sums[(size_t)(y + 1) * stride + x + 1] = sums[(size_t)y * stride + x + 1] + row;
            }
        }
        int x0 = 0, y0 = 0, x1 = side - kWindow, y1 = side - kWindow;
        if (near) {
            const float cx = near->x / step - kWindow / 2, cy = near->y / step - kWindow / 2, around = kWindow * 0.4f;
            x0 = std::clamp((int)(cx - around), 0, x1); x1 = std::clamp((int)(cx + around), 0, x1);
            y0 = std::clamp((int)(cy - around), 0, y1); y1 = std::clamp((int)(cy + around), 0, y1);
        }
        for (int y = y0; y <= y1; y += 2)
            for (int x = x0; x <= x1; x += 2)
                if (passes(sums, stride, x, y)) {
                    const float size = kWindow * step, cx = x * step + size / 2, cy = y * step + size / 2;
                    Hit* same = nullptr;
                    for (Hit& h : hits)
                        if (std::fabs(h.x - cx) < 0.25f * size && std::fabs(h.y - cy) < 0.25f * size && h.size < 1.6f * size && size < 1.6f * h.size) { same = &h; break; }
                    if (!same) { hits.push_back({cx, cy, size, 1}); continue; }
                    const float k = 1.f / ++same->count;
                    same->x += (cx - same->x) * k; same->y += (cy - same->y) * k; same->size += (size - same->size) * k;
                }
    }
    const Hit* best = nullptr;
    for (const Hit& h : hits) if (h.count >= 3 && (!best || h.size * h.count > best->size * best->count)) best = &h;
    if (!best) return false;
    out = {best->x, best->y, best->size, 1, 0};
    return true;
}

// The square in which the model expects the face, from the points of the last picture.
FaceFinder::Box FaceFinder::around(const std::vector<float>& p) const {
    float ax = 0, ay = 0, bx = 0, by = 0;
    for (int i = 0; i < kPoints; ++i) { ax += mean_[2 * i]; ay += mean_[2 * i + 1]; bx += p[2 * i]; by += p[2 * i + 1]; }
    ax /= kPoints; ay /= kPoints; bx /= kPoints; by /= kPoints;
    float c = 0, s = 0, d = 0;
    for (int i = 0; i < kPoints; ++i) {
        const float mx = mean_[2 * i] - ax, my = mean_[2 * i + 1] - ay, x = p[2 * i] - bx, y = p[2 * i + 1] - by;
        c += mx * x + my * y; s += mx * y - my * x; d += mx * mx + my * my;
    }
    c /= d; s /= d;
    const float size = std::max(1e-3f, std::sqrt(c * c + s * s)), dx = 0.5f - ax, dy = 0.5f - ay;
    return {bx + c * dx - s * dy, by + s * dx + c * dy, size, c / size, s / size};
}

// Regression trees (Kazemi and Sullivan), as in dlib.
void FaceFinder::fit(const Box& box, std::vector<float>& out) const {
    std::vector<float> now = mean_;
    std::vector<int> seen(pixels_);
    int32_t sum[kPoints * 2];
    const float c = box.cos * box.size, s = box.sin * box.size;
    for (const uint8_t* at : cascades_) {
        const Pixel* pixels = reinterpret_cast<const Pixel*>(at);
        const Tree* trees = reinterpret_cast<const Tree*>(at + (size_t)pixels_ * sizeof(Pixel));
        const Box turn = around(now);       // of the current points relative to the mean ones
        const float tc = turn.cos * turn.size, ts = turn.sin * turn.size;
        for (int i = 0; i < pixels_; ++i) {
            const Pixel& p = pixels[i];
            const float x = now[2 * p.near] + tc * p.x - ts * p.y - 0.5f, y = now[2 * p.near + 1] + ts * p.x + tc * p.y - 0.5f;
            const int px = nearest(box.x + c * x - s * y), py = nearest(box.y + s * x + c * y);
            seen[i] = px >= 0 && py >= 0 && px < n_ && py < n_ ? grey_[(size_t)py * n_ + px] : 0;
        }
        memset(sum, 0, sizeof sum);
        for (int i = 0; i < trees_; ++i) {
            const Tree& t = trees[i];
            int k = 0;
            while (k < 3) k = 2 * k + (seen[t.pixels[2 * k]] - seen[t.pixels[2 * k + 1]] > t.limits[k] ? 1 : 2);
            const int8_t* leaf = t.leaves[k - 3];
            const int32_t scale = (int32_t)(t.scale * kFixed);
            for (int v = 0; v < kPoints * 2; ++v) sum[v] += scale * leaf[v];
        }
        for (int v = 0; v < kPoints * 2; ++v) now[v] += sum[v] / kFixed;
    }
    out.resize(kPoints * 2);
    for (int i = 0; i < kPoints; ++i) {
        const float x = now[2 * i] - 0.5f, y = now[2 * i + 1] - 0.5f;
        out[2 * i] = box.x + c * x - s * y;
        out[2 * i + 1] = box.y + s * x + c * y;
    }
}

// Turns and moves the model of the head until its points lie over those in the picture (Gauss-Newton).
void FaceFinder::solve() {
    const float f = focal(n_);
    if (!known_) {
        pose_ = Pose();
        const Box b = around(points_);
        pose_.t.z = std::clamp(1.05f * f / b.size, 0.8f, 12.f);
        pose_.t.x = (points_[54] - n_ / 2.f) / f * pose_.t.z;
        pose_.t.y = (n_ / 2.f - points_[55]) / f * pose_.t.z;
    }
    Vec3 model[kPoints];
    for (int i = 0; i < kPoints; ++i) model[i] = place(i);
    for (int round = 0; round < 8; ++round) {
        float a[6][7] = {};
        for (int i = 0; i < kPoints; ++i) {
            // The edge of the face depends on the view and the mouth moves.
            const float weight = i < 17 ? 0.15f : i < 27 ? 0.5f : i < 48 ? 1 : 0.2f;
            const Vec3 q = pose_.turn(model[i]), p{q.x + pose_.t.x, q.y + pose_.t.y, std::max(0.2f, q.z + pose_.t.z)};
            const float x = p.x / p.z, y = p.y / p.z, w = 1 / p.z;
            const float ex = (points_[2 * i] - n_ / 2.f) / f - x, ey = (n_ / 2.f - points_[2 * i + 1]) / f - y;
            const float jx[7] = {-x * w * q.y, w * q.z + x * w * q.x, -w * q.y, w, 0, -x * w, ex};
            const float jy[7] = {-w * q.z - y * w * q.y, y * w * q.x, w * q.x, 0, w, -y * w, ey};
            for (int r = 0; r < 6; ++r) for (int k = r; k < 7; ++k) a[r][k] += weight * (jx[r] * jx[k] + jy[r] * jy[k]);
        }
        for (int r = 0; r < 6; ++r) { a[r][r] += 1e-5f + 1e-3f * a[r][r]; for (int k = 0; k < r; ++k) a[r][k] = a[k][r]; }
        for (int r = 0; r < 6; ++r)
            for (int q = 0; q < 6; ++q) {
                if (q == r) continue;
                const float k = a[q][r] / a[r][r];
                for (int i = r; i < 7; ++i) a[q][i] -= k * a[r][i];
            }
        float d[6];
        for (int r = 0; r < 6; ++r) d[r] = a[r][6] / a[r][r];
        const float angle = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (angle > 1e-7f) {
            const float turn = std::min(angle, 0.5f), c = std::cos(turn), s = std::sin(turn), x = d[0] / angle, y = d[1] / angle, z = d[2] / angle, v = 1 - c;
            const float m[9] = {c + x * x * v, x * y * v - z * s, x * z * v + y * s, y * x * v + z * s, c + y * y * v, y * z * v - x * s,
                                z * x * v - y * s, z * y * v + x * s, c + z * z * v};
            float r[9];
            for (int i = 0; i < 3; ++i) for (int k = 0; k < 3; ++k) r[i * 3 + k] = m[i * 3] * pose_.r[k] + m[i * 3 + 1] * pose_.r[3 + k] + m[i * 3 + 2] * pose_.r[6 + k];
            // Keep it a rotation in spite of rounding.
            for (int i = 0; i < 2; ++i) {
                const float dot = i ? r[0] * r[3] + r[1] * r[4] + r[2] * r[5] : 0;
                for (int k = 0; k < 3; ++k) r[i * 3 + k] -= dot * r[k];
                const float len = std::sqrt(r[i * 3] * r[i * 3] + r[i * 3 + 1] * r[i * 3 + 1] + r[i * 3 + 2] * r[i * 3 + 2]);
                for (int k = 0; k < 3; ++k) r[i * 3 + k] /= len;
            }
            r[6] = r[1] * r[5] - r[2] * r[4]; r[7] = r[2] * r[3] - r[0] * r[5]; r[8] = r[0] * r[4] - r[1] * r[3];
            memcpy(pose_.r, r, sizeof r);
        }
        pose_.t.x += d[3]; pose_.t.y += d[4];
        pose_.t.z = std::clamp(pose_.t.z + d[5], 0.8f, 20.f);
        if (angle < 1e-4f && std::fabs(d[5]) < 1e-3f) break;
    }
    // Every point goes along its ray to the depth it has on the model.
    for (int i = 0; i < kPoints; ++i) {
        const Vec3 p = pose_.at(model[i]);
        const Vec3 seen{(points_[2 * i] - n_ / 2.f) / f * p.z, (n_ / 2.f - points_[2 * i + 1]) / f * p.z, p.z};
        shift_[i] = pose_.back({seen.x - p.x, seen.y - p.y, 0});
    }
}

bool FaceFinder::find(const uint32_t* px, int n) {
    n_ = n;
    grey_.resize((size_t)n * n);
    for (size_t i = 0; i < grey_.size(); ++i) {
        const uint32_t p = px[i];
        grey_[i] = (uint8_t)(((p & 255) * 77 + (p >> 8 & 255) * 150 + (p >> 16 & 255) * 29) >> 8);
    }
    Box box{};
    const bool jumped = !known_;
    if (known_) {
        box = around(points_);
        Box again;
        if (++age_ >= kCheck) {
            // A look from time to time notices a face that has left or been lost.
            age_ = 0;
            if (detect(again, &box)) missed_ = 0;
            else if (++missed_ >= 3) known_ = false;
        }
        if (!known_) return false;
    } else {
        if (looks_++ % 2 || !detect(box)) return false;     // a look at the whole picture takes long
        age_ = missed_ = 0;
    }
    std::vector<float> points;
    fit(box, points);
    if (jumped) { box = around(points); fit(box, points); known_ = false; }
    const float size = around(points).size;
    if (!(size > 0.08f * n && size < 2.f * n)) { known_ = false; return false; }
    if (jumped) points_ = points;
    else {
        // Calm while the head is still, quick when it moves.
        float moved = 0;
        for (int i = 27; i < 48; ++i) moved += std::hypot(points[2 * i] - points_[2 * i], points[2 * i + 1] - points_[2 * i + 1]);
        const float follow = std::clamp(0.35f + moved / 21 / size * 25, 0.35f, 1.f);
        for (size_t i = 0; i < points.size(); ++i) points_[i] += follow * (points[i] - points_[i]);
    }
    solve();
    known_ = true;
    return true;
}

} // namespace kip
