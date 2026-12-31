// The small screens: pause with its volumes, waiting, somebody has left, the first player, won and lost.
#pragma once
#include "world.hpp"

namespace melbits {

class Panels {
public:
    enum Id { Pause = 311, Face = 865, Waiting = 896, Continue = 918, Accept = 940 };
    explicit Panels(World& w);
    void pause(const Json& s);
    void waiting(bool tv, const std::string& id, const std::string& info);          // id empty: the usual text
    void waitingForPause();                                 // somebody else has stopped the game
    void left(int players, bool ready);
    void status(int status, bool finished, bool melbit);
    void tick(float dt);
    bool hold = false;                                      // a button does what a finger on the screen does
    bool won() const { return world_.kit.on(Face) && status_ == 1; }

private:
    void confirm(int which);                                // 0 once more, 1 leave
    World& world_;
    int status_ = 0, confirm_ = 0;
    float wait_ = 0, send_ = 0;
    uint32_t count_ = 0;
};

} // namespace melbits
