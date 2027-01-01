// Tables and helpers shared by the original screens and the plain ones.
#pragma once
#include "text.hpp"
#include "ui.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace kip {

// On a device with two screens the answering area fills the whole lower one, which is 1440 units of the canvas wide.
constexpr float kDualX = 1440 / 1920.f, kDualY = 1080 / (1080 - rules::kTopBar);

inline Colour mix(Colour a, Colour b, float t) {
    return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t};
}

constexpr float kPrismDepth = 458;       // from the axis of the matching prism to its side in front, units on the screen

struct Character { const char *id, *picture, *node; };
inline const Character kCharacters[] = {
#ifdef KIP_DECADES
    {"COUNTRY", "country", "Country"}, {"HIP_HOP", "hiphop", "HipHop"}, {"FASHION", "fashion", "Fashion"}, {"ROCKER", "rocker", "Rocker"},
    {"ELECTRO", "electro", "Electro"}, {"FUTURE", "internet", "Internet"}, {"POPCORN", "popcorn", "Popcorn"}, {"GAMER", "gamer", "Gamer"}};
#else
    {"MOUNTAINEER", "mountaineer", "Mountaineer"}, {"HOTDOGMAN", "hotdog", "Hotdogman"}, {"SPACEMAN", "spaceman", "Spaceman"},
    {"MAGICIAN", "wizard", "Wizard"}, {"COWGIRL", "cowgirl", "CowGirl"}, {"GOFF", "princess", "GothPrincess"},
    {"SCIENTIST", "scientist", "Scientist"}, {"LOVER", "skulllady", "Lover"}};
#endif

struct LanguageName { const char *code, *name; };
inline const LanguageName kLanguages[] = {
    {"pl", "Polski"}, {"en", "English"}, {"en-us", "English (US)"}, {"cs", "Čeština"}, {"da", "Dansk"}, {"de", "Deutsch"},
    {"el", "Ελληνικά"}, {"es", "Español"}, {"es-mx", "Español (México)"}, {"fi", "Suomi"}, {"fr", "Français"},
    {"fr-ca", "Français (Canada)"}, {"hu", "Magyar"}, {"it", "Italiano"}, {"nl", "Nederlands"}, {"no", "Norsk"},
    {"pt", "Português"}, {"pt-br", "Português (Brasil)"}, {"ru", "Русский"}, {"sv", "Svenska"}, {"tr", "Türkçe"}};

inline const char* powerSuffix(int type) {
    switch (type) {
    case kBet: return "Bet";
    case kFreeze: return "Freeze";
    case kBomb: return "Bomb";
    case kConceal: return "Conceal";
    case kPaint: return "Paint";
    case kFlashpoints: return "Flashpoints";
#ifdef KIP_DECADES
    case kLockdown: return "Hotspot";
    case kZip: return "Zip";
    case kBug: return "Simon";
    case kBeatBox: return "BeatBox";
    case kFiftyFifty: return "FiftyFifty";
    case kLetterScatter: return "LetterScatter";
    case kDisco: return "DiscoInferno";
    case kDoubleTrouble: return "DoubleTrouble";
#endif
    case kPaintFreeze: return "PaintFreeze";
    case kFreezeBomb: return "FreezeBomb";
    case kPaintConceal: return "PaintConceal";
    }
    return "";
}

inline bool parseAddress(const std::string& s, uint32_t& ip) {
    unsigned a, b, c, d;
    char rest;
    if (sscanf(s.c_str(), "%3u.%3u.%3u.%3u%c", &a, &b, &c, &d, &rest) != 4 || a > 255 || b > 255 || c > 255 || d > 255 || a == 0) return false;
    ip = a << 24 | b << 16 | c << 8 | d;
    return true;
}

inline std::string withHoles(const std::string& text, const std::vector<int>& holes) {
    if (holes.empty()) return text;
    std::u16string u = toUtf16(text);
    int visible = 0;
    for (auto& ch : u) {
        if (isWhitespace(ch)) continue;
        if (std::find(holes.begin(), holes.end(), visible++) != holes.end()) ch = kEatenChar;
    }
    return toUtf8(u);
}

inline std::string number(float v) {
    char b[32];
    if (std::fabs(v - std::round(v)) < 1e-3f) snprintf(b, sizeof b, "%.0f", v); else snprintf(b, sizeof b, "%.4g", v);
    return b;
}

} // namespace kip
