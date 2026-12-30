// A connection that never blocks. The platforms have ordinary sockets for it (bsd_tcp.cpp); the tests have their own.
#pragma once
#include <cstdint>
#include <memory>

namespace playlink {

struct ITcp {
    enum State { Closed, Opening, Open };
    virtual ~ITcp() = default;
    virtual bool connect(uint32_t ip, int port) = 0;            // begins; ip in host order
    virtual State state() = 0;                                  // Closed also when it failed or the other side has gone
    virtual int send(const uint8_t* data, int size) = 0;        // how much was taken, 0 when there is no room now
    virtual int receive(uint8_t* data, int size) = 0;           // 0 when there is nothing
    virtual void close() = 0;
};

std::unique_ptr<ITcp> createTcp();

} // namespace playlink
