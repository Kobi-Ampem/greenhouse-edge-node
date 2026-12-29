#pragma once

#include <cstdint>
#include <cstring>

#include "gh/mqtt_packet.hpp"
#include "gh/transport.hpp"

namespace gh::mqtt {

struct ClientConfig {
  const char* client_id;
  const char* status_topic;      // retained "online" on connect; the will says "offline"
  uint16_t keepalive_s = 30;
  uint32_t connack_timeout_ms = 5'000;
  uint32_t backoff_min_ms = 1'000;
  uint32_t backoff_max_ms = 32'000;
};

// A publishing MQTT client as a state machine: call poll() often with the current time and it
// connects, keeps the link alive, notices when it is dead and reconnects with exponential
// backoff. It never blocks and never allocates. QoS 1: the caller gets the packet id of each
// PUBACK from take_ack() and decides what to resend.
class Client {
 public:
  enum class State { Disconnected, Connecting, Connected };

  Client(Transport& t, const ClientConfig& c) : t_(t), c_(c), backoff_ms_(c.backoff_min_ms) {}

  void poll(uint32_t now_ms) {
    if (state_ != State::Disconnected && !t_.connected()) return drop(now_ms);
    switch (state_) {
      case State::Disconnected:
        if (static_cast<uint32_t>(now_ms - retry_at_ms_) < 0x8000'0000u) start(now_ms);
        return;
      case State::Connecting:
        receive(now_ms);
        if (state_ == State::Connecting && now_ms - since_ms_ >= c_.connack_timeout_ms) drop(now_ms);
        return;
      case State::Connected:
        receive(now_ms);
        if (state_ != State::Connected) return;
        if (now_ms - last_rx_ms_ >= c_.keepalive_s * 1'500u) return drop(now_ms);  // 1.5 x keep-alive
        if (now_ms - last_tx_ms_ >= c_.keepalive_s * 500u) {  // ping at half the keep-alive
          uint8_t buf[2];
          send(buf, pingreq(buf, sizeof buf), now_ms);
        }
        return;
    }
  }

  // Sends a QoS 1 PUBLISH; returns its packet id, or 0 if not connected or the send failed.
  uint16_t publish(const char* topic, const void* payload, std::size_t len, bool dup, uint32_t now_ms,
                   bool retain = false) {
    if (state_ != State::Connected) return 0;
    next_id_ = static_cast<uint16_t>(next_id_ == 0xFFFF ? 1 : next_id_ + 1);  // 0 is not a valid id
    uint8_t buf[kMaxPacket];
    const std::size_t n = mqtt::publish(buf, sizeof buf, topic, next_id_, payload, len, dup, retain);
    if (n == 0 || !send(buf, n, now_ms)) return 0;
    return next_id_;
  }

  // The id of a PUBACK received since the last call, or 0.
  uint16_t take_ack() {
    const uint16_t id = acked_;
    acked_ = 0;
    return id;
  }

  void disconnect() {
    if (state_ == State::Connected) {
      uint8_t buf[2];
      t_.write(buf, mqtt::disconnect(buf, sizeof buf));
    }
    t_.close();
    state_ = State::Disconnected;
  }

  State state() const { return state_; }
  bool connected() const { return state_ == State::Connected; }
  uint32_t connects() const { return connects_; }
  uint32_t drops() const { return drops_; }

  static constexpr std::size_t kMaxPacket = 384;

 private:
  void start(uint32_t now_ms) {
    since_ms_ = now_ms;
    if (!t_.open()) return drop(now_ms);
    reader_.reset();
    uint8_t buf[kMaxPacket];
    const std::size_t n = connect(buf, sizeof buf, c_.client_id, c_.keepalive_s, Will{c_.status_topic, "offline"});
    state_ = State::Connecting;
    if (n == 0 || !send(buf, n, now_ms)) drop(now_ms);
  }

  void receive(uint32_t now_ms) {
    uint8_t buf[64];
    for (;;) {
      const int n = t_.read(buf, sizeof buf);
      if (n < 0) return drop(now_ms);
      if (n == 0) return;
      for (int i = 0; i < n; i++) {
        if (reader_.feed(buf[i])) handle(reader_.packet(), now_ms);
        if (reader_.error()) return drop(now_ms);
        if (state_ == State::Disconnected) return;
      }
    }
  }

  void handle(const Packet& p, uint32_t now_ms) {
    last_rx_ms_ = now_ms;
    if (p.type == kConnack && state_ == State::Connecting) {
      if (p.len != 2 || p.body[1] != 0) return drop(now_ms);  // refused
      state_ = State::Connected;
      connects_++;
      backoff_ms_ = c_.backoff_min_ms;
      publish(c_.status_topic, "online", 6, false, now_ms, true);
    } else if (p.type == kPuback && p.len == 2) {
      acked_ = u16_at(p.body);
    }
  }

  bool send(const uint8_t* buf, std::size_t n, uint32_t now_ms) {
    if (t_.write(buf, n) != static_cast<int>(n)) {
      drop(now_ms);
      return false;
    }
    last_tx_ms_ = now_ms;
    return true;
  }

  void drop(uint32_t now_ms) {
    t_.close();
    if (state_ != State::Disconnected) drops_++;
    state_ = State::Disconnected;
    retry_at_ms_ = now_ms + backoff_ms_;
    backoff_ms_ = backoff_ms_ >= c_.backoff_max_ms / 2 ? c_.backoff_max_ms : backoff_ms_ * 2;
  }

  Transport& t_;
  ClientConfig c_;
  Reader<64> reader_;
  State state_ = State::Disconnected;
  uint32_t backoff_ms_;
  uint32_t retry_at_ms_ = 0, since_ms_ = 0, last_rx_ms_ = 0, last_tx_ms_ = 0;
  uint16_t next_id_ = 0, acked_ = 0;
  uint32_t connects_ = 0, drops_ = 0;
};

}  // namespace gh::mqtt
