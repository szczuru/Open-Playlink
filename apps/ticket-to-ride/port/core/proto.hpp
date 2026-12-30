// The little of Protocol Buffers that the game uses: numbers, texts and messages within messages.
#pragma once
#include <cstdint>
#include <string>

namespace ttr {

class Writer {
public:
    Writer& number(int field, int64_t v) { varint((uint64_t)field << 3); varint((uint64_t)v); return *this; }
    Writer& bytes(int field, const std::string& v) { varint((uint64_t)field << 3 | 2); varint(v.size()); out_ += v; return *this; }
    Writer& message(int field, const Writer& w) { return bytes(field, w.out_); }
    const std::string& data() const { return out_; }
private:
    void varint(uint64_t v) { for (; v > 127; v >>= 7) out_ += (char)(v | 128); out_ += (char)v; }
    std::string out_;
};

// for (Reader r(data); r.next();) switch (r.field) ...; stops at anything that is not well formed.
class Reader {
public:
    explicit Reader(const std::string& s) : p_((const uint8_t*)s.data()), end_(p_ + s.size()) {}
    int field = 0;
    int64_t number = 0;
    std::string bytes;              // empty for numbers
    bool ok = true, text = false;   // text: `bytes` holds the value

    bool next() {
        uint64_t tag, v;
        if (p_ == end_) return false;
        if (!varint(tag) || !(tag >> 3)) return ok = false;
        field = (int)(tag >> 3);
        number = 0;
        bytes.clear();
        text = (tag & 7) == 2;
        switch (tag & 7) {
            case 0: if (!varint(v)) return ok = false; number = (int64_t)v; return true;
            case 1: return skip(8);
            case 2:
                if (!varint(v) || v > (uint64_t)(end_ - p_)) return ok = false;
                bytes.assign((const char*)p_, (size_t)v);
                p_ += v;
                return true;
            case 5: return skip(4);
            default: return ok = false;
        }
    }
    // Repeated numbers come one by one or together.
    template <class F> void numbers(F f) {
        if (!text) { f(number); return; }
        Reader r(bytes);
        for (uint64_t v; r.p_ != r.end_ && r.varint(v);) f((int64_t)v);
    }

private:
    bool varint(uint64_t& v) {
        v = 0;
        for (int shift = 0; shift < 64 && p_ != end_; shift += 7) {
            const uint8_t b = *p_++;
            v |= (uint64_t)(b & 127) << shift;
            if (b < 128) return true;
        }
        return false;
    }
    bool skip(int n) { if (end_ - p_ < n) return ok = false; p_ += n; return true; }
    const uint8_t *p_, *end_;
};

} // namespace ttr
