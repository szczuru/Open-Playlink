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
};

} // namespace kip
