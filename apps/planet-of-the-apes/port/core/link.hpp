// The connection with the game on the PS4: a stream of packets, each a number and a JSON text (docs/PROTOCOL.md).
#pragma once
#include "../../../../shared/core/tcp.hpp"
#include "../../../knowledge-is-power/port/core/json.hpp"

#include <deque>
#include <functional>
#include <string>

namespace apes {

enum Packet : uint8_t { ConnectRequest, Connected, Joined, ClientAction, ChangeState, Kick, KeepAlive };

std::string pack(Packet type, const std::string& json);
// Takes one packet off the front of `in`. False when it has not arrived completely; `broken` when it never will.
bool unpack(std::string& in, Packet& type, std::string& json, bool& broken);

class Link {
public:
    enum State { Disconnected, Connecting, IsConnected, Joining, IsJoined, SignedIn };

    explicit Link(playlink::ITcp& tcp) : tcp_(tcp) {}

    std::string deviceId, deviceModel, language = "en";
    std::function<void(const std::string&)> log;

    void connect(uint32_t ip);
    void disconnect();
    void join();                                            // when connected
    void choose(const std::string& choice, const std::string& node, int player);
    void key(const std::string& name, bool down, int player);
    void tick(double now);

    State state() const { return state_; }
    int player() const { return player_; }
    const std::string& colour() const { return colour_; }   // "RRGGBB"
    void setColour(const std::string& hex) { colour_ = hex; if (!colour_.empty() && colour_[0] == '#') colour_.erase(0, 1); }
    float holdTime() const { return hold_; }
    bool hasMessage() const { return !messages_.empty(); }
    kip::Json next() { kip::Json m = std::move(messages_.front()); messages_.pop_front(); return m; }

    static constexpr int kPort = 1000, kMorePorts = 10;

private:
    void send(Packet type, const std::string& json);
    void action(kip::Json j);
    void take(Packet type, const std::string& json);
    void begin();
    void end(const std::string& why);
    void note(const std::string& s) { if (log) log(s); }

    playlink::ITcp& tcp_;
    State state_ = Disconnected;
    uint32_t ip_ = 0;
    int port_ = kPort, player_ = -1;
    double now_ = 0, started_ = 0, heard_ = 0, nextPing_ = 0;
    std::string in_, out_, colour_ = "000000";
    float hold_ = 2;
    std::deque<kip::Json> messages_;
};

} // namespace apes
