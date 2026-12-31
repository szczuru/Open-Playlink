#include "photos.hpp"
#include "../../../../shared/core/photo.hpp"

#include <algorithm>
#include <cmath>
#include <dirent.h>

namespace thatsyou {

constexpr int kSample = 64, kMap = 128;

Photos::Photos(Painter& painter, Gpu& gpu, Camera* camera, const std::string& data, const std::string& saves, bool slow)
    : painter_(painter), gpu_(gpu), camera_(camera), data_(data), folder_(saves + "photos/"), w_(slow ? 180 : 360), h_(slow ? 240 : 480) {
    if (camera_ && slow) camera_->live = Camera::kSize / 2;
    for (int i = 0; i < kEffects; ++i) {
        std::vector<uint8_t> b;
        if (!readFile(data_ + "fx/" + std::to_string(i) + ".map", b) || b.size() < (size_t)kMap * kMap * 4) continue;
        maps_[i].uv.resize((size_t)kMap * kMap * 2);
        for (size_t k = 0; k < maps_[i].uv.size(); ++k) maps_[i].uv[k] = (uint16_t)(b[k * 2] | b[k * 2 + 1] << 8);
    }
    if (!camera_) files();
}

void Photos::files() {
    names_.clear();
    if (DIR* d = opendir(folder_.c_str())) {
        while (const dirent* e = readdir(d)) {
            std::string n = e->d_name, low = n;
            for (char& c : low) c = (char)(c >= 'A' && c <= 'Z' ? c + 32 : c);
            const size_t dot = low.rfind('.');
            const std::string kind = dot == std::string::npos ? "" : low.substr(dot);
            if (kind == ".jpg" || kind == ".jpeg" || kind == ".png") names_.push_back(folder_ + n);
        }
        closedir(d);
    }
    std::sort(names_.begin(), names_.end());
    if (names_.empty()) names_.push_back(data_ + "img/placeholderperson");
}

void Photos::next(int by) {
    if (camera()) return;
    if (names_.empty()) files();
    const int n = (int)names_.size();
    for (int i = 0; i < n; ++i) {
        at_ = ((at_ + by) % n + n) % n;
        std::vector<uint8_t> file;
        std::vector<uint32_t> px;
        int w = 0, h = 0;
        if (!readFile(names_[(size_t)at_], file) || !fromJpeg(file, px, w, h)) { if (!by) by = 1; continue; }
        // The largest part of the shape 3:4 from its middle becomes the middle of a square, as if a camera had seen it.
        const float k = std::min((float)w / 3, (float)h / 4), cw = k * 3, ch = k * 4, x0 = ((float)w - cw) * 0.5f, y0 = ((float)h - ch) * 0.5f;
        side_ = Camera::kSize;
        source_.assign((size_t)side_ * side_, 0xFFFFFFFF);
        const int tw = side_ * 3 / 4, left = (side_ - tw) / 2;
        for (int y = 0; y < side_; ++y) for (int x = 0; x < tw; ++x) {
            const uint32_t c = px[(size_t)std::min(h - 1, (int)(y0 + ((float)y + 0.5f) * ch / (float)side_)) * w + std::min(w - 1, (int)(x0 + ((float)x + 0.5f) * cw / (float)tw))];
            const uint32_t a = c >> 24;                     // on white
            uint32_t o = 0xFF000000;
            for (int s = 0; s < 24; s += 8) o |= ((c >> s & 255) * a / 255 + 255 - a) << s;
            source_[(size_t)y * side_ + left + tw - 1 - x] = o;     // a camera is shown as a mirror, a file is not
        }
        dirty_ = true;
        return;
    }
}

void Photos::run(bool on, bool samples) {
    samples_ = on && samples;
    if (on == on_) return;
    on_ = on;
    if (!on) { if (camera_) camera_->stop(); source_.clear(); return; }
    silent_ = 0;
    broken_ = false;
    if (camera_) camera_->start(); else next(0);
}

static float smooth(float x, float s) {                     // folds the right half onto the left one, without a sharp edge
    return x >= 0.5f - s ? (1 - s) * 0.5f - (x - (0.5f - s)) * (x - (0.5f + s)) / (2 * s) : x + s * 0.5f;
}

Vec Photos::from(int e, float u, float v) const {
    if (e == Mirror) return {smooth(0.5f - std::fabs(0.5f - u), 0.015f), v};
    if (e == Mirrors) {
        float y = 1 - v;
        y = 0.7f - std::fabs(0.7f - y) - 0.2f;
        y = smooth(y, 0.0105f) + 0.2f;
        y = 0.3f + std::fabs(0.3f - y);
        return {u, 1 - y};
    }
    if (e <= 0 || e >= kEffects || maps_[e].uv.empty()) return {u, v};
    const float x = std::clamp(u * kMap - 0.5f, 0.f, kMap - 1.f), y = std::clamp(v * kMap - 0.5f, 0.f, kMap - 1.f);
    const int xi = std::min((int)x, kMap - 2), yi = std::min((int)y, kMap - 2);
    const float fx = x - (float)xi, fy = y - (float)yi;
    const uint16_t *a = &maps_[e].uv[((size_t)yi * kMap + xi) * 2], *b = a + kMap * 2;
    auto part = [&](int i) { return ((a[i] * (1 - fx) + a[i + 2] * fx) * (1 - fy) + (b[i] * (1 - fx) + b[i + 2] * fx) * fy) / 65535; };
    return {part(0), part(1)};
}

// For every point where it comes from in the source, whose middle is seen as a mirror.
void Photos::table(int e, int w, int h, std::vector<uint32_t>& to) const {
    to.resize((size_t)w * h);
    const float part = (float)side_ * 0.75f, left = ((float)side_ - part) * 0.5f;
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        const Vec p = from(e, ((float)x + 0.5f) / (float)w, ((float)y + 0.5f) / (float)h);
        const int sx = std::clamp((int)(left + (1 - p.x) * part), 0, side_ - 1), sy = std::clamp((int)(p.y * (float)side_), 0, side_ - 1);
        to[(size_t)y * w + x] = (uint32_t)(sy * side_ + sx);
    }
}

