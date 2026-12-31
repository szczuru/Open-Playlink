// The messages of Unity's old high-level network code inside those of its network library: numbers as it packs them and their frames.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace playlink {

using Bytes = std::vector<uint8_t>;

class Writer {
public:
    Bytes data;
    Writer& u8(int v) { data.push_back((uint8_t)v); return *this; }
    Writer& u16(int v) { return u8(v).u8(v >> 8); }
    Writer& i32(int32_t v) { return u16(v & 0xFFFF).u16((uint32_t)v >> 16); }
    Writer& real(float v);
    Writer& half(float v);
    Writer& packed(uint32_t v);
    Writer& string(const std::string& s);
    Writer& bytes(const Bytes& b);
};

class Reader {
public:
    Reader(const uint8_t* p, size_t n) : p_(p), end_(p + n) {}
    explicit Reader(const Bytes& b) : Reader(b.data(), b.size()) {}
    bool good() const { return good_; }
    size_t left() const { return (size_t)(end_ - p_); }
    int u8();
    int u16() { int a = u8(); return a | u8() << 8; }
    int32_t i32() { uint32_t a = (uint32_t)u16(); return (int32_t)(a | (uint32_t)u16() << 16); }
    float real();
    uint64_t packed();
    std::string string() { return text((size_t)u16()); }
    Bytes bytes();
private:
    std::string text(size_t n);
    const uint8_t *p_, *end_;
    bool good_ = true;
};

// Messages inside those of the network library: size, type, contents; long ones in pieces.
// `most`: what fits into one packet of the connection.
std::vector<Bytes> frame(int type, const Bytes& contents, size_t most = 1400);
class Unframer {
public:
    struct Message { int type; Bytes data; };
    bool take(const Bytes& packet, std::vector<Message>& out);
    void clear() { pieces_.clear(); }
private:
    Bytes pieces_;
};

} // namespace playlink
