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
}

} // namespace kip
