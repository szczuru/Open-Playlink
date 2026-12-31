#include "patterns.hpp"
#include "../../../knowledge-is-power/port/core/text.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace wordhunters {

// --- words ------------------------------------------------------------------

std::string Dictionary::list(const std::string& ending) const {
    std::vector<uint8_t> b;
    if (name_.empty() || !playlink::readFile(folder_ + "words/" + name_ + "." + ending, b)) return "";
    return std::string(b.begin(), b.end());
}

void Dictionary::language(const std::string& l) {
    if (l == name_) return;
    name_ = l;
    all_ = list("all");
}

bool Dictionary::has(const Word& word) const {
    std::string w = utf8(word);
    while (!w.empty() && (w.back() == ' ' || w.back() == '-')) w.pop_back();
    if (w.empty() || all_.empty()) return false;
    size_t a = 0, b = all_.size() - 1;                      // a line begins after a, and the last one ends at b
    while (a < b) {
        size_t m = all_.rfind('\n', (a + b) / 2);
        if (m == std::string::npos || m < a) m = a;
        const size_t end = all_.find('\n', m + 1);
        if (end == std::string::npos) return false;
        const int c = all_.compare(m + 1, end - m - 1, w);
        if (!c) return true;
        if (c < 0) a = end; else b = m;
    }
    return false;
}

Word chooseLetters(Kit& kit, int n, int language, const Word& without) {
    static const char* const tables[9][2] = {
        {"eeeeeeeeeeeeaaaaaaaaaiiiiiiiiioooooooouuuu", "nnnnnnrrrrrrttttttllllssssddddgggbbccmmppffhhvvwwyykjxqz"}, {}, 
        {"eeeeeeeeeeeeeeeaaaaaaaaaiiiiiiiiioooooouuuuuu", "nnnnnnrrrrrrssssssttttttllllldddmmmggbbccppffhhvvjqkwxyz"},
        {"eeeeeeeeeeeeeeeiiiiiiuuuuuuaaaaaoooäöü", "nnnnnnnnnsssssssrrrrrrttttttddddhhhhggglllmmmmbbwzccffkkpjvxqy"},
        {"oooooooooooooooaaaaaaaaaaaaaaiiiiiiiiiiiiieeeeeeeeeeeuuuuu", "ccccccrrrrrrssssssttttttlllllmmmmmnnnnnbbbdddfffpppvvvgghhzzq"},
        {"aaaaaaaaaaaaeeeeeeeeeeeeoooooooooiiiiiiuuuuu", "ssssssnnnnnrrrrrllllttttdddddggccccbbmmpphhfvyjñxy"}, {}, {}, {}};
    const int l = language == 8 ? 5 : language >= 2 && language <= 5 ? language : 0;
    Word out;
    const int vowels = kit.chance(3 * n / 7, std::max(3 * n / 7, 5 * n / 7 - 1));
    Word table[2] = {letters(kip::toUpper(tables[l][0])), letters(kip::toUpper(tables[l][1]))};
    for (int i = 0; i < n; ++i) {
        const Word& t = table[i < vowels ? 0 : 1];
        char32_t c = U'E';
        for (int k = 0; k < 40; ++k) { c = t[(size_t)kit.chance(0, (int)t.size() - 1)]; if (without.find(c) == Word::npos) break; }
        out += c;
    }
    for (size_t i = out.size(); i > 1; --i) std::swap(out[i - 1], out[(size_t)kit.chance(0, (int)i - 1)]);
    return out;
}

// --- parts ------------------------------------------------------------------

Push::Push(Kit& k, int id, int rank, bool quick) : kit(k), id_(id), rank_(rank), quick_(quick) {}

void Push::begin(bool shown) { active(false); begun_ = true; active(shown); }

void Push::active(bool on) {
    if (on == (node != nullptr) || (on && !begun_)) return;
    if (!on) { kit.remove(*node); node = nullptr; return; }
    Node& parent = kit.of(id_);
    const Json& s = parent.script("GenericButtonPattern");
    const auto& p = s["buttonPos"].items();
    node = &kit.spawn(parent, Kit::number(s["buttonPrefab"]), p.empty() ? 0 : p[0].asFloat(), p.size() < 2 ? 0 : p[1].asFloat(), s["buttonScale"].asFloat(1));
    Hands& h = kit.on(*node);
    h.press = [this] { Node* n = node; kit.feedback(*n, Pressed); if (const Call f = pressed) f(); };
    h.release = [this] { if (const Call f = released) f(); };
    h.rank = rank_;
    h.quick = quick_;
    kit.feedback(*node, Appear);
}

void Timer::show() { kit.of(28).say(std::to_string((int)std::ceil(left()))); }
void Timer::begin(double seconds) { left_ = seconds; begun_ = true; paused_ = false; kit.of(27).show(true); kit.style(kit.of(27), Normal); show(); }
void Timer::end() { begun_ = false; left_ = 0; kit.of(27).show(false); }
void Timer::sync(double t) { if (begun_ && !paused_ && left_ > 0 && std::fabs(t - left_) > 0.5) { left_ = t; show(); } }
void Timer::pause(bool on) { paused_ = on; kit.style(kit.of(27), on ? Greyed : Normal); }
void Timer::tick(float dt) { if (!begun_ || paused_) return; left_ -= dt; show(); }

void Score::begin(int v) { value_ = v; kit.of(id_ + 1).show(true); kit.of(id_ + 2).say(std::to_string(v)); }
void Score::set(int v) { value_ = v; kit.of(id_ + 1).show(true); kit.of(id_ + 2).say(std::to_string(v)); kit.feedback(kit.of(id_), Scored); }

void Rack::back(int tile, Vec from) {
    leave(tile);
    size_t best = 0;
    float least = 1e9f;
    for (size_t i = 0; i < places.size(); ++i) { const float d = std::hypot(places[i].x - from.x, places[i].y - from.y); if (d < least) { least = d; best = i; } }
    if (places.empty()) return;
    if (tiles[best] >= 0) {
        int left = (int)best, right = (int)best;
        while (left >= 0 && tiles[(size_t)left] >= 0) --left;
        while (right < (int)tiles.size() && tiles[(size_t)right] >= 0) ++right;
        const bool toRight = right < (int)tiles.size() && (left < 0 || right - (int)best <= (int)best - left);
        if (toRight) for (int i = right; i > (int)best; --i) tiles[(size_t)i] = tiles[(size_t)i - 1];
        else if (left >= 0) for (int i = left; i < (int)best; ++i) tiles[(size_t)i] = tiles[(size_t)i + 1];
    }
    tiles[best] = tile;
}

void glide(Node& n, Vec to, float dt) {
    const float dx = to.x - n.at[0], dy = to.y - n.at[1];
    const float k = std::hypot(dx, dy) > 10 ? std::min(1.f, dt * 12) : 1;
    Kit::at(n, n.at[0] + dx * k, n.at[1] + dy * k);
}

// --- letters into spaces ----------------------------------------------------

Anagram::Anagram(Kit& k, int id) : Pattern(k, id, "AnagramPattern"), done_(k, 42, 1, true), hasDone_(ref("Done") != 0) {}

void Anagram::row(const Word& w, int prefab, float y, bool letter) {
    const float d = f("spacing");
    for (size_t i = 0; i < w.size(); ++i) {
        Node& n = kit.spawn(node, w[i] == U' ' && letter ? ref("prefabEntrySpace") : prefab, ((float)i - (float)(w.size() - 1) / 2) * d + f("offsetX"), y);
        Kit::write(n, w[i]);
        if (letter) { tiles.push_back({&n, w[i]}); rack_.places.push_back({n.at[0], n.at[1]}); rack_.tiles.push_back((int)tiles.size() - 1); }
        else spaces.push_back({&n, w[i]});
        kit.feedback(n, Appear);
    }
}

