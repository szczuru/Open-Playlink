// Game-side state shown by the UI. Numeric values match the original enums.
#pragma once
#include "edition.hpp"
#include "paint.hpp"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace kip {

enum class Screen {
    Initial = 1, JoinedGame = 3, NameEntry = 4, Trivia = 8, CategorySelect = 9, PowerPlay = 10,
    ConfirmProfile = 15, Avatar = 18, Overrule = 19, Guesstimate = 20, Sorting = 21, Linking = 22,
    Ordering = 23, MissingLetter = 24, Matching = 25, OddOneOut = 26,        // Decades only
    Holding = 30, LookAtTv = 33, Continue = 40,
    Portrait = 118,     // second half of the original's screen 18
};

enum class ActivityType {
    None = 0, Trivia = 10, Guess = 20, Sort = 30, Link = 50, Order = 60, Letters = 70, OddOneOut = 80, Match = 90, PowerPlay = 100, Category = 200, Overrule = 300,
};

enum class PlayingStage { None = 0, InActivity = 1, Prompting = 2, Holding = 3 };
enum class SetupStage { WaitAfterJoining = 1, CreatingProfile = 2, WaitToSubmit = 3, PromptingStart = 4, Submitted = 5 };

enum PowerType {
    kBet = 1, kDuel = 2, kBuddyUp = 3, kFreeze = 4, kBomb = 5, kConceal = 6, kPaint = 7, kFlashpoints = 8,
    kMask = 9, kPaintFreeze = 10, kFreezeBomb = 11, kPaintConceal = 12,
    // Decades
    kLockdown = 20, kZip = 22, kBug = 24, kBeatBox = 25, kFiftyFifty = 26, kLetterScatter = 28, kDisco = 29, kDoubleTrouble = 40,
};
enum RoundType { kRoundFinal = 5 };

namespace rules {   // constants of the original game
constexpr float kInteractionTime = 1.5f;
constexpr float kWrongAnswerBlock = 1.f;
constexpr float kBombBlock = 2.f;
constexpr float kLinkCorrectBlock = 0.5f;
constexpr float kLinkWrongBlock = 0.75f;
constexpr float kStartHold = 2.f;
constexpr float kContinueRepeat = 2.f;
constexpr float kProfileSubmitDelay = 2.f;
constexpr int kFreezeBarriersPerPlay = 5;
constexpr float kBombSpeed = kDecades ? 450.f : 900.f;     // units per second
constexpr float kBombFuse = kDecades ? 0.5f : 0.f;         // nothing explodes earlier
constexpr float kBombRadius = 586 * 0.41f / 2;  // units
constexpr float kBombThrobFrequency = 0.5681818f, kBombThrobMin = 1.f, kBombThrobMax = 1.24f;
int bombCount(int plays);                       // 6, 8, 10, 11, 12 for 1..5 plays
constexpr float kOrderCorrectBlock = 0.4f, kOrderWrongBlock = 0.1f;
constexpr float kLetterCorrectBlock = 0.5f, kLetterWrongBlock = 1.f, kLetterShown = 0.2f;
constexpr float kOddCorrectBlock = 1.f, kOddWrongBlock = 1.4f;
constexpr float kMatchCorrectBlock = 0.5f, kMatchWrongBlock = 1.75f;
constexpr float kBugSpeed = 4000.f;             // units per second
constexpr int kBugPlaces = 11;
extern const float kBugPlace[kBugPlaces][2];
constexpr float kZipReach = 450.f, kZipRise = 116.f;        // from the middle to the end of a zip, units
void zipAcross(int direction, float& x, float& y);          // the way of its slider, from the middle to the end
int guessSteps(float min, float max, float interval);
float guessValue(float share, float min, float max, float interval);
}

struct Clock {      // time of the running activity
    float limit = 0, elapsed = 0, interactionLimit = 0;
    float left() const { return elapsed < limit ? limit - elapsed : 0; }
    bool interacting() const { return interactionLimit > elapsed; }
};

struct Answer { std::string text; int displayIndex = 0; bool correct = false; };
struct PowerPlayUse { int type = 0, count = 0; std::vector<int> culprits; };
struct PlayerSlot {
    int slot = 0;
    std::string name, image;
    Colour colour;
    bool self = false, away = false;
};

struct PaintBit {       // a small splat that belongs to a layer, not to a single answer
    int layer = 0, index = 0;
    bool visible = true;
    WipeTable wipe{rules::kPaintBitGrid};
};

struct Lock { int chain = 0, point = 0; float opened = -1; };       // chain 1..7, point 1..15
struct Bug {
    int steps = 0, pressed = 0, level = 0;
    std::vector<int> path;          // places it runs through
    float pressedAt = -10;
    float walked(float now) const;  // 0..1 of the way to its present place
};
struct Zip {
    int direction = 0;              // see rules::zipAcross
    float share = 0;                // of the way
    bool held = false, open = false;
};

