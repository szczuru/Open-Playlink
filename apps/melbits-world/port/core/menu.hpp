// The menus of the first player: the first two Melbits, main menu, worlds with their levels, album (ClientMelbitsMenu).
#pragma once
#include "world.hpp"

namespace melbits {

class Menu {
public:
    enum Id { Screen = 76 };
    explicit Menu(World& w);
    void state(const Json& s, bool intro);                  // ShowMelbitsMenu
    void intro(int state);                                  // FirstMelbitsIntroState
    bool introduces() const { return world_.kit.on(80); }
    void reset();
    void swipe(bool next);
    void tick(float dt, bool shaking);
    bool wantsShakes() const { return shown() && introduces() && intro_ == 1; }
    bool shown() const { return world_.kit.on(Screen); }

private:
    void option(int n, bool clicked);
    void worlds(const Json& s);
    void levels(int world, const Json& s);
    void pick(int level);
    void change(int by);
    void list(bool on);                                     // of the levels, over the picture of the world
    void album(const Json& s);

    World& world_;
    int intro_ = 0, selected_ = 0, level_ = 0, tag_ = -1;
    bool changing_ = false;
    struct Slot { Node* node; int level; };
    std::vector<Slot> slots_[4];
};

} // namespace melbits
