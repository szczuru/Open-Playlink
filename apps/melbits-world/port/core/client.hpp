// What the PS4 says and which screen it brings (ClientInputManager); and what the buttons of a console do there.
#pragma once
#include "lobby.hpp"
#include "menu.hpp"
#include "panels.hpp"
#include "profile.hpp"
#include "selector.hpp"
#include "virus.hpp"
#include "../../../../shared/core/program.hpp"

namespace melbits {

class Client {
public:
    explicit Client(World& w);
    void heard(const Link::Event& e);
    void tick(float dt);
    void motion(const playlink::Motion& m) { motion_ = m; felt_ = true; }
    void wake();

    bool button(playlink::Button b, bool down);             // false: nothing here takes it
    void sticks(float lx, float ly, float rx, float ry);

    enum Place { Start, Tuto, Other, Choice, Wardrobe, Game, Virus, Won };
    Place place() const;                                    // for the help beside the picture
    bool playing() const { return controls_.shown(); }
    const Controls& controls() const { return controls_; }
    Lobby& lobby() { return lobby_; }
    int screen() const { return screen_; }

private:
    void message(int id, const Bytes& data);
    void show(int root);
    void hideOverlays();
    void closed();
    void paint();
    void game(playlink::Button b, bool down);

    World& world_;
    Lobby lobby_;
    Menu menu_;
    Panels panels_;
    Profile profile_;
    Selector selector_;
    Controls controls_;
    Viruses viruses_;
    int screen_ = 0;
    bool kicked_ = false, felt_ = false, spun_ = false;
    playlink::Motion motion_;
    float slow_[3] = {};
    float left_[2] = {}, right_[2] = {};
};

} // namespace melbits
