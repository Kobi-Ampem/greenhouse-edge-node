#include "gh/controller.hpp"

#include <gtest/gtest.h>

#include <limits>

using namespace gh;

namespace {
constexpr float kNaN = std::numeric_limits<float>::quiet_NaN();
Inputs at(uint32_t t, float temp, float tank = 500.0f, float hum = 60.0f) {
  return Inputs{temp, hum, tank, 1'000.0f + static_cast<float>(t % 7), t};
}
}  // namespace

TEST(Controller, NormalDay) {
  Controller c;
  const Outputs o = c.step(at(0, 25.0f));
  EXPECT_FALSE(o.fan);
  EXPECT_FALSE(o.pump);
  EXPECT_EQ(o.state, State::Normal);
  EXPECT_EQ(o.alarms, 0);
}

TEST(Controller, HeatTurnsTheFanOnThenAlarms) {
  Controller c;
  EXPECT_TRUE(c.step(at(0, 31.0f)).fan);
  Outputs o = c.step(at(1'000, 36.0f));
  EXPECT_EQ(o.state, State::Warning);
  EXPECT_TRUE(o.alarms & kHot);
  o = c.step(at(2'000, 41.0f));
  EXPECT_EQ(o.state, State::Critical);
  EXPECT_TRUE(o.alarms & kVeryHot);
}

TEST(Controller, FanRespectsItsMinimumOnTime) {
  Controller c;
  EXPECT_TRUE(c.step(at(0, 31.0f)).fan);
  EXPECT_TRUE(c.step(at(10'000, 25.0f)).fan);   // cool already, but only on for 10 s
  EXPECT_FALSE(c.step(at(60'000, 25.0f)).fan);  // 60 s minimum reached
}

TEST(Controller, RefillsAndAlarmsOnALowTank) {
  Controller c;
  Outputs o = c.step(at(0, 25.0f, 290.0f));
  EXPECT_TRUE(o.pump);
  o = c.step(at(1'000, 25.0f, 190.0f));
  EXPECT_TRUE(o.alarms & kTankLow);
  EXPECT_EQ(o.state, State::Warning);
  o = c.step(at(2'000, 25.0f, 70.0f));
  EXPECT_EQ(o.state, State::Critical);
  // Refilled: the pump stops at 800 mm once its minimum on-time has passed.
  EXPECT_FALSE(c.step(at(40'000, 25.0f, 810.0f)).pump);
}

TEST(Controller, FailSafeWhenTheTemperatureSensorDies) {
  Controller c;
  c.step(at(0, 25.0f));
  Outputs o{};
  for (uint32_t t = 1; t <= 5; t++) o = c.step(at(t * 1'000, kNaN));
  EXPECT_TRUE(o.alarms & kTempFault);
  EXPECT_TRUE(o.fan) << "fan runs while temperature is unknown";
  EXPECT_EQ(o.state, State::Warning);
}

TEST(Controller, FailSafeWhenTheLevelSensorDies) {
  Controller c;
  EXPECT_TRUE(c.step(at(0, 25.0f, 250.0f)).pump);
  Outputs o{};
  for (uint32_t t = 1; t <= 5; t++) o = c.step(at(40'000 + t * 1'000, 25.0f, kNaN));
  EXPECT_TRUE(o.alarms & kTankFault);
  EXPECT_FALSE(o.pump) << "pump stops while the level is unknown";
}

TEST(Controller, OneMissedReadChangesNothing) {
  Controller c;
  EXPECT_TRUE(c.step(at(0, 31.0f)).fan);
  const Outputs o = c.step(at(1'000, kNaN));
  EXPECT_TRUE(o.fan);
  EXPECT_EQ(o.alarms, 0);
}
