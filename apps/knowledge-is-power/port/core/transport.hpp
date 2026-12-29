// Reliable message link over UDP, following the original UDPAcknowledgedSend/Receive,
// connection state machine and connection health indicator.
#pragma once
#include "wire.hpp"

#include <deque>
#include <functional>
#include <map>
#include <string>

namespace kip {

// Implemented by the platform layer. Both calls must never block.
struct IUdp {
    virtual ~IUdp() = default;
    virtual bool open(int port) = 0;    // port 0 = any; reopens when already open
    virtual void close() = 0;
    virtual bool sendTo(uint32_t ip, int port, const uint8_t* data, int size) = 0;   // ip in host order
    virtual int receive(uint8_t* buffer, int capacity, uint32_t& ip) = 0;            // <= 0 when empty
};

enum class ConnectionStatus { NotTrying, Failed, Trying, Connected };

// Additive-increase / multiplicative-decrease parameter from the original network layer.
struct Aimd {
    float value, add, mult, min, max;
    void success() { set(value + add); }
    void failure() { set(value * mult); }
    void set(float v) { value = v > max ? max : v; if (value < min) value = min; }
};

class Transport {
public:
    static constexpr float kConnectTimeout = 10.f, kJoinInterval = 1.5f, kHeartbeatInterval = 1.f;
    static constexpr float kDeathTime = 17.f, kBadThreshold = kDeathTime * 0.666f;

    // sender uses any port, receiver is bound to 9060 + offset
    Transport(IUdp& sender, IUdp& receiver) : out_(sender), in_(receiver) {}

    std::function<void()> onConnected, onConnectFailed, onLost;
    std::function<void(int reason)> onRefused;
    std::function<void(wire::Transfer&&)> onTransfer;
    std::function<void(const std::string&)> log;    // optional diagnostics

    void connect(uint32_t ip, const std::string& deviceUid, uint8_t userData);
    void setPortOffset(int offset);     // after AssignPlayerIDAndSlot; resets the link
    void disconnect(float flushSeconds = 0);
    void send(int transferId, wire::Bytes data);
    void sendJson(const std::string& json);

    void tick(double now);

    ConnectionStatus status() const { return status_; }
    bool good() const { return good_; }
    bool idle() const { return queue_.empty() && state_ == Idle; }
    float timeToDeath() const { return life_; }

private:
    enum SendState { Idle, Sending, Waiting };
    struct Piece { int offset, size; bool sent, acked; };
    struct Incoming { int id; int numParts; int have; int size; wire::Bytes data; std::vector<bool> got; double last; };

    void resetLink();
    void flushAcks();
    void resetLife() { life_ = kDeathTime; indicator_ = kBadThreshold; }
    void handleDatagram(const uint8_t* p, int n, double now);
    void handlePart(const wire::Part& part, double now);
    void handleAck(const wire::Ack& ack);
    void deliver(wire::Bytes&& b);
    void tickSender(double now, float dt);
    void tickHealth(float dt);
    void close(ConnectionStatus s);
    int serverPort() const { return wire::kServerPort + offset_; }

    IUdp& out_;
    IUdp& in_;
    ConnectionStatus status_ = ConnectionStatus::NotTrying;
    uint32_t ip_ = 0;
    int offset_ = 0;
    std::string uid_;
    uint8_t userData_ = 0;
    double now_ = 0, started_ = 0, lastJoin_ = 0, lastHeartbeat_ = 0, flushUntil_ = 0;
    bool haveNow_ = false, good_ = true, begin_ = false, heartbeat_ = false, closing_ = false;
    float life_ = kDeathTime, indicator_ = kBadThreshold;

    std::deque<wire::Transfer> queue_;
    SendState state_ = Idle;
    wire::Bytes current_;
    std::vector<Piece> pieces_;
    int partId_ = 0, sendFrom_ = 0;
    float cooldown_ = 0;
    double sentAt_ = 0;
    Aimd ackTimeout_{0.5f, 0.f, 1.f, 0.5f, 2.f}, sendCooldown_{0.1f, -0.1f, 2.f, 0.1f, 0.5f};

    std::vector<Incoming> incoming_;
    std::deque<int> completed_;
    std::map<int, wire::Ack> acks_;
    wire::BigHeader big_{0, 0};
    wire::Bytes bigData_;
    int bigNext_ = 0;
};

} // namespace kip
