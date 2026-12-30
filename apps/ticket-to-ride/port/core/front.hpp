// The screens. The stage is 720 units high and at least 1280 wide; everything is drawn anew in every frame, and what can
// be tapped is noted down while it is drawn.
#pragma once
#include "../../../../shared/core/painter.hpp"
#include "link.hpp"

#include <functional>
#include <map>
#include <set>

namespace ttr {

using namespace playlink;

using Texts = std::map<std::string, std::string>;
const Texts& polishTexts();             // the original has none
const Texts& ownTexts();                // English, for what the original says in another way

class Front {
public:
    Front(Painter& painter, Link& link, const std::string& data);

    std::function<void(const std::string&, float)> play;            // a sound
    std::function<void()> onSave, onNameWanted;
    std::function<void(const std::string&)> log;
    std::string language = "en";
    std::map<std::string, Texts> texts;
    int font = 0;

    enum Screen { Servers, Lobby, Table, Waiting, End };
    Screen screen() const { return screen_; }
    void tick(float dt, float width);
    void draw(const Matrix& view);

    // Fingers, in units of the stage. Number 0 is also the cursor of the buttons.
    void touch(int finger, bool down, Vec at);
    void back();
    void zoom(float by);                                            // around the middle of the map
    bool pan(float x, float y);                                     // false when nothing can move
    Vec next(Vec from, int dx, int dy) const;                       // nearest thing to tap in this direction
    std::string say(const std::string& key) const;
    std::string say(const std::string& key, const std::string& value) const;    // in the place of %s or %d
    void named(const std::string& name);

    // for the tests
    const Game* game() const { return game_.get(); }
    int me() const { return me_; }
    Vec routeAt(int route) const;
    Vec cityAt(int city) const;
    struct Zone { Rect r; std::string id; std::function<void()> tap; bool drag = false; };
    const Zone* zone(const std::string& id) const;
    bool loaded() const { return waiting_.empty() && !painter_.loading(); }
    bool dialog() const { return !dialog_.title.empty(); }

private:
    struct Dialog {
        std::string title, text;
        std::vector<std::pair<std::string, std::function<void()>>> buttons;
    };
    struct Option { std::string note; std::vector<int> cards; std::function<void()> take; };
    struct Who { std::string name, bot; int colour = 0; bool mine = false; };
    struct Slide { int card; Vec from; float left; };               // a card on its way to the hand

    // --- what happens ---
    void begin(Record&& r);
    void moved(const Event& e, bool now);
    void happened(const Event& e, const Player& before);
    void own();                                                     // moves that need no decision
    void send(Event e);
    void loadMap(int id);
    void choose(int id);
    void toast(const std::string& text, bool bad = false);
    void ask(const std::string& title, const std::string& text, std::vector<std::pair<std::string, std::function<void()>>> buttons);
    void chooseRoute(int route);
    void chooseCity(int city);
    void dropped(int colour, Vec at);
    void refuse(int answer, int route);
    int nearRoute(Vec at) const;
    int nearCity(Vec at) const;
    bool canPlay() const { return game_ && me_ >= 0 && game_->current() == me_ && !sent_ && !game_->finished(); }
    const Player& mine() const { return game_->player(me_); }
    void nextColour(int c);

    // --- drawing ---
    void servers();
    void lobby();
    void maps();
    void table();
    void waiting();
    void end();
    void board();                                                   // the map with all that lies on it
    void column();                                                  // decks and open cards
    void chooser();                                                 // tickets to choose from
    void players();
    void tickets();
    void hand(float y, float left, float right);
    void options();
    void tunnel();
    void shares();
    void technologies();
    void firstMix();
    void sheet(const std::string& title, float y, float width);    // paper with a title
    void drawDialog();
    void drawToast();

