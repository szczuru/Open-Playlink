#include "keyboard.hpp"

#include <algorithm>
#include <cmath>

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#ifdef __GNUC__
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "../../../apps/knowledge-is-power/port/third_party/stb_truetype.h"

#ifdef _WIN32
#define SECTION ".section .rdata,\"dr\"\n"
#else
#define SECTION ".section .rodata\n"
#endif
__asm__(SECTION ".global deck_font\n.balign 16\ndeck_font:\n.incbin \"" FONT "\"\n.global deck_font_end\ndeck_font_end:\n.byte 0\n.text\n");

using playlink::Button;

static constexpr float kKey = 58, kGap = 6, kTop = 300;         // units of a picture 720 high

static std::u32string decode(const std::string& s) {
    std::u32string out;
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = (unsigned char)s[i++];
        int more = c < 0x80 ? 0 : c < 0xE0 ? 1 : c < 0xF0 ? 2 : 3;
        char32_t v = more ? c & (0x3F >> more) : c;
        for (; more && i < s.size(); --more) v = v << 6 | ((unsigned char)s[i++] & 0x3F);
        out += v;
    }
    return out;
}

static std::string encode(const std::u32string& s) {
    std::string out;
    for (char32_t c : s) {
        if (c < 0x80) out += (char)c;
        else if (c < 0x800) { out += (char)(0xC0 | c >> 6); out += (char)(0x80 | (c & 63)); }
        else if (c < 0x10000) { out += (char)(0xE0 | c >> 12); out += (char)(0x80 | (c >> 6 & 63)); out += (char)(0x80 | (c & 63)); }
        else { out += (char)(0xF0 | c >> 18); out += (char)(0x80 | (c >> 12 & 63)); out += (char)(0x80 | (c >> 6 & 63)); out += (char)(0x80 | (c & 63)); }
    }
    return out;
}

static char32_t upper(char32_t c) {             // of the letters below
    if ((c >= 'a' && c <= 'z') || (c >= 0xE0 && c <= 0xFE && c != 0xF7)) return c - 32;
    return c >= 0x100 && c < 0x180 ? c - 1 : c;
}

// --- letters ----------------------------------------------------------------

static const stbtt_fontinfo& font() {
    static const stbtt_fontinfo f = [] { stbtt_fontinfo i; stbtt_InitFont(&i, deck_font, 0); return i; }();
    return f;
}

Letters::Letters(playlink::Gpu& gpu, float scale) : gpu_(gpu), scale_(scale) {
    const uint32_t px[4] = {~0u, ~0u, ~0u, ~0u};
    white_ = gpu_.create(2, 2, px, 2);
}

const Letters::Glyph& Letters::glyph(char32_t c, float size) {
    const auto key = std::make_pair(c, (int)std::lround(size));
    auto found = glyphs_.find(key);
    if (found != glyphs_.end()) return found->second;
    Glyph g;
    const float k = stbtt_ScaleForPixelHeight(&font(), size * scale_);
    int advance, left;
    stbtt_GetCodepointHMetrics(&font(), (int)c, &advance, &left);
    g.advance = advance * k / scale_;
    if (unsigned char* grey = stbtt_GetCodepointBitmap(&font(), k, k, (int)c, &g.w, &g.h, &g.x, &g.y)) {
        std::vector<uint32_t> px((size_t)g.w * g.h);
        for (size_t i = 0; i < px.size(); ++i) px[i] = (uint32_t)grey[i] << 24 | 0xFFFFFF;
        g.texture = gpu_.create(g.w, g.h, px.data(), g.w);
        stbtt_FreeBitmap(grey, nullptr);
    }
    return glyphs_[key] = g;
}

void Letters::quad(int texture, float x, float y, float w, float h, uint32_t colour) {
    const playlink::Gpu::Vertex v[6] = {{x, y, 0, 0}, {x + w, y, 1, 0}, {x + w, y + h, 1, 1}, {x, y, 0, 0}, {x + w, y + h, 1, 1}, {x, y + h, 0, 1}};
    gpu_.triangles(texture, v, 6, colour, false);
}

