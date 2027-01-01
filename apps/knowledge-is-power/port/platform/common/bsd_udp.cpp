#include "bsd_udp.hpp"

#include <arpa/inet.h>
#include <cstring>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

namespace kip {

static sockaddr_in address(uint32_t ip, int port) {
    sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons((uint16_t)port);
    a.sin_addr.s_addr = htonl(ip);
    return a;
}

bool BsdUdp::open(int port) {
    close();
    fd_ = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd_ < 0) return false;
    int on = 1;
    setsockopt(fd_, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);
    setsockopt(fd_, SOL_SOCKET, SO_BROADCAST, &on, sizeof on);
#ifdef __3DS__
    static int spare = 49200;       // this system does not choose a port by itself
    if (!port) port = spare = spare >= 49900 ? 49200 : spare + 1;
#endif
    sockaddr_in a = address(INADDR_ANY, port);
    if (bind(fd_, (sockaddr*)&a, sizeof a) < 0 || fcntl(fd_, F_SETFL, fcntl(fd_, F_GETFL, 0) | O_NONBLOCK) < 0) {
        close();
        return false;
    }
    return true;
}

void BsdUdp::close() {
    if (fd_ >= 0) ::close(fd_);
    fd_ = -1;
}

bool BsdUdp::sendTo(uint32_t ip, int port, const uint8_t* data, int size) {
    if (fd_ < 0) return false;
    sockaddr_in a = address(ip, port);
    return sendto(fd_, data, size, 0, (sockaddr*)&a, sizeof a) == size;
}

int BsdUdp::receive(uint8_t* buffer, int capacity, uint32_t& ip) {
    if (fd_ < 0) return -1;
    sockaddr_in a;
    socklen_t n = sizeof a;
    int got = (int)recvfrom(fd_, buffer, capacity, 0, (sockaddr*)&a, &n);
    if (got > 0) ip = ntohl(a.sin_addr.s_addr);
    return got;
}

} // namespace kip
