// Non-blocking UDP for platforms with BSD sockets (Switch, iOS, desktop; Vita through its newlib port).
#pragma once
#include "../../core/transport.hpp"

namespace kip {

class BsdUdp : public IUdp {
public:
    ~BsdUdp() override { close(); }
    bool open(int port) override;
    void close() override;
    bool sendTo(uint32_t ip, int port, const uint8_t* data, int size) override;
    int receive(uint8_t* buffer, int capacity, uint32_t& ip) override;
private:
    int fd_ = -1;
};

} // namespace kip
