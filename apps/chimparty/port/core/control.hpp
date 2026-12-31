// The phone as the remote control of the menus on the television (ControlUI): panels with buttons that have to be held, and the list of games
// that the players put together themselves (ControlUICustomGamePanel).
#pragma once
#include "widgets.hpp"

namespace chimparty {

class ControlUi : public Widget {
public:
    ControlUi(World& w, Node& holder);
    void show(const Json& state);                           // ControlStateJson
    void hide();                                            // another screen has come
    void colours();
    void tick(float dt);
    bool back();                                            // only of what the phone alone shows
    void backButton(bool down);                             // the arrow of the panel, by a button of a console
    const std::string& panel() const { return panel_; }

private:
    enum Doing { Resting, Filling, Falling };
    struct Item {
        Node* node = nullptr;
        std::string id;
        float time = 1, part = 0, floor = 0;                // floor: a short touch is still seen up to here
        bool instant = false, arrow = false, on = true, there = true;
        Node *icon = nullptr, *progress = nullptr;
        std::string usual, off;
        Doing doing = Resting;
    };
    Node& n(int id) const { return Kit::of(*root_, id); }
    Item& item(Node& node, const Json& s, float time);
    void containers();
    void games();
    void down(Item& i);
    void up(Item& i);
    void done(Item& i);
    void rest(Item& i);
    void rest();                                            // CleanAllProgress
    void enable(Item& i, bool on);
    void send(const Item& i, float value, bool instant);
    void queue(const std::vector<std::string>& keys);
    void theme(const std::string& level);
    void untheme();
    void bars(int scroll);

    World& w_;
    Node* root_ = nullptr;
    std::map<std::string, std::vector<std::unique_ptr<Item>>> items_;       // of each panel
    std::vector<Item*> removes_;
    std::string panel_, level_;
    std::vector<std::string> keys_;
    bool full_ = false, scrolled_ = false;
    int follow_ = 0;                                        // frames until the queue shows its end
};

} // namespace chimparty