struct Trivia {
    std::string id, text;
    std::vector<Answer> answers;
    std::vector<PlayerSlot> players;
    bool finale = false;
    int correct = -1, chosen = -1, wrongAnswers = 0;
    std::vector<bool> consumed;
    int iceLayers = 0, paintLayers = 0, concealPlays = 0;
    std::vector<int> ice, paint;                // layers left on every answer
    std::vector<WipeTable> wipe;                // top paint layer of every answer
    std::vector<int> paintLayout;               // layout of every layer, bottom first
    std::vector<PaintBit> bits;
    std::vector<std::string> paintFaces, iceFaces;      // portraits of the attackers, one per play
    std::vector<float> iceHit;                  // time of the last tap, below 0 = none
    std::vector<int> bombOwner;                 // attacker index of every bomb
    std::vector<float> bombBlockUntil;          // 0 = not exploded
    int bombsTouched = 0;
    float blockedUntil = 0;
    std::vector<std::vector<int>> redacted;     // characters removed, indices without whitespace
    // Decades
    std::vector<Lock> locks;
    float unlockedAt = -1;
    Bug bug;
    std::vector<Zip> zips;                      // one per answer, or none
    std::vector<bool> hidden;                   // by fifty-fifty
    int scatter = 0, disco = 0;                 // levels
    bool locked() const { return !locks.empty() && unlockedAt < 0; }
    bool bugged() const { return bug.pressed < bug.steps; }
};

struct Guess {
    std::string id, text, unit;
    float min = 0, max = 1, interval = 1, share = 0.5f, value = 0;
};

struct SortAnswer { std::string text, id; int direction = 0, chosen = 0; };
struct Sorting {
    std::string id, text, leftLabel, leftId, rightLabel, rightId;
    std::vector<SortAnswer> answers;
    int current = 0;
    bool dragging = false;
};

struct LinkAnswer {
    std::string text, id;
    int match = -1;
    bool top = false;
    int slot = -1;          // 0-2 top row, 3-5 bottom row, -1 not displayed
    bool linked = false;
};
struct LinkRecord { std::string from, to; bool correct; };
struct Linking {
    std::string id, text;
    std::vector<LinkAnswer> answers;
    std::vector<LinkRecord> records;
    int first = -1;
    float blockedUntil = 0;
    int lastA = -1, lastB = -1;     // shown until blockedUntil
    bool lastCorrect = false;
};

// The four challenges of Decades. Each goes on to the next round after a short block.
struct Challenge {
    std::string id, text;
    int current = 0, score = 0, rounds = 0;
    float blockedUntil = 0, since = 0;          // `since`: beginning of the block or of the round
    bool lastCorrect = false;
    bool done() const { return current >= rounds; }
};
struct Ordering : Challenge {
    struct Round { std::vector<std::string> words; int layout = 0; };
    std::vector<Round> all;
    std::vector<int> linked;
    bool dragging = false;
};
struct MissingLetter : Challenge {
    struct Round { std::u16string logic, shown; char16_t correct = 0; std::u16string letters; };
    std::vector<Round> all;
    std::vector<bool> locked;
    int held = -1, last = -1;
    float heldSince = 0;
};
struct OddOneOut : Challenge {
    struct Round { std::vector<std::string> answers; int odd = 0; };
    std::vector<Round> all;
    std::vector<bool> locked;
    int chosen = -1;
};
struct Matching : Challenge {
    static constexpr int kFaces = 5;
    struct Round { std::string question, answer; int face = 0; };
    std::vector<Round> all;
    std::vector<std::string> dummies;
    bool locked[kFaces] = {};
    int chosen = -1;
    std::string answer(int face) const;         // what the side of the prism says in this round
};

struct Category { std::string text; int door = 0, type = 0; };
struct CategorySelect { std::vector<Category> choices; int chosen = -1; };

struct Ability {
    int index = 0, type = 0, target = 0, targetCount = 0;
    std::vector<int> valid;
    bool isNew = false;
    int second = 0;                 // double trouble joins two
    bool targetsAll() const { return (target == 4 || target == 5) && targetCount > 1; }
};
struct AbilitySelect {
    std::vector<Ability> abilities;
    std::vector<PlayerSlot> players;
    int chosen = -1;                // position in abilities
    std::vector<int> targets;       // player slot indices
};

enum class OverruleStatus { NotActive = 1, Active = 2, Attempting = 3, Accepted = 4, Rejected = 5 };
struct Overrule { OverruleStatus status = OverruleStatus::NotActive; Category category; std::string winner; };

struct Popup {
    bool open = false;
    std::string text, button;       // localisation keys
};

struct GameState {
    Screen screen = Screen::Initial;
    double screenSince = 0;
    PlayingStage stage = PlayingStage::None;
    SetupStage setup = SetupStage::WaitAfterJoining;
    ActivityType activity = ActivityType::None;
    Clock clock;
    bool sent = false, paused = false;

    int playerId = -1, slot = -1;
    bool inGame = false;
    std::string name, selectedAvatar, lockedAvatar, holdingText;
    std::map<std::string, bool> avatarAvailable;
    Colour playerColour{0.55f, 0.35f, 0.85f, 1}, background{0.16f, 0.12f, 0.3f, 1}, primary, secondary;
    bool rainbow = false;
    int room = 3;                   // palette of the screens in Decades
    std::vector<PowerPlayUse> before;           // power plays against the player, shown while the question is on its way

    bool startMode = false, startHeld = false, continuePressed = false;
    float startProgress = 0;        // 0..1

    bool factOpen = false;
    int factNumber = 0;
    Popup popup;

    Trivia trivia;
    Guess guess;
    Sorting sorting;
    Linking linking;
    Ordering ordering;
    MissingLetter letters;
    OddOneOut odd;
    Matching matching;
    CategorySelect category;
    AbilitySelect ability;
    Overrule overrule;
};

} // namespace kip