void Anagram::begin(const Word& w, int most, int least, const Word& template_) {
    end();
    most_ = most;
    least_ = least;
    entered = sparse = frozen_ = false;
    taps = begun = true;
    row(template_, ref("prefabEntrySpace"), f("spacesY"), false);       // below the letters
    const float y = f("lettersY"), d = f("spacing");
    if (w.size() < 10) row(w, ref("prefabLetterKey"), y, true);
    else { row(w.substr(0, w.size() / 2), ref("prefabLetterKey"), y + d / 2, true); row(w.substr(w.size() / 2), ref("prefabLetterKey"), y - d / 2, true); }
    for (size_t i = 0; i < spaces.size(); ++i) {
        const char32_t wants = spaces[i].wants;
        kit.on(*spaces[i].node).takes = [this, wants, i](Node& n) {
            if (spaces[i].tile < 0 && std::count_if(spaces.begin(), spaces.end(), [](const Space& s) { return s.tile >= 0; }) >= most_) return false;
            if (wants == U'_' || wants == U'?' || wants == U' ') return true;
            for (auto& t : tiles) if (t.node == &n) return t.letter == wants;
            return false;
        };
    }
    for (size_t i = 0; i < tiles.size(); ++i) hands((int)i);
    if (hasDone_) {
        done_.begin(false);
        done_.pressed = [this] { if (!complete() || entered) return; entered = true; done_.end(); kit.feedback(node, Complete); };
    }
    kit.feedback(node, Appear);
}

int Anagram::spaceOf(const Node* n) const { for (size_t i = 0; i < spaces.size(); ++i) if (spaces[i].node == n && n) return (int)i; return -1; }

void Anagram::take(int t) {
    if (tiles[(size_t)t].space < 0) { rack_.leave(t); return; }
    spaces[(size_t)tiles[(size_t)t].space].tile = -1;
    tiles[(size_t)t].space = -1;
}

bool Anagram::put(int t, int to) {
    Space& s = spaces[(size_t)to];
    if (s.tile >= 0 && tiles[(size_t)s.tile].fixed) return false;
    take(t);
    if (s.tile >= 0) { Tile& old = tiles[(size_t)s.tile]; old.space = -1; rack_.back(s.tile, {old.node->at[0], old.node->at[1]}); }
    s.tile = t;
    tiles[(size_t)t].space = to;
    Kit::at(*tiles[(size_t)t].node, s.node->at[0], s.node->at[1]);
    return true;
}

void Anagram::hands(int i) {
    Node* n = tiles[(size_t)i].node;
    Hands& h = kit.on(*n);
    h.rank = 2;
    h.lift = [this, i] {
        const int s = tiles[(size_t)i].space;
        kit.feedback(*tiles[(size_t)i].node, Emptied);
        if (s >= 0) kit.feedback(*spaces[(size_t)s].node, Emptied);
        take(i);
    };
    h.drop = [this, i](Node* target) {
        const int s = spaceOf(target);
        if (s >= 0 && put(i, s)) return true;
        Node& me = *tiles[(size_t)i].node;
        rack_.back(i, {me.at[0], me.at[1]});
        return false;
    };
    h.press = [this, i] {                                   // a tap: into the first space that is free and takes it
        if (!taps || entered || tiles[(size_t)i].space >= 0) return;
        for (size_t s = 0; s < spaces.size(); ++s) {
            const Hands to = kit.on(*spaces[s].node);
            if (spaces[s].tile >= 0 || !to.takes || !to.takes(*tiles[(size_t)i].node)) continue;
            Node &me = *tiles[(size_t)i].node, &there = *spaces[s].node;
            if (put(i, (int)s)) { kit.feedback(there, Filled); kit.feedback(me, Filled); }
            return;
        }
    };
    if (taps) h.put = [this, i] {                           // the button of a console does both ways
        if (!taps) { Hands& me = kit.on(*tiles[(size_t)i].node); me.put = nullptr; kit.push(true); return; }
        if (entered) return;
        const Vec from{tiles[(size_t)i].node->at[0], tiles[(size_t)i].node->at[1]};
        if (tiles[(size_t)i].space < 0) {
            const Call tap = kit.on(*tiles[(size_t)i].node).press;
            tap();
            if (tiles[(size_t)i].space < 0) return;
            std::vector<Node*> rest;
            for (auto& t : tiles) if (!t.fixed && t.space < 0) rest.push_back(t.node);
            kit.choose(from, rest);
            return;
        }
        Node& me = *tiles[(size_t)i].node;
        take(i);
        rack_.back(i, {me.at[0], -1e4f});
        kit.feedback(me, Emptied);
    };
}

void Anagram::place(int s, char32_t letter) {
    if (s < 0 || s >= (int)spaces.size() || spaces[(size_t)s].tile >= 0) return;
    Node& n = kit.spawn(node, ref("prefabEntryPreFilledSpace"), spaces[(size_t)s].node->at[0], spaces[(size_t)s].node->at[1]);
    Kit::write(n, letter);
    tiles.push_back({&n, letter, s, true});
    spaces[(size_t)s].tile = (int)tiles.size() - 1;
    kit.feedback(*spaces[(size_t)s].node, Filled);
    kit.feedback(n, Appear);
}

void Anagram::only(Word needed) {
    for (auto& t : tiles) if (!t.fixed && t.space < 0 && needed.find(t.letter) == Word::npos) { kit.off(*t.node); kit.feedback(*t.node, Unused); }
}

Word Anagram::entry() const {
    Word w;
    for (auto& s : spaces) w += s.tile < 0 ? U' ' : tiles[(size_t)s.tile].letter;
    return w;
}

Word Anagram::word() const {
    const Word w = entry();
    const size_t a = w.find_first_not_of(U' ');
    return a == Word::npos ? Word() : w.substr(a, w.find_last_not_of(U' ') - a + 1);
}

bool Anagram::complete() const {
    const Word w = word();
    int n = 0;
    for (char32_t c : w) n += c != U' ';
    return (sparse || n == (int)w.size()) && n >= least_ && n <= most_ && n > 0;
}

void Anagram::tick(float dt) {
    if (!begun) return;
    if (hasDone_ && !frozen_) done_.active(complete() && !entered);
    if (frozen_) return;
    for (size_t i = 0; i < rack_.tiles.size(); ++i)
        if (const int t = rack_.tiles[i]; t >= 0 && !kit.held(*tiles[(size_t)t].node)) glide(*tiles[(size_t)t].node, rack_.places[i], dt);
}

void Anagram::finished(bool timedOut) {
    frozen_ = true;
    for (auto& t : tiles) kit.off(*t.node);
    for (auto& s : spaces) kit.off(*s.node);
    if (!timedOut) for (auto& t : tiles) if (t.space >= 0) kit.feedback(*t.node, Complete);
    for (auto& t : tiles) if (t.space < 0) kit.feedback(*t.node, Unused);
    done_.end();
}

void Anagram::end() {
    for (auto& t : tiles) kit.remove(*t.node);
    for (auto& s : spaces) kit.remove(*s.node);
    tiles.clear();
    spaces.clear();
    rack_ = {};
    done_.end();
    begun = false;
}

// --- a row in order ---------------------------------------------------------

