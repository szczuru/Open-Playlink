#include "link.hpp"

#include <algorithm>

namespace apes {

using kip::Json;
using playlink::ITcp;

std::string pack(Packet type, const std::string& json) {
    std::string out(1, (char)type);
    size_t n = json.size();
    for (; n > 127; n >>= 7) out += (char)((n & 127) | 128);      // as .NET writes the length of a string
    out += (char)n;
    return out + json;
}

bool unpack(std::string& in, Packet& type, std::string& json, bool& broken) {
    size_t n = 0, at = 1;
    for (int shift = 0;; shift += 7) {
        if (shift > 28) { broken = true; return false; }
        if (at >= in.size()) return false;
        const uint8_t b = (uint8_t)in[at++];
        n |= (size_t)(b & 127) << shift;
        if (b < 128) break;
    }
    if (n > 1 << 20) { broken = true; return false; }
    if (in.size() < at + n) return false;
    type = (Packet)in[0];
    json = in.substr(at, n);
    in.erase(0, at + n);
    return true;
}

void Link::connect(uint32_t ip) {
    tcp_.close();
    ip_ = ip;
    port_ = kPort;
    player_ = -1;
    messages_.clear();
    heard_ = now_;
    state_ = Connecting;
    begin();
}

void Link::begin() {
    in_.clear();
    out_.clear();
    started_ = now_;
    tcp_.connect(ip_, port_);
}

void Link::end(const std::string& why) {
    if (state_ != Disconnected) note("disconnected: " + why);
    tcp_.close();
    state_ = Disconnected;
}

void Link::disconnect() { end("by the player"); }

void Link::send(Packet type, const std::string& json) { if (tcp_.state() == ITcp::Open) out_ += pack(type, json); }

void Link::join() {
    state_ = Joining;
    send(ConnectRequest, Json::object().set("device_id", deviceId).set("device_model", deviceModel).set("platform", "Android").set("lang", language).dump());
}

void Link::action(Json j) {
    Json all = Json::object();
    all.set("device_id", deviceId);
    for (auto& m : j.members()) all.set(m.first, m.second);
    send(ClientAction, all.dump());
}

void Link::choose(const std::string& choice, const std::string& node, int player) {
    Json j = Json::object();
    j.set("type", "choice").set("choice", choice).set("node", node);
    if (player >= 0) j.set("player_id", player);
    action(j);
}

void Link::key(const std::string& name, bool down, int player) {
    Json j = Json::object();
    j.set("type", "key_press").set("key_name", name).set("key_down", down);
    if (player >= 0) j.set("player_id", player);
    action(j);
}

// Numbers may come as texts too.
static int number(const Json& j, int fallback) {
    if (j.type() == Json::String) return j.asString().empty() ? fallback : atoi(j.asString().c_str());
    return j.asInt(fallback);
}

void Link::take(Packet type, const std::string& json) {
    const Json j = Json::parse(json);
    switch (type) {
        case Connected:
            player_ = j.isObject() ? number(j["player_id"], -1) : -1;
            note("connected, player " + std::to_string(player_));
            setColour("000000");
            state_ = IsJoined;
            break;
        case Joined:
            player_ = number(j["player_id"], -1);
            note("joined as player " + std::to_string(player_) + " " + j["player_colour"].asString());
            setColour(j["player_colour"].asString());
            if (const int ms = number(j["tiebreaker_hold_time"], -1); ms >= 0) hold_ = (float)ms / 1000;
            state_ = SignedIn;
            break;
        case ChangeState:
            note("state " + json);
            messages_.push_back(j);
            break;
        case Kick: end("kicked"); break;
        case KeepAlive:
            if (j.isObject()) {
                if (j.members().empty()) { Json black = Json::object(); messages_.push_back(black.set("colorValue", "#000000")); }
                else messages_.push_back(j);
            }
            heard_ = now_;
            break;
        default: note("unknown packet " + std::to_string(type));
    }
}

void Link::tick(double now) {
    now_ = now;
    if (state_ == Disconnected) return;
    const ITcp::State s = tcp_.state();
    if (state_ == Connecting) {
        if (s == ITcp::Open) { note("open on port " + std::to_string(port_)); state_ = IsConnected; return; }
        if (s == ITcp::Closed || now - started_ > 10) {
            tcp_.close();
            if (port_ >= kPort + kMorePorts) return end("no answer");
            ++port_;
            begin();
        }
        return;
    }
    uint8_t b[1024];
    for (int i = 0, n; i < 64 && (n = tcp_.receive(b, sizeof b)) > 0; ++i) in_.append((const char*)b, (size_t)n);
    Packet type;
    std::string json;
    bool broken = false;
    while (state_ != Disconnected && !in_.empty() && unpack(in_, type, json, broken)) take(type, json);
    if (broken) return end("not a packet");
    if (state_ == Disconnected) return;
    if (tcp_.state() == ITcp::Closed) return end("the PS4 closed the connection");

    if (now > nextPing_) { nextPing_ = now + 1; send(KeepAlive, "{}"); }
    if (now - heard_ > 30) return end("silent for 30 s");
    while (!out_.empty()) {
        const int n = tcp_.send((const uint8_t*)out_.data(), (int)std::min<size_t>(out_.size(), 4096));
        if (n <= 0) break;
        out_.erase(0, (size_t)n);
    }
}

} // namespace apes
