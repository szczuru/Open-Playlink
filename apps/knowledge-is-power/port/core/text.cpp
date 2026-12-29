#include "text.hpp"
#include "json.hpp"

namespace kip {

std::u16string toUtf16(const std::string& s) {
    std::u16string out;
    for (size_t i = 0; i < s.size();) {
        unsigned char c = s[i++];
        int extra = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
        unsigned u = extra == 3 ? c & 7 : extra == 2 ? c & 15 : extra == 1 ? c & 31 : c;
        while (extra-- > 0 && i < s.size()) u = u << 6 | ((unsigned char)s[i++] & 63);
        if (u >= 0x10000) { u -= 0x10000; out += (char16_t)(0xD800 + (u >> 10)); out += (char16_t)(0xDC00 + (u & 1023)); }
        else out += (char16_t)u;
    }
    return out;
}

bool isWhitespace(char16_t c) {
    return c == ' ' || (c >= 9 && c <= 13) || c == 0x85 || c == 0xA0 || c == 0x1680 || (c >= 0x2000 && c <= 0x200A)
        || c == 0x2028 || c == 0x2029 || c == 0x202F || c == 0x205F || c == 0x3000;
}

std::string toUtf8(const std::u16string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        unsigned u = s[i];
        if (u >= 0xD800 && u < 0xDC00 && i + 1 < s.size()) u = 0x10000 + ((u - 0xD800) << 10) + (s[++i] - 0xDC00);
        appendUtf8(out, u);
    }
    return out;
}

static char16_t upper(char16_t c) {
    if (c < 0x80) return c >= 'a' && c <= 'z' ? c - 32 : c;
    if (c == 0xFF) return 0x178;
    if (c >= 0xE0 && c < 0xFF && c != 0xF7) return c - 32;
    if ((c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E)) return c & 1 ? c : c - 1;
    if (c >= 0x100 && c < 0x178 && c != 0x131 && c != 0x138 && c != 0x149) return c & 1 ? c - 1 : c;
    if (c == 0x131) return 'I';
    if (c == 0x3AC) return 0x386;
    if (c >= 0x3AD && c <= 0x3AF) return c - 37;
    if (c == 0x3C2) return 0x3A3;
    if (c >= 0x3B1 && c <= 0x3CB) return c - 32;
    if (c == 0x3CC) return 0x38C;
    if (c == 0x3CD || c == 0x3CE) return c - 63;
    if (c >= 0x430 && c <= 0x44F) return c - 32;
    if (c >= 0x450 && c <= 0x45F) return c - 80;
    return c;
}

std::string toUpper(const std::string& s) {
    std::u16string u = toUtf16(s);
    for (auto& c : u) c = upper(c);
    return toUtf8(u);
}

} // namespace kip
