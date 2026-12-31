#include "link.hpp"

#include <algorithm>

namespace chimparty {

void Link::connect(uint32_t ip) {
    net_.close();
    ip_ = ip;
    events_.clear();
    stage_ = Waiting;
    since_ = now_;
}

void Link::disconnect() {
    if (stage_ == Off) return;
    net_.close();
    stage_ = Off;
    note("left");
}

void Link::end(const std::string& why) {
    note("disconnected: " + why);
    net_.close();
    stage_ = Off;
    events_.push_back(Event::Closed);
}

void Link::put(int type, const Bytes& data) {
    if (stage_ != Joined) return;
    for (Bytes& b : frame(type, data)) net_.send(0, std::move(b));
}

void Link::send(int message, const Bytes& data) { put(typeOf(Game, message), data); }

void Link::tick(double now) {
    now_ = now;
    if (stage_ == Off) return;
    if (stage_ == Waiting) {                                // the app waits as long before it begins
        if (now - since_ < 0.5) return;
        unframer_.clear();
        state_ = State();
        stage_ = Trying;
        if (!net_.connect(ip_, kNetwork)) return end("no socket");
    }
    net_.tick(now);
    Unet::Event e;
    while (stage_ != Off && net_.next(e)) {
        if (e.kind == Unet::Event::Connected) {
            note("connected");
            stage_ = Joined;
            put(typeOf(Manager, Introduction), Writer().string(guid).packed(kBuild).data);
            events_.push_back(Event::Opened);
        } else if (e.kind == Unet::Event::Data) {
            std::vector<Unframer::Message> got;
            const bool good = e.channel != 0 || unframer_.take(e.data, got);
            for (auto& m : got) if (stage_ != Off) take(m);
            if (!good) note("a damaged message");
        } else end(e.error == Unet::Mismatch ? "another version of the network settings" : "error " + std::to_string(e.error));
    }
}

bool Link::next(Event& e) {
    if (events_.empty()) return false;
    e = std::move(events_.front());
    events_.pop_front();
    return true;
}

void Link::take(const Unframer::Message& m) {
    Reader r(m.data);
    if (m.type == typeOf(Manager, PlayerData)) {
        PlayerInfo p = readPlayer(r);
        if (!r.good()) return note("a player that cannot be read");
        if (p.photo.empty() && !p.again) p.photo = std::move(me_.photo);
        note("player, avatar " + std::to_string(p.avatar) + (p.again ? " anew" : ""));
        me_ = std::move(p);
        known_ = true;
        events_.push_back(Event::Player);
    } else if (m.type == typeOf(Game, Vibrate)) {
        Event e(Event::Vibrate);
        for (int n = r.u16(); n > 0 && r.good(); --n) e.pattern.push_back((int)std::min<uint64_t>(r.packed(), 10000));
        e.number = r.i32();
        if (r.good()) events_.push_back(e);
    } else if (m.type == typeOf(Game, StateChanged)) {
        const int before = state_.number("UIState");
        if (!state_.read(m.data)) return note("a state that cannot be read, " + std::to_string(m.data.size()) + " bytes");
        if (state_.number("UIState") != before) note("screen " + std::to_string(state_.number("UIState")));
        events_.push_back(Event::Changed);
    } else if (m.type == typeOf(Game, Stars)) {
        Event e(Event::Stars);
        e.number = (int)std::min<uint64_t>(r.packed(), 1000);
        if (r.good()) events_.push_back(e);
    } else note("message " + std::to_string(m.type));
}

} // namespace chimparty
