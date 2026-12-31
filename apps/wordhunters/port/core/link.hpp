// The phone's side of the network of Wordhunters: finds the PS4 and exchanges texts (JSON) with it over Unity's network library.
#pragma once
#include "../../../../shared/net/hlapi.hpp"
#include "../../../../shared/net/unet.hpp"
#include "../../../knowledge-is-power/port/core/json.hpp"

#include <set>

namespace wordhunters {

using kip::Json;
using playlink::Bytes;
using playlink::Unet;

constexpr int kPort = 4444, kFindPort = 27777, kFindFrom = 11129, kVersion = 1019;
constexpr Unet::Settings kNetwork{0xecf8ffa0, 0.25, kPort, 2, 100, 10, 1440, 0.02, false};
constexpr const char *kAsk = "72b9b207-7983-4ef2-91d6-c6d52c36807b-request", *kAnswer = "fdd15692-b7e9-4186-9c4c-c4037c33b340-reply";

// Four seconds of questions to everyone in the network.
class Finder {
public:
    enum State { Idle, Looking, Done, Failed };
    struct Found { std::string name; uint32_t ip; };
    explicit Finder(kip::IUdp& udp) : udp_(udp) {}
    void start();
    void stop();
    void tick(double now);
    State state() const { return state_; }
    const std::vector<Found>& found() const { return found_; }
    bool other() const { return other_; }                   // a game of another version has answered
    std::set<uint32_t> targets;                             // addresses to ask, also of whole networks
private:
    void ask();
    kip::IUdp& udp_;
    State state_ = Idle;
    std::vector<Found> found_;
    bool other_ = false;
    double now_ = 0, end_ = 0, next_ = 0;
};

class Link {
public:
    enum Stage { Off, Trying, Greeting, Joined, Leaving };
    struct Event { enum Type { Opened, Message, Closed } type; Json json; };

    explicit Link(Unet& net) : net_(net) {}
    std::string uid;                                        // of this phone, the same in every game
    std::function<void(const std::string&)> log;

    void connect(uint32_t ip);
    void leave();                                           // says so first
    void cut();                                             // at once, without an event
    void slept() { if (stage_ != Off) end("slept"); }       // the sockets of the device are gone
    void tick(double now);
    bool next(Event& e);
    void send(const std::string& text);
    Stage stage() const { return stage_; }
    uint32_t address() const { return ip_; }

    enum Type { Text = 200, Ping, Dead, Ack, Uid };
    static constexpr size_t kPart = 1300, kMostWaiting = 20;
    static constexpr int kLast = 9999;

private:
    struct Part { int number, place; Bytes data; };
    void put(int channel, int type, const Bytes& data);
    void take(int type, const Bytes& data);
    void end(const std::string& why);
    void go(Stage s) { stage_ = s; since_ = now_; }

    Unet& net_;
    playlink::Unframer unframer_[2];
    std::deque<Event> events_;
    std::deque<Part> queue_;
    std::vector<uint32_t> waiting_;                         // parts that the PS4 has not confirmed
    Stage stage_ = Off;
    uint32_t ip_ = 0;
    int number_ = 0;
    double now_ = 0, since_ = 0, heard_ = 0, sent_ = 0;
};

} // namespace wordhunters
