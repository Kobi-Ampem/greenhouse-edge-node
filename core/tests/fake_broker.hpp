#pragma once

// A scripted MQTT broker behind the Transport interface, for tests: it parses what the client
// sends and answers like a broker, unless told to misbehave.

#include <deque>
#include <string>
#include <vector>

#include "gh/mqtt_packet.hpp"
#include "gh/transport.hpp"

struct Published {
  std::string topic;
  uint16_t id;
  std::string payload;
  bool dup;
  bool retain;
};

class FakeBroker : public gh::Transport {
 public:
  // Script
  int refuse_opens = 0;       // the next N open() calls fail
  uint8_t connack_code = 0;   // non-zero: refuse the CONNECT
  bool answer_connect = true;
  bool answer_pings = true;
  bool ack_publishes = true;

  // Observations
  std::vector<Published> published;
  int connects = 0, pings = 0, disconnects = 0, opens = 0;

  void kill() { up_ = false; }  // the network drops

  bool open() override {
    opens++;
    if (refuse_opens > 0) {
      refuse_opens--;
      return false;
    }
    up_ = true;
    to_client_.clear();
    reader_.reset();
    return true;
  }
  void close() override { up_ = false; }
  bool connected() override { return up_; }

  int write(const uint8_t* data, std::size_t len) override {
    if (!up_) return -1;
    for (std::size_t i = 0; i < len; i++)
      if (reader_.feed(data[i])) on_packet(reader_.packet());
    return static_cast<int>(len);
  }

  int read(uint8_t* data, std::size_t len) override {
    if (!up_) return -1;
    std::size_t n = 0;
    while (n < len && !to_client_.empty()) {
      data[n++] = to_client_.front();
      to_client_.pop_front();
    }
    return static_cast<int>(n);
  }

 private:
  void on_packet(const gh::mqtt::Packet& p) {
    using namespace gh::mqtt;
    if (p.type == kConnect) {
      connects++;
      if (answer_connect) reply({0x20, 2, 0, connack_code});
    } else if (p.type == kPublish) {
      const uint16_t tl = u16_at(p.body);
      Published m;
      m.topic.assign(reinterpret_cast<const char*>(p.body + 2), tl);
      m.id = u16_at(p.body + 2 + tl);
      m.payload.assign(reinterpret_cast<const char*>(p.body + 4 + tl), p.len - 4 - tl);
      m.dup = p.flags & 0x08;
      m.retain = p.flags & 0x01;
      published.push_back(m);
      if (ack_publishes) reply({0x40, 2, static_cast<uint8_t>(m.id >> 8), static_cast<uint8_t>(m.id & 0xFF)});
    } else if (p.type == kPingreq) {
      pings++;
      if (answer_pings) reply({0xD0, 0});
    } else if (p.type == kDisconnect) {
      disconnects++;
    }
  }
  void reply(std::initializer_list<uint8_t> bytes) { to_client_.insert(to_client_.end(), bytes); }

  bool up_ = false;
  std::deque<uint8_t> to_client_;
  gh::mqtt::Reader<512> reader_;
};
