#pragma once

// TCP to the broker on Linux, non-blocking, behind the core's Transport interface. `down` makes
// it behave like a lost network: open() fails and an open connection is cut.

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <cstdint>
#include <string>

#include "gh/transport.hpp"

class PosixTransport : public gh::Transport {
 public:
  PosixTransport(std::string host, uint16_t port) : host_(std::move(host)), port_(port) {}
  ~PosixTransport() override { close(); }

  bool down = false;  // simulated outage

  bool open() override {
    close();
    if (down) return false;
    fd_ = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd_ < 0) return false;
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(port_);
    if (::inet_pton(AF_INET, host_.c_str(), &a.sin_addr) != 1 ||
        ::connect(fd_, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0) {
      close();
      return false;
    }
    const int one = 1;
    ::setsockopt(fd_, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);  // small packets, no batching delay
    ::fcntl(fd_, F_SETFL, ::fcntl(fd_, F_GETFL) | O_NONBLOCK);
    return true;
  }

  void close() override {
    if (fd_ >= 0) ::close(fd_);
    fd_ = -1;
  }

  bool connected() override {
    if (down) close();
    return fd_ >= 0;
  }

  int write(const uint8_t* data, std::size_t len) override {
    if (!connected()) return -1;
    std::size_t sent = 0;
    while (sent < len) {  // packets are small; wait briefly if the socket buffer is full
      const ssize_t n = ::send(fd_, data + sent, len - sent, MSG_NOSIGNAL);
      if (n > 0) {
        sent += static_cast<std::size_t>(n);
      } else if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
        pollfd p{fd_, POLLOUT, 0};
        if (::poll(&p, 1, 100) <= 0) return -1;
      } else {
        return -1;
      }
    }
    return static_cast<int>(len);
  }

  int read(uint8_t* data, std::size_t len) override {
    if (!connected()) return -1;
    const ssize_t n = ::recv(fd_, data, len, 0);
    if (n > 0) return static_cast<int>(n);
    if (n == 0) return -1;  // the broker closed the connection
    return (errno == EAGAIN || errno == EWOULDBLOCK) ? 0 : -1;
  }

  // Waits up to timeout_ms for incoming bytes (so the simulator does not spin).
  void wait_readable(int timeout_ms) {
    if (fd_ < 0) return;
    pollfd p{fd_, POLLIN, 0};
    ::poll(&p, 1, timeout_ms);
  }

 private:
  std::string host_;
  uint16_t port_;
  int fd_ = -1;
};
