// Finds consoles with the PS4 device discovery broadcast (UDP 987).
#pragma once
#include "transport.hpp"

#include <string>
#include <vector>

namespace kip {

struct Console { uint32_t ip; std::string name, app; bool awake; double seen; };

class Discovery {
public:
    explicit Discovery(IUdp& socket) : socket_(socket) {}
    void start();
    void addTarget(uint32_t ip) { if (ip) targets_.push_back(ip); }     // subnet broadcast, last used console
    // For systems that forbid broadcasts (iOS): asks the addresses of the network one by one.
    void sweep(uint32_t ownIp, uint32_t mask);
    void stop();
    void tick(double now);
    const std::vector<Console>& consoles() const { return list_; }   // sorted by name

    static bool parseReply(const std::string& text, Console& out);

private:
    IUdp& socket_;
    bool running_ = false;
    double last_ = -10;
    std::vector<Console> list_;
    std::vector<uint32_t> targets_{0xFFFFFFFF};
    uint32_t own_ = 0, first_ = 0, count_ = 0, next_ = 0;   // the sweep: hosts first_ .. first_ + count_ - 1
};

} // namespace kip
