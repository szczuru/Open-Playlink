// One minigame on the phone (UIClientGeneric and its helpers): the screens that all share and the special ones of each game.
#pragma once
#include "widgets.hpp"

namespace frantics {

class Client;

// What only one minigame has (UIClientGameSpecific).
class Special : public Widget {
public:
    explicit Special(Client& c, int prefab = 0);
    virtual void enter(int) {}                              // Empty: whatever is not its own
    virtual void leave(int) {}
    virtual bool has(int) const { return false; }           // screens of its own; the shared ones stay empty then
    virtual void changed() {}                               // after every change of the state
    virtual void players() {}
    virtual void tick(float) {}
    virtual void paused(bool) {}
    virtual int help(int) const { return 0; }               // where the button "?" is
    virtual void chosen(const std::string&) {}
    virtual bool step(int, int) { return false; }           // the cross of a console
    virtual void accept() {}                                // the main button of a console
    virtual bool flat() const { return false; }
protected:
    Client& c;
    World& w;
    Node* top = nullptr;                                    // its prefab
    Node& n(int id) const { return Kit::of(*top, id); }
    State& state() const { return w.link.state(); }
};

class Client : public Widget {
public:
    Client(World& w, int level);
    ~Client() override;

    void changed(const std::vector<std::string>& names);
    void players();
    void vibrate(const std::vector<int>& pattern, int ms);
    void paused(bool on);
    void lost(bool again);                                  // the connection; true: it is tried again
    void found();
    void tick(float dt);
    bool back();
    bool step(int dx, int dy);
    void fire() { sling_->fire(); }
    void accept() { own_->accept(); }
    Call leave, retry;
    std::unique_ptr<Node> root;
    Node& area;
    World& w;
    const int level;
    const Json& about;                                      // of the level
    const Json* settings;                                   // its UIClientSettings
    const Json* rules;

    // For the special ones.
    void say(const std::string& text);                      // in the middle; "": nothing
    void bar(const std::string& text);
    void look(bool attention = true);                       // "look here!"
    void go(int state);
    int shown() const { return state_; }
    bool still() const { return paused_; }
    Node& slot(int id) { return Kit::of(area, id); }
    std::unique_ptr<Node>& tree() { return root; }
    Press& press() { return *press_; }
    Choice& choice() { return *choice_; }
    void showPress(bool on) { press_->node.show(on); }
    void pressIcon(const std::string& s) { press_->icon(s); }
    bool pointer = false;                                   // the tilt is shown though the game does not ask for it
    bool flat() const { return (*rules)["GameControlsMode"].asInt(100) == 0; }      // steered only to the left and right
    int data(const char* name) const { return w.link.state().whole(name); }

private:
    void enter(int state);
    void exit(int state);
    void ready(bool on);
    void helpPanel();
    void money(bool first);
    void portrait();
    void action();
    const Json& sabotage() const { return (*rules)["Sabotage"]; }

    std::unique_ptr<Press> press_;
    std::unique_ptr<Hold> skip_;
    std::unique_ptr<Sling> sling_;
    std::unique_ptr<Swiper> swipe_;
    std::unique_ptr<Choice> choice_;
    std::unique_ptr<Dialogue> talk_;
    std::unique_ptr<Balance> balance_;
    std::unique_ptr<Arrow> arrow_;
    std::unique_ptr<SettingsPanel> panel_;
    std::unique_ptr<NoWifi> wifi_;
    std::unique_ptr<Press> again_;
    std::unique_ptr<Special> own_;
    Node *readyButton_ = nullptr, *calibrate_ = nullptr, *dials_[2] = {}, *help_ = nullptr, *bar_ = nullptr;
    int state_ = Empty, coins_ = 0, crowns_ = 0, sabotage_ = -1, helped_ = -1;
    bool known_ = false, paused_ = false, glowed_ = false, sent_ = false, alarm_ = false, lost_ = false, waiting_ = false;
    float clock_ = 0;
    double nextTilt_ = 0;
};

std::unique_ptr<Special> special(Client& c);                // games.cpp
std::unique_ptr<Special> customize(Client& c);              // cust.cpp

} // namespace frantics
