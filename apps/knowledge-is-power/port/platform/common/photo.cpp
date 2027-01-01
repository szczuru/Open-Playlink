#include "photo.hpp"
#include "props.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace kip {

namespace {
// Colour and strength of the rim, from the materials of the original.
struct Rim { const char* avatar; float intensity, r, g, b, a; };
const Rim kRims[] = {
    {"cowgirl", 0.797f, 0.037f, 0.03f, 0.03f, 1}, {"skulllady", 1, 0.27f, 0.231f, 0.294f, 0.541f}, {"mountaineer", 0.762f, 1, 1, 1, 1},
    {"princess", 0.723f, 0.161f, 0.055f, 0.055f, 1}, {"spaceman", 0.773f, 0.027f, 0.024f, 0.11f, 0.859f}, {"wizard", 0.792f, 1, 0.235f, 0.727f, 0.534f},
};      // the hot dog and the scientist have none
}

PhotoFilter::PhotoFilter(SoftCanvas& canvas, const std::string& avatar) {
    constexpr int n = Camera::kSize;
    int w, h;
    auto* colours = canvas.picture("tex/filter_" + avatar + ".png", w, h);
    if (!colours || w != 1024 || h != 32) return;
    table_ = *colours;
    std::vector<float> over((size_t)n * 4);         // one row
    auto lay = [&](int x, float r, float g, float b, float a) {
        float* o = &over[(size_t)x * 4];
        const float c[4] = {r * a, g * a, b * a, a};
        for (int i = 0; i < 4; ++i) o[i] = o[i] * (1 - a) + c[i];
    };
    const Rim* rim = std::find_if(std::begin(kRims), std::end(kRims), [&](const Rim& r) { return avatar == r.avatar; });
    auto* mask = rim == std::end(kRims) ? nullptr : canvas.picture("tex/filter_rim.png", w, h);
    int sw = 0, sh = 0;
    auto* snow = avatar == "mountaineer" ? canvas.picture("tex/filter_snow.png", sw, sh) : nullptr;      // lies over the lower half
    over_.resize((size_t)n * n);
    for (int y = 0; y < n; ++y) {
        std::fill(over.begin(), over.end(), 0.f);
        for (int x = 0; x < n && mask; ++x) {
            const float u = (x + 0.5f) / n, v = (y + 0.5f) / n, dx = 2 * u - 1, dy = 2 * v - 1;
            const float hole = ((*mask)[(size_t)(int)(v * h) * w + (int)(u * w)] >> 24) / 255.f;
            lay(x, rim->r, rim->g, rim->b, std::clamp((dx * dx + dy * dy) * rim->intensity * (1 - hole) * rim->a, 0.f, 1.f));
        }
        for (int x = 0; x < n && snow && y >= n / 2; ++x) {
            const uint32_t p = (*snow)[(size_t)((y - n / 2) * sh / (n - n / 2)) * sw + x * sw / n];
            lay(x, (p & 255) / 255.f, (p >> 8 & 255) / 255.f, (p >> 16 & 255) / 255.f, (p >> 24) / 255.f);
        }
        for (int i = 0; i < n * 4; ++i) over_[(size_t)y * n + i / 4] |= (uint32_t)(over[i] * 255 + 0.5f) << 8 * (i & 3);
    }
}

void PhotoFilter::apply(std::vector<uint32_t>& px, int n) const {
    if (table_.empty() || over_.empty() || px.size() != (size_t)n * n || Camera::kSize % n) return;
    const size_t step = Camera::kSize / n;
    for (size_t i = 0; i < px.size(); ++i) {
        // Red and green are smoothed between the entries of the table and blue is rounded, as in the shader.
        const uint32_t p = px[i];
        const unsigned r = (p & 255) * 31 * 257 >> 8, g = (255 - (p >> 8 & 255)) * 31 * 257 >> 8, b = ((p >> 16 & 255) * 31 + 127) / 255;
        const unsigned x = r >> 8, y = g >> 8, fx = r & 255, fy = g & 255, x1 = std::min(31u, x + 1), y1 = std::min(31u, y + 1);
        const uint32_t *top = &table_[y * 1024 + b * 32], *low = &table_[y1 * 1024 + b * 32];
        const unsigned k3 = fx * fy >> 8, k1 = fx - k3, k2 = fy - k3, k0 = 256 - fx - fy + k3;
        const uint32_t c0 = top[x], c1 = top[x1], c2 = low[x], c3 = low[x1], o = over_[(i / n * Camera::kSize + i % n) * step], keep = 256 - (o >> 24);
        uint32_t rb = ((c0 & 0xFF00FF) * k0 + (c1 & 0xFF00FF) * k1 + (c2 & 0xFF00FF) * k2 + (c3 & 0xFF00FF) * k3) >> 8 & 0xFF00FF;
        uint32_t gg = ((c0 >> 8 & 255) * k0 + (c1 >> 8 & 255) * k1 + (c2 >> 8 & 255) * k2 + (c3 >> 8 & 255) * k3) >> 8;
        rb = (rb * keep >> 8 & 0xFF00FF) + (o & 0xFF00FF);
        gg = (gg * keep >> 8) + (o >> 8 & 255);
        px[i] = 0xFF000000u | std::min<uint32_t>(255, rb >> 16) << 16 | std::min<uint32_t>(255, gg) << 8 | std::min<uint32_t>(255, rb & 0xFFFF);
    }
}

PhotoLook::Hold::Hold(std::atomic_flag& flag) : f(flag) { while (f.test_and_set()) {} }

