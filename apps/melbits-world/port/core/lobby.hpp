// Before the game: welcome, the way to the PS4 with its errors, how to play, settings, about (ClientLobbyController and others).
#pragma once
#include "world.hpp"

namespace melbits {

class Lobby {
public:
    enum Id { Welcome = 18, Screen = 26, Settings = 954, Tutorial = 999, About = 1107 };
    explicit Lobby(World& w);
    void start(const char* text, const char* button);       // the panel with the button that connects
    void connect(uint32_t only = 0);
    void failed(Link::Failure f);
    void joined() { by_ = 0; }
    void type();                                            // the address, by hand
    void swipe(bool next);
    void tick(float dt);
    void settings(bool on);
    void hide();                                            // what lies over the other screens
    bool over() const { return world_.kit.on(Settings) || world_.kit.on(Tutorial) || world_.kit.on(About); }
    bool taught() const { return world_.kit.on(Tutorial); }
    bool first() const { return world_.kit.on(Welcome); }
    bool seen() const { return world_.kit.on(Screen) && !over(); }

private:
    void panel(int id) { world_.kit.only({30, 44, 60, 70}, id); }
    void teach();
    void slide(int by);
    void page();
    void closeTutorial();
    World& world_;
    std::vector<Node*> slides_;
    int slide_ = 0;
    bool closing_ = false;
    uint32_t by_ = 0;
    Link::Stage stage_ = Link::Off;
};

} // namespace melbits
