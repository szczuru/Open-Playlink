#include "link.hpp"

#include <algorithm>

namespace melbits {

// --- the search ---------------------------------------------------------------------

void Finder::start() {
    found_ = 0;
    state_ = Place::Good;
    step_ = 0;
    next_ = 0;
    running_ = socket_.open(kSearchPort) || socket_.open(0);
}

void Finder::stop() { if (running_) socket_.close(); running_ = false; }

void Finder::tick(double now) {
    now_ = now;
    if (!running_) return;
    if (now >= next_) {
        dice_ = dice_ * 1664525 + 1013904223;
        next_ = now + 0.5 + 0.25 * (dice_ >> 8 & 1023) / 1024.0;
        const Bytes q = question();
        for (uint32_t ip : targets_) socket_.sendTo(ip, kSearchPort, q.data(), (int)q.size());
    }
    if (own_ && ~mask_ && ~mask_ < 4096) for (int i = 0; i < 6; ++i) {           // the whole network in about a second
        const uint32_t host = step_++ % (~mask_ + 1), ip = (own_ & mask_) | host;
        const Bytes q = question();
        if (host && host != ~mask_ && ip != own_) socket_.sendTo(ip, kSearchPort, q.data(), (int)q.size());
    }
    uint8_t b[1500];
    uint32_t from;
    for (int n; (n = socket_.receive(b, sizeof b, from)) > 0;) {
        Place p;
        if (found_ || from == own_ || !answer(b, (size_t)n, p) || p.state == Place::Damaged) continue;
        state_ = p.state;
        found_ = p.ip && p.state == Place::Good ? p.ip : from;
    }
}

// --- the connection -----------------------------------------------------------------

void Link::begin(uint32_t only) {
    net_.close();
    finder_.stop();
    events_.clear();
    repeated_.clear();
    only_ = only;
    tries_ = 0;
    if (wifi && !wifi()) { stage_ = Off; return fail(NoWifi); }
    if (only || last) connect(only ? only : last); else attempt();
}

void Link::attempt() {
    stage_ = Searching;
    since_ = now_;
    note("searching");
    finder_.start();
}

void Link::connect(uint32_t ip) {
    finder_.stop();
    ip_ = ip;
    ++tries_;
    since_ = now_;
    stage_ = Trying;
    unframer_.clear();
    if (!net_.connect(ip, network())) missed(NoAnswer);
}

void Link::missed(Failure f) {
    note("no answer, " + std::to_string(f));
    net_.close();
    last = 0;
    if (tries_ < 3 && !only_) attempt(); else fail(f);
}

void Link::fail(Failure f) {
    finder_.stop();
    net_.close();
    stage_ = Off;
    last = 0;
    Event e{Event::Failed};
    e.failure = f;
    events_.push_back(e);
}

void Link::disconnect() {
    if (stage_ == Off) return;
    finder_.stop();
    net_.close();
    stage_ = Off;
    note("left");
}

void Link::end(const std::string& why) {
    note("disconnected: " + why);
    const bool was = stage_ == Joined;
    finder_.stop();
    net_.close();
    stage_ = Off;
    events_.push_back({was ? Event::Closed : Event::Failed, 0, {}, was ? None : NoAnswer});
}

void Link::send(int message, const Bytes& data) {
    if (stage_ != Joined) return;
    for (Bytes& b : playlink::frame(message, data, kMost)) net_.send(0, std::move(b));
}

void Link::input(int message, const Bytes& data) {
    if (stage_ != Joined) return;
    repeated_ = playlink::frame(message, data, kMost)[0];
    again_ = now_;
    until_ = now_ + kRepeating;
}

void Link::tick(double now) {
    now_ = now;
    finder_.tick(now);
    if (stage_ == Off) return;
    if (stage_ == Searching) {
        if (finder_.found()) {
            if (finder_.state() == Place::Newer) return fail(OldApp);
            connect(finder_.address());
        } else if (now - since_ > kSearch) fail(NotFound);
        return;
    }
    net_.tick(now);
    Unet::Event e;
    while (stage_ > Searching && net_.next(e)) {
        if (e.kind == Unet::Event::Connected) {
            note("connected");
            stage_ = Greeting;
            since_ = now;
        } else if (e.kind == Unet::Event::Data) {
            std::vector<Unframer::Message> got;
            const bool good = unframer_.take(e.data, got);
            for (auto& m : got) if (stage_ > Trying) take(m);
            if (!good) note("a damaged message");
        } else if (stage_ != Joined) missed(NoAnswer);
        else end(e.error == Unet::Mismatch ? "another version of the network settings" : "error " + std::to_string(e.error));
    }
    if (stage_ == Trying && now - since_ > kConnect) missed(NoAnswer);
    else if (stage_ == Greeting && now - since_ > kGreeting) missed(NoGreeting);
    if (stage_ == Joined && !repeated_.empty() && now >= again_) {
        net_.send(1, repeated_);
        again_ = std::max(again_ + kRepeat, now);
        if (now >= until_) repeated_.clear();
    }
}

bool Link::next(Event& e) {
    if (events_.empty()) return false;
    e = std::move(events_.front());
    events_.pop_front();
    return true;
}

void Link::take(const Unframer::Message& m) {
    if (stage_ == Greeting && m.type == Welcome) {
        Reader r(m.data);
        const Bytes b = r.bytes();
        const Place p = readPlace(b.data(), b.size());
        if (p.state == Place::Newer) return fail(OldApp);
        if (p.state != Place::Good || (p.ip && p.ip != ip_)) note("a greeting from " + std::to_string(p.ip));
        if (p.state == Place::Good && p.ip && p.ip != ip_ && !only_) return missed(NoGreeting);
        stage_ = Joined;
        last = ip_;
        events_.push_back({Event::Opened});
        return;
    }
    if (m.type >= MasterAccepted && m.type <= LevelSelected) events_.push_back({Event::Message, m.type, m.data});
    else note("message " + std::to_string(m.type));
}

} // namespace melbits
