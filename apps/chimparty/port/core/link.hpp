// The phone's side of a game of Chimparty: joins the PS4 and keeps the player and the state that it sends.
#pragma once
#include "wire.hpp"
#include "../../../../shared/net/unet.hpp"

#include <functional>

namespace chimparty {

using playlink::Unet;
constexpr int kPort = 7777;
constexpr Unet::Settings kNetwork{0x7208ed7b, 0.5, kPort, 2, 6, 5, 1500, 0.02};

class Link {
public:
    enum Stage { Off, Waiting, Trying, Joined };

    struct Event {
        enum Type { Opened, Closed, Player, Changed, Vibrate, Stars } type;
        int number = 0;                                     // Vibrate: how long, see kLengths; Stars: how many
        std::vector<int> pattern;
        Event(Type t = Opened) : type(t) {}
    };

    explicit Link(Unet& net) : net_(net) {}

    std::string guid;                                       // of this phone, the same in every game
    std::function<void(const std::string&)> log;

    void connect(uint32_t ip);
    void disconnect();
    void slept() { if (stage_ != Off) end("slept"); }       // the sockets of the device are gone
    void tick(double now);
    bool next(Event& e);

    Stage stage() const { return stage_; }
    uint32_t address() const { return ip_; }
    State& state() { return state_; }
    const PlayerInfo* own() const { return known_ ? &me_ : nullptr; }

    void send(int message, const Bytes& data = {});

    static constexpr int kBuild = 15947;

private:
    void put(int type, const Bytes& data);
    void take(const Unframer::Message& m);
    void end(const std::string& why);
    void note(const std::string& s) { if (log) log(s); }

    Unet& net_;
    Unframer unframer_;
    std::deque<Event> events_;
    Stage stage_ = Off;
    uint32_t ip_ = 0;
    double now_ = 0, since_ = 0;
    bool known_ = false;
    PlayerInfo me_;
    State state_;
};

} // namespace chimparty
