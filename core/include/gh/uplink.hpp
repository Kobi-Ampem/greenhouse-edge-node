#pragma once

#include <cstdint>

#include "gh/mqtt_client.hpp"
#include "gh/record.hpp"
#include "gh/ring_buffer.hpp"

namespace gh {

// Sends readings in order, one at a time, at QoS 1. A reading leaves the buffer only when the
// broker acknowledges it (PUBACK), so a connection lost mid-send just means sending it again
// (with the DUP flag) after reconnecting. Delivery is therefore at least once: the receiver
// drops repeats by (boot, seq). One reading in flight keeps the order simple; at one reading per
// second that is plenty (experiment 3 measures the replay rate after an outage).
template <std::size_t N>
class Uplink {
 public:
  Uplink(mqtt::Client& client, const char* topic, uint32_t ack_timeout_ms = 10'000)
      : client_(client), topic_(topic), ack_timeout_ms_(ack_timeout_ms) {}

  void add(Record r) {
    const bool full = buffer_.size() == N;
    // The reading carries the running count of readings this buffer has dropped, including
    // the one this push is about to drop.
    r.dropped = buffer_.dropped() + (full ? 1u : 0u);
    // If the oldest reading is in flight it is the one about to be dropped: forget its packet
    // id, or its late PUBACK would pop the next reading, which was never sent.
    if (full && in_flight_ != 0) in_flight_ = 0;
    buffer_.push(r);
  }

  void poll(uint32_t now_ms) {
    client_.poll(now_ms);
    if (!client_.connected()) {
      in_flight_ = 0;  // anything unacknowledged is sent again after reconnecting
      return;
    }
    const uint16_t ack = client_.take_ack();
    if (in_flight_ != 0 && ack == in_flight_) {
      buffer_.pop();
      in_flight_ = 0;
      delivered_++;
    }
    if (in_flight_ != 0 && now_ms - sent_ms_ >= ack_timeout_ms_) {
      client_.disconnect();  // no PUBACK: assume the link is broken and start over
      in_flight_ = 0;
      return;
    }
    if (in_flight_ == 0 && !buffer_.empty()) send(now_ms);
  }

  std::size_t pending() const { return buffer_.size(); }
  uint32_t dropped() const { return buffer_.dropped(); }
  uint32_t delivered() const { return delivered_; }
  uint32_t resent() const { return resent_; }

 private:
  void send(uint32_t now_ms) {
    char json[kMaxRecordJson];
    const Record& r = buffer_.front();
    const std::size_t n = encode(r, json, sizeof json);
    const bool dup = sent_before_ && last_seq_ == r.seq && last_boot_ == r.boot;
    in_flight_ = client_.publish(topic_, json, n, dup, now_ms);
    if (in_flight_ != 0) {
      sent_ms_ = now_ms;
      if (dup) resent_++;
      sent_before_ = true;
      last_seq_ = r.seq;
      last_boot_ = r.boot;
    }
  }

  mqtt::Client& client_;
  const char* topic_;
  uint32_t ack_timeout_ms_;
  RingBuffer<Record, N> buffer_;
  uint16_t in_flight_ = 0;
  uint32_t sent_ms_ = 0;
  bool sent_before_ = false;
  uint32_t last_seq_ = 0, last_boot_ = 0;
  uint32_t delivered_ = 0, resent_ = 0;
};

}  // namespace gh