float Letters::width(const std::string& utf8, float size) {
    float w = 0;
    for (char32_t c : decode(utf8)) w += glyph(c, size).advance;
    return w;
}

void Letters::draw(const std::string& utf8, float x, float baseline, float size, uint32_t colour) {
    for (char32_t c : decode(utf8)) {
        const Glyph& g = glyph(c, size);
        if (g.texture) quad(g.texture, std::round(x * scale_) + g.x, std::round(baseline * scale_) + g.y, (float)g.w, (float)g.h, colour);
        x += g.advance;
    }
}

void Letters::box(float x, float y, float w, float h, uint32_t colour) {
    quad(white_, std::round(x * scale_), std::round(y * scale_), std::round(w * scale_), std::round(h * scale_), colour);
}

// --- keys -------------------------------------------------------------------

std::vector<Keyboard::Key> Keyboard::keys() const {
    static const std::u32string plain[4] = {U"1234567890", U"qwertyuiop", U"asdfghjkl'", U"zxcvbnm-._"};
    static const std::u32string more[4] = {U"\u0105\u0107\u0119\u0142\u0144\u00F3\u015B\u017A\u017C\u00DF", U"\u00E4\u00F6\u00FC\u00E9\u00E8\u00EA\u00EB\u00E0\u00E2\u00EE",
                                           U"\u00EF\u00F4\u00FB\u00F9\u00E7\u00F1\u00E1\u00ED\u00FA\u00E5", U"\u00E6\u00F8\u00E3\u00F5!?&@+,"};
    static const std::u32string digits[4] = {U"123", U"456", U"789", U".0"};
    std::vector<Key> out;
    const auto* rows = address_ ? digits : accents_ ? more : plain;
    const float w = address_ ? 120 : 84, step = w + kGap, left = (width_ - (address_ ? 3 : 10) * step + kGap) / 2;
    for (int r = 0; r < 4; ++r)
        for (size_t i = 0; i < rows[r].size(); ++i) out.push_back({left + i * step, kTop + r * (kKey + kGap), w, rows[r][i]});
    const float y = kTop + 4 * (kKey + kGap);
    if (address_) {
        out.push_back({left + 2 * step, y - kKey - kGap, w, Erase});
        out.push_back({left, y, w * 1.5f + kGap / 2, Cancel});
        out.push_back({left + 1.5f * step, y, w * 1.5f + kGap / 2, Accept});
        return out;
    }
    float x = left;
    for (auto& k : {std::pair<char32_t, int>{Shift, 1}, {Accents, 1}, {Space, 3}, {Erase, 1}, {Cancel, 2}, {Accept, 2}}) {
        out.push_back({x, y, k.second * step - kGap, k.first});
        x += k.second * step;
    }
    return out;
}

std::string Keyboard::label(char32_t c) const {
    switch (c) {
        case Shift: return "Shift";
        case Accents: return accents_ ? "abc" : "\u0105\u00E4\u00E9";
        case Space: return polish_ ? "Spacja" : "Space";
        case Erase: return "\u2190";
        case Cancel: return polish_ ? "Anuluj" : "Cancel";
        case Accept: return "OK";
        default: return encode({shift_ ? upper(c) : c});
    }
}

void Keyboard::start(const playlink::TextRequest& r) {
    title_ = r.title;
    text_ = decode(r.initial);
    most_ = r.maxLength > 0 ? (size_t)r.maxLength : 60;
    address_ = r.address;
    accents_ = done_ = false;
    shift_ = !address_ && text_.empty();
    open_ = true;
    at_ = address_ ? 4 : 14;
}

void Keyboard::close(bool ok) { open_ = false; done_ = true; ok_ = ok; }

bool Keyboard::take(std::string& text, bool& ok) {
    if (!done_) return false;
    done_ = false;
    ok = ok_;
    text = ok ? encode(text_) : "";
    return true;
}

void Keyboard::type(const std::string& utf8) {
    for (char32_t c : decode(utf8)) if (c >= 32 && text_.size() < most_ && (!address_ || (c >= '0' && c <= '9') || c == '.')) text_ += c;
}

void Keyboard::erase() { if (!text_.empty()) text_.pop_back(); }

