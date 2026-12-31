#include "link.hpp"

#include <algorithm>
#include <cstdlib>

namespace wordhunters {

using playlink::Reader;
using playlink::Writer;

// --- finding the PS4 --------------------------------------------------------

void Finder::start() {
    found_.clear();
    other_ = false;
    end_ = now_ + 4;
    next_ = now_ + 0.2;
    state_ = udp_.open(kFindFrom) || udp_.open(0) ? Looking : Failed;
    if (state_ == Looking) ask();
}

void Finder::stop() { if (state_ == Looking) state_ = Idle; udp_.close(); }

void Finder::ask() {
    const std::string s = kAsk;
    Bytes b{(uint8_t)(s.size() >> 8), (uint8_t)s.size()};
    b.insert(b.end(), s.begin(), s.end());
    for (uint32_t ip : targets) if (ip) udp_.sendTo(ip, kFindPort, b.data(), (int)b.size());
}

void Finder::tick(double now) {
    now_ = now;
    if (state_ != Looking) return;
    uint8_t b[2048];
    uint32_t ip = 0;
    for (int n; (n = udp_.receive(b, sizeof b, ip)) > 0;) {
        if (n < 2) continue;
        const size_t size = std::min<size_t>((size_t)(b[0] << 8 | b[1]), (size_t)n - 2);
        std::string s((const char*)b + 2, size);
        s.erase(std::remove(s.begin(), s.end(), '\0'), s.end());
        const std::string mark = kAnswer;
        if (s.compare(0, mark.size(), mark)) continue;
        s.erase(0, mark.size());
        const size_t cut = s.rfind("::/");
        if (cut == std::string::npos) continue;
        if (std::atoi(s.c_str() + cut + 3) != kVersion) { other_ = true; continue; }
        s.resize(cut);
        if (std::none_of(found_.begin(), found_.end(), [&](const Found& f) { return f.ip == ip; })) found_.push_back({s, ip});
    }
    if (now >= end_) { state_ = Done; udp_.close(); return; }
    if (now >= next_) { next_ = now + (targets.size() > 8 ? 1 : 0.2); ask(); }      // one by one through a whole network: not so often
}

// --- the connection ---------------------------------------------------------

void Link::connect(uint32_t ip) {
    net_.close();
    events_.clear();
    queue_.clear();
    waiting_.clear();
    for (auto& u : unframer_) u.clear();
    number_ = 0;
    ip_ = ip;
    heard_ = sent_ = now_;
    go(Trying);
    if (!net_.connect(ip, kNetwork)) end("no socket");
}

void Link::cut() { net_.close(); stage_ = Off; queue_.clear(); }

void Link::leave() {
    if (stage_ != Joined) { if (stage_ != Leaving) cut(); return; }
    put(0, Dead, {});
    go(Leaving);
}

void Link::end(const std::string& why) {
    if (log) log("disconnected: " + why);
    cut();
    events_.push_back({Event::Closed, {}});
}

void Link::put(int channel, int type, const Bytes& data) {
    for (Bytes& b : playlink::frame(type, data)) net_.send(channel, std::move(b));
    sent_ = now_;
}

void Link::send(const std::string& text) {
    if (stage_ != Joined) return;
    const int number = number_++ & 0xFFFF;
    int place = 0;
    for (size_t at = 0; at < text.size(); at += kPart, ++place) {
        const size_t n = std::min(kPart, text.size() - at);
        queue_.push_back({number, at + n == text.size() ? kLast : place, Bytes(text.begin() + (ptrdiff_t)at, text.begin() + (ptrdiff_t)(at + n))});
    }
}

void Link::take(int type, const Bytes& data) {
    heard_ = now_;
    switch (type) {
        case Text:
            if (stage_ == Joined && data.size() > 4) {
                Event e{Event::Message, Json::parse((const char*)data.data() + 4, data.size() - 4)};
                if (e.json.isObject()) events_.push_back(std::move(e));
                else if (log) log("not understood: " + std::string(data.begin() + 4, data.end()));
            }
            break;
        case Ping: if (now_ - sent_ > 0.25) put(1, Ping, {}); break;
        case Dead: end("the PS4 has closed the game"); break;
        case Ack:
            if (stage_ == Greeting) { go(Joined); events_.push_back({Event::Opened, {}}); }
            else if (stage_ == Joined) {
                Reader r(data);
                const uint32_t what = (uint32_t)r.packed();
                waiting_.erase(std::remove(waiting_.begin(), waiting_.end(), what), waiting_.end());
            }
            break;
        default: break;
    }
}

void Link::tick(double now) {
    now_ = now;
    if (stage_ == Off) return;
    net_.tick(now);
    Unet::Event e;
    while (stage_ != Off && net_.next(e)) {
        if (e.kind == Unet::Event::Connected) {
            if (stage_ != Trying) continue;
            put(0, Uid, Writer().string(uid).data);
            go(Greeting);
        } else if (e.kind == Unet::Event::Disconnected) {
            if (stage_ == Leaving) cut();
            else end("network library, error " + std::to_string(e.error));
        } else {
            std::vector<playlink::Unframer::Message> in;
            unframer_[e.channel & 1].take(e.data, in);
            for (auto& m : in) if (stage_ != Off) take(m.type, m.data);
        }
    }
    while (stage_ == Joined && !queue_.empty() && waiting_.size() < kMostWaiting) {
        const Part p = std::move(queue_.front());
        queue_.pop_front();
        Bytes b = Writer().u16(p.number).u16(p.place).data;
        b.insert(b.end(), p.data.begin(), p.data.end());
        put(0, Text, b);
        if (p.place != kLast) waiting_.push_back((uint32_t)p.number << 16 | (uint32_t)p.place);
    }
    if (stage_ == Joined && now - heard_ > 6) end("silence");
    else if (stage_ == Trying && now - since_ > 5) end("no connection");
    else if (stage_ == Greeting && now - since_ > 5) end("no answer");
    else if (stage_ == Leaving && now - since_ > 0.5) cut();
}

bool Link::next(Event& e) {
    if (events_.empty()) return false;
    e = std::move(events_.front());
    events_.pop_front();
    return true;
}

} // namespace wordhunters
