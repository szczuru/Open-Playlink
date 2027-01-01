// Cards of a match: what they are, how they move and how they lie in a hand.
#pragma once
#include "world.hpp"

namespace uno {

enum class Kind { Number, Skip, Reverse, Draw2, Wild, Joker, Special };      // Joker: the wild card with four to draw

struct CardAbout {
    int index = 0, guid = 0;                                // the number in messages; what is printed on it
    Kind kind = Kind::Number;
    int colour = 4, value = 0;                              // red, green, yellow, blue, none
    std::string mesh, action;                               // action: of a special card
    Theme theme = Theme::None;                              // ... and where it comes from
    static CardAbout byIndex(int index, Theme theme, int specials);
    static CardAbout byGuid(int guid);
    std::string coloured(int colour) const;                 // the mesh once its colour was chosen
};

struct Card {
    CardAbout about;
    Node *node = nullptr, *mesh = nullptr, *shadow = nullptr, *glow = nullptr;
    bool used = false, chosen = false;
    bool held = false;                                      // it does not lie in the hand although it belongs there
    V3 p;
    Quat q;
    float s = 1;

    // One movement at a time; `then` after it and a pause.
    struct { bool on = false, bends = false; V3 from, by, to; Quat turn, turned; float time = 0, length = 0, pause = 0; int ease = 0; std::function<void()> then; } way;
    bool draws = false;                                     // from the deck
    float drawn = 0;
    Player clip;
    int shakes = 32;
    float shook = 0, light = 1, dim = 1, dimming = 0;       // light goes to dim

    void fly(const V3& to, const Quat& turned, float seconds, int ease = 0, float pause = 0, std::function<void()> then = nullptr);     // ease 0: even, 1: slower at the end, 2: faster
};

// All cards that a screen has shown so far; those that are no longer needed are used again.
class Cards {
public:
    Cards(World& w, Node& place) : w_(w), place_(place) {}
    Card& take(const CardAbout& about);
    void give(Card& c);
    void look(Card& c, const std::string& mesh);
    void glow(Card& c, bool on);
    void light(Card& c, bool dark, float seconds);
    void draw(Card& c, const V3& p, const Quat& q, float pause, std::function<void()> then);     // from the deck to the middle
    void tick(float dt);
    Card* of(const Node* n) const;
private:
    World& w_;
    Node& place_;
    std::vector<std::unique_ptr<Card>> all_;
};

// Where the cards of a hand lie.
struct Lie {
    explicit Lie(float wide);
    int most = 15;                                          // more of them close up by their colours
    std::vector<V3> places(const std::vector<Card*>& cards, int chosen, int open) const;
private:
    float width_, open_;
    int fit_, openFit_;
};

} // namespace uno