void Keyboard::press(char32_t c) {
    switch (c) {
        case Shift: shift_ = !shift_; return;
        case Accents: accents_ = !accents_; return;
        case Space: type(" "); shift_ = true; return;
        case Erase: erase(); return;
        case Cancel: close(false); return;
        case Accept: close(true); return;
        default: type(label(c)); shift_ = false;
    }
}

void Keyboard::touch(float x, float y) {
    const auto all = keys();
    for (size_t i = 0; i < all.size(); ++i) {
        const Key& k = all[i];
        if (x < k.x - kGap / 2 || x > k.x + k.w + kGap / 2 || y < k.y - kGap / 2 || y > k.y + kKey + kGap / 2) continue;
        at_ = i;
        return press(k.c);
    }
}

void Keyboard::button(Button b) {
    const auto all = keys();
    const Key from = all[std::min(at_, all.size() - 1)];
    auto go = [&](int dx, int dy) {                 // the nearest key in that direction
        float best = 1e9f;
        for (size_t i = 0; i < all.size(); ++i) {
            const float x = all[i].x + all[i].w / 2 - from.x - from.w / 2, y = all[i].y - from.y;
            if (dx ? y != 0 || x * dx <= 0 : y * dy <= 0) continue;
            const float far = dx ? std::fabs(x) : std::fabs(y) * 100 + std::fabs(x);
            if (far < best) { best = far; at_ = i; }
        }
    };
    switch (b) {
        case Button::Left: return go(-1, 0);
        case Button::Right: return go(1, 0);
        case Button::Up: return go(0, -1);
        case Button::Down: return go(0, 1);
        case Button::Accept: return press(from.c);
        case Button::Back: return close(false);
        case Button::Extra: return erase();
        case Button::View: if (!address_) shift_ = !shift_; return;
        case Button::LeftShoulder: case Button::RightShoulder: if (!address_) accents_ = !accents_; return;
        case Button::Menu: return close(true);
        default: return;
    }
}

void Keyboard::draw() {
    if (!open_) return;
    letters_.box(0, 0, width_, 720, 0xE0181410);
    const float field = std::min(width_ - 80, 900.f), left = (width_ - field) / 2;
    letters_.draw(title_, (width_ - letters_.width(title_, 34)) / 2, 130, 34, 0xFFFFFFFF);
    letters_.box(left, 170, field, 76, 0xFFFFFFFF);
    std::u32string shown = text_;                   // the end of a long text
    while (!shown.empty() && letters_.width(encode(shown), 44) > field - 50) shown.erase(0, 1);
    const std::string s = encode(shown);
    letters_.draw(s, left + 20, 223, 44, 0xFF201810);
    letters_.box(left + 22 + letters_.width(s, 44), 182, 3, 52, 0xFFD08020);
    const auto all = keys();
    for (size_t i = 0; i < all.size(); ++i) {
        const Key& k = all[i];
        const bool chosen = i == std::min(at_, all.size() - 1), on = (k.c == Shift && shift_) || (k.c == Accents && accents_);
        if (chosen) letters_.box(k.x - 4, k.y - 4, k.w + 8, kKey + 8, 0xFFFFFFFF);
        letters_.box(k.x, k.y, k.w, kKey, k.c == Accept ? 0xFF4C9A3Cu : k.c == Cancel ? 0xFF4848B8u : on ? 0xFFB87830u : k.c <= Accept ? 0xFF58483Cu : 0xFF786454u);
        const std::string t = label(k.c);
        const float size = k.c <= Accept && k.c != Erase ? 24.f : 32.f;
        letters_.draw(t, k.x + (k.w - letters_.width(t, size)) / 2, k.y + kKey / 2 + size * 0.32f, size, 0xFFFFFFFF);
    }
    const std::string line = std::string(polish_ ? "A wybierz   B anuluj   X usu\u0144" : "A choose   B cancel   X erase") +
                             (address_ ? "" : polish_ ? "   Y shift   L1 inne litery" : "   Y shift   L1 more letters") + "   MENU = OK";
    letters_.draw(line, (width_ - letters_.width(line, 22)) / 2, 672, 22, 0xFFC8C0B8);
}
