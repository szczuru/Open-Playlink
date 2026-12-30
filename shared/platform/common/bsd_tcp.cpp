#ifndef PLAYLINK_OWN_TCP
#include "../../core/tcp.hpp"

#include <arpa/inet.h>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

namespace playlink {
namespace {

class BsdTcp : public ITcp {
public:
    ~BsdTcp() override { close(); }

    bool connect(uint32_t ip, int port) override {
        close();
        fd_ = socket(AF_INET, SOCK_STREAM, 0);
        if (fd_ < 0) return false;
        int on = 1;
        setsockopt(fd_, IPPROTO_TCP, TCP_NODELAY, &on, sizeof on);
#ifdef SO_NOSIGPIPE
        setsockopt(fd_, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on);
#endif
        sockaddr_in a;
        memset(&a, 0, sizeof a);
        a.sin_family = AF_INET;
        a.sin_port = htons((uint16_t)port);
        a.sin_addr.s_addr = htonl(ip);
        if (fcntl(fd_, F_SETFL, fcntl(fd_, F_GETFL, 0) | O_NONBLOCK) < 0) { close(); return false; }
        const int r = ::connect(fd_, (sockaddr*)&a, sizeof a);
        if (r < 0 && errno != EINPROGRESS && errno != EWOULDBLOCK && errno != EAGAIN) { close(); return false; }
        state_ = r == 0 ? Open : Opening;
        return true;
    }

    State state() override {
        if (state_ != Opening) return state_;
        fd_set w, e;
        FD_ZERO(&w); FD_ZERO(&e);
        FD_SET(fd_, &w); FD_SET(fd_, &e);
        timeval none{0, 0};
        if (select(fd_ + 1, nullptr, &w, &e, &none) <= 0) return state_;
        int error = 0;
        socklen_t n = sizeof error;
        if (getsockopt(fd_, SOL_SOCKET, SO_ERROR, &error, &n) < 0 || error || FD_ISSET(fd_, &e)) close();
        else state_ = Open;
        return state_;
    }

    int send(const uint8_t* data, int size) override {
        if (state_ != Open) return 0;
#ifdef MSG_NOSIGNAL
        const int n = (int)::send(fd_, data, (size_t)size, MSG_NOSIGNAL);
#else
        const int n = (int)::send(fd_, data, (size_t)size, 0);
#endif
        if (n >= 0) return n;
        if (!later()) close();
        return 0;
    }

    int receive(uint8_t* data, int size) override {
        if (state_ != Open) return 0;
        const int n = (int)recv(fd_, data, (size_t)size, 0);
        if (n > 0) return n;
        if (n == 0 || !later()) close();
        return 0;
    }

    void close() override {
        if (fd_ >= 0) ::close(fd_);
        fd_ = -1;
        state_ = Closed;
    }

private:
    static bool later() { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR; }
    int fd_ = -1;
    State state_ = Closed;
};

} // namespace

std::unique_ptr<ITcp> createTcp() { return std::make_unique<BsdTcp>(); }

} // namespace playlink
#endif
