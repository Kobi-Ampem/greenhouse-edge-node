#pragma once

// MQTT 3.1.1 packets (OASIS standard, 2014), only those a publishing sensor needs. Encoders
// write into a caller's buffer and return the length, or 0 if it does not fit: no heap.

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace gh::mqtt {

enum Type : uint8_t {
  kConnect = 1, kConnack = 2, kPublish = 3, kPuback = 4,
  kPingreq = 12, kPingresp = 13, kDisconnect = 14,
};

class Writer {
 public:
  Writer(uint8_t* buf, std::size_t cap) : buf_(buf), cap_(cap) {}
  void byte(uint8_t b) {
    if (len_ < cap_) buf_[len_] = b;
    len_++;
  }
  void u16(uint16_t v) {
    byte(static_cast<uint8_t>(v >> 8));
    byte(static_cast<uint8_t>(v & 0xFF));
  }
  void bytes(const void* p, std::size_t n) {
    for (std::size_t i = 0; i < n; i++) byte(static_cast<const uint8_t*>(p)[i]);
  }
  void str(const char* s) {  // UTF-8 string with a 2-byte length prefix
    const std::size_t n = std::strlen(s);
    u16(static_cast<uint16_t>(n));
    bytes(s, n);
  }
  // Remaining length: 7 bits per byte, high bit set when more follow (at most 4 bytes).
  void varint(std::size_t v) {
    do {
      uint8_t b = static_cast<uint8_t>(v % 128);
      v /= 128;
      if (v > 0) b |= 0x80;
      byte(b);
    } while (v > 0);
  }
  std::size_t done() const { return len_ <= cap_ ? len_ : 0; }

 private:
  uint8_t* buf_;
  std::size_t cap_;
  std::size_t len_ = 0;
};

constexpr std::size_t kMaxRemaining = 268'435'455;  // the largest 4-byte remaining length

inline std::size_t varint_size(std::size_t v) { return v < 128 ? 1 : v < 16'384 ? 2 : v < 2'097'152 ? 3 : 4; }

struct Will {
  const char* topic;
  const char* message;
};

// CONNECT with a clean session, and a retained QoS 1 will: if the node vanishes without a
// DISCONNECT, the broker publishes `will.message` on `will.topic` for it.
inline std::size_t connect(uint8_t* buf, std::size_t cap, const char* client_id, uint16_t keepalive_s,
                           const Will& will) {
  const std::size_t body = 10 + 2 + std::strlen(client_id) + 2 + std::strlen(will.topic) + 2 +
                           std::strlen(will.message);
  Writer w(buf, cap);
  w.byte(kConnect << 4);
  w.varint(body);
  w.str("MQTT");
  w.byte(4);                              // protocol level 3.1.1
  w.byte(0x02 | 0x04 | 0x08 | 0x20);      // clean session, will, will QoS 1, will retain
  w.u16(keepalive_s);
  w.str(client_id);
  w.str(will.topic);
  w.str(will.message);
  return w.done();
}

inline std::size_t publish(uint8_t* buf, std::size_t cap, const char* topic, uint16_t packet_id,
                           const void* payload, std::size_t payload_len, bool dup, bool retain = false) {
  const std::size_t body = 2 + std::strlen(topic) + 2 + payload_len;
  if (body > kMaxRemaining) return 0;
  Writer w(buf, cap);
  w.byte(static_cast<uint8_t>(kPublish << 4 | (dup ? 0x08 : 0) | 0x02 | (retain ? 0x01 : 0)));  // QoS 1
  w.varint(body);
  w.str(topic);
  w.u16(packet_id);
  w.bytes(payload, payload_len);
  return w.done();
}

inline std::size_t pingreq(uint8_t* buf, std::size_t cap) {
  Writer w(buf, cap);
  w.byte(kPingreq << 4);
  w.byte(0);
  return w.done();
}

inline std::size_t disconnect(uint8_t* buf, std::size_t cap) {
  Writer w(buf, cap);
  w.byte(kDisconnect << 4);
  w.byte(0);
  return w.done();
}

// A packet received from the broker. `body` points into the Reader's buffer and is valid until
// the next feed().
struct Packet {
  uint8_t type;
  uint8_t flags;
  const uint8_t* body;
  std::size_t len;
};

// Reassembles packets from a byte stream that may arrive in any pieces. Packets larger than N
// (a broker never sends a publishing-only client anything big) set an error, and the caller
// drops the connection.
template <std::size_t N = 64>
class Reader {
 public:
  // Takes one byte; returns true when it completes a packet, available from packet().
  bool feed(uint8_t b) {
    if (error_) return false;
    if (complete_) reset();
    if (pos_ == 0) {
      first_ = b;
      pos_ = 1;
      return false;
    }
    if (in_length_) {
      length_ += static_cast<std::size_t>(b & 0x7F) * multiplier_;
      multiplier_ *= 128;
      if (!(b & 0x80)) {
        in_length_ = false;
        if (length_ > N) {
          error_ = true;
          return false;
        }
        if (length_ == 0) return complete_ = true;
      } else if (multiplier_ > 128 * 128 * 128) {
        error_ = true;  // a fifth length byte is malformed
      }
      return false;
    }
    body_[got_++] = b;
    if (got_ == length_) complete_ = true;
    return complete_;
  }

  Packet packet() const {
    return Packet{static_cast<uint8_t>(first_ >> 4), static_cast<uint8_t>(first_ & 0x0F), body_, length_};
  }
  bool error() const { return error_; }
  void reset() {
    pos_ = got_ = length_ = 0;
    multiplier_ = 1;
    in_length_ = true;
    complete_ = error_ = false;
  }

 private:
  uint8_t body_[N]{};
  uint8_t first_ = 0;
  std::size_t pos_ = 0, got_ = 0, length_ = 0, multiplier_ = 1;
  bool in_length_ = true, complete_ = false, error_ = false;
};

inline uint16_t u16_at(const uint8_t* p) { return static_cast<uint16_t>(p[0] << 8 | p[1]); }

}  // namespace gh::mqtt
