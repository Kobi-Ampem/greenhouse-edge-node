#include "gh/hysteresis.hpp"

#include <gtest/gtest.h>

using gh::Hysteresis;
using gh::Relay;

TEST(Hysteresis, RisingNeedsToFallBelowTheLowerLevel) {
  auto hot = Hysteresis::rising(30.0f, 28.0f);
  EXPECT_FALSE(hot.update(29.9f));
  EXPECT_TRUE(hot.update(30.0f));   // on at the upper level
  EXPECT_TRUE(hot.update(29.0f));   // still on inside the band
  EXPECT_TRUE(hot.update(28.1f));
  EXPECT_FALSE(hot.update(28.0f));  // off at the lower level
  EXPECT_FALSE(hot.update(29.9f));  // and stays off inside the band
}

TEST(Hysteresis, FallingForALowTank) {
  auto low = Hysteresis::falling(200.0f, 300.0f);  // mm of water
  EXPECT_FALSE(low.update(250.0f));
  EXPECT_TRUE(low.update(200.0f));
  EXPECT_TRUE(low.update(299.0f));
  EXPECT_FALSE(low.update(300.0f));
}

TEST(Hysteresis, NoiseAroundOneLevelDoesNotChatter) {
  auto hot = Hysteresis::rising(30.0f, 28.0f);
  int flips = 0;
  bool last = false;
  for (int i = 0; i < 1000; i++) {
    const float noisy = 30.0f + ((i % 2) ? 0.3f : -0.3f);  // 29.7, 30.3, 29.7, ...
    if (hot.update(noisy) != last) flips++, last = !last;
  }
  EXPECT_EQ(flips, 1);
}

TEST(Hysteresis, NoBandKeepsItsDirection) {
  // on == off: a plain threshold. It must still mean "too hot", not "too cold".
  auto hot = Hysteresis::rising(30.0f, 30.0f);
  EXPECT_FALSE(hot.update(25.0f));
  EXPECT_TRUE(hot.update(31.0f));
  EXPECT_FALSE(hot.update(29.0f));
  auto low = Hysteresis::falling(200.0f, 200.0f);
  EXPECT_FALSE(low.update(500.0f));
  EXPECT_TRUE(low.update(150.0f));
}

TEST(Relay, HonoursMinimumOnAndOffTimes) {
  Relay pump(10'000, 5'000);
  EXPECT_TRUE(pump.request(true, 0));        // the first change is immediate
  EXPECT_TRUE(pump.request(false, 9'999));   // too soon to stop
  EXPECT_FALSE(pump.request(false, 10'000));
  EXPECT_FALSE(pump.request(true, 14'999));  // too soon to restart
  EXPECT_TRUE(pump.request(true, 15'000));
  EXPECT_EQ(pump.switches(), 3u);
}

TEST(Relay, WorksAcrossTheMillisecondCounterWrap) {
  Relay fan(10'000, 10'000);
  const uint32_t before_wrap = 0xFFFF'F000u;  // about 4 s before millis() wraps to 0
  EXPECT_TRUE(fan.request(true, before_wrap));
  EXPECT_TRUE(fan.request(false, before_wrap + 5'000u));   // wrapped, 5 s held: refused
  EXPECT_FALSE(fan.request(false, before_wrap + 10'000u)); // wrapped, 10 s held: allowed
}