Row::Row(Kit& k, int id) : Pattern(k, id, "PureAnagramPattern"), done_(k, 42, 1, true), hasDone_(ref("Done") != 0) {}

void Row::begin(const Word& w, bool removes) {
    end();
    removes_ = removes;
    entered = frozen_ = solving_ = false;
    begun = true;
    time_ = 0;
    row_.resize(w.size());
    for (size_t i = 0; i < w.size(); ++i) {
        Node& n = kit.spawn(node, ref("prefabLetterKey"), slot(i), f("lettersY"));
        row_[i] = {&n, w[i], slot(i)};
        Kit::write(n, w[i]);
        Node* me = &n;
        Hands& h = kit.on(n);
        h.rank = 2;
        h.lift = [] {};
        h.move = [this, me] { if (!frozen_) sort(*me); };
        h.drop = [this, me](Node*) {
            if (const int i = at(me); i >= 0) { Kit::at(*me, row_[(size_t)i].to, f("lettersY")); kit.feedback(*me, Filled); }
            return false;
        };
        h.nudge = [this, me](int dx, int) {
            const int i = at(me), j = i + dx;
            if (!dx || i < 0 || j < 0 || j >= (int)row_.size()) return;
            std::swap(row_[(size_t)i], row_[(size_t)j]);
            settle(true);
            Kit::at(*me, row_[(size_t)j].to, f("lettersY"));
        };
        if (removes) {
            h.press = [this, me] {
                const int i = at(me);
                if (i < 0 || frozen_) return;
                const char32_t c = row_[(size_t)i].letter;
                row_.erase(row_.begin() + i);
                kit.feedback(node, Pressed);
                kit.feedback(*me, Pressed);
                kit.remove(*me);
                if (s["RemoveGapsInWordAsLettersAreRemoved"].asInt()) settle(false);
                if (removed) removed(c, entry());
            };
            h.put = h.press;
        }
        kit.feedback(n, Appear);
    }
    if (hasDone_) {
        done_.begin(false);
        done_.pressed = [this] { entered = true; done_.end(); kit.feedback(node, Complete); };
    }
}

void Row::settle(bool sound) {
    bool changed = false;
    for (size_t i = 0; i < row_.size(); ++i) { if (row_[i].to != slot(i)) changed = true; row_[i].to = slot(i); }
    if (changed && sound) kit.feedback(node, Click);
}

void Row::sort(Node& me) {
    // The one that moves counts half a place further than it is.
    const float half = f("spacing") / 2;
    auto where = [&](const Letter& l, const Letter& other) {
        if (l.node != &me) return l.to;
        return l.node->at[0] <= other.to ? l.node->at[0] + half : l.node->at[0] - half;
    };
    const Word before = entry();
    const int was = at(&me);
    if (was < 0) return;
    const Letter mine = row_[(size_t)was];
    row_.erase(row_.begin() + was);
    size_t to = 0;
    while (to < row_.size() && where(mine, row_[to]) > row_[to].to) ++to;
    row_.insert(row_.begin() + (long)to, mine);
    if ((int)to != was) settle(true);
}

Word Row::entry() const { Word w; for (auto& l : row_) w += l.letter; return w; }

void Row::tick(float dt) {
    if (!begun) return;
    time_ += dt;
    if (hasDone_ && !frozen_ && !entered && time_ > 0.5f) done_.active(true);
    for (auto& l : row_) {
        if (kit.held(*l.node) || l.node == moving_) continue;
        const float d = l.to - l.node->at[0];               // 0.3 of the way in every picture of the original
        l.node->at[0] = std::fabs(d) < 1 ? l.to : l.node->at[0] + d * (1 - std::pow(0.7f, dt * 60));
    }
    if (!solving_ || (wait_ -= dt) > 0) return;
    const float y = f("lettersY");
    if (!moving_) {
        // The next letter that is not where it belongs.
        size_t i = 0;
        while (i < row_.size() && i < solution_.size() && row_[i].letter == solution_[i]) ++i;
        size_t j = i;
        while (j < row_.size() && i < solution_.size() && row_[j].letter != solution_[i]) ++j;
        if (i >= row_.size() || j >= row_.size() || i >= solution_.size()) { solving_ = false; return; }
        moving_ = row_[j].node;
        from_ = row_[j].to;
        to_ = slot(i) - 1;
        part_ = 0;
        up_ = -up_;
        kit.front(*moving_);
    }
    part_ = std::min(1.f, part_ + std::min(800 / std::max(1.f, std::fabs(to_ - from_)), 2.f) * dt);
    const float t = ease(part_);
    Kit::at(*moving_, from_ + (to_ - from_) * t, y + up_ * std::sin(t * 3.14159265f));
    sort(*moving_);
    if (part_ >= 1) {
        if (const int i = at(moving_); i >= 0) Kit::at(*moving_, row_[(size_t)i].to, y);
        kit.feedback(*moving_, Filled);
        moving_ = nullptr;
    }
}

void Row::solve(const Word& solution, float up, float delay) { solution_ = solution; up_ = up; wait_ = delay; solving_ = true; moving_ = nullptr; }

void Row::finished(bool timedOut) {
    frozen_ = true;
    for (auto& l : row_) { kit.off(*l.node); if (!timedOut) kit.feedback(*l.node, Complete); }
    done_.end();
}

void Row::end() {
    for (auto& l : row_) kit.remove(*l.node);
    row_.clear();
    done_.end();
    moving_ = nullptr;
    begun = solving_ = false;
}

// --- vowels -----------------------------------------------------------------

Vowels::Vowels(Kit& k) : Pattern(k, 76, "DisemvoweledAnagramPattern"), done_(k, 42, 1, true) {}

void Vowels::begin(const Word& consonants, const Word& vowels) {
    end();
    begun = true;
    entered = frozen_ = false;
    const float d = f("spacing");
    for (size_t i = 0; i < consonants.size() + vowels.size(); ++i) {
        const bool vowel = i >= consonants.size();
        const size_t k = vowel ? i - consonants.size() : i, count = vowel ? vowels.size() : consonants.size();
        const Vec at{((float)k - (float)(count - 1) / 2) * d, vowel ? f("extraLettersY") : f("lettersY")};
        const char32_t c = vowel ? vowels[k] : consonants[k];
        Node& n = kit.spawn(node, vowel ? ref("prefabVowelKey") : ref("prefabConsonantKey"), at.x, at.y);
        Kit::write(n, c);
        const int t = (int)tiles_.size();
        tiles_.push_back({&n, c, -1, !vowel});
        if (vowel) {
            rack_.places.push_back(at);
            rack_.tiles.push_back(t);
            Hands& h = kit.on(n);
            h.rank = 2;
            h.lift = [] {};
            h.move = [this, t] { if (!frozen_) moved(t); };
            h.drop = [this, t](Node*) {
                Node& me = *tiles_[(size_t)t].node;
                if (std::find(word_.begin(), word_.end(), t) != word_.end()) kit.feedback(me, Filled);
                else rack_.back(t, {me.at[0], me.at[1]});
                return false;
            };
            h.nudge = [this, t](int dx, int dy) { if (!frozen_) shove(t, dx, dy); };
        } else word_.push_back(t);
        kit.feedback(n, Appear);
    }
    done_.begin(true);
    done_.pressed = [this] { entered = true; done_.end(); kit.feedback(node, Complete); };
}

