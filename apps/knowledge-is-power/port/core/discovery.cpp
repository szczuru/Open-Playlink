#include "discovery.hpp"

#include <algorithm>

namespace kip {

static constexpr double kPollInterval = 1.0, kForgetAfter = 6.0;

void Discovery::start() { if (!running_) running_ = socket_.open(0); }
void Discovery::sweep(uint32_t ownIp, uint32_t mask) {
    if (mask < 0xFFFFFF00) mask = 0xFFFFFF00;       // of a large network only the part around this device
    const uint32_t hosts = ~mask;                   // with the address of the network itself and the broadcast
    const uint32_t first = (ownIp & mask) + 1, count = ownIp && hosts > 2 ? hosts - 1 : 0;
    if (own_ == ownIp && first_ == first && count_ == count) return;
    own_ = ownIp; first_ = first; count_ = count; next_ = 0;
}

void Discovery::stop() { if (running_) socket_.close(); running_ = false; list_.clear(); }

bool Discovery::parseReply(const std::string& t, Console& c) {
    if (t.compare(0, 5, "HTTP/") != 0) return false;
    size_t code = t.find(' ');
    if (code == std::string::npos) return false;
    c.awake = t.compare(code + 1, 3, "200") == 0;
    for (size_t p = t.find('\n'); p != std::string::npos && p + 1 < t.size();) {
        size_t e = t.find('\n', ++p), colon = t.find(':', p);
        std::string value;
        if (colon != std::string::npos && (e == std::string::npos || colon < e)) {
            value = t.substr(colon + 1, (e == std::string::npos ? t.size() : e) - colon - 1);
            while (!value.empty() && (value.back() == '\r' || value.back() == '\0')) value.pop_back();
            std::string key = t.substr(p, colon - p);
            if (key == "host-name") c.name = value;
            else if (key == "running-app-name") c.app = value;
        }
        p = e;
    }
    return true;
}

void Discovery::tick(double now) {
    if (!running_) return;
    static const char probe[] = "SRCH * HTTP/1.1\ndevice-discovery-protocol-version:00020020\n";
    auto ask = [&](uint32_t ip) { socket_.sendTo(ip, wire::kDiscoveryPort, (const uint8_t*)probe, sizeof probe - 1); };
    if (now - last_ >= kPollInterval) {
        last_ = now;
        for (uint32_t ip : targets_) ask(ip);
        if (count_) for (auto& c : list_) ask(c.ip);        // the sweep takes too long to keep them alive
    }
    // A few addresses at a time: a whole network takes about two seconds at 60 frames per second.
    for (int i = 0; i < 2 && count_; ++i) {
        const uint32_t ip = first_ + next_;
        next_ = (next_ + 1) % count_;
        if (ip != own_) ask(ip);
    }
    uint8_t buf[2048];
    uint32_t ip;
    for (int n, i = 0; i < 32 && (n = socket_.receive(buf, sizeof buf, ip)) > 0; ++i) {
        Console c{ip, "", "", false, now};
        if (!parseReply(std::string((char*)buf, n), c)) continue;
        auto it = std::find_if(list_.begin(), list_.end(), [&](const Console& o) { return o.ip == ip; });
        if (it == list_.end()) list_.push_back(c); else *it = c;
    }
    list_.erase(std::remove_if(list_.begin(), list_.end(), [&](const Console& c) { return now - c.seen > kForgetAfter; }), list_.end());
    std::sort(list_.begin(), list_.end(), [](const Console& a, const Console& b) { return a.name < b.name; });
}

} // namespace kip
