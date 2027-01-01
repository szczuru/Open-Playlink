// What stands around the menus and the rooms: the way back, the buttons at the bottom, the circle while the console thinks, "look at the TV"
// and the board of those who wait for the first player.
#pragma once
#include "world.hpp"

namespace uno {

enum class Tv { None, Normal, EndOfRound, WaitingHost, WaitingHostFinishOnlineGame, News, Leaderboard, Credits, Continue, NormalWithController };

class Frame {
public:
    enum Kind { StartGame, NoReady, DefaultSetting, Next, Customization, Invite, Close };
    enum Mask { Nothing = -1, Blind = 1, Full = 2, Corner = 3 };

    explicit Frame(World& w);
    ~Frame();

    std::function<void()> onBack;
    std::function<void(Kind)> onButton;
    std::function<bool(Button)> onPad;                      // for what the cross and the other buttons do in this menu
    std::function<void()> creditsOver, boardOver;           // the player closes what the TV shows

    void back(bool shown);                                  // with the buttons; only the first player has them
    void backText(const std::string& key);
    void buttons(const std::vector<std::pair<Kind, std::string>>& all);
    bool has(Kind k) const;
    Node* button(Kind k);
    void press(Kind k);

    void wait(Mask m, double number);                       // until the console has answered that number and `done` was called
    void done();
    void force(bool shown, Mask m = Full);
    bool busy() const { return mask_ || tv_; }

    void tv(Tv type);
    Tv tv() const { return type_; }
    void bar(bool shown);                                   // at the top right
    void toast();                                           // "not everyone is ready"
    void toastOff();
    void heard(int id, const Data& d);
    Layer& layer() { return *l_; }

private:
    void mask();
    void tick(float dt);
    void creditsSpeed();

    World& w_;
    Layer* l_;
    Node *back_, *others_, *wait_, *bar_, *toast_ = nullptr;
    std::vector<std::pair<Kind, Node*>> buttons_;
    Mask mask_Kind_ = Nothing;
    bool mask_ = false, done_ = false, shownBack_ = false, forced_ = false, fast_ = false;
    double asked_ = -1, answered_ = -1;
    float since_ = 0, pressed_ = 9;
    Layer* tv_ = nullptr;
    Tv type_ = Tv::None;
};

// For everyone but the first player: a picture of oneself and whether one is ready. One for the whole program.
class Waiting {
public:
    explicit Waiting(World& w) : w_(w) {}
    void open();
    void close();
    bool on() const { return l_ != nullptr; }
    void title(const std::string& key);
    void refresh();
private:
    World& w_;
    Layer* l_ = nullptr;
    Layer* player_ = nullptr;
    std::string title_ = "UI_MOBILE_MAINMENU_WAITING_HOST";
};

// Gives the picture of a player to the two widgets that the trees have for it.
void showFace(World& w, Node& hud, int uid);

} // namespace uno
