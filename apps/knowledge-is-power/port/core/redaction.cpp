#include "redaction.hpp"
#include "text.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace kip {

UnityRandom::UnityRandom(int seed) {
    s_[0] = (unsigned)seed;
    for (int i = 1; i < 4; ++i) s_[i] = s_[i - 1] * 1812433253u + 1;
}
unsigned UnityRandom::next() {
    unsigned t = s_[0] ^ s_[0] << 11;
    s_[0] = s_[1]; s_[1] = s_[2]; s_[2] = s_[3];
    return s_[3] = s_[3] ^ s_[3] >> 19 ^ t ^ t >> 8;
}
int UnityRandom::range(int min, int max) { return max > min ? min + (int)(next() % (unsigned)(max - min)) : min; }

static bool isDigit(char16_t c) { return c >= '0' && c <= '9'; }
static bool isLetterOrDigit(char16_t c) {
    if (c < 0x80) return isDigit(c) || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
    if (c < 0xC0) return c == 0xAA || c == 0xB5 || c == 0xBA;
    return c != 0xD7 && c != 0xF7 && !(c >= 0x2000 && c < 0x2C00) && !(c >= 0x3000 && c < 0x3005) && !(c >= 0xD800 && c < 0xF900);
}

static bool isVowel(char16_t c) {
    static const std::u16string vowels =
        u"AEIOUaeiouÀÁÂÃÄÅÈÉÊËÌÍÎÏÒÓÔÕÖØÙÚÛÜŒÆàáâãäåèéêëìíîïòóôõöøùúûüœæ"
        u"АЭУОЫЯЕЁЮИаэуоъяеёюи"
        u"αεηιουωΑΕΗΙΟΥΩάέήίόύώΆΈΉΊΌΎΏϊϋΪΫΰΐϔϓ";
    return vowels.find(c) != std::u16string::npos;
}

struct Candidate { int index, priority; };

template <class T> static void shuffle(std::vector<T>& v, UnityRandom& rng) {
    for (int i = (int)v.size() - 1; i >= 0; --i) std::swap(v[rng.range(0, i + 1)], v[i]);
}

static std::vector<int> pick(std::vector<Candidate>& c, int count, UnityRandom& rng) {
    shuffle(c, rng);
    std::stable_sort(c.begin(), c.end(), [](const Candidate& a, const Candidate& b) { return a.priority < b.priority; });
    std::vector<int> out;
    for (int i = 0; i < count && i < (int)c.size(); ++i) out.push_back(c[i].index);
    return out;
}

static int countForWord(int length, int plays) {
    if (plays == 0) return 0;
    if (length < 4) return std::max(0, plays - 1);
    return length > 8 ? plays + 2 : length > 5 ? plays + 1 : plays;
}

static std::vector<int> differences(const std::u16string& a, const std::u16string& b) {
    std::vector<int> out;
    for (size_t i = 0; i < a.size() && i < b.size(); ++i) if (a[i] != b[i]) out.push_back((int)i);
    return out;
}

static std::vector<std::u16string> split(const std::u16string& s) {
    std::vector<std::u16string> out(1);
    for (char16_t c : s) { if (c == ' ') out.emplace_back(); else out.back() += c; }
    return out;
}

// A wrong answer that could end up looking like the right one keeps one telling character.
static int protectedInWords(const std::u16string& answer, const std::u16string& right, int plays, UnityRandom& rng) {
    if (answer.size() != right.size()) return -1;
    auto a = split(answer), b = split(right);
    if (a.size() != b.size()) return -1;
    int removed = 0;
    for (size_t i = 0; i < a.size(); ++i) {
        if (a[i].size() != b[i].size() || (!a[i].empty() && a[i][0] != b[i][0])) return -1;
        removed += countForWord((int)a[i].size(), plays);
    }
    auto diff = differences(answer, right);
    return diff.empty() || (int)diff.size() > removed ? -1 : diff[rng.range(0, (int)diff.size())];
}

// The original reads positions in the full text as if they skipped whitespace, so in later words
// of an answer the holes sit further right than intended. Kept, because players see the same holes.
static std::vector<int> asVisibleIndices(const std::u16string& s, std::vector<int> at) {
    int visible = (int)std::count_if(s.begin(), s.end(), [](char16_t c) { return !isWhitespace(c); });
    at.erase(std::remove_if(at.begin(), at.end(), [&](int i) { return i >= visible; }), at.end());
    std::sort(at.begin(), at.end());
    return at;
}

static bool isNumeric(const std::string& s) {
    if (s.empty()) return false;
    char* end;
    std::strtof(s.c_str(), &end);
    while (*end == ' ') ++end;
    return *end == 0 && s.find_first_of("xXnNpP") == std::string::npos;
}

std::vector<std::vector<int>> redactAnswers(const std::vector<std::string>& answers, int correct, int plays) {
    int n = (int)answers.size(), length = 0;
    std::vector<std::vector<int>> out(n);
    if (plays <= 0 || n == 0) return out;
    std::vector<std::u16string> text;
    for (auto& a : answers) { text.push_back(toUtf16(a)); length += (int)text.back().size(); }
    UnityRandom rng(length * plays);
    const std::u16string right = correct >= 0 && correct < n ? text[correct] : std::u16string();

    if (std::all_of(answers.begin(), answers.end(), isNumeric)) {
        float share = (plays + 1) * 0.1f;
        std::vector<int> counts, order;
        int given = 0;
        for (int i = 0; i < n; ++i) {
            counts.push_back((int)std::floor(share * text[i].size()));
            given += counts.back();
            order.push_back(i);
        }
        int extra = (int)std::nearbyint(share * length) - given;
        shuffle(order, rng);
        for (int i = 0; i < extra; ++i) ++counts[order[i % n]];
        for (int i = 0; i < n; ++i) {
            if (counts[i] < 1) continue;
            int keep = -1;
            if (i != correct && text[i].size() == right.size()) {
                auto diff = differences(text[i], right);
                if (!diff.empty() && counts[i] >= (int)diff.size()) keep = diff[rng.range(0, (int)diff.size())];
            }
            std::vector<Candidate> c;
            for (int k = 0; k < (int)text[i].size(); ++k) if (k != keep && isDigit(text[i][k])) c.push_back({k, 1});
            out[i] = asVisibleIndices(text[i], pick(c, counts[i], rng));
        }
        return out;
    }

    for (int i = 0; i < n; ++i) {
        const auto& s = text[i];
        int keep = i != correct ? protectedInWords(s, right, plays, rng) : -1;
        for (int first = 0; first < (int)s.size();) {
            if (isWhitespace(s[first])) { ++first; continue; }
            int last = first;
            while (last + 1 < (int)s.size() && !isWhitespace(s[last + 1])) ++last;
            int count = countForWord(last - first + 1, plays);
            if (count > 0) {
                std::vector<Candidate> c;     // the first letter always stays, the last one goes last
                for (int k = first + 1; k <= last; ++k)
                    if (k != keep && isLetterOrDigit(s[k])) c.push_back({k, k == last ? 99 : isVowel(s[k]) ? 1 : 2});
                for (int k : asVisibleIndices(s, pick(c, count, rng))) out[i].push_back(k);
            }
            first = last + 1;
        }
    }
    return out;
}

} // namespace kip