void Vowels::moved(int t) {
    Node& me = *tiles_[(size_t)t].node;
    const std::vector<int> before = word_;
    const auto i = std::find(word_.begin(), word_.end(), t);
    const bool in = i != word_.end();
    if (me.at[1] >= (f("lettersY") + f("extraLettersY")) / 2) {
        if (!in && (int)word_.size() >= s["MaxLettersInSolution"].asInt(9)) return;
        if (in) word_.erase(i); else rack_.leave(t);
        const float half = f("spacing") / 2;
        // Where the others are now: with a gap at its old place.
        std::vector<int> order = word_;
        size_t to = 0;
        for (; to < order.size(); ++to) {
            const float x = in ? slot(to + (std::find(before.begin(), before.end(), order[to]) - before.begin() > std::find(before.begin(), before.end(), t) - before.begin() ? 1 : 0) + 0) : slot(to);
            const float at = in ? ((float)(std::find(before.begin(), before.end(), order[to]) - before.begin()) - (float)(before.size() - 1) / 2) * f("spacing") : x;
            const float mine = me.at[0] <= at ? me.at[0] + half : me.at[0] - half;
            if (in ? mine <= at : me.at[0] <= at) break;
        }
        word_.insert(word_.begin() + (long)to, t);
    } else if (in) { word_.erase(i); rack_.back(t, {me.at[0], me.at[1]}); }
    if (word_ != before) kit.feedback(node, Click);
}

void Vowels::shove(int t, int dx, int dy) {
    Node& me = *tiles_[(size_t)t].node;
    auto i = std::find(word_.begin(), word_.end(), t);
    if (dy < 0 && i == word_.end() && (int)word_.size() < s["MaxLettersInSolution"].asInt(9)) {
        rack_.leave(t);
        size_t to = 0;
        while (to < word_.size() && slot(to) < me.at[0]) ++to;
        word_.insert(word_.begin() + (long)to, t);
        kit.feedback(node, Click);
    } else if (dy > 0 && i != word_.end()) {
        word_.erase(i);
        rack_.back(t, {me.at[0], f("extraLettersY")});
        kit.feedback(node, Click);
    } else if (dx && i != word_.end()) {
        const long at = i - word_.begin(), to = at + dx;
        if (to < 0 || to >= (long)word_.size()) return;
        std::swap(word_[(size_t)at], word_[(size_t)to]);
        kit.feedback(node, Click);
    }
    i = std::find(word_.begin(), word_.end(), t);
    if (i != word_.end()) Kit::at(me, slot((size_t)(i - word_.begin())), f("lettersY"));
    else if (const int p = rack_.of(t); p >= 0) Kit::at(me, rack_.places[(size_t)p].x, rack_.places[(size_t)p].y);
}

Word Vowels::entry() const { Word w; for (int t : word_) w += tiles_[(size_t)t].letter; return w; }

void Vowels::tick(float dt) {
    if (!begun || frozen_) return;
    for (size_t i = 0; i < word_.size(); ++i) {
        Node& n = *tiles_[(size_t)word_[i]].node;
        if (kit.held(n)) continue;
        const float d = slot(i) - n.at[0];
        Kit::at(n, std::fabs(d) < 1 ? slot(i) : n.at[0] + d * (1 - std::pow(0.7f, dt * 60)), f("lettersY"));
    }
    for (size_t i = 0; i < rack_.tiles.size(); ++i) if (const int t = rack_.tiles[i]; t >= 0 && !kit.held(*tiles_[(size_t)t].node)) glide(*tiles_[(size_t)t].node, rack_.places[i], dt);
}

void Vowels::finished(bool timedOut) {
    frozen_ = true;
    for (auto& t : tiles_) kit.off(*t.node);
    if (!timedOut) for (int t : word_) kit.feedback(*tiles_[(size_t)t].node, Complete);
    done_.end();
}

void Vowels::end() {
    for (auto& t : tiles_) kit.remove(*t.node);
    tiles_.clear();
    word_.clear();
    rack_ = {};
    done_.end();
    begun = false;
}

// --- letters on a belt ------------------------------------------------------

Sushi::Sushi(Kit& k) : Pattern(k, 84, "WordSushi2AnagramPattern"), done_(k, 42, 1, true) {}

void Sushi::begin(const Word& w, int most, int least, int language) {
    end();
    begun = true;
    entered = frozen_ = false;
    most_ = most;
    least_ = least;
    language_ = language;
    belt_ = 950;
    const float d = f("spaceSpacing");
    for (int i = 0; i < most; ++i) {
        Node& n = kit.spawn(node, ref("prefabEntrySpace"), ((float)i - (float)(most - 1) / 2) * d, f("spacesY"));
        Kit::write(n, U'_');
        kit.on(n).takes = [](Node&) { return true; };
        spaces_.push_back({&n, U'_'});
        kit.feedback(n, Appear);
    }
    end_ = 0;
    coming_ = w;
    done_.begin(false);
    done_.pressed = [this] { if (gaps() || entered) return; entered = true; done_.end(); kit.feedback(node, Complete); };
}

void Sushi::more(char32_t c) {
    Node& n = kit.spawn(node, ref("prefabLetterKey"), end_ + belt_, f("lettersY"));
    Kit::write(n, c);
    dishes_.push_back({&n, c, end_, -1});
    end_ += f("tileSpacing");
    hands(&n);
}

void Sushi::hands(Node* n) {
    Hands& h = kit.on(*n);
    h.rank = 2;
    h.lift = [this, n] {
        Dish& d = dishes_[(size_t)at(n)];
        if (d.space >= 0) { kit.feedback(*spaces_[(size_t)d.space].node, Emptied); spaces_[(size_t)d.space].tile = -1; d.space = -1; }
        kit.feedback(*n, Emptied);
        d.x = 1e6f;
    };
    h.drop = [this, n](Node* target) {
        for (size_t i = 0; i < spaces_.size(); ++i) if (spaces_[i].node == target && target) return put(n, (int)i);
        back(n);
        return false;
    };
    h.press = [this, n] {
        if (dishes_[(size_t)at(n)].space >= 0 || entered) return;
        for (size_t i = 0; i < spaces_.size(); ++i) if (spaces_[i].tile < 0) { put(n, (int)i); kit.feedback(*spaces_[i].node, Filled); kit.feedback(*n, Filled); return; }
    };
    h.put = [this, n] {
        Dish& d = dishes_[(size_t)at(n)];
        if (d.space < 0) {
            const Vec from{n->at[0], n->at[1]};
            const Call tap = kit.on(*n).press;
            tap();
            std::vector<Node*> rest;
            for (auto& o : dishes_) if (o.space < 0) rest.push_back(o.node);
            if (dishes_[(size_t)at(n)].space >= 0) kit.choose(from, rest);
            return;
        }
        spaces_[(size_t)d.space].tile = -1;
        d.space = -1;
        kit.feedback(*n, Emptied);
        back(n);
    };
}

bool Sushi::put(Node* n, int to) {
    Space& s = spaces_[(size_t)to];
    if (s.tile >= 0) for (auto& d : dishes_) if (d.space == to) { d.space = -1; Node* old = d.node; s.tile = -1; back(old); break; }
    dishes_[(size_t)at(n)].space = to;
    s.tile = 0;
    Kit::at(*n, s.node->at[0], s.node->at[1]);
    return true;
}

// The nearest free place on the belt.
void Sushi::back(Node* n) {
    const float d = f("tileSpacing");
    const long middle = std::lround((n->at[0] - belt_) / d);
    for (long far = 0; far < 60; ++far) for (long k : {middle - far, middle + far}) {
        const float x = (float)k * d;
        if (x + belt_ < -850 || std::any_of(dishes_.begin(), dishes_.end(), [&](const Dish& o) { return o.node != n && o.space < 0 && std::fabs(o.x - x) < d / 2; })) continue;
        dishes_[(size_t)at(n)].x = x;
        end_ = std::max(end_, x + d);
        return;
    }
}

