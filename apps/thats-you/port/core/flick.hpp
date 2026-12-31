// A card that is dragged with a finger and thrown to the top of the screen, as the original does it. In units of the screen, y up.
#pragma once
#include <algorithm>
#include <cmath>

namespace thatsyou {

struct Flick {
    enum State { Rest, Dragged, Flying, Falling, Gone };
    State state = Rest;
    float x = 0, y = 0;                                     // away from its place
    float speed = 0, height = 1320;                         // of the card
    bool picked = false, landed = false, thrown = false;    // for one step

    void reset() { *this = Flick{Rest, 0, 0, 0, height, false, false, false, 0, 0, 0, 0, 0, 0, 0}; }
    bool idle() const { return state == Rest && !x; }
    void take(float fx, float fy) {
        if (state == Flying || state == Gone) return;
        state = Dragged;
        startX_ = fx - x; startY_ = fy - y;
        fingerX_ = fx; fingerY_ = fy;
        last_ = y; speed = 0; picked = true;
    }
    void drag(float fx, float fy) { fingerX_ = fx; fingerY_ = fy; }
    bool will() const {                                     // it would fly if it were let go now
        const float ahead = y + (speed > 0 ? speed * speed / (2 * kFall) : 0);
        return (ahead > kThreshold * height / 650 && speed >= 0) || ahead > kFar;
    }
    void release() {
        if (state != Dragged) return;
        state = will() ? Flying : Falling;
        thrown = state == Flying;
        time_ = 0;
        from_ = x;
    }
    void toss() { if (state == Rest || state == Dragged || state == Falling) { state = Flying; thrown = true; time_ = 0; from_ = x; speed = std::max(speed, 600.f); } }
    void tick(float dt) {
        if (dt <= 0) return;
        time_ += dt;
        if (state == Dragged) {
            const float dx = fingerX_ - startX_, dy = fingerY_ - startY_;
            x = std::copysign(std::min(1.f, std::fabs(dx) / 1000) * 100, dx);
            y = dy >= 0 ? dy : -std::min(1.f, -dy / 1000) * 100;
            speed += ((y - last_) / dt - speed) * std::min(1.f, dt / 0.1f);
            last_ = y;
        } else if (state == Flying) {
            speed += (kMost - speed) * std::min(1.f, time_);
            y += speed * dt;
            if (y > kAway) state = Gone;
        } else if (state == Falling) {
            speed -= kFall * dt;
            y += speed * dt;
            if (y <= 0) { y = 0; speed = 0; state = Rest; landed = true; time_ = 0; from_ = x; }
        } else if (state == Rest && x) x = time_ >= 0.5f ? 0 : from_ * (1 - time_ / 0.5f);
        // From below it comes back by itself.
        if (state == Falling && y < 0) y = 0;
    }
    float tilt() const { return -std::clamp(x / 100, -1.f, 1.f) * 5; }    // degrees

    static constexpr float kFall = 22000, kThreshold = 60, kFar = 850, kMost = 9000, kAway = 2200;
    float startX_ = 0, startY_ = 0, fingerX_ = 0, fingerY_ = 0, last_ = 0, time_ = 0, from_ = 0;
};

} // namespace thatsyou
