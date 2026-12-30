// The screens of the original and what moves between them: the blueprints FrontEnd, InGame, LogBook and those of the cards.
#pragma once
#include "link.hpp"
#include "widgets.hpp"

#include <set>

namespace agenda {

// ATouchInputInterpreter: turns fingers into swipes and into the movements that the PS4 follows. Units: a phone 1080 wide.
class Fingers {
public:
    enum Swipe { Left, Right, Up, Down };
    static constexpr int kMost = 11;
    bool enabled = false;               // the PS4 may see the fingers as pressing
    std::function<void(int)> onSwipe;

    void set(int finger, bool down, Vec at);
    void releaseAll() { for (auto& f : fingers_) f.down = false; }
    bool any() const { for (auto& f : fingers_) if (f.down) return true; return false; }
    void tick(float dt, Link& link, float height);
private:
    struct Finger { bool down = false, was = false; Vec now, start, last, seen; };
    Finger fingers_[kMost];
    float wait_ = 0;
    int swipe_ = -1;
    Vec place_;
};

class Front {
public:
    enum State { PublisherLegal, SupermassiveLegal, Title, NameEntry, Options, ServerList, InGame, HiddenAgendas, GoldenAgenda, Sync, LogBook, Extras, Colours,
                 NameAgain, Pause = 17, QuitFromPause, RoleCards = 20, TrustCards, Reconnect, BookInGame, BookLost, BookPaused, BookPausedLost };

    Front(Theme& theme, Link& link, const std::map<int, std::string>& pictures);

    std::function<void()> onNameWanted;
    std::function<void()> onSave;
    bool known = false;                 // a name has been entered before

    void tick(float dt, float height);
    void name(const std::string& typed);
    bool released(Widget* w);           // a button
    void pressed(Widget* w);
    void back();                        // the button of the console
    // Shortcuts of the buttons. `accept` is false when there is nothing that a button could mean without a cursor.
    bool accept();
    void acceptEnd() { holdingNow_ = false; }
    void menu();
    void takeOver();
    void logBook();
    void event(int e);

    State state() const { return state_; }
    bool aiming() const { return state_ == InGame && link_.interact; }     // the PS4 follows the finger
    bool cards() const { return state_ == HiddenAgendas || state_ == GoldenAgenda || state_ == RoleCards || state_ == TrustCards; }
    Widget* scroller();                 // the list that is on the screen, or null
    Screen& root() { return *root_; }
    Fingers fingers;

private:
    // The stack of cards of predictions, roles and players.
    struct Cards {
        Screen* screen = nullptr;
        Deck* deck = nullptr;
        const char* deal = "";
        const char* give = "";
        std::vector<Widget*> order;
        int state = 0;
        bool active = false, locked = false, hinted = false;
    };
    // One card face down: the hidden agenda and the golden one.
    struct Reveal { Screen* screen = nullptr; bool golden = false, active = false; int state = 0; };

    void enter(State s);
    void hide(State from, State to);
    void show(State s);
    void startCards(Cards& c);
    void cardsTo(Cards& c, int state);
    void cardsTick(Cards& c);
    void cardsEvent(Cards& c, const std::string& e);
    void swipe(int s);
    void toBack(Cards& c);
    void number(Cards& c, int offset);
    void choose(Cards& c, int i);
    void revealTo(Reveal& r, int state);
    void revealTick(Reveal& r);

    void tickInGame(float dt);
    void tickScore(float dt);
    void tickBook(float dt);
    void tickServers(float dt);
    void openTab(int tab);
    void openEntry(Book b, int entry);
    void closePopup();
    void bind();                        // what the widgets show, every time anew as in the original
    void bindCard(Screen& s, bool visible);
    std::string pictureOf(int number) const;
    bool interactive() const;
    bool chosenOrGone(const Deck& d) const { return !d.offered(); }
    Widget* add(Widget* to, const char* what, int number);
    void clear(Widget* w);
    void sound(const char* name) { if (theme_.play) theme_.play(name); }
    void say(Screen& s, const char* widget, const char* key) { s.set(widget, theme_.say(key)); }

    Theme& theme_;
    Link& link_;
    const std::map<int, std::string>& pictures_;
    std::unique_ptr<Screen> root_;
    Screen *title_, *nameEntry_, *servers_, *game_, *sync_, *colours_, *pause_, *reconnect_, *book_, *hold_, *score_, *flare_;
    Cards predictions_, roles_, trust_;
    Reveal agenda_, golden_;
    State state_ = PublisherLegal;
    std::string said_;                  // language of the fixed texts

    float timer_ = 0, serverTimer_ = -1, reconnectIn_ = -1, holding_ = 0;
    bool holdingNow_ = false, announced_ = false, fingerBefore_ = false;
    int shownScore_ = 0, realScore_ = 0, firstScore_ = 0;
    float scoreTime_ = 0;
    bool scoreMoves_ = false;
    bool autoEnter_ = false, autoExit_ = false;
    float bookRefresh_ = 0;
    int entry_ = 0;
    Book entryBook_ = Biographies;
    bool entryOpen_ = false;
};

} // namespace agenda
