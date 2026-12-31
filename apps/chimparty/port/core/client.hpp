// Everything that the phone shows (ChimpClientUI): one screen at a time, as the PS4 says, and what lies over it.
#pragma once
#include "control.hpp"
#include "lobby.hpp"
#include "props.hpp"

namespace chimparty {

class Client : public Widget {
public:
    Client(World& w, kip::Discovery& finder);
    ~Client() override;

    void opened(bool anew);                                 // the PS4 has let us in, or our player has changed
    void closed();
    void changed();
    void vibrate(const std::vector<int>& pattern, int length);
    void stars(int count) { wardrobe_->stars(count); }
    void tick(float dt);
    bool back(bool down);
    void menu() { settings(!n(390).active); }
    void accept(bool down);                                 // the main button of a console
    bool big() const { return shown_ == ActionButton && !lobby_->seen() && !over(); }
    int shown() const { return shown_; }
    bool start() const { return lobby_->panel() == Lobby::Start || lobby_->panel() == Lobby::First; }
    Lobby& lobby() { return *lobby_; }
    Wardrobe& wardrobe() { return *wardrobe_; }
    ControlUi& control() { return *control_; }

    std::unique_ptr<Node> root;
    Node& area;

private:
    Node& n(int id) const { return Kit::of(area, id); }
    State& state() const { return w_.link.state(); }
    bool over() const;                                      // something lies over the screen
    void go(int screen);
    void leave(int screen);
    void settings(bool on);
    void helping(int page);
    void overlay(int id, bool on) { n(id).show(on); if (on) Kit::front(n(id)); }
    void colours();
    // The big button.
    void down();
    void up();
    void usable(bool on);
    void glow(bool on) { n(118).show(on); }
    void special();
    // The photograph.
    void ready(bool on);
    void camera(bool on);
    void watch();
    void take();
    void face(const Bytes& jpeg);
    void ring(float dt);
    // All games, for those who test.
    void games();
    void themes(int game);

    World& w_;
    std::unique_ptr<Lobby> lobby_;
    std::unique_ptr<ControlUi> control_;
    std::unique_ptr<Wardrobe> wardrobe_;
    int shown_ = Empty, param_ = 0;
    bool usable_ = true, held_ = false, glowed_ = false, bongo_ = false, coconut_ = false, tried_ = false, proper_ = false, inside_ = false, leaving_ = false, offline_ = false;
    float wifi_ = 0;
    std::map<int, Colour> before_;

    bool camera_ = false, picture_ = false, holding_ = false, sent_ = false;
    float ring_ = 0;
    std::vector<uint32_t> frame_;
    int side_ = 0;
    Bytes photo_;
};

} // namespace chimparty
