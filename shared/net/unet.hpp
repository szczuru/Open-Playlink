// Unity's old network library as the games use it: one connection over UDP with two channels (docs/PROTOCOL.md of Frantics).
// Channel 0 is reliable and keeps the order; channel 1 carries only the newest state, or whatever arrives.
#pragma once
#include "../../apps/knowledge-is-power/port/core/transport.hpp"

#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace playlink {

using Bytes = std::vector<uint8_t>;

class Unet {
public:
    enum State { Closed, Listening, Connecting, Open };
    enum Error { None = 0, Timeout = 6, Mismatch = 10, Refused = 4 };
    struct Settings {
        uint32_t check;                                     // number that both sides work out from their settings
        double ping;                                        // seconds between pings
        int port;
        double connectTimeout = 2, disconnectTimeout = 2;
        int attempts = 10;
        size_t packet = 1440;
        double ackDelay = 0.02;
        bool states = true;                                 // channel 1 is a StateUpdate, otherwise Unreliable
        bool sequenced = false;                             // channel 1 is an UnreliableSequenced: like a state, but nothing waiting is dropped
        size_t fragment = 0;                                // channel 0 is a ReliableFragmentedSequenced with pieces of this size, otherwise ReliableSequenced
        size_t largest() const { return fragment ? fragment * 24 : packet - 40; }
        bool numbered() const { return states || sequenced; }
    };
    static constexpr double kResend = 1.2, kReducedPing = 0.1, kSendDelay = 0.01;

    explicit Unet(kip::IUdp& udp) : udp_(udp) {}

    std::function<void(void*, size_t)> random;

    bool connect(uint32_t ip, const Settings& s);
    bool listen(const Settings& s);                         // the other side; only for tests
    void close();                                           // tells the other side
    bool send(int channel, Bytes data);
    void tick(double now);

    struct Event { enum Kind { Connected, Data, Disconnected } kind; int channel; Bytes data; Error error; };
    bool next(Event& e);

    State state() const { return state_; }
    double roundTrip() const { return trip_; }
    size_t waiting() const { return queue_.size() + flying_.size(); }

private:
    struct Flying { uint16_t id; Bytes body; double sent; };       // body: channel, length and so on

    void reset();
    void push(uint16_t v) { out_.push_back((uint8_t)(v >> 8)); out_.push_back((uint8_t)v); }
    void system(uint8_t type);
    void header();                                          // of a packet with messages
    void flush();
    void ping(double now);
    void acks(double now, bool only);
    void take(const uint8_t* p, size_t n, uint32_t ip);
    void systemPacket(const uint8_t* p, size_t n, uint32_t ip);
    void acknowledged(uint16_t end, uint32_t bits);
    bool fresh(uint16_t id);                                // a reliable message not seen before
    void message(int channel, const uint8_t* p, size_t n);
    void messages(const uint8_t* p, size_t n);
    void ordered(uint8_t number, std::vector<Bytes> parts);
    void piece(const uint8_t* p, size_t n);
    void state(uint8_t number, const std::vector<Bytes>& parts);
    void deliver(int channel, Bytes data) { events_.push_back({Event::Data, channel, std::move(data), None}); }
    void end(Error e);
    double resend() const;

    kip::IUdp& udp_;
    State state_ = Closed;
    Settings settings_{};
    std::deque<Event> events_;
    Bytes out_;
    uint32_t ip_ = 0;
    double now_ = 0, heard_ = 0, tried_ = 0, pinged_ = 0, pingEvery_ = 0, trip_ = 0.1, flushed_ = 0;
    int attempts_ = 0;
    uint16_t packet_ = 0, session_ = 0, theirSession_ = 0, own_ = 1, theirs_ = 0;
    uint32_t theirTime_ = 0;
    double theirTimeAt_ = 0;

    // What this side sends.
    std::deque<Bytes> queue_;                               // reliable, not yet numbered
    std::deque<Flying> flying_;
    uint16_t nextId_ = 1, sendEnd_ = 32;                    // last number that the other side can acknowledge
    uint32_t sendBits_ = 0;
    uint8_t orderNumber_ = 0, stateNumber_ = 0;
    std::deque<Bytes> loose_;                               // for channel 1; only the newest when these are states

    // What it receives.
    uint16_t takeEnd_ = 32;
    uint32_t takeBits_ = 0;
    uint16_t lastPacket_ = 0;
    std::vector<bool> packets_;
    bool anyPacket_ = false, anyState_ = false;
    uint8_t wantedNumber_ = 1, seenState_ = 0;
    std::map<uint8_t, std::vector<Bytes>> early_, pieces_;
    int acksLeft_ = 0;
    double ackAt_ = 0;
};

} // namespace playlink
