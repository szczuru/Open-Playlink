// The player's name and picture (ClientProfileScreen).
#pragma once
#include "world.hpp"

namespace melbits {

class Profile {
public:
    enum Id { Screen = 973 };
    explicit Profile(World& w);
    ~Profile();
    void open(bool first);
    void close();
    void changed();                                         // the player's number or colour
    void joined() { waiting_ = false; }
    void tick(float dt);
    void name();                                            // the keyboard
    void shoot();
    void ok();
    bool shown() const { return world_.kit.on(Screen); }

private:
    static constexpr int kSide = 256;                       // of the picture that is sent
    void icon(const char* sprite);
    void live(bool on);
    void show(std::vector<uint32_t> px, int side, Node& n, bool mirror);
    World& world_;
    std::vector<uint32_t> last_, shot_;                     // squares; the second one is what is sent, not mirrored
    int lastSide_ = 0;
    std::vector<uint8_t> usual_;                            // the picture of those who have none
    bool live_ = false, asked_ = false, waiting_ = false, broken_ = false;
    double begun_ = 0;
};

} // namespace melbits
