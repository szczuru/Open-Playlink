// The phone's side of a game of Melbits World: looks for the PS4, joins it and carries messages.
#pragma once
#include "wire.hpp"
#include "../../../knowledge-is-power/port/core/transport.hpp"

#include <deque>
#include <functional>

namespace melbits {

// Asks the network for a PS4 with the game.
class Finder {
public:
    explicit Finder(kip::IUdp& s) : socket_(s) {}
    void target(uint32_t ip) { if (ip) targets_.push_back(ip); }        // besides everybody: broadcast address of the network
    void sweep(uint32_t own, uint32_t mask) { own_ = own; mask_ = mask; }        // for systems that forbid broadcasts: one by one
    void start();
    void stop();
    void tick(double now);
    bool running() const { return running_; }
    bool found() const { return found_ != 0; }
    uint32_t address() const { return found_; }
    Place::State state() const { return state_; }
private:
    kip::IUdp& socket_;
    std::vector<uint32_t> targets_{0xFFFFFFFF};
    uint32_t own_ = 0, mask_ = 0, step_ = 0, found_ = 0, dice_ = 7;
    bool running_ = false;
    double now_ = 0, next_ = 0;
    Place::State state_ = Place::Good;
};

// The way to a PS4 (ConnectivityManagerClient): the last address, otherwise a search, up to three times.
class Link {
public:
    enum Stage { Off, Searching, Trying, Greeting, Joined };
    enum Failure { None, NoWifi, NotFound, NoAnswer, OldApp, NoGreeting };

    struct Event { enum Type { Message, Opened, Closed, Failed } type = Message; int message = 0; Bytes data = {}; Failure failure = None; };

    Link(Unet& net, Finder& finder) : net_(net), finder_(finder) {}
    std::function<void(const std::string&)> log;
    std::function<bool()> wifi;
    uint32_t last = 0;                                      // where it was connected before; 0 when that has failed

    void begin(uint32_t only = 0);                          // `only`: an address given by hand
    void disconnect();
    void slept() { if (stage_ != Off) end("slept"); }       // the sockets of the device are gone
    void tick(double now);
    bool next(Event& e);

    Stage stage() const { return stage_; }
    uint32_t address() const { return ip_; }

    void send(int message, const Bytes& data = {});
    // The state of a control: sent again and again for a second, until there is a newer one (SendUnreliableMessage).
    void input(int message, const Bytes& data);

    static constexpr double kRepeat = 0.067, kRepeating = 1.0, kConnect = 10, kGreeting = 10, kSearch = 10;

private:
    void attempt();
    void connect(uint32_t ip);
    void missed(Failure f);
    void fail(Failure f);
    void take(const Unframer::Message& m);
    void end(const std::string& why);
    void note(const std::string& s) { if (log) log(s); }

    Unet& net_;
    Finder& finder_;
    Unframer unframer_;
    std::deque<Event> events_;
    Stage stage_ = Off;
    uint32_t ip_ = 0, only_ = 0;
    int tries_ = 0;
    double now_ = 0, since_ = 0;
    Bytes repeated_;
    double again_ = 0, until_ = 0;
};

} // namespace melbits
