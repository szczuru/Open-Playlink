// The connection with the game: joining, what is told every frame and what is heard.
#pragma once
#include "wire.hpp"
#include "../../../../shared/core/program.hpp"
#include "../../../../shared/core/tcp.hpp"

#include <functional>
#include <map>

namespace erica {

class Link {
public:
    enum State { Idle, Connecting, Playing };
    explicit Link(playlink::ITcp& tcp) : tcp_(tcp) {}

    std::string device;                                     // told to the game
    std::function<void(const std::string&)> log;

    void connect(uint32_t ip);
    void disconnect();
    void lost() { end("the device has slept"); }
    void tick(double now);
    State state() const { return state_; }
    uint32_t ip() const { return ip_; }
    double trying() const { return state_ == Connecting ? now_ - since_ : 0; }
    const Wanted& wanted() const { return wanted_; }

    // --- to be told with the next frame ---
    enum Phase { Down, Move, Up };
    void finger(int id, Phase phase, float x, float y, float w, float h);
    void rotation(float azimuth, float pitch, float roll);  // radians
    void pause();
    bool muted = false;                                     // while the button for the pause is held
    void flush();                                           // the end of a frame

private:
    void begin();
    void end(const std::string& why);
    void hear(uint32_t id, const std::string& packet);
    void say(const std::string& packet) { out_ += packet; }
    void note(const std::string& s) { if (log) log(s); }

    struct Finger { float offset = 0; int x = 0, y = 0; };
    playlink::ITcp& tcp_;
    State state_ = Idle;
    uint32_t ip_ = 0;
    double now_ = 0, since_ = 0, tried_ = 0, heard_ = 0, told_ = 0;
    bool trying_ = false, asked_ = false;
    std::string in_, out_, frame_;
    int touches_ = 0;
    std::map<int, Finger> fingers_;
    int turned_[3] = {}, turn_[3] = {};
    bool turns_ = false;
    Wanted wanted_;
};

// The rotation of the device as Android tells it to the original.
class Compass {
public:
    void feel(const playlink::Motion& m, float dt);
    float azimuth = 0, pitch = 0, roll = 0;
    bool known = false;
private:
    float east_[3] = {1, 0, 0};                             // as seen from the device
};

} // namespace erica
