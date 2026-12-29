#pragma once

// The core's Transport over the ESP32's WiFiClient.

#include <WiFi.h>

#include "gh/transport.hpp"

class WifiTransport : public gh::Transport {
 public:
  WifiTransport(const char* host, uint16_t port) : host_(host), port_(port) {}

  bool open() override {
    if (WiFi.status() != WL_CONNECTED) return false;
    client_.stop();
    if (!client_.connect(host_, port_, 3'000)) return false;  // blocks up to 3 s (network task only)
    client_.setNoDelay(true);
    return true;
  }
  void close() override { client_.stop(); }
  bool connected() override { return WiFi.status() == WL_CONNECTED && client_.connected(); }
  int write(const uint8_t* data, std::size_t len) override {
    return client_.write(data, len) == len ? static_cast<int>(len) : -1;
  }
  int read(uint8_t* data, std::size_t len) override {
    if (!client_.connected()) return -1;
    const int avail = client_.available();
    if (avail <= 0) return 0;
    return client_.read(data, std::min<std::size_t>(len, static_cast<std::size_t>(avail)));
  }

 private:
  const char* host_;
  uint16_t port_;
  WiFiClient client_;
};
