#include "gh/uplink.hpp"

#include <gtest/gtest.h>

#include <set>
#include <string>

#include "fake_broker.hpp"

using gh::Record;

namespace {
const gh::mqtt::ClientConfig kCfg{"node01", "gh/node01/status"};

Record reading(uint32_t seq) {
  Record r;
  r.boot = 1;
  r.seq = seq;
  r.temp_c = 25.0f;
  return r;
}

// The seq numbers the broker received as readings (not status messages).
std::vector<uint32_t> seqs(const FakeBroker& b) {
  std::vector<uint32_t> out;
  for (const auto& m : b.published) {
    if (m.topic != "gh/node01/r") continue;
    const auto at = m.payload.find("\"s\":");
    out.push_back(static_cast<uint32_t>(std::stoul(m.payload.substr(at + 4))));
  }
  return out;
}
}  // namespace

TEST(Uplink, DeliversInOrder) {
  FakeBroker b;
  gh::mqtt::Client c(b, kCfg);
  gh::Uplink<16> up(c, "gh/node01/r");
  for (uint32_t i = 0; i < 10; i++) up.add(reading(i));
  for (uint32_t t = 0; t < 5'000; t += 100) up.poll(t);
  EXPECT_EQ(up.delivered(), 10u);
  EXPECT_EQ(up.pending(), 0u);
  const std::vector<uint32_t> want = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9};
  EXPECT_EQ(seqs(b), want);
}

TEST(Uplink, ConnectionLostMidSendResendsWithDup) {
  FakeBroker b;
  gh::mqtt::Client c(b, kCfg);
  gh::Uplink<16> up(c, "gh/node01/r");
  for (uint32_t t = 0; t < 300; t += 100) up.poll(t);  // connected
  b.ack_publishes = false;
  up.add(reading(0));
  up.poll(300);    // sent, no PUBACK will come
  b.kill();
  up.poll(400);    // connection gone
  b.ack_publishes = true;
  for (uint32_t t = 500; t < 5'000; t += 100) up.poll(t);
  EXPECT_EQ(up.delivered(), 1u);
  EXPECT_EQ(up.resent(), 1u);
  const auto& last = b.published.back();
  EXPECT_TRUE(last.dup);
  EXPECT_EQ(seqs(b), (std::vector<uint32_t>{0, 0}));  // at least once: the receiver dedupes
}

TEST(Uplink, NoAckWithinTheTimeoutRestartsTheLink) {
  FakeBroker b;
  gh::mqtt::Client c(b, kCfg);
  gh::Uplink<16> up(c, "gh/node01/r", 2'000);
  for (uint32_t t = 0; t < 300; t += 100) up.poll(t);
  b.ack_publishes = false;
  up.add(reading(0));
  for (uint32_t t = 300; t < 2'500; t += 100) up.poll(t);
  EXPECT_EQ(b.disconnects, 1) << "a clean DISCONNECT after 2 s without a PUBACK";
  b.ack_publishes = true;
  for (uint32_t t = 2'500; t < 10'000; t += 100) up.poll(t);
  EXPECT_EQ(c.connects(), 2u);
  EXPECT_EQ(up.delivered(), 1u);
  EXPECT_TRUE(b.published.back().dup);
}

TEST(Uplink, OutageLongerThanTheBufferDropsTheOldestVisibly) {
  FakeBroker b;
  gh::mqtt::Client c(b, kCfg);
  gh::Uplink<8> up(c, "gh/node01/r");
  b.refuse_opens = 1'000'000;  // network down
  for (uint32_t i = 0; i < 20; i++) {
    up.add(reading(i));
    up.poll(i * 1'000);
  }
  EXPECT_EQ(up.pending(), 8u);
  EXPECT_EQ(up.dropped(), 12u);
  b.refuse_opens = 0;
  for (uint32_t t = 20'000; t < 80'000; t += 100) up.poll(t);
  EXPECT_EQ(seqs(b), (std::vector<uint32_t>{12, 13, 14, 15, 16, 17, 18, 19}));
  // The newest reading says how many were dropped, so the receiver can explain the gap 0..11.
  EXPECT_NE(b.published.back().payload.find("\"drop\":12"), std::string::npos);
}

TEST(Uplink, DroppingTheReadingInFlightDoesNotLoseTheNextOne) {
  FakeBroker b;
  gh::mqtt::Client c(b, kCfg);
  gh::Uplink<2> up(c, "gh/node01/r");
  for (uint32_t t = 0; t < 300; t += 100) up.poll(t);
  up.add(reading(0));
  up.poll(300);        // 0 sent; its PUBACK is on the way but not read yet
  up.add(reading(1));  // buffer: 0, 1 (full)
  up.add(reading(2));  // drops 0, the one in flight
  // The late PUBACK for 0 must not pop 1, which was never sent.
  for (uint32_t t = 400; t < 30'000; t += 100) up.poll(t);
  const auto got = seqs(b);
  const std::set<uint32_t> unique(got.begin(), got.end());
  EXPECT_TRUE(unique.count(1)) << "reading 1 was never sent";
  EXPECT_TRUE(unique.count(2));
}
