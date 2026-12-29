#include "gh/mqtt_client.hpp"

#include <gtest/gtest.h>

#include "fake_broker.hpp"

using gh::mqtt::Client;
using State = Client::State;

namespace {
const gh::mqtt::ClientConfig kCfg{"node01", "gh/node01/status"};

// Polls every 100 ms from `from` to `to`.
void run(Client& c, uint32_t from, uint32_t to) {
  for (uint32_t t = from; t <= to; t += 100) c.poll(t);
}
}  // namespace

TEST(MqttClient, ConnectsAndAnnouncesItselfOnline) {
  FakeBroker b;
  Client c(b, kCfg);
  c.poll(0);
  EXPECT_EQ(c.state(), State::Connecting);
  c.poll(100);
  EXPECT_EQ(c.state(), State::Connected);
  ASSERT_EQ(b.published.size(), 1u);
  EXPECT_EQ(b.published[0].topic, "gh/node01/status");
  EXPECT_EQ(b.published[0].payload, "online");
  EXPECT_TRUE(b.published[0].retain);
}

TEST(MqttClient, PublishAndAck) {
  FakeBroker b;
  Client c(b, kCfg);
  run(c, 0, 200);
  c.take_ack();  // the "online" message
  const uint16_t id = c.publish("gh/node01/r", "{}", 2, false, 300);
  ASSERT_NE(id, 0);
  c.poll(400);
  EXPECT_EQ(c.take_ack(), id);
  EXPECT_EQ(c.take_ack(), 0);
}

TEST(MqttClient, RefusedConnectBacksOffExponentially) {
  FakeBroker b;
  b.connack_code = 5;  // not authorised
  Client c(b, kCfg);
  run(c, 0, 60'000);
  // Attempts at 0, then backoffs of 1, 2, 4, 8, 16, 32, 32 s ...: 0, 1, 3, 7, 15, 31 s.
  EXPECT_EQ(b.connects, 6);
  EXPECT_EQ(c.state(), State::Disconnected);
}

TEST(MqttClient, NoConnackTimesOut) {
  FakeBroker b;
  b.answer_connect = false;
  Client c(b, kCfg);
  run(c, 0, 4'900);
  EXPECT_EQ(c.state(), State::Connecting);
  c.poll(5'000);
  EXPECT_EQ(c.state(), State::Disconnected);
}

TEST(MqttClient, PingsAndNoticesADeadBroker) {
  FakeBroker b;
  Client c(b, kCfg);
  run(c, 0, 60'000);
  EXPECT_GE(b.pings, 3);  // every 15 s
  EXPECT_TRUE(c.connected());
  b.answer_pings = false;  // the broker is gone but the socket looks open (half-open TCP)
  run(c, 60'100, 110'000);
  EXPECT_GE(c.drops(), 1u);
}

TEST(MqttClient, ReconnectsAfterTheNetworkDrops) {
  FakeBroker b;
  Client c(b, kCfg);
  run(c, 0, 500);
  b.kill();
  c.poll(600);
  EXPECT_EQ(c.state(), State::Disconnected);
  b.refuse_opens = 2;  // network still down for two attempts
  run(c, 700, 20'000);
  EXPECT_TRUE(c.connected());
  EXPECT_EQ(c.connects(), 2u);
}

TEST(MqttClient, PacketIdsSkipZero) {
  FakeBroker b;
  Client c(b, kCfg);
  run(c, 0, 200);  // id 1 went to "online"
  uint16_t last = 0;
  for (int i = 0; i < 70'000; i++) {
    last = c.publish("t", "x", 1, false, 300);
    ASSERT_NE(last, 0) << i;
  }
}

TEST(MqttClient, PublishWhileDisconnectedIsRefused) {
  FakeBroker b;
  Client c(b, kCfg);
  EXPECT_EQ(c.publish("t", "x", 1, false, 0), 0);
}
