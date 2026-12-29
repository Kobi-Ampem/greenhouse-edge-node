#include "gh/mqtt_packet.hpp"

#include <gtest/gtest.h>

#include <vector>

using namespace gh::mqtt;

namespace {
std::vector<uint8_t> bytes(std::size_t (*f)(uint8_t*, std::size_t)) {
  uint8_t buf[16];
  return std::vector<uint8_t>(buf, buf + f(buf, sizeof buf));
}
}  // namespace

TEST(Mqtt, ConnectBytes) {
  uint8_t buf[128];
  const std::size_t n = connect(buf, sizeof buf, "n1", 30, Will{"s", "off"});
  const std::vector<uint8_t> want = {
      0x10, 22,                                  // CONNECT, remaining length 10 + 12
      0, 4, 'M', 'Q', 'T', 'T', 4,               // protocol name and level
      0x2E,                                      // clean session, will QoS 1 retained
      0, 30,                                     // keep-alive
      0, 2, 'n', '1',                            // client id
      0, 1, 's',                                 // will topic
      0, 3, 'o', 'f', 'f'};                      // will message
  EXPECT_EQ(std::vector<uint8_t>(buf, buf + n), want);
}

TEST(Mqtt, PublishQos1Bytes) {
  uint8_t buf[64];
  std::size_t n = publish(buf, sizeof buf, "a/b", 0x1234, "hi", 2, false);
  EXPECT_EQ(std::vector<uint8_t>(buf, buf + n),
            (std::vector<uint8_t>{0x32, 9, 0, 3, 'a', '/', 'b', 0x12, 0x34, 'h', 'i'}));
  n = publish(buf, sizeof buf, "a/b", 1, "hi", 2, true, true);
  EXPECT_EQ(buf[0], 0x3B);  // DUP and RETAIN set, QoS 1
}

TEST(Mqtt, SmallControlPackets) {
  EXPECT_EQ(bytes(pingreq), (std::vector<uint8_t>{0xC0, 0}));
  EXPECT_EQ(bytes(disconnect), (std::vector<uint8_t>{0xE0, 0}));
}

TEST(Mqtt, RemainingLengthBoundaries) {
  // The spec's table: 127 is one byte, 128 two, 16,383 two, 16,384 three.
  const std::pair<std::size_t, std::vector<uint8_t>> cases[] = {
      {0, {0x00}}, {127, {0x7F}}, {128, {0x80, 0x01}}, {16'383, {0xFF, 0x7F}},
      {16'384, {0x80, 0x80, 0x01}}, {268'435'455, {0xFF, 0xFF, 0xFF, 0x7F}}};
  for (const auto& [v, want] : cases) {
    uint8_t buf[8];
    Writer w(buf, sizeof buf);
    w.varint(v);
    EXPECT_EQ(std::vector<uint8_t>(buf, buf + w.done()), want) << v;
    EXPECT_EQ(varint_size(v), want.size()) << v;
  }
}

TEST(Mqtt, EncodersRefuseSmallBuffers) {
  uint8_t buf[10];
  EXPECT_EQ(publish(buf, sizeof buf, "topic/long", 1, "payload", 7, false), 0u);
  EXPECT_EQ(connect(buf, sizeof buf, "client", 30, Will{"t", "m"}), 0u);
}

TEST(MqttReader, ReassemblesPacketsFromAnyPieces) {
  // CONNACK accepted, then PUBACK for packet 7, then PINGRESP, one byte at a time.
  const uint8_t stream[] = {0x20, 2, 0, 0, 0x40, 2, 0, 7, 0xD0, 0};
  Reader<> r;
  std::vector<Packet> got;
  for (uint8_t b : stream)
    if (r.feed(b)) got.push_back(r.packet());
  ASSERT_EQ(got.size(), 3u);
  EXPECT_EQ(got[0].type, kConnack);
  EXPECT_EQ(got[1].type, kPuback);
  EXPECT_EQ(got[2].type, kPingresp);
  EXPECT_EQ(got[2].len, 0u);
}

TEST(MqttReader, PubackCarriesItsId) {
  Reader<> r;
  const uint8_t head[] = {0x40, 2, 0x12};
  for (uint8_t b : head) EXPECT_FALSE(r.feed(b));
  ASSERT_TRUE(r.feed(0x34));
  EXPECT_EQ(u16_at(r.packet().body), 0x1234);
}

TEST(MqttReader, OversizeAndMalformedLengthsAreErrors) {
  Reader<8> small;
  const uint8_t big[] = {0x30, 9};
  for (uint8_t b : big) small.feed(b);
  EXPECT_TRUE(small.error());
  Reader<> bad;
  const uint8_t five[] = {0x30, 0x80, 0x80, 0x80, 0x80};
  for (uint8_t b : five) bad.feed(b);
  EXPECT_TRUE(bad.error());
}
