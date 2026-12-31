// What all screens share.
#pragma once
#include "figure.hpp"
#include "kit.hpp"
#include "link.hpp"

#include <cmath>

namespace melbits {

// Animator.StringToHash: the usual CRC-32.
inline uint32_t hashOf(const std::string& s) {
    uint32_t c = 0xFFFFFFFFu;
    for (unsigned char b : s) { c ^= b; for (int i = 0; i < 8; ++i) c = c >> 1 ^ (c & 1 ? 0xEDB88320u : 0); }
    return ~c;
}

struct World {
    Kit& kit;
    Link& link;
    Settings& settings;
    const Models& models;
    uint32_t id = 0;                                        // of this device: the CRC-32 of its number
    int index = 0;                                          // the player and its colours, as the PS4 says
    Colour colour{0.968627f, 0.388235f, 0.835294f, 1}, add{0.0784314f, 0.0784314f, 0.0784314f, 0};
    playlink::Motion motion{{0, 0, -1}, {0, 0, -1}};        // of the picture as it is held
    bool shaking = false;                                   // harder than 1.1 of its weight, compared with the last second
    std::function<bool()> covered = [] { return false; };   // something lies over the screens: they do not take swipes
    std::string name() const { return settings.name.empty() ? "Player " + std::to_string(index + 1) : settings.name; }
};

// The turn of the device in the world, as far as its weight tells: the direction of the compass is missing.
inline Turn attitude(const playlink::Motion& m) {
    const float *g = m.gravity, l = std::sqrt(g[0] * g[0] + g[1] * g[1] + g[2] * g[2]);
    if (l < 0.05f) return {};
    const float x = -g[1] / l, y = g[0] / l, w = 1 - g[2] / l, n = std::sqrt(x * x + y * y + w * w);
    return n < 0.001f ? Turn{0, 1, 0, 0} : Turn{x / n, y / n, 0, w / n};
}

// Things that fly apart and fade: instead of the particle systems of the game.
class Sparks {
public:
    explicit Sparks(Kit& kit) : kit_(kit) {}
    // Places and sizes in parts of the height of the picture.
    void burst(Vec at, int count, float size, float speed, const std::vector<Colour>& colours) {
        for (int i = 0; i < count && all_.size() < 160; ++i) {
            const float a = kit_.chance() * 6.2832f, v = speed * (0.35f + 0.65f * kit_.chance());
            all_.push_back({at.x, at.y, std::cos(a) * v, std::sin(a) * v, size * (0.5f + 0.5f * kit_.chance()), 0, 0.4f + 0.4f * kit_.chance(), colours[(size_t)kit_.chance(0, (int)colours.size() - 1)]});
        }
    }
    void clear() { all_.clear(); }
    void tick(float dt) {
        for (auto& s : all_) { s.age += dt; s.x += s.vx * dt; s.y += s.vy * dt; s.vy += 0.9f * dt; }
        all_.erase(std::remove_if(all_.begin(), all_.end(), [](const Spark& s) { return s.age >= s.life; }), all_.end());
    }
    void draw() {
        const float h = kit_.high();
        for (auto& s : all_) { const float left = 1 - s.age / s.life, r = s.size * h * (0.4f + 0.6f * left); kit_.stage.ring(kit_.base(), s.x * h, s.y * h, r, r, s.colour.pack(std::min(1.f, left * 2))); }
    }
private:
    struct Spark { float x, y, vx, vy, size, age, life; Colour colour; };
    Kit& kit_;
    std::vector<Spark> all_;
};

} // namespace melbits