    bool pic(const std::string& name, const Rect& r, uint32_t tint = 0xFFFFFFFF, const Rect& from = {0, 0, 1, 1});
    void flipped(const std::string& name, const Rect& r) { pic(name, r, 0xFFFFFFFF, {1, 0, -1, 1}); }
    void centred(const std::string& name, Vec at, float w, uint32_t tint = 0xFFFFFFFF);
    void write(float size, const std::string& text, const Rect& r, uint32_t colour, Align align = Align::Centre, bool shadow = false, bool wrap = true);
    void shade(float strength, std::function<void()> tap = [] {}) { fill({0, 0, w_, 720}, rgba(0, 0, 0, strength)); hot("shade", {0, 0, w_, 720}, std::move(tap)); }
    void fill(const Rect& r, uint32_t c) { painter_.fill(view_, r, c); }
    void hot(const std::string& id, const Rect& r, std::function<void()> tap, bool drag = false) { zones_.push_back({r, id, std::move(tap), drag}); }
    bool button(const std::string& id, const std::string& look, const Rect& r, const std::string& label, std::function<void()> tap, bool on = true);
    bool held(const std::string& id) const { return held_ == id; }
    void card(int colour, const Rect& r, uint32_t tint = 0xFFFFFFFF);
    void ticket(int t, const Rect& r, uint32_t tint = 0xFFFFFFFF);
    float ticketShape() const;                                      // height for a width of 1
    void face(const Who& w, Vec at, float size);
    void number(int n, Vec at, float size, uint32_t colour = 0xFFFFFFFF);
    Vec at(int x, int y) const { return {map_.x + x * scale_, map_.y + y * scale_}; }
    void cars(int route, const std::string& atlas, float grow, uint32_t tint);
    void background(const std::string& name);
    std::string cardName(int colour) const;
    std::string ticketName(int t) const;
    void want(const std::vector<std::string>& pictures) { for (auto& p : pictures) waiting_.push_back(p); }
    void wantGame();

    Painter& painter_;
    Link& link_;
    std::string data_;
    Matrix view_;
    float w_ = 1280, time_ = 0;
    Screen screen_ = Servers;
    std::vector<std::string> waiting_;

    std::vector<Zone> zones_, drawn_;
    std::string held_;
    struct Finger { bool down = false, moved = false; Vec start, at; };
    Finger fingers_[4];
    enum Drag { NoDrag, MapDrag, CardDrag, ListDrag };
    Drag drag_ = NoDrag;
    int dragColour_ = -1;
    float pinch_ = 0;

    Dialog dialog_;
    std::string toast_;
    bool toastBad_ = false;
    float toastFor_ = 0;
    bool picking_ = false;              // of a map
    float flagIn_ = 0;
    int seenMap_ = -1;

    // the game
    std::map<int, std::shared_ptr<const Map>> known_;
    std::unique_ptr<Game> game_;
    std::vector<Who> who_;
    int me_ = -1;
    std::string style_ = "us", tickets_ = "us", cards_ = "us";      // names of the pictures of this map
    float shape_ = 1;                   // of the picture of the map
    bool sent_ = false;                 // my move is on its way
    float sentFor_ = 0;
    std::vector<int> kept_;             // of the offered tickets
    int looked_ = -1;                   // ticket whose cities are shown
    float lookedFor_ = 0;
    std::vector<Option> options_;
    std::string optionsTitle_;
    int chosenRoute_ = -1, chosenCity_ = -1;
    bool showTickets_ = false, showTechnos_ = false, showMap_ = false, showShares_ = false;
    int techno_ = -1;
    float listAt_ = 0, listEnd_ = 0;
    std::vector<Slide> slides_;
    std::vector<int> fresh_;            // routes claimed a moment ago
    float freshFor_ = 0;
    std::vector<int> dug_;              // cards that a tunnel has turned over
    float dugFor_ = 0;
    int dugExtra_ = 0;
    bool scored_ = false;
    float endFor_ = 0;

    // where the map is
    Rect place_, map_;                  // window, whole map
    float scale_ = 1, zoom_ = 1;
    Vec middle_{0.5f, 0.5f};            // part of the map in the middle of the window
};

Front& frontOf(Program& p);             // for the tests

} // namespace ttr
