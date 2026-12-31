#include "wire.hpp"

namespace melbits {

namespace {
const char kKey[] = "mVP4jr3nM4n0";

uint32_t check(const uint8_t* p, size_t n) {                // CRC-32 with numbers of its own
    uint32_t c = 0xfff4f2f0;
    while (n--) {
        c ^= *p++;
        for (int i = 0; i < 8; ++i) c = c & 1 ? c >> 1 ^ 0xed785313 : c >> 1;
    }
    c = ~c;                                                 // the original turns its bytes around
    return c >> 24 | (c >> 8 & 0xFF00) | (c << 8 & 0xFF0000) | c << 24;
}

void mix(Bytes& b) { for (size_t i = 0; i < b.size(); ++i) b[i] ^= (uint8_t)kKey[i % 12]; }

std::string shortText(Reader& r) {                          // of .NET: the length in groups of seven bits
    size_t n = 0;
    for (int shift = 0; shift < 21; shift += 7) { const int b = r.u8(); n |= (size_t)(b & 127) << shift; if (!(b & 128)) break; }
    std::string s;
    if (n > r.left()) n = r.left() + 1;
    while (n-- && r.good()) s += (char)r.u8();
    return s;
}

void shortText(Writer& w, const std::string& s) { w.u8((int)s.size() & 127); for (char c : s) w.u8((uint8_t)c); }
}

bool readList(Reader& r, std::vector<uint32_t>& v) {
    v.clear();
    for (int n = r.u16(); n > 0 && r.good(); --n) v.push_back((uint32_t)r.packed());
    return r.good();
}

void writeList(Writer& w, const std::vector<uint32_t>& v) { w.u16((int)v.size()); for (uint32_t i : v) w.packed(i); }

bool readDna(Reader& r, Dna& d) {
    readList(r, d.prefabs);
    readList(r, d.movements);
    for (uint32_t* v : {&d.body, &d.arms, &d.face, &d.palette, &d.sheet, &d.ears, &d.sounds}) *v = (uint32_t)r.packed();
    return readList(r, d.props);
}

void writeDna(Writer& w, const Dna& d) {
    writeList(w, d.prefabs);
    writeList(w, d.movements);
    for (uint32_t v : {d.body, d.arms, d.face, d.palette, d.sheet, d.ears, d.sounds}) w.packed(v);
    writeList(w, d.props);
}

Place readPlace(const uint8_t* p, size_t n) {
    Bytes b(p, p + n);
    mix(b);
    Reader r(b);
    Place out;
    out.version = r.u8();
    out.protocol = r.u16();
    if (!r.good()) return out;
    if (out.version > 1 || out.protocol) { out.state = Place::Newer; return out; }
    out.flags = r.u8();
    out.network = shortText(r);
    out.password = shortText(r);
    out.ip = (uint32_t)r.i32();
    out.bits = r.u8();
    const size_t end = b.size() - r.left();
    const uint32_t sum = (uint32_t)r.i32();
    if (r.good() && sum == check(b.data(), end)) out.state = Place::Good;
    return out;
}

Bytes writePlace(const Place& p) {
    Writer w;
    w.u8(p.version).u16(p.protocol).u8(p.flags);
    shortText(w, p.network);
    shortText(w, p.password);
    w.i32((int32_t)p.ip).u8(p.bits);
    w.i32((int32_t)check(w.data.data(), w.data.size()));
    mix(w.data);
    return w.data;
}

Bytes question() { return {0x11, 0x7E, 0x26}; }

bool answer(const uint8_t* p, size_t n, Place& out) {
    if (n < 3 || p[0] != 0x10 || p[1] != 0x7E) return false;
    out = readPlace(p + 2, n - 2);
    return true;
}

} // namespace melbits