PhotoLook::PhotoLook(SoftCanvas& canvas, IFiles& files, const std::string& avatar, int live)
    : filter_(canvas, avatar), props_(std::make_unique<FaceProps>(files, avatar)), live_(live) {}
PhotoLook::~PhotoLook() = default;

void PhotoLook::show(std::vector<uint32_t>& px) {
    constexpr int size = Camera::kSize;
    if (px.size() != (size_t)size * size) return;
    Hold hold(busy_);
    if (live_ * 2 == size) {
        raw_.swap(px);
        px.resize((size_t)live_ * live_);
        for (int y = 0; y < live_; ++y) {
            const uint32_t *a = &raw_[(size_t)y * 2 * size], *b = a + size;
            uint32_t* to = &px[(size_t)y * live_];
            for (int x = 0; x < live_; ++x, a += 2, b += 2) {
                const uint32_t rb = (a[0] & 0xFF00FF) + (a[1] & 0xFF00FF) + (b[0] & 0xFF00FF) + (b[1] & 0xFF00FF), g = (a[0] >> 8 & 255) + (a[1] >> 8 & 255) + (b[0] >> 8 & 255) + (b[1] >> 8 & 255);
                to[x] = 0xFF000000u | (rb >> 2 & 0xFF00FF) | (g << 6 & 0xFF00);
            }
        }
    } else raw_ = px;
    props_->follow(px, live_);
    props_->draw(px, live_);
    filter_.apply(px, live_);
}

bool PhotoLook::finish(std::vector<uint32_t>& px) {
    Hold hold(busy_);
    if (raw_.empty()) return false;
    px = raw_;
    props_->draw(px, Camera::kSize);
    filter_.apply(px, Camera::kSize);
    return true;
}

void PhotoBooth::update(double now) {
    if (!camera_) return;
    const Screen screen = client_.state().screen;
    if (!ui_.photo.empty() && (screen == Screen::Initial || screen == Screen::NameEntry || screen == Screen::Avatar)) clear();
    if (screen != Screen::Portrait && !running_) look_.reset();
    const bool wanted = client_.camera && screen == Screen::Portrait && ui_.photo.empty();
    if (wanted != running_) {
        running_ = wanted;
        ui_.feed = false;
        last_.clear();
        heard_ = now;
        if (wanted) {
            pictures_ = 0;
            const char* avatar = pictureOf(client_.state().lockedAvatar);
            const std::string name = avatar ? avatar : "";
            if (!look_ || lookOf_ != name) look_ = std::make_shared<PhotoLook>(canvas_, files_, name, camera_->live);
            lookOf_ = name;
            camera_->filter = [look = look_](std::vector<uint32_t>& px) { look->show(px); };
            camera_->start();
        } else stop();
    }
    if (!running_) return;
    const int n = camera_->live;
    if (camera_->frame(last_) && last_.size() == (size_t)n * n) {
        // The player sees a mirror, cut to a circle.
        shown_.resize(last_.size());
        for (int y = 0; y < n; ++y) {
            const float d = std::fabs(y + 0.5f - n / 2.f), half = std::sqrt(std::max(0.f, n * n / 4.f - d * d));
            const uint32_t* from = &last_[(size_t)y * n];
            uint32_t* to = &shown_[(size_t)y * n];
            for (int x = 0; x < n; ++x) {
                const float a = std::clamp(half - std::fabs(x + 0.5f - n / 2.f) + 0.5f, 0.f, 1.f);
                to[x] = (from[n - 1 - x] & 0xFFFFFF) | (uint32_t)(a * 255) << 24;
            }
        }
        canvas_.setPicture(kLivePicture, n, n, shown_);
        ui_.feed = true;
        if (!pictures_++) shownAt_ = now;
        heard_ = now;
    }
    if (camera_->waiting()) heard_ = now;
    if (camera_->failed() || now - heard_ > 6) {
        if (client_.link().log) client_.link().log("! no picture from the camera");
        stop();
        look_.reset();
        running_ = ui_.feed = false;
        client_.camera = false;             // from now on without a photo, as on a device that has no camera
        client_.photoDone();
    }
}

void PhotoBooth::stop() {
    camera_->stop();
    camera_->filter = nullptr;
    if (pictures_ < 2 || heard_ <= shownAt_ || !client_.link().log) return;
    char line[80];
    snprintf(line, sizeof line, "camera: %d pictures, %.1f per second", pictures_, (pictures_ - 1) / (heard_ - shownAt_));
    client_.link().log(line);
}

void PhotoBooth::take() {
    if (!running_ || !ui_.feed) return;
    stop();
    if (look_) look_->finish(last_);
    if (last_.size() != (size_t)Camera::kSize * Camera::kSize) return;
    running_ = ui_.feed = false;
    for (uint32_t& p : last_) p |= 0xFF000000u;
    // A name of its own for every photo, since the canvas keeps what it made of the last one.
    ui_.photo = "player:photo" + std::to_string(++taken_);
    canvas_.setPicture(ui_.photo, Camera::kSize, Camera::kSize, last_);
}

void PhotoBooth::clear() {
    if (ui_.photo.empty()) return;
    canvas_.dropPicture(ui_.photo);
    ui_.photo.clear();
}

wire::Bytes PhotoBooth::portrait() {
    wire::Bytes data;
    // A larger file would be split on its way, which the port does not do for pictures.
    for (int quality : {75, 60, 40, 20}) {
        data = canvas_.jpeg(512, [this](ICanvas& c) { ui_.drawOwnPortrait(c, 512); }, quality);
        if (data.size() < 120000) break;
    }
    return data;
}

} // namespace kip