Word Sushi::word() const {
    Word w;
    for (size_t i = 0; i < spaces_.size(); ++i) { char32_t c = U' '; for (auto& d : dishes_) if (d.space == (int)i) c = d.letter; w += c; }
    const size_t a = w.find_first_not_of(U' ');
    return a == Word::npos ? Word() : w.substr(a, w.find_last_not_of(U' ') - a + 1);
}

bool Sushi::gaps() const { const Word w = word(); return w.find(U' ') != Word::npos || (int)w.size() < least_ || (int)w.size() > most_; }

void Sushi::tick(float dt) {
    if (!begun) return;
    if (!frozen_) done_.active(!gaps() && !entered);
    belt_ -= 150 * dt;
    while (end_ + belt_ < 1000) {
        if (coming_.empty()) coming_ = chooseLetters(kit, 20, language_);
        const char32_t c = coming_[0];
        coming_.erase(0, 1);
        more(c);
        if (frozen_) kit.off(*dishes_.back().node);
    }
    for (size_t i = 0; i < dishes_.size();) {
        Dish& d = dishes_[i];
        if (d.space < 0 && !kit.held(*d.node)) {
            if (d.x + belt_ < -1000) { kit.gone(*d.node); dishes_.erase(dishes_.begin() + (long)i); continue; }
            const float to = d.x + belt_, y = f("lettersY");
            if (std::fabs(d.node->at[1] - y) < 1 && std::fabs(d.node->at[0] - to) < 30) Kit::at(*d.node, to, y); else glide(*d.node, {to, y}, dt);
        }
        ++i;
    }
}

void Sushi::finished(bool timedOut) {
    frozen_ = true;
    for (auto& d : dishes_) { kit.off(*d.node); if (d.space < 0) kit.feedback(*d.node, Unused); else if (!timedOut) kit.feedback(*d.node, Complete); }
    for (auto& s : spaces_) kit.off(*s.node);
    done_.end();
}

void Sushi::end() {
    for (auto& d : dishes_) kit.remove(*d.node);
    for (auto& s : spaces_) kit.remove(*s.node);
    dishes_.clear();
    spaces_.clear();
    done_.end();
    begun = false;
}

// --- one letter is exchanged ------------------------------------------------

Swap::Swap(Kit& k) : Pattern(k, 67, "LetterStackPattern") {}

void Swap::begin(const Word& w) {
    end();
    begun = true;
    const float d = f("spacing");
    for (size_t i = 0; i < w.size(); ++i) {
        const Vec at{((float)i - (float)(w.size() - 1) / 2) * d, f("lettersY")};
        Node& n = kit.spawn(node, ref("prefabLetterKey"), at.x, at.y);
        Kit::write(n, w[i]);
        tiles_.push_back({&n, w[i]});
        homes_.push_back(at);
        hands((int)i);
        kit.feedback(n, Appear);
    }
}

void Swap::hands(int i) {
    Hands& h = kit.on(*tiles_[(size_t)i].node);
    h.rank = 1;
    h.lift = [this, i] { kit.feedback(*tiles_[(size_t)i].node, Emptied); };
    h.drop = [this, i](Node* target) {
        for (size_t k = 0; k < spaces_.size(); ++k) if (spaces_[k].node == target && target && k < word_.size()) {
            Word next = word_;
            next[k] = tiles_[(size_t)i].letter;
            last_ = i;
            kit.feedback(*target, Filled);
            if (placed) placed((int)k, next);
            break;
        }
        return false;
    };
}

void Swap::word(const Word& w) {
    for (auto& n : spaces_) kit.remove(*n.node);
    spaces_.clear();
    word_ = w;
    for (size_t i = 0; i < w.size(); ++i) {
        Node& n = kit.spawn(node, ref("prefabEntrySpace"), ((float)i - (float)(w.size() - 1) / 2) * f("spacing"), f("wordY"));
        Kit::write(n, w[i]);
        kit.on(n).takes = [](Node&) { return true; };
        spaces_.push_back({&n, w[i]});
        kit.feedback(n, Appear);
    }
}

void Swap::answer(bool right, int language) {
    kit.feedback(node, right ? Correct : Wrong);
    if (!right || last_ < 0) return;
    Tile& t = tiles_[(size_t)last_];
    Word used = word_;
    for (auto& o : tiles_) used += o.letter;
    t.letter = chooseLetters(kit, 1, language, used)[0];
    if (kit.chance(0, 2) == 0) t.letter = chooseLetters(kit, 7, language, used)[0];        // also vowels
    Kit::write(*t.node, t.letter);
    kit.feedback(*t.node, Appear);
    t.node->at[1] = -700;
    last_ = -1;
}

void Swap::tick(float dt) { for (size_t i = 0; i < tiles_.size(); ++i) if (!kit.held(*tiles_[i].node) && kit.on(*tiles_[i].node).lift) glide(*tiles_[i].node, homes_[i], dt); }

void Swap::over() {
    for (auto& t : tiles_) { kit.feedback(*t.node, Complete); kit.on(*t.node).on = false; }
    for (auto& s : spaces_) kit.feedback(*s.node, Complete);
    kit.feedback(node, Complete);
}

void Swap::end() {
    for (auto& t : tiles_) kit.remove(*t.node);
    for (auto& s : spaces_) kit.remove(*s.node);
    tiles_.clear();
    spaces_.clear();
    homes_.clear();
    word_.clear();
    last_ = -1;
    begun = false;
}

// --- halves of words --------------------------------------------------------

Pairs::Pairs(Kit& k) : Pattern(k, 92, "PairsGridPattern"), done_(k, 42, 1, true) {}

void Pairs::begin(const std::string& text) {
    end();
    begun = true;
    entered = frozen_ = false;
    std::vector<std::string> parts;
    for (size_t at = 0; at < text.size();) {
        const size_t stop = std::min(text.find(' ', at), text.size());
        if (stop > at) parts.push_back(kip::toUpper(text.substr(at, stop - at)));
        at = stop + 1;
    }
    const float y = f("YOffset"), x = f("XOffset");
    const int rows = std::max(1, s["NumRows"].asInt(4));
    for (int i = 0; i < rows * 2; ++i) {
        const float row = (float)(rows - 1 - i / 2) - (float)(rows - 1) / 2, side = i % 2 ? 1.f : -1.f;
        Node& n = kit.spawn(node, ref("prefabDropTargetSubWord"), x + side * f("SubSpaceSpacing"), y + row * f("SpaceRowSpacing"));
        kit.on(n).takes = [](Node&) { return true; };
        places_.push_back({&n});
        kit.feedback(n, Appear);
    }
    for (int i = 0; i < rows * 2 && i < (int)parts.size(); ++i) {
        const float row = (float)(rows - 1 - i / 2) - (float)(rows - 1) / 2, side = i % 2 ? 1.f : -1.f;
        const Vec home{x + f("SubWordTileOffset") + side * f("SubWordSpacing"), y + row * f("WordRowSpacing")};
        Node& n = kit.spawn(node, ref("prefabDraggableSubWord"), home.x, home.y);
        if (auto* t = Kit::label(n)) { t->say = parts[(size_t)i]; t->low = 20; t->high = t->size; }
        halves_.push_back({&n, parts[(size_t)i], home});
        Hands& h = kit.on(n);
        h.rank = 2;
        h.lift = [this, i] {
            Half& me = halves_[(size_t)i];
            kit.feedback(*me.node, Emptied);
            if (me.space >= 0) { places_[(size_t)me.space].half = -1; me.space = -1; }
        };
        h.drop = [this, i](Node* target) {
            for (size_t k = 0; k < places_.size(); ++k) if (places_[k].node == target && target) return put(i, (int)k);
            return false;
        };
        h.press = [this, i] {
            if (halves_[(size_t)i].space >= 0 || entered) return;
            for (size_t k = 0; k < places_.size(); ++k) if (places_[k].half < 0) { put(i, (int)k); kit.feedback(*places_[k].node, Filled); kit.feedback(*halves_[(size_t)i].node, Filled); return; }
        };
        h.put = [this, i] {
            Half& me = halves_[(size_t)i];
            if (me.space < 0) {
                const Call tap = kit.on(*me.node).press;
                tap();
                std::vector<Node*> rest;
                for (auto& o : halves_) if (o.space < 0) rest.push_back(o.node);
                if (halves_[(size_t)i].space >= 0) kit.choose(halves_[(size_t)i].home, rest);
                return;
            }
            places_[(size_t)me.space].half = -1;
            me.space = -1;
        };
        kit.feedback(n, Appear);
    }
    done_.begin(false);
    done_.pressed = [this] { if (entered) return; entered = true; done_.end(); kit.feedback(node, Complete); };
}

