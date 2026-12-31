// The games for one player, which need no PS4: put the letters in order, and find a word that was shown.
#include "game.hpp"
#include "../../../knowledge-is-power/port/core/text.hpp"

#include <algorithm>

namespace wordhunters {

namespace {

struct Goal { int bronze, silver, gold; };
constexpr Goal kAnagram{5, 10, 25}, kFind[5] = {{15, 20, 25}, {10, 15, 20}, {5, 10, 15}, {5, 10, 15}, {3, 5, 10}};
struct Size { int w, h, least, most; } constexpr kSize[5] = {{3, 3, 5, 5}, {4, 3, 5, 5}, {4, 4, 5, 6}, {5, 4, 5, 6}, {5, 5, 6, 6}};

struct Kind { bool find; const char *name, *menu, *play; int root, levels[5]; };
constexpr Kind kKinds[2] = {
    {false, "AnagramSolver", "Choose1pDifficultyAnagramSolver_Device", "AnagramSolver1pState_Device", 229, {238, 255, 272, 289, 306}},
    {true, "FindTheLetters", "Choose1pDifficultyFindTheLetters_Device", "FindTheLetters1pState_Device", 323, {332, 349, 366, 383, 400}}};

Goal goal(bool find, int level) { return find ? kFind[level] : kAnagram; }
std::string key(const Kind& k, int level) { return k.name + std::to_string(level + 1); }

// The objects of a row of stars, by the beginnings of their names.
struct Stars { Node *medal[3] = {}, *text[3] = {}, *best = nullptr, *play = nullptr, *name = nullptr; };
Stars stars(Node& row) {
    Stars s;
    static const char* const names[3] = {"PF_BronzeStar", "PF_SilverStar", "PF_GoldStar"};
    row.each([&](Node& n) {
        for (int i = 0; i < 3; ++i) if (n.name.rfind(names[i], 0) == 0) {
            s.medal[i] = &n;
            n.each([&](Node& k) { if (k.text) s.text[i] = &k; });
        }
        if (n.name.rfind("PF_PersonalBestStar", 0) == 0) n.each([&](Node& k) { if (k.text) s.best = &k; });
        if (n.name == "PF_Play") s.play = &n;
        if (n.name.rfind("LevelText", 0) == 0) s.name = &n;
    });
    return s;
}

} // namespace

struct ChooseGame : State {
    using State::State;
    Cards cards{kit, 97, "AorBCardPattern"};
    void begin() override {
        const Json& s = cards.s;
        cards.add(Kit::number(s["prefab_a"]), s["X_A"].asFloat(), s["Y_Offset"].asFloat(), s["CardScale"].asFloat(1), 0, 0);
        cards.add(Kit::number(s["prefab_b"]), s["X_B"].asFloat(), s["Y_Offset"].asFloat(), s["CardScale"].asFloat(1), 0, 1);
        cards.chosen = [this](int c) { kit.later(this, 1, [this, c] { g.go(kKinds[c].menu); }); };
    }
    void end() override { cards.end(); }
    void back() override { g.go("MainMenuState_Device"); }
};

struct SoloGame;

struct ChooseLevel : State {
    ChooseLevel(Game& game, const Kind& k) : State(game), kind(k) {}
    const Kind& kind;
    std::vector<std::pair<int, int>> awarded;               // level, medal: shown one after another
    float hide = 0;
    void row(int level) {
        Node& n = kit.of(kind.levels[level]);
        const Stars s = stars(n);
        const Goal t = goal(kind.find, level);
        const int goals[3] = {t.bronze, t.silver, t.gold}, best = g.settings.best[key(kind, level)];
        const bool open = level == 0 || g.settings.best[key(kind, level - 1)] >= goal(kind.find, level - 1).bronze;
        kit.style(n, open ? Normal : Greyed);
        for (int i = 0; i < 3; ++i) {
            const bool now = std::find(awarded.begin(), awarded.end(), std::make_pair(level, i)) != awarded.end();
            const bool have = best >= goals[i] && !now;
            if (s.medal[i] && have) kit.style(*s.medal[i], Highlight);
            if (s.text[i]) { s.text[i]->say(std::to_string(goals[i])); s.text[i]->show(open && !have && (i == 0 || best >= goals[i - 1])); }
        }
        if (s.best) s.best->say(best ? std::to_string(best) : "");
        if (s.play) s.play->show(open);
        if (!open) { kit.off(n); return; }
        Hands& h = kit.on(n);
        Node* me = &n;
        h.press = [this, me, level] { kit.feedback(*me, Pressed); play(level); };
        h.rank = 1 + level;
    }
    void play(int level);
    void begin() override {
        kit.forget(this);
        kit.of(kind.root).show(true);
        for (int i = 0; i < 5; ++i) row(i);
        float at = 1;
        for (auto a : awarded) {
            kit.later(this, at, [this, a] {
                awarded.erase(std::remove(awarded.begin(), awarded.end(), a), awarded.end());
                row(a.first);
                if (a.first < 4 && a.second == 0) row(a.first + 1);
                if (Node* m = stars(kit.of(kind.levels[a.first])).medal[a.second]) kit.feedback(*m, Appear);
            });
            at += 0.5f;
        }
    }
    void update(float) override { g.tv(0); }                // it lies where the television does
    void end() override {
        awarded.clear();
        for (int l : kind.levels) kit.off(kit.of(l));
        kit.later(&kind, 1, [this] { if (g.shown() != kind.menu) kit.of(kind.root).show(false); });
    }
    void back() override { g.go("Choose1pGame_Device"); }
};

struct SoloGame : State {
    SoloGame(Game& game, const Kind& k) : State(game), kind(k), score(k.find ? game.score : game.score2) {}
    const Kind& kind;
    Score& score;
    int level = 0, points = 0, best = 0, start = 0, stage = 0;
    float time = 0;
    void go(int s) { stage = s; time = 0; }
    void enter() {
        g.language(g.own);
        points = 0;
        best = start = g.settings.best[key(kind, level)];
        score.begin();
        Node& row = kit.of(215);
        kit.forget(&row);
        row.show(true);
        kit.style(row, Normal);
        const Stars s = stars(row);
        const Goal t = goal(kind.find, level);
        const int goals[3] = {t.bronze, t.silver, t.gold};
        for (int i = 0; i < 3; ++i) {
            if (s.medal[i] && best >= goals[i]) kit.style(*s.medal[i], Highlight);
            if (s.text[i]) { s.text[i]->say(std::to_string(goals[i])); s.text[i]->show(best < goals[i] && (i == 0 || best >= goals[i - 1])); }
        }
        if (s.best) s.best->say(best ? std::to_string(best) : "");
    }
    void point() {
        score.set(++points);
        if (points <= best) return;
        best = points;
        g.settings.best[key(kind, level)] = best;
        const Stars s = stars(kit.of(215));
        const Goal t = goal(kind.find, level);
        const int goals[3] = {t.bronze, t.silver, t.gold};
        for (int i = 0; i < 3; ++i) if (points == goals[i]) {
            if (s.medal[i]) { kit.feedback(*s.medal[i], Appear); kit.style(*s.medal[i], Highlight); }
            if (s.text[i]) s.text[i]->show(false);
            if (i < 2 && s.text[i + 1]) s.text[i + 1]->show(true);
        }
        if (s.best) s.best->say(std::to_string(best));
    }
    void over() {
        auto& menu = g.state<ChooseLevel>(kind.menu);
        const Goal t = goal(kind.find, level);
        const int goals[3] = {t.bronze, t.silver, t.gold};
        for (int i = 0; i < 3; ++i) if (start < goals[i] && best >= goals[i]) menu.awarded.push_back({level, i});
        start = best;
        g.go(kind.menu);
    }
    void leave() {
        kit.device.remember();
        score.end();
        g.timer.end();
        g.solo("");
        g.title("");
        Node& row = kit.of(215);
        kit.later(&row, 0.5f, [&row] { row.show(false); });
        g.tv(1);
    }
    void back() override { over(); }
};

struct AnagramSolo : SoloGame {
    explicit AnagramSolo(Game& game) : SoloGame(game, kKinds[0]) {}
    Row row{kit, 56};
    Push tick{kit, 94, 0}, cross{kit, 95, 0};
    std::vector<std::pair<Word, Word>> puzzles;             // the word, and its letters in the order of the puzzle
    size_t next = 0;
    enum { Teach, Wait, Play, Right, WrongOne, Solve, Leave };
    void begin() override {
        kit.vibrate();
        enter();
        puzzles.clear();
        const std::string list = g.words.list(std::to_string(level + 5));
        for (size_t at = 0; at < list.size();) {
            const size_t end = std::min(list.find('\n', at), list.size());
            const Word line = letters(kip::toUpper(list.substr(at, end - at)));
            const size_t gap = line.find(U' ');
            if (gap != Word::npos) puzzles.push_back({line.substr(gap + 1), line.substr(0, gap)});
            at = end + 1;
        }
        for (size_t i = puzzles.size(); i > 1; --i) std::swap(puzzles[i - 1], puzzles[(size_t)kit.chance(0, (int)i - 1)]);
        next = 0;
        go(level == 0 ? Teach : Wait);
    }
    void update(float dt) override {
        time += dt;
        row.tick(dt);
        switch (stage) {
            case Teach:
                if (time > 0.5f) g.solo(kit.say("ID_GAME_INSTRUCTIONS_ANAGRAM_SOLVER_1IPLAYER_A"));
                if (time > 3) { g.solo(""); go(Wait); }
                break;
            case Wait:
                if (time < 1) break;
                if (next >= puzzles.size()) { over(); return; }
                row.begin(puzzles[next].second, false);
                g.timer.begin(30);
                go(Play);
                break;
            case Play:
                if (row.entered) {
                    const Word w = row.entry();
                    g.timer.pause(true);
                    if (w == puzzles[next].first || g.words.has(w)) {
                        row.finished(false);
                        point();
                        kit.feedback(row.node, Correct);
                        tick.begin(true);
                        go(Right);
                    } else miss(false);
                } else if (g.timer.out()) miss(true);
                break;
            case Right: if (time > 1) { tick.end(); row.end(); ++next; go(Wait); } break;
            case WrongOne: if (time > 1) { row.solve(puzzles[next].first, 160, 0); go(Solve); } break;
            case Solve: if (row.solving()) time = 0; else if (time > 1) { cross.end(); row.end(); go(Leave); } break;
            case Leave: if (time > 1) over(); break;
            default: break;
        }
    }
    void miss(bool late) {
        row.finished(true);
        if (late) g.timer.end();
        kit.feedback(row.node, Wrong);
        cross.begin(true);
        go(WrongOne);
    }
    void end() override { row.end(); tick.end(); cross.end(); leave(); }
};

struct FindSolo : SoloGame {
    explicit FindSolo(Game& game) : SoloGame(game, kKinds[1]) {}
    Show show{kit, 72};
    Grid grid{kit, 71};
    std::vector<Word> list;
    Word word, given;
    enum { Pause, TeachA, Look, Before, TeachB, Play, Right, WrongOne };
    void begin() override {
        kit.vibrate();
        enter();
        const Size& s = kSize[level];
        list.clear();
        const std::string easy = g.words.list("easy");
        for (size_t at = 0; at < easy.size();) {
            const size_t end = std::min(easy.find('\n', at), easy.size());
            const Word w = letters(easy.substr(at, end - at));
            if ((int)w.size() >= s.least && (int)w.size() <= s.most) list.push_back(w);
            at = end + 1;
        }
        g.timer.begin(60);
        grid.validate = [this](const Word& now, const std::vector<Grid::At>& where) -> int {
            if (now.size() < word.size() && word.compare(0, now.size(), now) == 0) return 0;
            const bool right = now == word;
            grid.freeze();
            if (right) { grid.all(Unused); grid.feedback(Used, where); point(); } else grid.all(Unused);
            go(right ? Right : WrongOne);
            return right ? Correct : Wrong;
        };
        go(level == 0 ? TeachA : Pause);
    }
    void puzzle() {
        const Size& s = kSize[level];
        const size_t i = (size_t)kit.chance(0, (int)list.size() - 1);
        word = list[i];
        list.erase(list.begin() + (long)i);
        given = word + chooseLetters(kit, std::max(0, s.w * s.h - (int)word.size()), g.puzzle, word);
        for (size_t k = given.size(); k > 1; --k) std::swap(given[k - 1], given[(size_t)kit.chance(0, (int)k - 1)]);
    }
    void update(float dt) override {
        time += dt;
        if (g.timer.out()) { over(); return; }
        const Size& s = kSize[level];
        switch (stage) {
            case TeachA:
                g.timer.pause(true);
                if (time > 0.5f) g.solo(kit.say("ID_GAME_INSTRUCTIONS_FIND_THE_LETTERS_1PLAYER_A"));
                if (time > 3) { g.solo(""); go(Pause); time = 1; }
                break;
            case Pause:
                g.timer.pause(true);
                if (time < 0.5f) break;
                if (list.empty()) { over(); return; }
                puzzle();
                show.begin(word);
                go(Look);
                break;
            case Look: if (time > 2) { show.end(); go(level == 0 && points == 0 ? TeachB : Before); } break;
            case TeachB:
                if (time > 0.5f) g.solo(kit.say("ID_GAME_INSTRUCTIONS_FIND_THE_LETTERS_1PLAYER_B"));
                if (time > 3) { g.solo(""); go(Before); time = 1; }
                break;
            case Before:
                if (time < 0.5f) break;
                g.timer.pause(false);
                grid.begin(given, s.w, s.h, false);
                go(Play);
                break;
            case Right: g.timer.pause(true); if (time > 0.8f) { grid.end(); go(Pause); } break;
            case WrongOne: g.timer.pause(true); if (time > 1) { grid.end(); go(level == 0 && points == 0 ? TeachA : Pause); } break;
            default: break;
        }
    }
    void end() override { show.end(); grid.end(); leave(); }
};

void ChooseLevel::play(int level) { g.state<SoloGame>(kind.play).level = level; g.go(kind.play); }

void addSolo(Game& g, std::map<std::string, std::unique_ptr<State>>& to) {
    to["Choose1pGame_Device"].reset(new ChooseGame(g));
    for (const Kind& k : kKinds) to[k.menu].reset(new ChooseLevel(g, k));
    to[kKinds[0].play].reset(new AnagramSolo(g));
    to[kKinds[1].play].reset(new FindSolo(g));
}

} // namespace wordhunters
