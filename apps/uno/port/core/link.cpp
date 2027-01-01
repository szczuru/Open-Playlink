#include "link.hpp"

#include <algorithm>

namespace uno {

using playlink::ITcp;

// --- looking for the PS4

static const char kHello[] = "playlink_uno";

bool Finder::ask(uint32_t to) { return udp_.sendTo(to, kPort, (const uint8_t*)kHello, sizeof kHello - 1); }

void Finder::begin(double now) {
    found.clear();
    on_ = udp_.open(kPort);
    since_ = again_ = now;
    next_ = 0;
    if (!on_) return;
    if (ip && mask) ask(ip | ~mask);
    if (known) ask(known);
}

void Finder::stop() { if (on_) udp_.close(); on_ = false; }

void Finder::tick(double now) {
    if (!on_) return;
    if (sweep && ip && mask) {
        // At most 512 neighbours, in the first second.
        const uint32_t net = ip & (mask | 0xFFFFFE00u), count = std::min<uint32_t>(~(mask | 0xFFFFFE00u), 511);
        for (const uint32_t upTo = (uint32_t)std::min((double)count, (now - since_) * 512); next_ < upTo; ++next_) if (net + next_ != ip) ask(net + next_);
    } else if (now - again_ > 0.7) {                        // a datagram may be lost
        again_ = now;
        if (ip && mask) ask(ip | ~mask);
        if (known) ask(known);
    }
    uint8_t b[2048];
    uint32_t from = 0;
    for (int tries = 0, n; tries < 64 && (n = udp_.receive(b, sizeof b, from)) > 0; ++tries) {
        Data d;
        if (from == ip || !readObject(b, (size_t)n, d) || d.type.find("ConsoleSystemInfo") == std::string::npos) continue;
        if (std::any_of(found.begin(), found.end(), [&](const Ps4& p) { return p.ip == from; })) continue;
        found.push_back({d["ConsoleSystemName"].asText(), d["WifiName"].asText(), from});
    }
    if (now - since_ > 2) {
        stop();
        std::sort(found.begin(), found.end(), [](const Ps4& a, const Ps4& b) { return a.name < b.name; });
    }
}

// --- the connection

Data press(const char* type, double number, Pad button, Axis axis, float x, float y) {
    Data d = Data::object(std::string("UNOPlayLink.") + type);
    d.add("CurrentSyn", number).add("CurrentBtn", Data::choice("GamepadInput.GamePad+Button", (int)button)).add("CurrentTrigger", Data::choice("GamepadInput.GamePad+Trigger", 2));
    d.add("CurrentAxis", Data::choice("GamepadInput.GamePad+Axis", (int)axis)).add("CurrentAxisXOffset", Data::real(x)).add("CurrentAxisYOffset", Data::real(y));
    return d;
}

void Link::connect(const Ps4& to) {
    tcp_.close();
    to_ = to;
    state_ = Connecting;
    failed_ = false;
    since_ = now_;
    in_.clear(); out_.clear();
    self = -1;
    if (!tcp_.connect(to.ip, kPort)) close("no socket");
}

void Link::close(const std::string& why) {
    if (state_ == Off) return;
    if (log) log("disconnected: " + why);
    failed_ = state_ == Connecting;
    if (state_ == On && !out_.empty() && tcp_.state() == ITcp::Open) tcp_.send((const uint8_t*)out_.data(), (int)out_.size());
    tcp_.close();
    state_ = Off;
    self = -1;
    in_.clear(); out_.clear();
}

void Link::send(int id, const Data& body) {
    if (state_ != On) return;
    Data head = Data::object("UNOPlayLink.MessageHead");
    head.add("m_MsgId", Data(Data::UShort, id)).add("m_MsgIndex", Data(Data::UInt, number_++)).add("m_MsgBody", body);
    const std::vector<uint8_t> b = writeObject(head);
    for (int shift = 24; shift >= 0; shift -= 8) out_ += (char)(b.size() >> shift & 255);
    out_.append((const char*)b.data(), b.size());
    if (log && id != Alive) log("> " + std::to_string(id));
}

void Link::tick(double now) {
    now_ = now;
    if (state_ == Off) return;
    const ITcp::State socket = tcp_.state();
    if (state_ == Connecting) {
        if (socket == ITcp::Closed || now - since_ > 5) { if (now - since_ > 0.5 || socket == ITcp::Opening) close("no answer"); return; }
        if (socket != ITcp::Open) return;
        state_ = On;
        beat_ = heard_ = now;
        if (log) log("connected");
        if (opened) opened();
        send(Alive, Data::object("UNOPlayLink.HeartBeatMessage"));
    }
    uint8_t b[16384];
    for (int n, all = 0; all < 1 << 20 && (n = tcp_.receive(b, sizeof b)) > 0; all += n) { in_.insert(in_.end(), b, b + n); heard_ = now; }
    size_t at = 0;
    while (state_ == On && in_.size() - at >= 4) {
        const size_t size = (size_t)in_[at] << 24 | (size_t)in_[at + 1] << 16 | (size_t)in_[at + 2] << 8 | in_[at + 3];
        if (size > 16u << 20) return close("bytes that are no messages");
        if (in_.size() - at < size + 4) break;
        Data head;
        const bool good = readObject(in_.data() + at + 4, size, head);
        at += size + 4;
        const int id = head["m_MsgId"].asInt(-1);
        if (log && id != Alive) log((good ? "< " : "< unreadable ") + std::to_string(id));
        if (good && heard) heard(id, head["m_MsgBody"]);
    }
    if (state_ != On) return;                               // closed by what was heard
    in_.erase(in_.begin(), in_.begin() + (long)at);
    if (socket == ITcp::Closed) return close("closed by the PS4");
    if (now - heard_ > 16) return close("silence");
    if (now - beat_ >= 2) { beat_ = now; send(Alive, Data::object("UNOPlayLink.HeartBeatMessage")); }
    while (!out_.empty()) {
        const int n = tcp_.send((const uint8_t*)out_.data(), (int)std::min<size_t>(out_.size(), 1 << 16));
        if (n <= 0) break;
        out_.erase(0, (size_t)n);
    }
    if (out_.size() > 1u << 20) close("the PS4 does not listen");
}

} // namespace uno
