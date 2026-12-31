#include "link.hpp"

#include <algorithm>
#include <cmath>

namespace erica {

using playlink::ITcp;

void Link::connect(uint32_t ip) {
    ip_ = ip;
    state_ = Connecting;
    since_ = now_;
    begin();
}

void Link::begin() {
    in_.clear(); out_.clear(); frame_.clear();
    fingers_.clear();
    wanted_ = {};
    muted = asked_ = false;
    tried_ = now_;
    trying_ = tcp_.connect(ip_, kPort);
}

void Link::end(const std::string& why) {
    if (state_ != Idle) note("disconnected: " + why);
    tcp_.close();
    state_ = Idle;
    wanted_ = {};
}

void Link::disconnect() {
    if (state_ == Playing && tcp_.state() == ITcp::Open) {
        const std::string bye = Writer(Disconnect).done();
        out_ += bye;
        tcp_.send((const uint8_t*)out_.data(), (int)out_.size());
    }
    end("by the player");
}

void Link::tick(double now) {
    now_ = now;
    if (state_ == Idle) return;
    const auto socket = tcp_.state();
    if (state_ == Connecting) {
        if (now - since_ > 30) return end("no answer");
        if (trying_ && (socket == ITcp::Closed || now - tried_ > 5)) { tcp_.close(); trying_ = false; }
        if (!trying_) { if (now - tried_ > 1) begin(); return; }
        if (socket == ITcp::Open && !asked_) { asked_ = true; say(Writer(Connect).u16(0).u16(1).done()); }
    }

    if (tcp_.state() == ITcp::Open) {
        uint8_t b[4096];
        for (int n, all = 0; all < 1 << 18 && (n = tcp_.receive(b, sizeof b)) > 0; all += n) in_.append((const char*)b, (size_t)n);
        uint32_t id = 0;
        std::string packet;
        bool broken = false;
        while (state_ != Idle && trying_ && take(in_, id, packet, broken)) hear(id, packet);
        if (broken) return end("bytes that are no packets");
        if (state_ == Idle) return;
    }
    if (state_ == Playing) {
        if (tcp_.state() != ITcp::Open) return end("closed by the PS4");
        if (now - heard_ > 15) return end("silence");
    }
    while (!out_.empty() && tcp_.state() == ITcp::Open) {
        const int n = tcp_.send((const uint8_t*)out_.data(), (int)std::min<size_t>(out_.size(), 1 << 16));
        if (n <= 0) break;
        out_.erase(0, (size_t)n);
    }
    if (out_.size() > 1 << 18) end("the PS4 does not listen");
}

void Link::hear(uint32_t id, const std::string& packet) {
    heard_ = now_;
    if (state_ == Connecting) {
        if (id != Connect || packet.size() < 12) return;
        const int result = Reader(packet, 8).i32();         // 2: joined already
        note("the game answers " + std::to_string(result));
        if (result != 0 && result != 2) { tcp_.close(); trying_ = false; tried_ = now_; return; }
        state_ = Playing;
        told_ = now_;
        turns_ = false;
        const std::string about = device + '\0';
        say(Writer(DeviceInfo).i32((int32_t)about.size()).add(about).done());
        return;
    }
    if (id == Input || (id >= Swipes && id <= Wipes)) { if (!wanted_.read(id, packet)) note("a packet that is not whole: " + std::to_string(id)); }
}

void Link::finger(int id, Phase phase, float x, float y, float w, float h) {
    if (state_ != Playing) return;
    if (phase == Down ? muted : !fingers_.count(id)) return;
    Finger& f = fingers_[id];
    const Place p = place(x, y, w, h, phase == Down, f.offset);
    const bool still = phase == Move && p.x == f.x && p.y == f.y;
    if (!still && (!muted || phase == Up) && (touches_ < 10 || phase == Up)) {
        ++touches_;
        frame_ += Writer(Touch).i32(phase).i32(id).i32(p.x).i32(p.y).done();
        f.x = p.x; f.y = p.y;
    }
    if (phase == Up) fingers_.erase(id);
}

void Link::rotation(float azimuth, float pitch, float roll) {
    const float all[3] = {azimuth, pitch, roll};
    for (int i = 0; i < 3; ++i) turn_[i] = (int)(all[i] * 1e7f);
    if (turns_ && std::equal(turn_, turn_ + 3, turned_)) return;
    turns_ = true;
    std::copy_n(turn_, 3, turned_);
    if (state_ == Playing) frame_ += Writer(Rotation).i32(0).i32(turn_[0]).i32(turn_[1]).i32(turn_[2]).done();
}

void Link::pause() { if (state_ == Playing) frame_ += Writer(Pause).i32(0).done(); }

void Link::flush() {
    touches_ = 0;
    if (state_ != Playing) { frame_.clear(); return; }
    if (frame_.empty() && now_ - told_ > 5) frame_ = Writer(Alive).done();
    if (frame_.empty()) return;
    told_ = now_;
    say(Writer(Input).add(frame_).done());
    frame_.clear();
}

// --- the rotation -----------------------------------------------------------

void Compass::feel(const playlink::Motion& m, float dt) {
    const float* g = m.gravity;
    const float length = std::sqrt(g[0] * g[0] + g[1] * g[1] + g[2] * g[2]);
    if (length < 0.2f) return;
    const float up[3] = {-g[0] / length, -g[1] / length, -g[2] / length};
    // A direction that stands still in the world turns the other way around the device; what has drifted is put right with the gravity.
    const float* w = m.turn;
    float e[3];
    for (int i = 0; i < 3; ++i) { const int j = (i + 1) % 3, k = (i + 2) % 3; e[i] = east_[i] - dt * (w[j] * east_[k] - w[k] * east_[j]); }
    for (int tries = 0; tries < 2; ++tries) {
        const float dot = e[0] * up[0] + e[1] * up[1] + e[2] * up[2];
        for (int i = 0; i < 3; ++i) e[i] -= dot * up[i];
        const float n = std::sqrt(e[0] * e[0] + e[1] * e[1] + e[2] * e[2]);
        if (n > 0.1f) { for (float& v : e) v /= n; break; }
        e[0] = 0; e[1] = 1; e[2] = 0;                       // it was straight up: begin with another one
    }
    std::copy_n(e, 3, east_);
    const float north = up[2] * e[0] - up[0] * e[2];        // of the axis to the top of the screen
    azimuth = std::atan2(e[1], north);
    pitch = std::asin(std::clamp(-up[1], -1.f, 1.f));
    roll = std::atan2(-up[0], up[2]);
    known = true;
}

} // namespace erica
