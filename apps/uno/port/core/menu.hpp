// The menus of the first phone: cards to choose from, the picker of decks, the rules of a match, options and the pages that explain the game.
#pragma once
#include "frame.hpp"

namespace uno {

class Menu;

// A menu that is no fan of cards.
struct Page {
    explicit Page(Menu& m) : m(m) {}
    virtual ~Page() = default;
    virtual void opened() {}
    virtual float close(bool forward) { (void)forward; return -1; }         // how long it moves by itself; -1: the usual way
    virtual void press(Frame::Kind) {}
    virtual void back();
    virtual bool pad(Button) { return false; }
    virtual void heard(int, const Data&) {}
    virtual void tick(float) {}
    virtual bool finger(Phase, float, float) { return false; }
    Menu& m;
    Timeline time;                                          // ends with the page
};

class Menu {
public:
    Menu(World& w, Waiting& waiting, const std::string& id, std::function<void()> left = nullptr);     // left: the options during a match; the way back from them
    ~Menu();
    void heard(int id, const Data& d);

    // For its pages.
    World& w;
    Kit& k;
    Layer* l;
    Node *holder, *desk, *ground;
    std::unique_ptr<Frame> frame;
    std::unique_ptr<Headline> line;
    void deck(bool shown);                                  // the one at the bottom right
    void cover(const std::string& picture, float seconds = 0.25f);          // the ground of a theme
    void next();                                            // the page goes on or back
    void previous();
    const std::string& id() const { return id_; }

private:
    struct Card { std::string child, tree, text, about; Node* node = nullptr; Node* shadow = nullptr; Node *name = nullptr, *glow = nullptr; };
    struct Place { V3 p; Quat q; float s = 1; };
    enum State { Empty, Opening, Shown, Closing };

    void open(const std::string& id);
    void deal();
    void shown();
    void hide(bool forward, std::function<void()> then);
    void select(int n, bool first = false);
    void confirm();
    void back();
    void tapped(int n);
    Place usual(int n) const;
    Place chosen(int n) const;
    void settle(float seconds);
    void put(Node& n, const Place& a, const Place& b, float t) const;
    std::string parent(const std::string& id) const;
    std::string after() const;                              // the menu behind the chosen card
    bool pad(Button b);

    Waiting& waiting_;
    std::function<void()> left_;
    std::string id_;
    std::vector<Card> cards_;
    std::unique_ptr<Page> page_;
    Node* pageNode_ = nullptr;
    State state_ = Empty;
    int picked_ = 0, turn_ = 0;
    Node *about_ = nullptr, *deckNode_, *cover_;
    bool deckShown_ = true;
    float quiet_ = 0;
    Place start_, inter_;
    V3 circle_, plain_;
    float shift_ = 0;
    std::function<void(bool)> answer_;                      // what waits for Validated
    bool asked_ = false;                                    // ... for PreValidate
    bool joining_ = true;                                   // the card "join a match" is there
};

std::unique_ptr<Page> themePage(Menu& m, Node& root);
std::unique_ptr<Page> setupPage(Menu& m, Node& root, bool online);
std::unique_ptr<Page> helpPage(Menu& m, Node& root);
std::unique_ptr<Page> medalPage(Menu& m, Node& root);
std::unique_ptr<Page> shopPage(Menu& m, Node& root);

// The pages with the rules, in a menu and during a game. kind 0: the house rules, 1: the game itself, 2: the special cards.
class RuleBook {
public:
    RuleBook(Kit& k, Node& book, int kind, std::function<void(int)> turned);
    void turn(int by);
    bool finger(Phase p, float x, float y) { return scroll_.finger(k_, p, x, y); }
    void tick(float dt) { scroll_.tick(dt); }
    bool pad(Button b);
private:
    void show();
    Kit& k_;
    Node& book_;
    int kind_, page_ = 0, pages_ = 3;
    std::function<void(int)> turned_;
    Scroller scroll_;
};

// A bar with two arrows and what is chosen between them.
void arrows(Node& bar, std::function<void(int)> turned);

} // namespace uno
