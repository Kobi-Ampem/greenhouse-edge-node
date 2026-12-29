#include "../sim.hpp"

#include <gtest/gtest.h>

#include "gh/controller.hpp"

namespace {
// Runs the real controller against the model for `hours`; returns the hottest true temperature.
double run_day(double hours, bool controlled, gh::Controller& c, sim::Greenhouse& g, const sim::Fault& f = {}) {
  double hottest = 0;
  bool fan = false, pump = false;
  for (uint32_t t = 0; t < hours * 3600; t++) {
    g.step(t, fan, pump, f);
    const auto r = g.read(t, f);
    if (controlled) {
      const auto o = c.step({r.temp_c, r.humidity_pct, r.tank_mm, r.light_raw, t * 1000u});
      fan = o.fan;
      pump = o.pump;
    }
    hottest = std::max(hottest, g.truth().temp_c);
  }
  return hottest;
}
}  // namespace

TEST(Sim, UncontrolledAfternoonGetsHotAndTheFanHelps) {
  gh::Controller c1, c2;
  sim::Greenhouse open_loop(1), closed_loop(1);
  const double hot = run_day(24, false, c1, open_loop);
  const double cooled = run_day(24, true, c2, closed_loop);
  EXPECT_GT(hot, 34.0) << "without a fan the afternoon should overheat";
  EXPECT_LT(cooled, hot - 2.0);
}

TEST(Sim, PumpKeepsTheTankUp) {
  gh::Controller c;
  sim::Greenhouse g(2);
  run_day(48, true, c, g);
  EXPECT_GT(g.truth().tank_mm, 250.0);
  EXPECT_GE(c.pump().switches(), 2u);
}

TEST(Sim, FaultsShowInTheReadings) {
  sim::Greenhouse g(3);
  const sim::Fault dead{sim::FaultKind::TempDead, 10, 20};
  for (uint32_t t = 0; t < 30; t++) {
    g.step(t, false, false, dead);
    const auto r = g.read(t, dead);
    if (t >= 10 && t < 20) {
      EXPECT_TRUE(std::isnan(r.temp_c)) << t;
    }
  }
  const sim::Fault stuck{sim::FaultKind::TempStuck, 0, 100};
  float first = 0;
  for (uint32_t t = 0; t < 100; t++) {
    g.step(t, false, false, stuck);
    const auto r = g.read(t, stuck);
    if (t == 0) first = r.temp_c;
    if (!std::isnan(r.temp_c)) {
      EXPECT_EQ(r.temp_c, first);
    }
  }
}
