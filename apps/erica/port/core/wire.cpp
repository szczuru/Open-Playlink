#include "wire.hpp"

#include <algorithm>

namespace erica {

std::string Writer::done() {
    const uint32_t n = (uint32_t)out_.size();
    for (int i = 0; i < 4; ++i) out_[(size_t)i] = (char)(n >> i * 8);
    return out_;
}

uint32_t Reader::bytes(int n) {
    if (at_ + (size_t)n > s_.size()) { ok = false; at_ = s_.size(); return 0; }
    uint32_t v = 0;
    for (int i = 0; i < n; ++i) v |= (uint32_t)(uint8_t)s_[at_++] << i * 8;
    return v;
}

int32_t Reader::i32() { return (int32_t)bytes(4); }

float Reader::fixed() {
    const int whole = (int16_t)bytes(2);
    return (float)whole + (float)bytes(2) / 65535.f;
}

std::string Reader::text() {
    const size_t end = s_.find('\0', at_);
    if (end == std::string::npos) { ok = false; return {}; }
    std::string t = s_.substr(at_, end - at_);
    at_ = end + 1;
    return t;
}

bool Wanted::read(uint32_t id, const std::string& packet) {
    Reader in(packet, 12);
    Wanted now = *this;
    if (id == Input || id == Swipes) {
        now.swipes.clear();
        for (int n = in.i32(); n > 0 && in.ok; --n) {
            Prompt p;
            p.kind = kSwipe;
            p.id = in.i32();
            p.x = in.fixed(); p.y = in.fixed(); p.dx = in.fixed(); p.dy = -in.fixed();
            in.text();
            now.swipes.push_back(p);
        }
    }
    if (id == Input || id == Scrubs) {
        now.scrubs.clear();
        now.scrubType = in.i32();
        for (int n = in.i32(); n > 0 && in.ok; --n) {
            Prompt p;
            p.kind = kScrub;
            p.id = in.i32();
            in.i32();
            p.x = in.fixed(); p.y = in.fixed(); p.dy = in.fixed(); p.dx = in.fixed();
            now.scrubs.push_back(p);
        }
    }
    if (id == Input || id == Wipes) now.wipe = in.i32() != 0;
    if (id == Input) { now.choices = in.i32(); now.tap = in.i32(); }
    if (!in.ok) return false;
    *this = std::move(now);
    return true;
}

bool take(std::string& in, uint32_t& id, std::string& packet, bool& broken) {
    if (in.size() < 8) return false;
    Reader r(in, 0);
    const uint32_t n = (uint32_t)r.i32();
    id = (uint32_t)r.i32();
    if (n < 8 || n > 1 << 20) { broken = true; return false; }
    if (in.size() < n) return false;
    packet = in.substr(0, n);
    in.erase(0, n);
    return true;
}

Place place(float x, float y, float w, float h, bool down, float& offset) {
    constexpr float wide = 16 / 9.f;
    float nx = 2 * x / w - 1, ny = 2 * y / h - 1;
    // The original compares with 16:9 exactly; the Vita, whose picture is a hair narrower, belongs to the wide ones too.
    if (w / h < 1.76f) ny *= wide; else nx *= wide;
    const float px = (nx * 0.5f + 0.5f) * 1920, py = (ny * 0.5f + 0.5f) * 1080;
    if (down) { const float part = py / 1080; offset = part < 0 ? -part : part > 1 ? 1 - part : 0; }
    return {(int)px, (int)(py + offset)};
}

} // namespace erica
