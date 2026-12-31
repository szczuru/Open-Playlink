#include "hlapi.hpp"

#include <algorithm>
#include <cstring>

namespace playlink {

Writer& Writer::real(float v) { uint32_t b; std::memcpy(&b, &v, 4); return i32((int32_t)b); }

Writer& Writer::half(float v) {                             // Mathf.FloatToHalf rounds towards zero in the last place
    uint32_t b;
    std::memcpy(&b, &v, 4);
    const uint32_t sign = b >> 16 & 0x8000;
    const int power = (int)(b >> 23 & 0xFF) - 127 + 15;
    uint32_t part = b & 0x7FFFFF;
    if (power >= 31) return u16((int)(sign | 0x7C00));
    if (power <= 0) {
        if (power < -10) return u16((int)sign);
        part = (part | 0x800000) >> (1 - power);
        return u16((int)(sign | part >> 13));
    }
    return u16((int)(sign | (uint32_t)power << 10 | part >> 13));
}

Writer& Writer::packed(uint32_t v) {
    if (v <= 240) return u8((int)v);
    if (v <= 2287) return u8((int)((v - 240) / 256 + 241)).u8((int)((v - 240) % 256));
    if (v <= 67823) return u8(249).u8((int)((v - 2288) / 256)).u8((int)((v - 2288) % 256));
    if (v <= 0xFFFFFF) return u8(250).u8(v & 0xFF).u8(v >> 8 & 0xFF).u8(v >> 16);
    return u8(251).i32((int32_t)v);
}

Writer& Writer::string(const std::string& s) { u16((int)s.size()); data.insert(data.end(), s.begin(), s.end()); return *this; }
Writer& Writer::bytes(const Bytes& b) { u16((int)b.size()); data.insert(data.end(), b.begin(), b.end()); return *this; }

int Reader::u8() {
    if (p_ == end_) { good_ = false; return 0; }
    return *p_++;
}

float Reader::real() { const int32_t v = i32(); float f; std::memcpy(&f, &v, 4); return f; }

uint64_t Reader::packed() {
    const int a = u8();
    if (a < 241) return (uint64_t)a;
    if (a < 249) return (uint64_t)(240 + 256 * (a - 241) + u8());
    if (a == 249) { const int b = u8(); return (uint64_t)(2288 + 256 * b + u8()); }
    uint64_t v = 0;
    for (int i = 0; i < a - 247; ++i) v |= (uint64_t)u8() << 8 * i;
    return v;
}

std::string Reader::text(size_t n) {
    if (n > left()) { good_ = false; p_ = end_; return {}; }
    std::string s((const char*)p_, n);
    p_ += n;
    return s;
}

Bytes Reader::bytes() { const std::string s = text((size_t)u16()); return Bytes(s.begin(), s.end()); }

namespace { constexpr int kPiece = 17; constexpr size_t kMost = 1400, kPieceSize = kMost - 32, kTooMuch = 4u << 20; }

std::vector<Bytes> frame(int type, const Bytes& contents) {
    Writer w;
    w.u16((int)std::min<size_t>(contents.size(), 0xFFFF)).u16(type);
    w.data.insert(w.data.end(), contents.begin(), contents.end());
    if (w.data.size() <= kMost) return {w.data};
    std::vector<Bytes> out;
    for (size_t at = 0; at < w.data.size(); at += kPieceSize) {
        const Bytes part(w.data.begin() + (ptrdiff_t)at, w.data.begin() + (ptrdiff_t)std::min(w.data.size(), at + kPieceSize));
        Writer p;
        p.u16((int)part.size() + 3).u16(kPiece).u8(0).bytes(part);
        out.push_back(p.data);
    }
    out.push_back(Writer().u16(1).u16(kPiece).u8(1).data);
    return out;
}

bool Unframer::take(const Bytes& packet, std::vector<Message>& out) {
    Reader r(packet);
    while (r.left()) {
        const int size = r.u16(), type = r.u16();
        if (!r.good() || (size_t)size > r.left()) return false;
        const uint8_t* at = packet.data() + (packet.size() - r.left());
        Bytes data(at, at + size);
        for (int i = 0; i < size; ++i) r.u8();
        if (type != kPiece) { out.push_back({type, std::move(data)}); continue; }
        Reader p(data);
        if (p.u8() == 0) {
            const Bytes part = p.bytes();
            if (!p.good() || pieces_.size() + part.size() > kTooMuch) return false;
            pieces_.insert(pieces_.end(), part.begin(), part.end());
            continue;
        }
        if (pieces_.size() < 4) return false;               // its size is cut to 16 bits, so everything after the type counts
        out.push_back({pieces_[2] | pieces_[3] << 8, Bytes(pieces_.begin() + 4, pieces_.end())});
        pieces_.clear();
    }
    return true;
}

} // namespace playlink
