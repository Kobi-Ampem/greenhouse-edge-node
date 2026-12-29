#include "gh/heartbeat.hpp"

#include <gtest/gtest.h>

using Beats = gh::Heartbeats<2>;

TEST(Heartbeats, NamesTheTaskThatStopped) {
  Beats hb({5'000, 30'000});  // sensing, network
  hb.beat(0, 0);
  hb.beat(1, 0);
  for (uint32_t t = 1'000; t <= 20'000; t += 1'000) {
    hb.beat(0, t);  // sensing keeps going; network is stuck in a connect
    EXPECT_EQ(hb.check(t), Beats::kNone) << t;
  }
  EXPECT_EQ(hb.check(30'001), 0) << "sensing stopped beating at 20 s; 5 s allowance";
  hb.beat(0, 30'001);
  EXPECT_EQ(hb.check(30'001), 1) << "network past its 30 s allowance";
}

TEST(Heartbeats, NotJudgedBeforeTheFirstBeat) {
  Beats hb({1'000, 1'000});
  EXPECT_EQ(hb.check(1'000'000), Beats::kNone);
}

TEST(Heartbeats, WorksAcrossTheMillisecondWrap) {
  Beats hb({5'000, 5'000});
  const uint32_t near = 0xFFFF'FC00u;
  hb.beat(0, near);
  hb.beat(1, near);
  EXPECT_EQ(hb.check(near + 4'000u), Beats::kNone);  // wrapped, 4 s
  EXPECT_EQ(hb.check(near + 6'000u), 0);              // wrapped, 6 s
}
