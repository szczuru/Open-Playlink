// The puzzles and their parts, as on the phone: letters to arrange, grids to draw words in, the lock, the keyboard, cards, clock and points.
#pragma once
#include "kit.hpp"

namespace wordhunters {

// Lists of words from the user's APK.
class Dictionary {
public:
    explicit Dictionary(std::string folder) : folder_(std::move(folder)) {}
    void language(const std::string& l);                    // "" for the languages without words
    bool has(const Word& w) const;
    std::string list(const std::string& ending) const;      // a file of this language
    const std::string& name() const { return name_; }
private:
    std::string folder_, name_, all_;
};

Word chooseLetters(Kit& kit, int n, int language, const Word& without = {});         // as many vowels as the app takes

// GenericButtonPattern: a button that comes and goes.
class Push {
public:
    Push(Kit& k, int id, int rank = 1, bool quick = false);
    ~Push() { end(); }
    void begin(bool shown);
    void active(bool on);
    void end() { active(false); begun_ = false; }
    void style(int s) { if (node) kit.style(*node, s); }
    void feedback(int f) { kit.feedback(kit.of(id_), f); if (node) kit.feedback(*node, f); }
    Call pressed, released;
    Node* node = nullptr;
    Kit& kit;
private:
    int id_, rank_;
    bool quick_, begun_ = false;
};

class Timer {
public:
    explicit Timer(Kit& k) : kit(k) {}
    void begin(double seconds);
    void end();
    void sync(double t);
    void pause(bool on);
    void tick(float dt);
    bool out() const { return begun_ && left_ <= 0; }
    double left() const { return left_ > 0 ? left_ : 0; }
private:
    void show();
    Kit& kit;
    double left_ = 0;
    bool begun_ = false, paused_ = false;
};

class Score {
public:
    Score(Kit& k, int id) : kit(k), id_(id) {}
    void begin(int v = 0);
    void set(int v);
    void end() { kit.of(id_ + 1).show(false); }
    int value() const { return value_; }
private:
    Kit& kit;
    int id_, value_ = 0;
};

struct Pattern {
    Pattern(Kit& k, int id, const char* script) : kit(k), node(k.of(id)), s(node.script(script)) {}
    virtual ~Pattern() = default;
    Pattern(const Pattern&) = delete;
    float f(const char* name) const { return s[name].asFloat(); }
    int ref(const char* name) const { return Kit::number(s[name]); }
    Kit& kit;
    Node& node;
    const Json& s;
    bool begun = false;
};

struct Tile { Node* node = nullptr; char32_t letter = U' '; int space = -1; bool fixed = false; };
struct Space { Node* node = nullptr; char32_t wants = U'_'; int tile = -1; };

// Places in the rack below; every tile that is not used goes to its own.
class Rack {
public:
    std::vector<Vec> places;
    std::vector<int> tiles;                                 // -1: free
    void back(int tile, Vec from);                          // to the nearest place; the others make room
    void leave(int tile) { for (int& t : tiles) if (t == tile) t = -1; }
    int of(int tile) const { for (size_t i = 0; i < tiles.size(); ++i) if (tiles[i] == tile) return (int)i; return -1; }
};
void glide(Node& n, Vec to, float dt);                      // 12 times the distance in a second, the last ten units at once

// AnagramPattern: letters into spaces.
class Anagram : public Pattern {
public:
    Anagram(Kit& k, int id);
    ~Anagram() override { end(); }
    void begin(const Word& letters, int most, int least, const Word& spaces);
    void end();
    void tick(float dt);
    void place(int space, char32_t letter);                 // PrePlaceEntry: a letter that stays
    void only(Word needed);                                 // the others cannot be used
    void finished(bool timedOut);
    Word entry() const;                                     // with the empty places
    Word word() const;                                      // without those around it
    bool complete() const;
    bool entered = false, sparse = false, taps = true;
    std::vector<Tile> tiles;
    std::vector<Space> spaces;
private:
    void row(const Word& w, int prefab, float y, bool letter);
    void hands(int tile);
    bool put(int tile, int space);
    void take(int tile);
    int spaceOf(const Node* n) const;
    Push done_;
    Rack rack_;
    int most_ = 0, least_ = 0;
    bool hasDone_, frozen_ = false;
};

// PureAnagramPattern: one row that is put in order.
class Row : public Pattern {
public:
    Row(Kit& k, int id);
    ~Row() override { end(); }
    void begin(const Word& letters, bool removes);
    void end();
    void tick(float dt);
    void finished(bool timedOut);
    void solve(const Word& solution, float up, float delay);        // shows how it had to be
    bool solving() const { return solving_; }
    Word entry() const;
    std::function<void(char32_t, const Word&)> removed;     // the letter and what remains
    bool entered = false;
private:
    struct Letter { Node* node; char32_t letter; float to; };
    void settle(bool sound);
    void sort(Node& moving);
    int at(const Node* n) const { for (size_t i = 0; i < row_.size(); ++i) if (row_[i].node == n) return (int)i; return -1; }
    float slot(size_t i) const { return ((float)i - (float)(row_.size() - 1) / 2) * f("spacing"); }
    Push done_;
    std::vector<Letter> row_;
    Word solution_;
    bool hasDone_, frozen_ = false, solving_ = false, removes_ = false;
    float time_ = 0, wait_ = 0, up_ = 0, part_ = 0, from_ = 0, to_ = 0;
    Node* moving_ = nullptr;
};

// DisemvoweledAnagramPattern: vowels go between consonants.
class Vowels : public Pattern {
public:
    explicit Vowels(Kit& k);
    ~Vowels() override { end(); }
    void begin(const Word& consonants, const Word& vowels);
    void end();
    void tick(float dt);
    void finished(bool timedOut);
    Word entry() const;
    bool entered = false;
private:
    float slot(size_t i) const { return ((float)i - (float)(word_.size() - 1) / 2) * f("spacing"); }
    void moved(int tile);
    void shove(int tile, int dx, int dy);
    Push done_;
    std::vector<Tile> tiles_;
    std::vector<int> word_;
    Rack rack_;
    bool frozen_ = false;
};

// WordSushi2AnagramPattern: letters come by on a belt.
class Sushi : public Pattern {
public:
    explicit Sushi(Kit& k);
    ~Sushi() override { end(); }
    void begin(const Word& letters, int most, int least, int language);
    void end();
    void tick(float dt);
    void finished(bool timedOut);
    Word word() const;
    bool gaps() const;
    bool entered = false;
private:
    struct Dish { Node* node; char32_t letter; float x; int space; };
    void more(char32_t letter);
    void hands(Node* n);
    void back(Node* n);
    bool put(Node* n, int space);
    int at(const Node* n) const { for (size_t i = 0; i < dishes_.size(); ++i) if (dishes_[i].node == n) return (int)i; return -1; }
    Push done_;
    std::vector<Dish> dishes_;
    std::vector<Space> spaces_;
    Word coming_;
    float belt_ = 0, end_ = 0;
    int most_ = 0, least_ = 0, language_ = 0;
    bool frozen_ = false;
};

// LetterStackPattern: a word in which one letter is exchanged.
class Swap : public Pattern {
public:
    explicit Swap(Kit& k);
    ~Swap() override { end(); }
    void begin(const Word& letters);
    void end();
    void word(const Word& w);                               // "" takes it away
    void tick(float dt);
    void answer(bool right, int language);                  // to the last letter
    void over();
    std::function<void(int space, const Word& word)> placed;
    const Word& shown() const { return word_; }
private:
    void hands(int tile);
    std::vector<Tile> tiles_;
    std::vector<Space> spaces_;
    std::vector<Vec> homes_;
    Word word_;
    int last_ = -1;
};

// PairsGridPattern: halves of words.
class Pairs : public Pattern {
public:
    explicit Pairs(Kit& k);
    ~Pairs() override { end(); }
    void begin(const std::string& halves);
    void end();
    void tick(float dt);
    void finished(bool timedOut);
    std::string solution() const;
    bool entered = false;
private:
    bool put(int tile, int space);
    struct Half { Node* node; std::string text; Vec home; int space = -1; };
    struct Place { Node* node; int half = -1; };
    Push done_;
    std::vector<Half> halves_;
    std::vector<Place> places_;
    bool frozen_ = false;
};

// GridPattern: letters in a square; words are drawn over them or typed.
class Grid : public Pattern {
public:
    Grid(Kit& k, int id);
    ~Grid() override { end(); }
    struct At { int x = 0, y = 0; bool operator==(const At& o) const { return x == o.x && y == o.y; } };
    void begin(const Word& letters, int w, int h, bool lines);
    void end();
    void tick(float dt);
    void freeze();                                          // no more input
    void clear();
    void feedback(int events, const std::vector<At>& where);
    void all(int events);
    void fall(const Word& letters);                         // WordBlast: new letters come from above
    void lasso(At a, At b, Colour c);
    std::function<int(const Word&, const std::vector<At>&)> validate;       // an event for the word: Correct, Wrong or none
    const std::vector<At>& path() const { return path_; }
    Word letters() const;
    bool typing = false;                                    // every letter counts at once
private:
    struct Cell { Node* node = nullptr; char32_t letter = U' '; float y = 0, speed = 0; };
    Cell& cell(At a) { return cells_[(size_t)(a.x + a.y * w_)]; }
    Vec middle(At a) const { const float d = f("spacing"); return {((float)a.x - (float)(w_ - 1) / 2) * d, ((float)(h_ - 1) / 2 - (float)a.y) * d}; }
    bool on(Vec v, At& a) const;
    bool add(At a);
    void hands(At a);
    void pick(At a);
    void push(At a);
    void drawn();
    void sink();
    Word word() const;
    std::vector<Cell> cells_;
    std::vector<At> path_;
    std::vector<Node*> lassos_;
    int w_ = 0, h_ = 0;
    bool frozen_ = false, straight_, drawing_ = false;
};

// ShowPattern: a word to look at.
class Show : public Pattern {
public:
    Show(Kit& k, int id);
    ~Show() override { end(); }
    void begin(const Word& w);
    void end();
    bool entered = false;
private:
    Push done_;
    std::vector<Node*> letters_;
    bool hasDone_;
};

// FindTheCombinationLockControllerPattern.
class Lock : public Pattern {
public:
    explicit Lock(Kit& k);
    ~Lock() override { end(); }
    void begin(const Word& letters);
    void end();
    void tick(float dt);
    void step(int by);
    char32_t letter() const;
    bool input = true;
private:
    void turn(float angle);
    int nearest() const;
    Word letters_;
    Node *lock_ = nullptr, *spinner_ = nullptr;
    std::vector<std::pair<Node*, float>> texts_;
    float angle_ = 0, target_ = 0, speed_ = 0;
    Vec last_;
    bool dragging_ = false;
    double frame_ = 0;
};

class Keyboard : public Pattern {
public:
    explicit Keyboard(Kit& k);
    ~Keyboard() override { end(); }
    void begin(const Word& w, int most);
    void end();
    void set(const Word& w);
    void tick();
    const Word& word() const { return word_; }
    bool entered = false;
private:
    Push done_;
    std::vector<Node*> keys_, spaces_;
    Word word_;
    int most_ = 8;
};

// ChargeUpButtonPattern: held for a second and a half.
class Charge : public Pattern {
public:
    explicit Charge(Kit& k) : Pattern(k, 48, "ChargeUpButtonPattern") {}
    ~Charge() override { end(); }
    void begin() { begun = true; held_ = 0; }
    void end();
    void active(bool on);
    void tick(float dt);
    Call pressed;
private:
    Node* button_ = nullptr;
    bool down_ = false, over_ = false;
    float held_ = 0, since_ = 0;
};

// Cards of which one is taken.
class Cards : public Pattern {
public:
    Cards(Kit& k, int id, const char* script) : Pattern(k, id, script) {}
    ~Cards() override { end(); }
    Node& add(int prefab, float x, float y, float scale, float turn, int value, bool choice = true);
    void end();
    void choose(int value);
    void timeout();
    void only(int bits);                                    // the values are bits: the others cannot be taken any more
    std::function<void(int)> chosen;
    bool asks = false;                                      // a press is only a question; choose() is the answer
    int choice = -1;
private:
    struct Card { Node* node; int value; };
    std::vector<Card> cards_;
};

} // namespace wordhunters