void Photos::fill(const std::vector<uint32_t>& t, std::vector<uint32_t>& to) const {
    to.resize(t.size());
    const uint32_t* s = source_.data();
    for (size_t i = 0; i < t.size(); ++i) to[i] = s[t[i]] | 0xFF000000;
}

void Photos::tick(float dt) {
    if (!on_) return;
    if (camera()) {
        std::vector<uint32_t> px;
        if (camera_->frame(px) && !px.empty()) {
            side_ = (int)std::lround(std::sqrt((double)px.size()));
            source_ = std::move(px);
            dirty_ = true;
            silent_ = 0;
        } else if (!camera_->waiting()) silent_ += dt;
        if (camera_->failed() || silent_ > 8) { camera_->stop(); broken_ = true; files(); next(0); }
    }
    if (source_.empty()) return;
    if (tableSide_ != side_) { tableOf_ = -1; for (auto& t : tables_) t.clear(); tableSide_ = side_; }
    if (tableOf_ != effect) { table(tableOf_ = effect, w_, h_, table_); dirty_ = true; }
    if (dirty_) {
        dirty_ = false;
        fill(table_, live_);
        if (!shown_.texture) shown_ = painter_.keep(kLive, w_, h_, live_.data());
        else gpu_.update(shown_.texture, 0, 0, w_, h_, live_.data(), w_);
    }
    if (samples_) {                                         // one of them in each picture
        const int e = turn_ = (turn_ + 1) % kEffects;
        if (tables_[e].empty()) table(e, kSample, kSample, tables_[e]);
        fill(tables_[e], small_);
        if (!sampleOf_[e]) sampleOf_[e] = painter_.keep(sample(e), kSample, kSample, small_.data()).texture;
        else gpu_.update(sampleOf_[e], 0, 0, kSample, kSample, small_.data(), kSample);
    }
}

std::vector<uint32_t> Photos::take() {
    std::vector<uint32_t> out;
    if (source_.empty()) return out;
    out.resize((size_t)kW * kH);
    const float part = (float)side_ * 0.75f, left = ((float)side_ - part) * 0.5f;
    for (int y = 0; y < kH; ++y) for (int x = 0; x < kW; ++x) {
        // Not as in a mirror any more.
        const Vec p = from(effect, 1 - ((float)x + 0.5f) / kW, ((float)y + 0.5f) / kH);
        const float sx = std::clamp(left + (1 - p.x) * part - 0.5f, 0.f, (float)side_ - 1.01f), sy = std::clamp(p.y * (float)side_ - 0.5f, 0.f, (float)side_ - 1.01f);
        const int xi = (int)sx, yi = (int)sy;
        const uint32_t fx = (uint32_t)((sx - (float)xi) * 256), fy = (uint32_t)((sy - (float)yi) * 256);
        const uint32_t *a = &source_[(size_t)yi * side_ + xi], *b = a + side_;
        const uint32_t w[4] = {(256 - fx) * (256 - fy) >> 8, fx * (256 - fy) >> 8, (256 - fx) * fy >> 8, fx * fy >> 8}, c[4] = {a[0], a[1], b[0], b[1]};
        uint32_t even = 0x800080, odd = 0x800080;
        for (int i = 0; i < 4; ++i) { even += (c[i] & 0xFF00FF) * w[i]; odd += (c[i] >> 8 & 0xFF00FF) * w[i]; }
        out[(size_t)y * kW + x] = (even >> 8 & 0xFF00FF) | (odd & 0xFF00FF00) | 0xFF000000;
    }
    if (!camera()) next(1);
    return out;
}

} // namespace thatsyou