bool Pairs::put(int i, int to) {
    Place& p = places_[(size_t)to];
    if (p.half >= 0) halves_[(size_t)p.half].space = -1;
    p.half = i;
    halves_[(size_t)i].space = to;
    Kit::at(*halves_[(size_t)i].node, p.node->at[0], p.node->at[1]);
    return true;
}

void Pairs::tick(float dt) {
    if (!begun || frozen_) return;
    done_.active(!entered && std::all_of(places_.begin(), places_.end(), [](auto& p) { return p.half >= 0; }));
    for (auto& h : halves_) if (h.space < 0 && !kit.held(*h.node)) {
        const float dx = h.home.x - h.node->at[0], dy = h.home.y - h.node->at[1], k = std::hypot(dx, dy) < 10 ? 1 : 1 - std::pow(0.7f, dt * 60);
        Kit::at(*h.node, h.node->at[0] + dx * k, h.node->at[1] + dy * k);
    }
}

std::string Pairs::solution() const {
    std::string out;
    for (size_t i = 0; i + 1 < places_.size(); i += 2) {
        if (i) out += ' ';
        for (size_t k : {i, i + 1}) if (places_[k].half >= 0) out += halves_[(size_t)places_[k].half].text;
    }
    return out;
}

void Pairs::finished(bool timedOut) {
    frozen_ = true;
    for (auto& h : halves_) { kit.off(*h.node); if (!timedOut) kit.feedback(*h.node, Complete); }
    for (auto& p : places_) kit.off(*p.node);
    done_.end();
}

void Pairs::end() {
    for (auto& h : halves_) kit.remove(*h.node);
    for (auto& p : places_) kit.remove(*p.node);
    halves_.clear();
    places_.clear();
    done_.end();
    begun = false;
}

// --- words in a square ------------------------------------------------------

Grid::Grid(Kit& k, int id) : Pattern(k, id, "GridPattern"), straight_(s["straightLinesOnly"].asInt() != 0) {}

void Grid::begin(const Word& w, int wide, int high, bool lines) {
    end();
    if (wide < 1 || high < 1 || wide > 40 || high > 40) return;
    begun = true;
    frozen_ = false;
    typing = !lines;
    w_ = wide;
    h_ = high;
    cells_.resize((size_t)(wide * high));
    for (int y = 0; y < high; ++y) for (int x = 0; x < wide; ++x) {
        const At a{x, y};
        const Vec v = middle(a);
        Cell& c = cell(a);
        const size_t i = (size_t)(x + y * wide);
        c.letter = i < w.size() ? w[i] : U' ';
        c.node = &kit.spawn(node, ref("prefabTile"), v.x, v.y);
        c.y = v.y;
        Kit::write(*c.node, c.letter);
        hands(a);
        kit.feedback(*c.node, Appear);
    }
    if (!lines) return;
    Stroke k;
    k.owner = this;
    k.area = &node;
    k.begin = [this](Vec v) { At a; clear(); drawing_ = true; if (!frozen_ && on(v, a)) add(a); };
    k.move = [this](Vec v) {
        At a;
        if (frozen_ || !drawing_ || !on(v, a)) return;
        const Vec m = middle(a);
        if (std::hypot(m.x - v.x, m.y - v.y) >= 0.4f * f("spacing")) return;
        add(a);
    };
    k.end = [this] { drawing_ = false; if (!frozen_) drawn(); };
    kit.stroke(k);
}

bool Grid::on(Vec v, At& a) const {
    const float d = f("spacing");
    a = {(int)std::floor(v.x / d + (float)w_ / 2), (int)std::floor((float)h_ / 2 - v.y / d)};
    return a.x >= 0 && a.y >= 0 && a.x < w_ && a.y < h_;
}

void Grid::push(At a) {
    path_.push_back(a);
    kit.style(*cell(a).node, Highlight);
    kit.feedback(*cell(a).node, Lit);
}

bool Grid::add(At a) {
    if (cell(a).letter == U' ' || !cell(a).node) return false;
    if (path_.empty()) { push(a); return true; }
    if (path_.back() == a) return false;
    if (path_.size() > 1 && path_[path_.size() - 2] == a) {
        Node& n = *cell(path_.back()).node;
        path_.pop_back();
        kit.style(n, Normal);
        kit.feedback(n, Unlit);
        return true;
    }
    if (std::find(path_.begin(), path_.end(), a) != path_.end()) return false;
    const At l = path_.back();
    if (std::abs(l.x - a.x) > 1 || std::abs(l.y - a.y) > 1) return false;
    if (straight_ && path_.size() > 1 && !(a.x - l.x == path_[1].x - path_[0].x && a.y - l.y == path_[1].y - path_[0].y)) return false;
    push(a);
    return true;
}

void Grid::clear() {
    for (At a : path_) if (Node* n = cell(a).node) { kit.style(*n, Normal); kit.feedback(*n, Unlit); }
    path_.clear();
}

Word Grid::word() const { Word w; for (At a : path_) w += cells_[(size_t)(a.x + a.y * w_)].letter; return w; }
Word Grid::letters() const { Word w; for (auto& c : cells_) w += c.letter; return w; }

void Grid::drawn() {
    if (path_.size() > 2 && validate) {
        const std::vector<At> way = path_;
        const Word w = word();
        const int event = validate(w, way);
        if (event) { kit.feedback(node, event); feedback(event, way); }
        if (event == Correct && ref("prefabTileForLetterDrop")) {
            path_.clear();
            for (At a : way) { Cell& c = cell(a); if (c.node) { kit.off(*c.node); kit.remove(*c.node); } c = {}; }
            sink();
            return;
        }
    }
    clear();
}

void Grid::hands(At a) {
    Hands& h = kit.on(*cell(a).node);
    h.rank = 1;
    if (typing) h.press = [this, a] {
        if (frozen_ || std::find(path_.begin(), path_.end(), a) != path_.end()) return;
        kit.feedback(*cell(a).node, Pressed);
        push(a);
        const std::vector<At> way = path_;
        if (validate) if (const int event = validate(word(), way)) kit.feedback(node, event);
    };
    else h.pick = [this, a] { pick(a); };
}

