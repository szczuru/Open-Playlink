#include "game.hpp"

#include <algorithm>
#include <cmath>

namespace kip {

namespace rules {
int bombCount(int plays) {
    static const int totals[] = {0, 6, 8, 10, 11, 12};
    return totals[std::clamp(plays, 0, 5)];
}

int guessSteps(float min, float max, float interval) {
    return interval > 0 && max > min ? (int)std::ceil((max - min) / interval) : 0;
}

float guessValue(float share, float min, float max, float interval) {
    int n = guessSteps(min, max, interval);
    int i = (int)std::floor(share / (1.f / (n + 1)));
    return std::clamp(min + i * interval, min, std::max(min, max));
}

const float kBugPlace[kBugPlaces][2] = {{-579, 150}, {-262, 250}, {216, 250}, {566, 176}, {754, -12}, {0, -12}, {-754, -12},
                                        {-540, -225}, {-262, -303}, {188, -303}, {545, -225}};

void zipAcross(int direction, float& x, float& y) {
    // right, down, up, left, up right, down right, up left, down left
    static const signed char ways[8][2] = {{1, 0}, {0, -1}, {0, 1}, {-1, 0}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1}};
    const auto& w = ways[direction & 7];
    x = w[0] * kZipReach;
    y = w[0] && w[1] ? w[1] * kZipRise : w[1] * (kZipReach / 2);
}
}

float Bug::walked(float now) const {
    if (pressed <= 0 || pressed >= (int)path.size()) return 1;
    const float *a = rules::kBugPlace[path[pressed - 1]], *b = rules::kBugPlace[path[pressed]];
    return std::clamp((now - pressedAt) * rules::kBugSpeed / std::max(1.f, std::hypot(b[0] - a[0], b[1] - a[1])), 0.f, 1.f);
}

std::string Matching::answer(int f) const {
    if (all.empty()) return "";
    for (size_t i = std::min((size_t)current, all.size() - 1); i < all.size(); ++i) if (all[i].face == f) return all[i].answer;
    const int n = (int)dummies.size() + 1, k = (((f - 1 - all.back().face) % n) + n) % n;
    return k < (int)dummies.size() ? dummies[k] : "";
}

} // namespace kip
