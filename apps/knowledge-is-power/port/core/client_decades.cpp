// What the sequel adds: a common clock, its own power plays and four challenges.
#include "client.hpp"
#include "text.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <numeric>

namespace kip {
using namespace rules;

constexpr double kSecond = 1e7;             // ticks of 100 ns
constexpr double kSyncEvery = 5;            // seconds
constexpr double kLead = 1 * kSecond;       // messages carry the time at which they were sent and count one second later
constexpr double kPatience = 5;             // seconds; a clock that does not agree must not stop the game

template <class T> static void shuffle(std::vector<T>& v) {
    for (size_t i = v.size(); i > 1; --i) std::swap(v[i - 1], v[rand() % i]);
}

// --- clock ------------------------------------------------------------------

double Client::networkTime() const { return syncTick_ > 0 ? syncTick_ + (now_ - syncArrived_) * kSecond : 0; }

void Client::tickDecades(float dt) {
    if (s_.playerId > 0 && link_.status() == ConnectionStatus::Connected && now_ - lastSync_ >= kSyncEvery) {
        lastSync_ = now_;
        send("ClientToServerTimeSyncMessage", Json::object().set("sentTick", std::floor(now_ * kSecond)));
    }
    while (!timed_.empty()) {           // in the order in which they came
        const Timed& t = timed_.front();
        const double time = networkTime();
        if (now_ - t.since < kPatience && !(time > 0 && time >= t.tick + kLead)) break;
        Timed due = std::move(timed_.front());
        timed_.pop_front();
        handle(due.type, due.msg);
    }

    if (!in(ActivityType::Trivia) || s_.paused || s_.sent) return;
    // Below a fifth of the way the slider falls back, further on it opens by itself.
    static const float keys[5][2] = {{0, -.0998f}, {.2f, 0}, {.3501f, .2022f}, {.389f, .7981f}, {1, 1}};
    for (auto& z : s_.trivia.zips) {
        if (z.held || z.open || z.share <= 0) continue;
        int k = 1;
        while (k < 4 && z.share > keys[k][0]) ++k;
        const float at = (z.share - keys[k - 1][0]) / (keys[k][0] - keys[k - 1][0]);
        const float force = keys[k - 1][1] + (keys[k][1] - keys[k - 1][1]) * std::clamp(at, 0.f, 1.f);
        const bool upright = z.direction == 1 || z.direction == 2;
        z.share += force * (z.direction >= 4 ? 3000 : 3500) * dt / (upright ? kZipReach : 2 * kZipReach);
        if (z.share >= 1) { z.share = 1; z.open = true; sound("POWER_PLAY_ZIP_END"); }
        z.share = std::max(0.f, z.share);
    }
}

// --- messages ---------------------------------------------------------------

static int paletteOf(int room, int round) {
    if (round == 5) return 200;
    if (room >= 30 && room <= 41) return 101 + room - 30;
    switch (room) {
    case 9: return 304;
    case 10: return 305;
    case 15: return 4;
    case 18: return 300;
    case 19: return 301;
    case 20: return 302;
    case 21: return 303;
    case 22: return 201;
    }
    return 1;
}

static void open(Challenge& c, const Json& m, int rounds) {
    c.id = m["ChallengeId"].asString();
    c.text = m[m["QuestionText"].type() == Json::String ? "QuestionText" : "Question"].asString();
    c.rounds = rounds;
}

bool Client::onDecades(const std::string& type, const Json& m) {
    const float limit = m["QuestionDuration"].asFloat();
    if (type == "ServerToClientTimeSyncMessage") {
        const double sent = m["clientSentTick"].asDouble(), ping = std::max(0.0, now_ * kSecond - sent) / 2;
        syncTick_ = m["serverSentTick"].asDouble() + (ping < 2 * kSecond ? ping : 0);
        syncArrived_ = now_;
    } else if (type == "ServerRoomMessage") {
        if (m["Room"].asInt() != 0) s_.room = paletteOf(m["Room"].asInt(), m["RoundType"].asInt(-1));
    } else if (type == "ServerAwaitTriviaAnsweringPhaseMessage") {
        s_.before.clear();
        for (auto& p : m["PowerPlays"].items()) if (p["Count"].asInt() > 0) s_.before.push_back({p["PowerType"].asInt(), p["Count"].asInt(), {}});
    } else if (type == "ServerBeginOrderingAnsweringPhase") {
        if (!begin(ActivityType::Order, m, Screen::Ordering, limit)) return true;
        auto& q = s_.ordering = Ordering();
        for (auto& r : m["OrderingAnswerData"].items()) {
            Ordering::Round o;
            for (auto& w : r["WordsInCorrectOrder"].items()) o.words.push_back(w.asString());
            o.layout = rand();
            q.all.push_back(o);
        }
        open(q, m, (int)q.all.size());
    } else if (type == "ServerBeginMissingLetterAnsweringPhase") {
        if (!begin(ActivityType::Letters, m, Screen::MissingLetter, limit)) return true;
        auto& q = s_.letters = MissingLetter();
        for (auto& r : m["MissingLetterAnswerData"].items()) {
            auto text = [&](const char* k) {
                if (r[k].type() != Json::Array) return toUtf16(r[k].asString());
                std::u16string all;
                for (auto& c : r[k].items()) all += toUtf16(c.asString());
                return all;
            };
            MissingLetter::Round o;
            o.logic = text("answerInfo");
            o.shown = text("finalDisplay");
            if (o.shown.empty()) o.shown = o.logic;
            const std::u16string correct = text("correct");
            o.correct = correct.empty() ? 0 : correct[0];
            o.letters = text("letters");
            q.all.push_back(o);
        }
        open(q, m, (int)q.all.size());
        if (!q.all.empty()) q.locked.assign(q.all[0].letters.size(), false);
    } else if (type == "ServerBeginEliminatingAnsweringPhase") {
        if (!begin(ActivityType::OddOneOut, m, Screen::OddOneOut, limit)) return true;
        auto& q = s_.odd = OddOneOut();
        for (auto& r : m["EliminatingAnswerData"].items()) {
            OddOneOut::Round o;
            for (auto& a : r["IncorrectAnswers"].items()) o.answers.push_back(a.asString());
            o.odd = rand() % ((int)o.answers.size() + 1);
            shuffle(o.answers);
            o.answers.insert(o.answers.begin() + o.odd, r["CorrectAnswer"].asString());
            q.all.push_back(o);
        }
        open(q, m, (int)q.all.size());
        if (!q.all.empty()) q.locked.assign(q.all[0].answers.size(), false);
    } else if (type == "ServerBeginMatchingAnsweringPhase") {
        if (!begin(ActivityType::Match, m, Screen::Matching, limit)) return true;
        auto& q = s_.matching = Matching();
        std::vector<int> faces(Matching::kFaces);
        std::iota(faces.begin(), faces.end(), 0);
        for (auto& r : m["MatchingData"].items()) {
            const size_t i = q.all.size() % faces.size();
            if (i == 0) shuffle(faces);         // every side is the right one once in five rounds
            q.all.push_back({r["QuestionText"].asString(), r["AnswerText"].asString(), faces[i]});
        }
        for (auto& d : m["DummyAnswerData"].items()) q.dummies.push_back(d.asString());
        shuffle(q.dummies);
        if (q.dummies.size() > Matching::kFaces - 1) q.dummies.resize(Matching::kFaces - 1);
        open(q, m, (int)q.all.size());
    } else if (type == "ServerToClientRequestOrderingAnswer") { if (in(ActivityType::Order)) sendChallenge(); }
    else if (type.find("Request") != std::string::npos && type.find("MissingLetterAnswer") != std::string::npos) { if (in(ActivityType::Letters)) sendChallenge(); }
    else if (type.find("Request") != std::string::npos && type.find("EliminatingAnswer") != std::string::npos) { if (in(ActivityType::OddOneOut)) sendChallenge(); }
    else if (type.find("Request") != std::string::npos && type.find("MatchingAnswer") != std::string::npos) { if (in(ActivityType::Match)) sendChallenge(); }
    else return false;
    return true;
}

// --- power plays ------------------------------------------------------------

void Client::beginEffects(const Json& plays) {
    auto& t = s_.trivia;
    const int n = (int)t.answers.size();
    int levels[64] = {};
    for (auto& p : plays.items()) if (int k = p["PowerType"].asInt(); k > 0 && k < 64) levels[k] += std::max(0, p["Count"].asInt());
    auto level = [&](int type) { return std::min(levels[type], 5); };

    if (int l = level(kLockdown)) {
        static const std::vector<int> points[7] = {{1, 2}, {3, 4}, {5}, {7, 8}, {6, 9, 10}, {11, 12, 13, 15}, {14}};
        std::vector<int> chains(7);
        std::iota(chains.begin(), chains.end(), 0);
        shuffle(chains);
        std::vector<int> free[7];
        for (int c = 0; c < 7; ++c) free[c] = points[c];
        const int count = 2 + l;            // each on another chain, as long as there are enough
        for (int i = 0; (int)t.locks.size() < count && i < 70; ++i) {
            auto& f = free[chains[i % 7]];
            if (f.empty()) continue;
            const int k = rand() % (int)f.size();
            t.locks.push_back({chains[i % 7] + 1, f[k], -1});
            f.erase(f.begin() + k);
        }
    }
    if (int l = level(kBug)) {
        t.bug.level = l;
        t.bug.steps = 1 + l;
        std::vector<int> starts;
        for (int i = 0; i < kBugPlaces; ++i) if (i < 4 || i > 6) starts.push_back(i);
        t.bug.path = {starts[rand() % starts.size()]};
        while ((int)t.bug.path.size() < t.bug.steps) {
            const float* at = kBugPlace[t.bug.path.back()];
            std::vector<int> far;
            for (int i = 0; i < kBugPlaces; ++i) if (std::hypot(kBugPlace[i][0] - at[0], kBugPlace[i][1] - at[1]) >= 600) far.push_back(i);
            t.bug.path.push_back(far[rand() % far.size()]);
        }
        sound("POWER_PLAY_SCRAMBLE_APPEAR");
    }
    if (int l = level(kZip)) {
        static const signed char ways[5][4] = {{0, 0, 0, 0}, {3, 0, 3, 0}, {3, 0, 2, 1}, {0, 3, 7, 5}, {6, 4, 7, 5}};
        t.zips.resize(n);
        for (int i = 0; i < n; ++i) t.zips[i].direction = ways[l - 1][i % 4];
    }
    t.scatter = level(kLetterScatter);
    t.disco = level(kDisco);
    if (levels[kFiftyFifty] && t.correct >= 0)
        for (int i = 0; i < n; ++i) t.hidden[i] = i != t.correct && i != 3 - t.correct;     // the opposite corner stays
}

void Client::tapLock(int i) {
    auto& t = s_.trivia;
    if (!in(ActivityType::Trivia) || inputBlocked() || t.bugged() || i < 0 || i >= (int)t.locks.size() || t.locks[i].opened >= 0) return;
    t.locks[i].opened = s_.clock.elapsed;
    sound("POWER_PLAY_LOCKDOWN_CLICK");
    if (std::all_of(t.locks.begin(), t.locks.end(), [](const Lock& l) { return l.opened >= 0; })) t.unlockedAt = s_.clock.elapsed;
}

void Client::tapBug() {
    auto& b = s_.trivia.bug;
    if (!in(ActivityType::Trivia) || inputBlocked() || !s_.trivia.bugged() || b.walked(s_.clock.elapsed) < 1) return;
    ++b.pressed;
    b.pressedAt = s_.clock.elapsed;
    sound(b.pressed < b.steps ? "POWER_PLAY_BUG_TAP" : "POWER_PLAY_SCRAMBLE_FINISHED");
}

void Client::holdZip(int i, bool held) {
    auto& t = s_.trivia;
    if (i < 0 || i >= (int)t.zips.size() || t.zips[i].open) return;
    if (held && (!in(ActivityType::Trivia) || inputBlocked() || t.locked() || t.bugged() || t.paint[i] > 0)) return;
    t.zips[i].held = held;
}

void Client::pullZip(int i, float share) {
    auto& t = s_.trivia;
    if (i < 0 || i >= (int)t.zips.size() || !t.zips[i].held) return;
    if (!in(ActivityType::Trivia) || inputBlocked()) { t.zips[i].held = false; return; }
    t.zips[i].share = std::clamp(share, 0.f, 1.f);
    if (share >= 1) { t.zips[i].open = true; t.zips[i].held = false; sound("POWER_PLAY_ZIP_END"); }
}

// --- challenges -------------------------------------------------------------

static Challenge* running(GameState& s) {
    switch (s.activity) {
    case ActivityType::Order: return &s.ordering;
    case ActivityType::Letters: return &s.letters;
    case ActivityType::OddOneOut: return &s.odd;
    case ActivityType::Match: return &s.matching;
    default: return nullptr;
    }
}

void Client::block(Challenge& c, bool correct, float seconds) {
    c.lastCorrect = correct;
    c.since = s_.clock.elapsed;
    c.blockedUntil = s_.clock.elapsed + seconds;
    if (!correct) return;
    ++c.score;
    send("ClientToServerOngoingChallengeMessage", Json::object().set("CorrectAnswerCount", c.score));
}

// Ends the block after an answer.
void Client::nextRound() {
    Challenge* c = running(s_);
    if (!c) return;
    if (c->rounds == 0) { sendChallenge(); return; }
    if (c->blockedUntil <= 0 || s_.clock.elapsed < c->blockedUntil) return;
    c->blockedUntil = 0;
    if (s_.activity == ActivityType::Order) s_.ordering.linked.clear();
    if (s_.activity == ActivityType::OddOneOut) s_.odd.chosen = -1;
    if (s_.activity == ActivityType::Match) s_.matching.chosen = -1;
    if (s_.activity == ActivityType::Letters) s_.letters.last = -1;
    if (!c->lastCorrect) return;
    ++c->current;
    c->since = s_.clock.elapsed;
    if (c->done()) { sendChallenge(); return; }
    if (s_.activity == ActivityType::Letters) s_.letters.locked.assign(s_.letters.all[c->current].letters.size(), false);
    if (s_.activity == ActivityType::OddOneOut) {
        s_.odd.locked.assign(s_.odd.all[c->current].answers.size(), false);
        sound("CHALLENGE_ELIMINATING_SLIDE_IN");
    }
    if (s_.activity == ActivityType::Match) {
        std::fill(std::begin(s_.matching.locked), std::end(s_.matching.locked), false);
        sound("CHALLENGE_MATCHING_NEW_ANSWER_APPEAR");
    }
}

void Client::sendChallenge() {
    Challenge* c = running(s_);
    if (s_.sent || !c) return;
    const int score = c->score;
    switch (s_.activity) {
    case ActivityType::Order: send("ClientToServerOrderingAnswer", Json::object().set("ClientOrderingCorrectAnswerCount", score)); break;
    case ActivityType::Letters: send("PrototypeClientToServerMissingLetterAnswer", Json::object().set("ClientMissingLetterCorrectAnswerCount", score)); break;
    case ActivityType::OddOneOut: send("ClientToServerEliminatingAnswer", Json::object().set("AnswerCount", score)); break;
    default: send("ClientToServerMatchingAnswer", Json::object().set("AnswerCount", score));
    }
    s_.sent = true;
    idle();
}

void Client::beginOrder(int word) {
    auto& q = s_.ordering;
    if (!in(ActivityType::Order) || inputBlocked() || q.done()) return;
    q.dragging = true;
    q.linked.clear();
    extendOrder(word);
}

void Client::extendOrder(int word) {
    auto& q = s_.ordering;
    if (!in(ActivityType::Order) || inputBlocked() || !q.dragging || q.done()) return;
    const int count = (int)q.all[q.current].words.size();
    if (word < 0 || word >= count || std::find(q.linked.begin(), q.linked.end(), word) != q.linked.end()) return;
    q.linked.push_back(word);
    if (word != (int)q.linked.size() - 1) {
        q.dragging = false;
        sound("CHALLENGE_CHAINING_INCORRECT");
        block(q, false, kOrderWrongBlock);
    } else if ((int)q.linked.size() == count) {
        q.dragging = false;
        sound("CHALLENGE_CHAINING_CORRECT");
        sound("CHALLENGE_CHAINING_SUCCESS");
        block(q, true, kOrderCorrectBlock);
    } else sound("CHALLENGE_CHAINING_CORRECT");
}

void Client::endOrder() {
    auto& q = s_.ordering;
    if (q.dragging) q.linked.clear();
    q.dragging = false;
}

void Client::holdLetter(int i) {
    auto& q = s_.letters;
    if (!in(ActivityType::Letters)) return;
    if (i >= 0 && (inputBlocked() || i >= (int)q.locked.size() || q.locked[i])) return;
    q.held = i;
    q.heldSince = s_.clock.elapsed;
}

void Client::chooseLetter(int i) {
    auto& q = s_.letters;
    q.held = -1;
    if (!in(ActivityType::Letters) || inputBlocked() || q.done() || i < 0 || i >= (int)q.locked.size() || q.locked[i]) return;
    const auto& r = q.all[q.current];
    const bool ok = r.letters[i] == r.correct;
    q.last = i;
    q.locked[i] = !ok;
    sound(ok ? "CHALLENGE_COMPLETING_CORRECT" : "CHALLENGE_COMPLETING_INCORRECT");
    block(q, ok, ok ? kLetterCorrectBlock : kLetterWrongBlock);
}

void Client::chooseOdd(int i) {
    auto& q = s_.odd;
    if (!in(ActivityType::OddOneOut) || inputBlocked() || q.done() || i < 0 || i >= (int)q.locked.size() || q.locked[i]) return;
    const bool ok = i == q.all[q.current].odd;
    q.chosen = i;
    q.locked[i] = !ok;
    sound(ok ? "CHALLENGE_ELIMINATING_CORRECT" : "CHALLENGE_ELIMINATING_INCORRECT");
    block(q, ok, ok ? kOddCorrectBlock : kOddWrongBlock);
}

void Client::chooseFace(int f) {
    auto& q = s_.matching;
    if (!in(ActivityType::Match) || inputBlocked() || q.done() || f < 0 || f >= Matching::kFaces || q.locked[f]) return;
    const bool ok = f == q.all[q.current].face;
    q.chosen = f;
    q.locked[f] = !ok;
    sound(ok ? "CHALLENGE_MATCHING_CORRECT" : "CHALLENGE_MATCHING_INCORRECT");
    block(q, ok, ok ? kMatchCorrectBlock : kMatchWrongBlock);
}

} // namespace kip