// The button of a console: letter after letter, the last one again when the word is ready.
void Grid::pick(At a) {
    if (frozen_ || drawing_) return;
    if (!path_.empty() && path_.back() == a) { drawn(); return; }
    if (straight_ && !path_.empty()) {
        const At b = path_.front();
        const int dx = a.x - b.x, dy = a.y - b.y, n = std::max(std::abs(dx), std::abs(dy));
        if (!dx || !dy || std::abs(dx) == std::abs(dy)) {   // the whole way at once
            clear();
            for (int i = 0; i <= n; ++i) push({b.x + (dx > 0) * i - (dx < 0) * i, b.y + (dy > 0) * i - (dy < 0) * i});
            return;
        }
    }
    if (!add(a) && std::find(path_.begin(), path_.end(), a) == path_.end()) { clear(); add(a); }
}

// Letters above empty places move down.
void Grid::sink() {
    for (int x = 0; x < w_; ++x) for (int y = h_ - 1, to = h_ - 1; y >= 0; --y) {
        if (!cell({x, y}).node) continue;
        if (to != y) { std::swap(cell({x, to}), cell({x, y})); cell({x, to}).speed = 400; }
        --to;
    }
    for (int y = 0; y < h_; ++y) for (int x = 0; x < w_; ++x) if (cell({x, y}).node) hands({x, y});
}

void Grid::fall(const Word& w) {
    if (!begun || w.size() < cells_.size()) return;
    for (int x = 0; x < w_; ++x) {
        int above = 0;
        for (int y = h_ - 1; y >= 0; --y) {
            Cell& c = cell({x, y});
            const char32_t letter = w[(size_t)(x + y * w_)];
            if (c.node) { if (c.letter != letter) { c.letter = letter; Kit::write(*c.node, letter); } continue; }
            if (letter == U' ') continue;
            const Vec v = middle({x, y});
            c.letter = letter;
            c.node = &kit.spawn(node, ref("prefabTileForLetterDrop"), v.x, 450 + f("spacing") * (0.5f + (float)above++));
            c.speed = 400;
            Kit::write(*c.node, letter);
            hands({x, y});
        }
    }
}

void Grid::tick(float dt) {
    for (int y = 0; y < h_ && begun; ++y) for (int x = 0; x < w_; ++x) {
        Cell& c = cell({x, y});
        if (!c.node) continue;
        const Vec to = middle({x, y});
        if (c.node->at[1] <= to.y) continue;
        c.speed += 8000 * dt;
        c.node->at[1] = std::max(to.y, c.node->at[1] - c.speed * dt);
    }
}

void Grid::freeze() {
    if (drawing_) { drawing_ = false; }
    if (!typing) clear();
    frozen_ = true;
    for (auto& c : cells_) if (c.node) kit.on(*c.node).on = false;
}

void Grid::feedback(int events, const std::vector<At>& where) { for (At a : where) if (a.x >= 0 && a.y >= 0 && a.x < w_ && a.y < h_) if (Node* n = cell(a).node) kit.feedback(*n, events); }
void Grid::all(int events) { for (auto& c : cells_) if (c.node) kit.feedback(*c.node, events); }

void Grid::lasso(At a, At b, Colour c) {
    if (!begun) return;
    auto r = [&](float v) { return (kit.chance() * 2 - 1) * v; };
    const float d = f("spacing"), thick = d * 0.8f + r(5);
    Vec p = middle(a), q = middle(b);
    p.x += r(18); p.y += r(18); q.x += r(18); q.y += r(18);
    Node& n = kit.spawn(node, ref("lassoPrefab"), (p.x + q.x) / 2, (p.y + q.y) / 2);
    n.size[0] = std::hypot(p.x - q.x, p.y - q.y) + d * 0.8f;
    n.size[1] = thick;
    n.turn = std::atan2(q.y - p.y, q.x - p.x) * 57.29578f;
    n.image = std::make_unique<playlink::ugui::Image>();
    n.image->sprite = "lasso";
    n.image->type = playlink::ugui::Image::Sliced;
    n.image->colour = c;
    n.image->through = true;
    if (auto s = kit.stage.sprites.find("blank_round_tile"); s != kit.stage.sprites.end() && !kit.stage.sprites.count("lasso")) {
        auto round = s->second;                             // half a circle at both ends
        round.unit = round.h / (d * 0.8f);
        for (int i = 0; i < 4; ++i) round.border[i] = (i % 2 ? round.h : round.w) * 0.495f;
        kit.stage.sprites["lasso"] = round;
    }
    lassos_.push_back(&n);
}

void Grid::end() {
    kit.unstroke(this);
    drawing_ = false;
    path_.clear();
    for (auto& c : cells_) if (c.node) kit.remove(*c.node);
    for (Node* n : lassos_) kit.remove(*n);
    cells_.clear();
    lassos_.clear();
    w_ = h_ = 0;
    begun = false;
}

// --- a word to look at ------------------------------------------------------

Show::Show(Kit& k, int id) : Pattern(k, id, "ShowPattern"), done_(k, 42, 1, true), hasDone_(ref("Done") != 0) {}

void Show::begin(const Word& w) {
    end();
    begun = true;
    entered = false;
    for (size_t i = 0; i < w.size(); ++i) {
        Node& n = kit.spawn(node, ref("prefabLetter"), ((float)i - (float)(w.size() - 1) / 2) * f("spacing"), 0);
        Kit::write(n, w[i]);
        letters_.push_back(&n);
        kit.feedback(n, Appear);
    }
    if (!hasDone_) return;
    done_.begin(true);
    done_.pressed = [this] { entered = true; for (Node* n : letters_) kit.remove(*n); letters_.clear(); done_.end(); };
}

void Show::end() {
    for (Node* n : letters_) kit.remove(*n);
    letters_.clear();
    done_.end();
    begun = false;
}

// --- the lock ---------------------------------------------------------------

Lock::Lock(Kit& k) : Pattern(k, 88, "FindTheCombinationLockControllerPattern") {}

void Lock::begin(const Word& w) {
    end();
    begun = input = true;
    letters_ = w;
    const auto& p = s["lockSpinnerPostion"].items();
    const int prefab = ref(("prefabCombinationLock_" + std::to_string(std::clamp((int)w.size(), 5, 9))).c_str());
    lock_ = &kit.spawn(node, prefab, p.empty() ? 0 : p[0].asFloat(), p.size() < 2 ? 0 : p[1].asFloat(), f("lockSpinnerScale"));
    const Json& l = lock_->script("FindTheCombinationLock");
    spinner_ = lock_->number(Kit::number(l["Spinner"]));
    for (auto& t : l["LetterTexts"].items()) if (Node* n = lock_->number(Kit::number(t))) {
        Kit::write(*n, texts_.size() < w.size() ? w[texts_.size()] : U' ');
        texts_.push_back({n, n->parent ? n->parent->turn : 0});
    }
    turn(0);
    target_ = speed_ = 0;
    kit.feedback(*lock_, Appear);
    Stroke k;
    k.owner = this;
    k.area = &node;
    k.begin = [this](Vec v) { last_ = v; dragging_ = true; };
    k.move = [this](Vec v) {
        if (!lock_) return;
        const Vec c{lock_->at[0], lock_->at[1]};
        float d = (std::atan2(v.y - c.y, v.x - c.x) - std::atan2(last_.y - c.y, last_.x - c.x)) * 57.29578f;
        last_ = v;
        if (!input) return;
        d = std::remainder(d, 360.f);
        const double t = std::max(0.004, kit.now - frame_);
        frame_ = kit.now;
        d = std::clamp(d, (float)(-360 * t), (float)(360 * t));
        const int before = nearest();
        turn(angle_ + d);
        if (nearest() != before) kit.feedback(node, Click);
        target_ = (float)nearest() * 360 / (float)letters_.size();
        speed_ = 180;
    };
    k.end = [this] { dragging_ = false; speed_ = 180; };
    kit.stroke(k);
}

