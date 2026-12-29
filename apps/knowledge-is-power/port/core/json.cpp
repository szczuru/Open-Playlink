#include "json.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace kip {

void appendUtf8(std::string& out, unsigned c) {
    if (c < 0x80) out += (char)c;
    else if (c < 0x800) { out += (char)(0xC0 | c >> 6); out += (char)(0x80 | (c & 63)); }
    else if (c < 0x10000) {
        out += (char)(0xE0 | c >> 12); out += (char)(0x80 | (c >> 6 & 63)); out += (char)(0x80 | (c & 63));
    } else {
        out += (char)(0xF0 | c >> 18); out += (char)(0x80 | (c >> 12 & 63));
        out += (char)(0x80 | (c >> 6 & 63)); out += (char)(0x80 | (c & 63));
    }
}

struct JsonParser {
    const char* p;
    const char* end;
    bool ok = true;

    void space() { while (p < end && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) ++p; }
    bool eat(char c) { space(); if (p < end && *p == c) { ++p; return true; } return false; }
    Json fail() { ok = false; return Json(); }

    bool word(const char* w) {
        size_t n = strlen(w);
        if ((size_t)(end - p) < n || memcmp(p, w, n) != 0) return false;
        p += n;
        return true;
    }

    int hex4() {
        if (end - p < 4) { ok = false; return 0; }
        int v = 0;
        for (int i = 0; i < 4; ++i) {
            char c = *p++;
            int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10
                  : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
            if (d < 0) { ok = false; return 0; }
            v = v * 16 + d;
        }
        return v;
    }

    std::string string() {  // opening quote already consumed
        std::string out;
        while (p < end && *p != '"') {
            char c = *p++;
            if (c != '\\') { out += c; continue; }
            if (p >= end) break;
            c = *p++;
            switch (c) {
            case 'n': out += '\n'; break;
            case 't': out += '\t'; break;
            case 'r': out += '\r'; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case 'u': {
                unsigned u = hex4();
                if (u >= 0xD800 && u < 0xDC00 && end - p >= 6 && p[0] == '\\' && p[1] == 'u') {
                    p += 2;
                    unsigned lo = hex4();
                    if (lo >= 0xDC00 && lo < 0xE000) u = 0x10000 + ((u - 0xD800) << 10) + (lo - 0xDC00);
                }
                if (u >= 0xD800 && u < 0xE000) u = 0xFFFD;
                appendUtf8(out, u);
                break;
            }
            default: out += c;
            }
        }
        if (p >= end) ok = false; else ++p;
        return out;
    }

    Json value(int depth) {
        space();
        if (p >= end || depth > 96) return fail();
        if (*p == '{') {
            ++p;
            Json j = Json::object();
            if (eat('}')) return j;
            do {
                if (!eat('"')) return fail();
                std::string key = string();
                if (!ok || !eat(':')) return fail();
                j.obj_.emplace_back(std::move(key), value(depth + 1));
                if (!ok) return Json();
            } while (eat(','));
            return eat('}') ? j : fail();
        }
        if (*p == '[') {
            ++p;
            Json j = Json::array();
            if (eat(']')) return j;
            do {
                j.arr_.push_back(value(depth + 1));
                if (!ok) return Json();
            } while (eat(','));
            return eat(']') ? j : fail();
        }
        if (*p == '"') { ++p; std::string s = string(); return ok ? Json(std::move(s)) : Json(); }
        if (word("true")) return Json(true);
        if (word("false")) return Json(false);
        if (word("null")) return Json();
        char buf[64];
        size_t n = 0;
        while (p < end && n < sizeof buf - 1 && (strchr("+-.eE", *p) || (*p >= '0' && *p <= '9')) && *p) buf[n++] = *p++;
        buf[n] = 0;
        char* stop;
        double d = strtod(buf, &stop);
        if (n == 0 || *stop || !std::isfinite(d)) return fail();
        Json j;
        j.type_ = Json::Number;
        j.num_ = d;
        return j;
    }
};

Json Json::parse(const char* text, size_t size) {
    JsonParser ps{text, text + size};
    if (size >= 3 && !memcmp(text, "\xEF\xBB\xBF", 3)) ps.p += 3;
    Json j = ps.value(0);
    ps.space();
    return ps.ok && ps.p == ps.end ? j : Json();
}

const Json& Json::operator[](const char* key) const {
    static const Json none;
    for (auto& m : obj_) if (m.first == key) return m.second;
    return none;
}

int Json::asInt(int fallback) const {
    if (type_ != Number || num_ < -2147483648.0 || num_ > 2147483647.0) return fallback;
    return (int)num_;
}

static void writeString(std::string& out, const std::string& s) {
    out += '"';
    for (unsigned char c : s) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); out += b; }
            else out += (char)c;
        }
    }
    out += '"';
}

void Json::write(std::string& out) const {
    char b[40];
    switch (type_) {
    case Null: out += "null"; break;
    case Bool: out += num_ != 0 ? "true" : "false"; break;
    case Number:
        if (!single_) snprintf(b, sizeof b, num_ == std::floor(num_) && std::fabs(num_) < 1e15 ? "%.0f" : "%.17g", num_);
        else if (!std::isfinite(num_)) snprintf(b, sizeof b, "0.0");
        else {
            // Shortest text that reads back as the same float, always with a fraction like JsonUtility.
            for (int prec = 1; prec <= 9; ++prec) {
                snprintf(b, sizeof b, "%.*g", prec, num_);
                if (strtof(b, nullptr) == (float)num_) break;
            }
            if (!strpbrk(b, ".e")) strcat(b, ".0");
        }
        out += b;
        break;
    case String: writeString(out, str_); break;
    case Array:
        out += '[';
        for (size_t i = 0; i < arr_.size(); ++i) { if (i) out += ','; arr_[i].write(out); }
        out += ']';
        break;
    case Object:
        out += '{';
        for (size_t i = 0; i < obj_.size(); ++i) {
            if (i) out += ',';
            writeString(out, obj_[i].first);
            out += ':';
            obj_[i].second.write(out);
        }
        out += '}';
    }
}

std::string Json::dump() const { std::string s; write(s); return s; }

} // namespace kip
