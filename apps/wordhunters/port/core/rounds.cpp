// The rounds of a game: secret word, votes, cards and the puzzles.
#include "game.hpp"

#include <algorithm>
#include <cmath>

namespace wordhunters {

// --- between the puzzles ----------------------------------------------------

struct ShowSecret : State {
    using State::State;
    Show show{kit, 60};
    std::string secret;
    double duration = 30, time = 0;
    bool done = false, over = false;
    void receive(const Json& m) override { if (!m["secret"].isNull()) secret = m["secret"].asString(); if (!m["duration"].isNull()) duration = m["duration"].asDouble(); }
    void begin() override {
        time = 0;
        done = over = false;
        g.secret = secret;
        g.progress = std::string(letters(secret).size(), ' ');
        show.begin(letters(secret));
    }
    void update(float dt) override {
        time += dt;
        if (time >= duration) { if (!over) { over = true; show.end(); } g.tv(1); }
        else if (show.entered && !done) { done = true; g.tv(1); g.send("ShowSecretWord_PS4", Out().set("finished", true)); }
    }
    void end() override { show.end(); g.tv(1); }
    bool reveals() const override { return done || over; }
};

struct ShowSecretDropIn : State {
    using State::State;
    Show show{kit, 60};
    void receive(const Json& m) override { if (!m["secret"].isNull()) { g.secret = m["secret"].asString(); g.progress = std::string(letters(g.secret).size(), ' '); } }
    void begin() override { show.begin(letters(g.secret)); }
    void update(float) override {
        if (!show.entered) return;
        g.send("WaitingForPlayersState_PS4", Out().set("droppedInAndReady", true));
        g.go("WaitingToJoinGameState_Device");
    }
    void end() override { show.end(); }
};

struct SkipInstructions : State {
    using State::State;
    Push skip{kit, 44, 1, true};
    void receive(const Json& m) override { if (!m["end"].isNull()) skip.end(); }
    void begin() override {
        skip.begin(true);
        skip.pressed = [this] { g.send("PlayerStatusListener", Out().set("skip", true)); skip.end(); };
    }
    void update(float) override { g.tv(1); }
    void end() override { skip.end(); g.tv(1); }
    bool leaves() const override { return false; }
    bool reveals() const override { return true; }
};

struct Destination : State {
    Destination(Game& game, const char* to) : State(game), to_(to) {}
    Cards cards{kit, 52, "ChooseDestinationCardPattern"};
    int a = 0, b = 0;
    double time = 10;
    bool over = false;
    void receive(const Json& m) override {
        if (!m["a"].isNull()) a = m["a"].asInt();
        if (!m["b"].isNull()) b = m["b"].asInt();
        if (!m["time"].isNull()) time = m["time"].asDouble();
    }
    void begin() override {
        over = false;
        g.title("");
        g.timer.begin(time);
        const Json& s = cards.s;
        const auto& all = s["prefabPostcard"].items();
        for (int i = 0; i < (a == b ? 1 : 2); ++i) {
            const int place = i ? b : a;
            if (place < 0 || place >= (int)all.size()) continue;
            Node& n = cards.add(Kit::number(all[(size_t)place]), s[i ? "X_B" : "X_A"].asFloat(), s["Y_Offset"].asFloat(), s["CardScale"].asFloat(1), kit.chance() * 6 - 3, i);
            kit.city(n, g.cityLanguage());
        }
        cards.chosen = [this](int c) { g.send(to_, Out().set("choice", c ? "b" : "a")); };
    }
    void update(float) override {
        if (cards.choice >= 0) g.tv(1);
        if (g.timer.out() && !over) { over = true; g.timer.end(); g.tv(1); cards.timeout(); }
    }
    void end() override { g.timer.end(); g.title(""); cards.end(); g.tv(1); }
    bool leaves() const override { return false; }
    bool reveals() const override { return true; }
private:
    const char* to_;
};

// Upgrades: 1 changes the destination, 2 gives more time, 4 another letter.
static void upgrades(Kit& kit, Cards& c, int cards, bool middle, bool choice) {
    static const struct { int bit; const char *prefab, *x; } all[3] = {{1, "prefabHijack", "X_Hijack"}, {2, "prefabTimeAdvantage", "X_TimeAdvantage"}, {4, "prefabUpgrade", "X_Upgrade"}};
    for (auto& i : all)
        if (cards & i.bit) c.add(Kit::number(c.s[i.prefab]), c.s[middle ? "X_TimeAdvantage" : i.x].asFloat(), c.s["Y_Offset"].asFloat(), c.s["CardScale"].asFloat(1), kit.chance() * 6 - 3, i.bit, choice);
    kit.feedback(c.node, Appear);
}

struct ChooseUpgrade : State {
    using State::State;
    Cards cards{kit, 51, "SabotageCardPattern"};
    Push skip{kit, 45, 0, true};
    int have = 0;
    double time = 10, late = 0;
    bool asked = false, sure = false, out = false, active = false;
    void receive(const Json& m) override {
        if (!m["cards"].isNull()) have = m["cards"].asInt();
        if (!m["time"].isNull()) time = m["time"].asDouble();
        if (!active) return;
        if (!m["cards"].isNull()) cards.only(have);         // another player has been faster
        if (m["confirm"].isNull()) return;
        if (const int c = m["confirm"].asInt()) confirmed(c); else asked = false;
    }
    void begin() override {
        kit.vibrate();
        asked = sure = out = false;
        active = true;
        late = 0;
        g.timer.begin(time);
        upgrades(kit, cards, have, false, true);
        g.title(kit.say("ID_PLAY_UPGRADE"));
        cards.asks = true;
        cards.chosen = [this](int c) { choose(c); };
        skip.begin(true);
        skip.pressed = [this] { choose(0); };
    }
    void confirmed(int c) {
        cards.choose(c);
        skip.end();
        g.timer.end();
        sure = true;
        if (!c) g.title("");
    }
    void choose(int c) {
        if (asked || g.timer.out()) return;
        asked = true;
        g.send("InFlightState_PS4", Out().set("choice", c));
        if (!c) confirmed(0);
    }
    void update(float dt) override {
        if (sure) { g.tv(1); return; }
        if (!out && !g.timer.out()) return;
        if (!out) { out = true; g.timer.end(); g.title(""); skip.end(); }
        late += dt;
        if (!asked || late > 2) { cards.timeout(); sure = true; }
    }
    void end() override { active = false; g.timer.end(); cards.end(); skip.end(); g.title(""); g.tv(1); }
};

struct AwardedUpgrade : State {
    using State::State;
    Cards cards{kit, 53, "SabotageCardPattern"};
    int have = 0;
    double time = 5, now = 0;
    bool over = false;
    void receive(const Json& m) override { if (!m["cards"].isNull()) have = m["cards"].asInt(); if (!m["time"].isNull()) time = m["time"].asDouble(); }
    void begin() override { kit.vibrate(); now = 0; over = false; upgrades(kit, cards, have, true, false); g.title(kit.say("ID_YOU_WON_A_FREE_UPGRADE")); }
    void update(float dt) override {
        now += dt;
        if (now > time && !over) { over = true; cards.end(); g.title(""); }
        if (now > time + 0.25) g.tv(1);
    }
    void end() override { cards.end(); g.title(""); g.tv(1); }
};

struct AddLetters : State {
    using State::State;
    Anagram word{kit, 61};
    Word rack, secret, current;
    double duration = 30;
    int more = 1;
    void receive(const Json& m) override {
        if (!m["letters"].isNull()) rack = letters(m["letters"].asString());
        if (!m["secret"].isNull()) secret = letters(m["secret"].asString());
        if (!m["current"].isNull()) current = letters(m["current"].asString());
        if (!m["duration"].isNull()) duration = m["duration"].asDouble();
        if (!m["num"].isNull()) more = m["num"].asInt();
    }
    static bool empty(char32_t c) { return c == U' ' || c == U'_'; }
    void begin() override {
        kit.vibrate();
        current.resize(secret.size(), U' ');
        const int have = (int)std::count_if(current.begin(), current.end(), [](char32_t c) { return !empty(c); });
        word.begin(rack, more + have, std::max(1, have), secret);
        for (auto& s : word.spaces) Kit::write(*s.node, s.wants);
        Word needed;
        for (size_t i = 0; i < secret.size(); ++i) if (empty(current[i])) needed += secret[i]; else word.place((int)i, current[i]);
        word.only(needed);
        word.sparse = true;
        g.timer.begin(duration);
        g.secret = utf8(secret);
        g.progress = utf8(current);
        begun = true;
    }
    void update(float dt) override {
        word.tick(dt);
        const Word now = word.entry();
        int left = more;
        for (size_t i = 0; i < now.size() && i < current.size(); ++i) left -= !empty(now[i]) && now[i] != current[i];
        g.title(left ? kit.say("ID_ADD_LETTER_TO_SECRET_WORD") : "");
        if (word.entered) g.tv(1);
        if (g.timer.out()) { g.timer.end(); word.finished(true); g.tv(1); }
    }
    void end() override {
        if (begun) {
            Word now = word.entry();
            for (char32_t& c : now) if (c == U' ') c = U'_';
            g.send("PlayerStatusListener", Out().set("secret", utf8(now)));
            g.progress = utf8(now);
        }
        begun = false;
        word.end();
        g.timer.end();
        g.title("");
        g.tv(1);
    }
    bool begun = false;
};

// --- puzzles ----------------------------------------------------------------

// What most of them have in common: letters, a time, and one answer.
template <class P> struct Puzzle : State {
    Puzzle(Game& game, const char* to, int id) : State(game), pattern(kit, id), to_(to) {}
    Puzzle(Game& game, const char* to) : State(game), pattern(kit), to_(to) {}
    P pattern;
    Word given;
    double time = 60;
    int round = -1;
    bool sent = false;
    void receive(const Json& m) override {
        if (!m["letters"].isNull()) given = letters(m["letters"].asString());
        if (!m["time"].isNull()) time = m["time"].asDouble();
        if (!m["round"].isNull()) round = m["round"].asInt();
    }
    void begin() override { kit.vibrate(); g.timer.begin(time); sent = false; start(); }
    virtual void start() = 0;
    virtual std::string answer(bool late) = 0;
    void update(float dt) override {
        pattern.tick(dt);
        if (sent) return;
        const bool late = !pattern.entered && g.timer.out();
        if (!pattern.entered && !late) return;
        sent = true;
        const double left = late ? 0 : g.timer.left();
        if (late) g.timer.end(); else g.timer.pause(true);
        pattern.finished(late);
        g.tv(1);
        Out m;
        const std::string a = answer(late);
        if (!late || a != "-") m.set("solution", a);
        m.set("time", left);
        if (round >= 0) m.set("round", round);
        g.send(to_, m);
    }
    void end() override { pattern.end(); g.timer.end(); g.tv(1); }
private:
    const char* to_;
};

struct AnagramSolver : Puzzle<Row> {
    explicit AnagramSolver(Game& game) : Puzzle(game, "AnagramSolverState_PS4", 55) {}
    void start() override { pattern.begin(given, false); }
    std::string answer(bool) override { return utf8(pattern.entry()); }
};

struct Disemvoweled : Puzzle<Vowels> {
    explicit Disemvoweled(Game& game) : Puzzle(game, "DisemvoweledState_PS4") {}
    Word vowels;
    void receive(const Json& m) override { Puzzle::receive(m); if (!m["vowels"].isNull()) vowels = letters(m["vowels"].asString()); }
    void start() override { pattern.begin(given, vowels); }
    std::string answer(bool) override { return utf8(pattern.entry()); }
};

struct WordBuilder : Puzzle<Anagram> {
    explicit WordBuilder(Game& game) : Puzzle(game, "WordBuilderState_PS4", 58) {}
    void start() override { pattern.begin(given, (int)given.size(), 3, Word(given.size(), U'_')); }
    std::string answer(bool) override { return utf8(pattern.word()); }
};

struct ExtendIt : Puzzle<Anagram> {
    explicit ExtendIt(Game& game) : Puzzle(game, "ExtendItState_PS4", 74) {}
    Word spaces;
    float now = 0, size = 1, shift = 0;
    void receive(const Json& m) override { Puzzle::receive(m); if (!m["spaces"].isNull()) spaces = letters(m["spaces"].asString()); }
    void start() override {
        now = shift = 0;
        size = 1;
        const int have = (int)std::count_if(spaces.begin(), spaces.end(), [](char32_t c) { return c != U' ' && c != U'_'; });
        pattern.begin(given, (int)given.size() + have, have + 1, Word(spaces.size(), U'_'));
        for (size_t i = 0; i < spaces.size(); ++i) if (spaces[i] != U' ' && spaces[i] != U'_') pattern.place((int)i, spaces[i]);
        pattern.taps = false;                               // the player says at which end
    }
    void update(float dt) override {
        now += dt;
        // Only as many places are shown as can be needed.
        if (now > 0.5f && !kit.dragging() && !pattern.spaces.empty()) {
            const Word w = pattern.entry();
            const int n = (int)given.size();
            const size_t first = w.find_first_not_of(U' '), last = w.find_last_not_of(U' ');
            const int before = first == Word::npos ? (int)w.size() : (int)first, after = last == Word::npos ? (int)w.size() : (int)(w.size() - 1 - last);
            const int left = std::min(std::max(2, n - 1 - before), n - 2), right = std::min(std::max(2, n - 1 - after), n - 2);
            const float to = std::pow(0.94f, (float)(left + right)), side = (float)(left - right) * pattern.f("spacing") * 0.5f, k = 1 - std::pow(0.9f, dt * 60);
            size += (to - size) * k;
            shift += (side - shift) * k;
            Kit::scale(pattern.node, size);
            Kit::at(pattern.node, shift * size, 0);
        }
        Puzzle::update(dt);
    }
    void end() override { Puzzle::end(); Kit::scale(pattern.node, 1); Kit::at(pattern.node, 0, 0); }
    std::string answer(bool) override { return utf8(pattern.word()); }
};

struct WordSushi : Puzzle<Sushi> {
    explicit WordSushi(Game& game) : Puzzle(game, "WordSushi2State_PS4") {}
    void start() override { pattern.begin(given, 9, 3, g.puzzle); }
    std::string answer(bool) override { const Word w = pattern.word(); return w.find(U' ') == Word::npos ? utf8(w) : ""; }
};

struct PairsGame : Puzzle<Pairs> {
    explicit PairsGame(Game& game) : Puzzle(game, "PairsState_PS4") {}
    std::string halves;
    void receive(const Json& m) override { Puzzle::receive(m); if (!m["subwords"].isNull()) halves = m["subwords"].asString(); }
    void start() override { pattern.begin(halves); }
    std::string answer(bool late) override { return late ? "-" : pattern.solution(); }
    bool leaves() const override { return false; }
};

// Letters are taken away, one after another.
struct Remover : State {
    Remover(Game& game, const char* to, int id, bool alphabet) : State(game), row(kit, id), to_(to), alphabet_(alphabet) {}
    Row row;
    Word given;
    double time = 60;
    bool begun = false, over = false;
    int points = 0;
    void receive(const Json& m) override {
        if (!m["time"].isNull()) time = m["time"].asDouble();
        if (m["letters"].isNull()) return;
        given = letters(m["letters"].asString());
        if (!begun) return;
        if (given.empty()) row.end(); else row.begin(given, true);
    }
    void begin() override {
        kit.vibrate();
        g.timer.begin(time);
        row.begin(given, true);
        g.score2.begin();
        begun = true;
        over = false;
        points = 0;
        row.removed = [this](char32_t c, const Word& rest) {
            bool right = !rest.empty();
            if (alphabet_) { right = true; for (char32_t o : rest) if (o < c) right = false; }
            else right = g.words.has(rest);
            if (right) g.score2.set(++points);
            Out m;
            if (right) m.set("score", points); else m.set("finished", 0);
            g.send(to_, m.set("word", utf8(rest)));
        };
    }
    void update(float dt) override {
        row.tick(dt);
        if (g.timer.out() && !over) { over = true; row.finished(true); g.timer.end(); g.tv(1); }
    }
    void end() override { begun = false; row.end(); g.timer.end(); g.score2.end(); g.tv(1); }
private:
    const char* to_;
    bool alphabet_;
};

struct Combination : State {
    using State::State;
    Lock lock{kit};
    Anagram found{kit, 89};
    Push tryIt{kit, 90, 1, true};
    Word given, solution;
    double time = 60, wait = 0;
    size_t progress = 0;
    bool over = false, begun = false;
    void receive(const Json& m) override {
        if (!m["time"].isNull()) time = m["time"].asDouble();
        if (!m["letters"].isNull()) given = letters(m["letters"].asString());
        if (!m["solution"].isNull()) solution = letters(m["solution"].asString());
        if (!m["end"].isNull() && begun) { g.tv(1); g.timer.end(); lock.input = false; over = true; wait = 0; }
    }
    void begin() override {
        kit.vibrate();
        g.timer.begin(time);
        over = false;
        begun = true;
        wait = 0;
        progress = 0;
        lock.begin(given);
        tryIt.begin(true);
        found.begin({}, (int)solution.size(), (int)solution.size(), Word(solution.size(), U'_'));
        tryIt.pressed = [this] {
            if (wait > 0 || over || progress >= solution.size()) return;
            const char32_t c = solution[progress];
            if (lock.letter() == c) {
                tryIt.feedback(Correct);
                found.place((int)progress, c);
                ++progress;
                g.send("FindTheCombinationState2_PS4", Out().set("solution", utf8(solution.substr(0, progress))));
            } else {
                tryIt.feedback(Wrong);
                tryIt.style(Greyed);
                wait = 1;
                lock.input = false;
                kit.vibrate();
            }
        };
    }
    void update(float dt) override {
        lock.tick(dt);
        if (tryIt.node) kit.front(kit.of(90));              // on the middle of the lock
        if (g.timer.out() && !over) { over = true; lock.input = false; g.timer.end(); g.tv(1); }
        if (wait > 0 && (wait -= dt) <= 0) { tryIt.style(Normal); lock.input = true; }
    }
    bool step(int dx) override { if (dx && !over) lock.step(dx); return dx != 0; }
    void end() override { begun = false; lock.end(); tryIt.end(); found.end(); g.timer.end(); g.tv(1); }
    bool leaves() const override { return false; }
};

struct FindLetters : State {
    using State::State;
    Grid grid{kit, 71};
    Word given, word;
    std::vector<Grid::At> typed;
    int w = 4, h = 4, points = 0;
    double time = 60, delay = -1;
    bool sentTyped = false, sentScore = false, begun = false;
    void receive(const Json& m) override {
        if (!m["time"].isNull()) time = m["time"].asDouble();
        if (!m["grid"].isNull() && !(begun && g.timer.out())) {
            given = letters(m["grid"].asString());
            word = letters(m["word"].asString());
            w = m["width"].asInt(w);
            h = m["height"].asInt(h);
            delay = m["delay"].asDouble();
            grid.end();
            typed.clear();
            sentTyped = false;
        }
        if (!m["typed"].isNull() && begun) {                 // the points for it
            const int s = m["typed"].asInt();
            grid.freeze();
            if (s < 1) { if (!sentTyped) grid.all(Unused); }
            else {
                g.score.set(points += s);
                grid.all(Unused);
                grid.feedback(Used, typed);
            }
        }
    }
    void begin() override {
        kit.vibrate();
        points = 0;
        sentTyped = sentScore = false;
        begun = true;
        if (delay < 0) delay = 0;
        g.timer.begin(time);
        g.score.begin();
        grid.validate = [this](const Word& now, const std::vector<Grid::At>& where) {
            const bool whole = now == word;
            if (!whole && now.size() < word.size() && word.compare(0, now.size(), now) == 0) return 0;
            grid.freeze();
            typed = where;
            if (!sentTyped) g.send("FindTheLettersState_PS4", Out().set("word", utf8(word)).set("typed", whole ? 1 : 0));
            sentTyped = true;
            return whole ? 0 : (int)Wrong;
        };
    }
    void update(float dt) override {
        if (delay >= 0 && !g.timer.out() && !sentScore && (delay -= dt) < 0) grid.begin(given, w, h, false);
        if (g.timer.out() && !sentScore) {
            sentScore = true;
            grid.freeze();
            g.timer.end();
            g.send("FindTheLettersState_PS4", Out().set("score", points));
            g.tv(1);
        }
    }
    void end() override { begun = false; delay = -1; grid.end(); g.timer.end(); g.score.end(); g.tv(1); }
};

struct WordFinder : State {
    using State::State;
    Grid grid{kit, 63};
    Word given;
    std::set<Word> found;
    int w = 4, h = 4, points = 0;
    double time = 60;
    bool sent = false;
    void receive(const Json& m) override {
        if (!m["grid"].isNull()) given = letters(m["grid"].asString());
        if (!m["width"].isNull()) w = m["width"].asInt();
        if (!m["height"].isNull()) h = m["height"].asInt();
        if (!m["time"].isNull()) time = m["time"].asDouble();
    }
    void begin() override {
        kit.vibrate();
        found.clear();
        points = 0;
        sent = false;
        g.timer.begin(time);
        g.score.begin();
        grid.begin(given, w, h, true);
        grid.validate = [this](const Word& word, const std::vector<Grid::At>&) -> int {
            if (found.count(word)) return 0;
            if (word.size() < 3 || !g.words.has(word)) return Wrong;
            found.insert(word);
            g.score.set(points += (int)word.size());
            g.send("WordFinderState_PS4", Out().set("word", utf8(word)));
            return Correct;
        };
    }
    void update(float dt) override {
        grid.tick(dt);
        if (!g.timer.out() || sent) return;
        sent = true;
        grid.freeze();
        g.timer.end();
        g.send("WordFinderState_PS4", Out().set("score", points));
        g.tv(1);
    }
    void end() override { grid.end(); g.timer.end(); g.score.end(); g.tv(1); }
};

struct WordBlast : State {
    using State::State;
    Grid grid{kit, 65};
    Word given, tiles;
    int w = 4, h = 4, points = 0, version = 0;
    double time = 60, now = 0, changed = 0;
    bool sent = false;
    void receive(const Json& m) override {
        if (!m["grid"].isNull()) { given = letters(m["grid"].asString()); version = 0; tiles.clear(); }
        if (!m["width"].isNull()) w = m["width"].asInt();
        if (!m["height"].isNull()) h = m["height"].asInt();
        if (!m["time"].isNull()) time = m["time"].asDouble();
        if (!m["tiles"].isNull() && m["ver"].asInt() == version) tiles = letters(m["tiles"].asString());
    }
    void begin() override {
        kit.vibrate();
        points = 0;
        now = changed = 0;
        sent = false;
        g.timer.begin(time);
        g.score.begin();
        grid.begin(given, w, h, true);
        grid.validate = [this](const Word& word, const std::vector<Grid::At>& where) -> int {
            if (word.size() < 3 || !g.words.has(word)) return Wrong;
            g.score.set(points += (int)word.size());
            for (auto a : where) given[(size_t)(a.x + a.y * w)] = U' ';
            for (int x = 0; x < w; ++x) for (int y = h - 1, to = h - 1; y >= 0; --y) {
                char32_t& c = given[(size_t)(x + y * w)];
                if (c != U' ') { std::swap(c, given[(size_t)(x + to * w)]); --to; }
            }
            changed = now;
            tiles.clear();
            g.send("WordBlastState_PS4", Out().set("word", utf8(word)).set("grid", utf8(given)).set("ver", ++version));
            return Correct;
        };
    }
    void update(float dt) override {
        now += dt;
        grid.tick(dt);
        if (!tiles.empty() && now > changed + 0.3 && !kit.dragging() && grid.path().empty()) { grid.fall(tiles); given = tiles; tiles.clear(); }
        if (!g.timer.out() || sent) return;
        sent = true;
        grid.freeze();
        g.timer.end();
        g.send("WordBlastState_PS4", Out().set("score", points));
        g.tv(1);
    }
    void end() override { grid.end(); g.timer.end(); g.score.end(); g.tv(1); }
};

struct WordSearch : State {
    using State::State;
    Grid grid{kit, 69};
    Word given;
    Colour colour;
    std::set<std::array<int, 5>> lassos;
    int w = 8, h = 5;
    double time = 60;
    bool over = false, begun = false;
    void receive(const Json& m) override {
        if (!m["letters"].isNull()) given = letters(m["letters"].asString());
        if (!m["width"].isNull()) w = m["width"].asInt();
        if (!m["height"].isNull()) h = m["height"].asInt();
        if (!m["time"].isNull()) time = m["time"].asDouble();
        if (!m["colour"].isNull()) { colour = hexColour(m["colour"].asString()); colour.a = std::min(colour.a, 0.5f); }     // the letters stay readable
        if (m["feedback"].isNull() || !begun) return;
        const int n = (int)letters(m["word"].asString()).size();
        if (!m["score"].isNull() && m["score"].asInt() != g.score.value()) g.score.set(m["score"].asInt());
        std::vector<Grid::At> where;
        for (int i = 0; i < n; ++i) where.push_back({m["x"].asInt() + i * m["dx"].asInt(), m["y"].asInt() + i * m["dy"].asInt()});
        grid.feedback(m["feedback"].asInt(), where);
        kit.feedback(grid.node, m["feedback"].asInt());
    }
    void begin() override {
        kit.vibrate();
        lassos.clear();
        over = false;
        begun = true;
        g.timer.begin(time);
        g.score.begin();
        grid.begin(given, w, h, true);
        grid.validate = [this](const Word& word, const std::vector<Grid::At>& where) -> int {
            if (!g.words.has(word)) return Wrong;
            if (word.size() < 3 || where.size() < 2) return 0;
            const int x = where[0].x, y = where[0].y, dx = where[1].x - x, dy = where[1].y - y, n = (int)word.size();
            if (!lassos.insert({x, y, dx, dy, n}).second) return 0;
            g.send("WordSearchState_PS4", Out().set("word", utf8(word)).set("x", x).set("y", y).set("dx", dx).set("dy", dy));
            grid.lasso(where.front(), where.back(), colour);
            return 0;
        };
    }
    void update(float dt) override {
        grid.tick(dt);
        if (g.timer.out() && !over) { over = true; grid.freeze(); g.timer.end(); g.tv(1); }
    }
    void end() override { begun = false; grid.end(); g.timer.end(); g.score.end(); g.tv(1); }
};

struct LetterStack : State {
    using State::State;
    Swap stack{kit};
    Word given, word;
    int hearts = 3;
    double time = 10;
    bool begun = false, ended = false;
    void receive(const Json& m) override {
        if (!m["time"].isNull()) time = m["time"].asDouble();
        if (!m["letters"].isNull()) given = letters(m["letters"].asString());
        if (!m["end"].isNull() && begun && !ended) {
            ended = true;
            stack.over();
            g.timer.end();
            g.title("");
            g.tv(1);
        }
        if (!m["lives"].isNull()) { hearts = m["lives"].asInt(); if (begun && hearts != g.lives.value()) g.lives.set(hearts); }
        if (!m["word"].isNull()) {
            word = letters(m["word"].asString());
            if (begun && !ended) turn();
        } else if (!m["next"].isNull() && begun && !ended && word.empty()) g.title(kit.say("ID_YOU_ARE_NEXT"));
    }
    void turn() {
        stack.word(word);
        if (word.empty()) { g.timer.end(); return; }
        g.timer.begin(time);
        kit.vibrate();
        g.title("");
    }
    void begin() override {
        begun = true;
        ended = false;
        g.lives.begin(hearts);
        kit.of(19).at[0] -= 130;                            // the heart lies over the longer translations of the title
        stack.begin(given);
        g.title(kit.say("ID_WAITING_FOR_YOUR_TURN"));
        if (!word.empty()) turn();
        stack.placed = [this](int space, const Word& next) {
            if (word.empty() || ended) return;
            g.timer.end();
            g.title(kit.say("ID_WAITING_FOR_YOUR_TURN"));
            word.clear();
            stack.word({});
            stack.answer(g.words.has(next), g.puzzle);
            g.send("LetterStack2State_PS4", Out().set("word", utf8(next)).set("space", space));
        };
    }
    void update(float dt) override {
        stack.tick(dt);
        if (word.empty() || ended || !g.timer.out()) return;
        g.timer.end();
        g.title(kit.say("ID_WAITING_FOR_YOUR_TURN"));
        word.clear();
        stack.word({});
        kit.feedback(stack.node, Wrong);
        g.send("LetterStack2State_PS4", Out().set("timeout", 1));
    }
    void end() override { if (begun) kit.of(19).at[0] += 130; begun = false; word.clear(); stack.end(); g.timer.end(); g.lives.end(); g.title(""); g.tv(1); }
    bool leaves() const override { return false; }
};

struct RealOrFake : State {
    using State::State;
    Push real{kit, 78, 2}, fake{kit, 79, 1};
    int seq = 0;
    double time = 5;
    bool go = false, running = false, begun = false;
    void receive(const Json& m) override {
        if (!m["seq"].isNull()) seq = m["seq"].asInt();
        if (!m["time"].isNull()) time = m["time"].asDouble();
        if (!m["seq"].isNull()) go = true;
        if (!m["end"].isNull() && begun) g.tv(1);
    }
    void begin() override { begun = true; }
    void stop() { g.timer.end(); real.end(); fake.end(); running = go = false; }
    void answer(int c) {
        if (!running) return;
        running = false;
        g.timer.end();
        real.end();
        fake.end();
        g.send("RealOrFakeState_PS4", Out().set("seq", seq).set("answer", c));
    }
    void update(float) override {
        if (go) {
            go = false;
            running = true;
            g.timer.begin(time);
            real.begin(true);
            fake.begin(true);
            real.pressed = [this] { answer('r'); };
            fake.pressed = [this] { answer('f'); };
        }
        if (running && g.timer.out()) answer(' ');
    }
    void end() override { begun = false; stop(); g.tv(1); }
    bool leaves() const override { return false; }
};

void addRounds(Game& g, std::map<std::string, std::unique_ptr<State>>& to) {
    auto add = [&](const char* name, State* s) { to[name].reset(s); };
    add("ShowSecretWord_Device", new ShowSecret(g));
    add("ShowSecretWordDropIn_Device", new ShowSecretDropIn(g));
    add("SkipInstructionsState_Device", new SkipInstructions(g));
    add("ChooseDestinationState_Device", new Destination(g, "ChooseDestinationState_PS4"));
    add("ChooseHijackedState_Device", new Destination(g, "InFlightState_PS4"));
    add("ChooseSabotageCard_Device", new ChooseUpgrade(g));
    add("AwardedSabotageCard_Device", new AwardedUpgrade(g));
    add("AddLettersToSecretWordState_Device", new AddLetters(g));
    add("AnagramSolverState_Device", new AnagramSolver(g));
    add("DisemvoweledState_Device", new Disemvoweled(g));
    add("WordBuilderState_Device", new WordBuilder(g));
    add("ExtendItState_Device", new ExtendIt(g));
    add("WordSushi2State_Device", new WordSushi(g));
    add("PairsState_Device", new PairsGame(g));
    add("AlphabettyForgettyState_Device", new Remover(g, "AlphabettyForgettyState_PS4", 86, true));
    add("OnceRemovedState_Device", new Remover(g, "OnceRemovedState_PS4", 81, false));
    add("FindTheCombinationState2_Device", new Combination(g));
    add("FindTheLettersState_Device", new FindLetters(g));
    add("WordFinderState_Device", new WordFinder(g));
    add("WordBlastState_Device", new WordBlast(g));
    add("WordSearchState_Device", new WordSearch(g));
    add("LetterStack2State_Device", new LetterStack(g));
    add("RealOrFakeState_Device", new RealOrFake(g));
}

} // namespace wordhunters