void Lock::turn(float a) {
    angle_ = std::fmod(a, 360.f);
    if (angle_ < 0) angle_ += 360;
    if (spinner_) spinner_->turn = angle_;
    for (auto& t : texts_) t.first->turn = -angle_ - t.second;      // the letters stay upright
}

int Lock::nearest() const { const int n = (int)letters_.size(); return n ? (int)std::nearbyint(angle_ / (360.f / (float)n)) % n : 0; }
char32_t Lock::letter() const { return letters_.empty() ? U' ' : letters_[(size_t)nearest()]; }

void Lock::step(int by) {
    if (!input || !lock_ || letters_.empty()) return;
    const int n = (int)letters_.size();
    const int now = (int)std::nearbyint(target_ / (360.f / (float)n));
    target_ = (float)((now + by + n) % n) * 360 / (float)n;
    speed_ = std::max(speed_, 360.f);
    kit.feedback(node, Click);
}

void Lock::tick(float dt) {
    if (!lock_ || dragging_) return;
    const float d = std::remainder(target_ - angle_, 360.f);
    if (std::fabs(d) < 0.01f) return;
    speed_ += 180 * dt;
    const float go = std::min(std::fabs(d), speed_ * dt);
    turn(angle_ + (d > 0 ? go : -go));
}

void Lock::end() {
    kit.unstroke(this);
    if (lock_) kit.remove(*lock_);
    lock_ = spinner_ = nullptr;
    texts_.clear();
    letters_.clear();
    dragging_ = false;
    begun = false;
}

// --- the keyboard -----------------------------------------------------------

Keyboard::Keyboard(Kit& k) : Pattern(k, 46, "KeyboardPattern"), done_(k, 42, 1, true) {}

void Keyboard::begin(const Word& w, int most) {
    end();
    begun = true;
    entered = false;
    most_ = most;
    static const char* const rows[3] = {"QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM-"};
    const float d = f("spacing");
    for (int r = 0; r < 3; ++r) {
        const Word keys = letters(rows[r]);
        for (size_t i = 0; i < keys.size(); ++i) {
            Node& n = kit.spawn(node, ref("prefabLetterKey"), ((float)i - (float)(keys.size() - 1) / 2) * d, f("KeysYOffset") + d * (1.5f - (float)r) - d * 0.5f);
            Kit::write(n, keys[i]);
            const char32_t c = keys[i];
            Node* me = &n;
            Hands& h = kit.on(n);
            h.press = [this, me, c] { kit.feedback(*me, Pressed); if ((int)word_.size() < most_) set(word_ + c); };
            h.rank = 2;
            keys_.push_back(me);
            kit.feedback(n, Appear);
        }
    }
    const float space = f("spaces_spacing"), y = f("SpacesYOffset") - 1.75f * d;
    for (int i = 0; i <= most; ++i) {
        const float x = (float)i * space + f("SpacesXOffset") - (float)(most - 1) * space / 2;
        Node& n = kit.spawn(node, i < most ? ref("prefabEntrySpace") : ref("prefabBackspaceKey"), i < most ? x : f("SpacesXOffset") - (float)(most + 1) * space / 2, y);
        if (i < most) { spaces_.push_back(&n); kit.feedback(n, Appear); continue; }
        Node* me = &n;
        Hands& h = kit.on(n);
        h.press = [this, me] { kit.feedback(*me, Pressed); if (!word_.empty()) set(word_.substr(0, word_.size() - 1)); };
        h.rank = 1;
        keys_.push_back(me);
        kit.feedback(n, Appear);
    }
    done_.begin(false);
    done_.pressed = [this] { if (word_.empty()) return; entered = true; };
    set(w);
}

void Keyboard::set(const Word& w) {
    word_ = w.substr(0, (size_t)most_);
    for (size_t i = 0; i < spaces_.size(); ++i) Kit::write(*spaces_[i], i < word_.size() ? word_[i] : U' ');
}

void Keyboard::tick() { if (begun) done_.active(!word_.empty() && !entered); }

void Keyboard::end() {
    for (Node* n : keys_) kit.remove(*n);
    for (Node* n : spaces_) kit.remove(*n);
    keys_.clear();
    spaces_.clear();
    done_.end();
    begun = false;
}

// --- a button to hold -------------------------------------------------------

void Charge::active(bool on) {
    if (on == (button_ != nullptr) || !begun) return;
    if (!on) { kit.remove(*button_); button_ = nullptr; down_ = false; held_ = 0; return; }
    button_ = &kit.spawn(node, ref("buttonPrefab"), 0, 0);
    over_ = false;
    held_ = 0;
    Hands& h = kit.on(*button_);
    h.press = [this] { down_ = true; since_ = 0; kit.sound("WH_UI_Charge_1"); };
    h.release = [this] { down_ = false; };
    h.rank = 1;
    kit.feedback(*button_, Appear);
}

void Charge::tick(float dt) {
    if (!button_) return;
    since_ += dt;
    if (down_ && !over_) {
        held_ += dt;
        if (held_ > 1.5f) { over_ = true; kit.feedback(node, Complete); if (const Call c = pressed) c(); if (!button_) return; }
    } else if (!over_ && since_ > 0.45f) held_ = std::max(0.f, std::min(0.1f, held_) - dt);
    const float k = 1.2f - 0.2f * (1 - std::clamp(held_ / 0.1f, 0.f, 1.f));
    Kit::scale(*button_, k);
    const Json& pie = button_->script("LongPressable");
    if (Node* p = button_->number(Kit::number(pie["Pie"])); p && p->image) p->image->amount = std::clamp(held_ / 1.5f, 0.f, 1.f);
}

void Charge::end() { active(false); begun = false; down_ = false; }

// --- cards ------------------------------------------------------------------

Node& Cards::add(int prefab, float x, float y, float scale, float turn, int value, bool choice_) {
    if (cards_.empty()) choice = -1;
    begun = true;
    Node& n = kit.spawn(node, prefab, x, y, scale);
    n.turn = turn;
    cards_.push_back({&n, value});
    if (choice_) {
        Hands& h = kit.on(n);
        h.press = [this, value] { if (!asks) choose(value); else if (const auto f = chosen) f(value); };
        h.rank = 1;
    }
    kit.feedback(n, Appear);
    return n;
}

void Cards::choose(int value) {
    if (choice >= 0) return;
    choice = value;
    for (auto& c : cards_) { kit.off(*c.node); kit.feedback(*c.node, c.value == value ? Pressed : Unused); }
    if (cards_.size() > 1 || !value) kit.feedback(node, Unused);
    if (const auto f = chosen; f && !asks) f(value);
}

void Cards::only(int bits) {
    for (size_t i = 0; i < cards_.size(); ++i) if (!(cards_[i].value & bits) && kit.has(*cards_[i].node)) { kit.off(*cards_[i].node); kit.feedback(*cards_[i].node, Unused); }
}

void Cards::timeout() {
    for (auto& c : cards_) { kit.off(*c.node); if (c.value != choice) kit.feedback(*c.node, Unused); }
    kit.feedback(node, Unused);
}

void Cards::end() {
    for (auto& c : cards_) kit.remove(*c.node);
    cards_.clear();
    begun = false;
}

} // namespace wordhunters
