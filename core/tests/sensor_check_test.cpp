#include "gh/sensor_check.hpp"

#include <gtest/gtest.h>

#include <limits>

using gh::Fault;
using gh::SensorCheck;

namespace {
constexpr float kNaN = std::numeric_limits<float>::quiet_NaN();
constexpr gh::CheckConfig kTemp{-40.0f, 80.0f, 3, 5, 2};  // DHT22's range
}  // namespace

TEST(SensorCheck, OneMissedReadIsNotAFault) {
  SensorCheck t(kTemp);
  EXPECT_EQ(t.update(24.0f), Fault::None);
  EXPECT_EQ(t.update(kNaN), Fault::None);
  EXPECT_EQ(t.update(kNaN), Fault::None);
  EXPECT_EQ(t.update(24.1f), Fault::None);
}

TEST(SensorCheck, AStreakOfMissedReadsIs) {
  SensorCheck t(kTemp);
  t.update(kNaN);
  t.update(kNaN);
  EXPECT_EQ(t.update(kNaN), Fault::NoResponse);
  EXPECT_EQ(t.update(24.0f), Fault::NoResponse);  // one good reading is not enough
  EXPECT_EQ(t.update(24.1f), Fault::None);         // recover_after = 2
}

TEST(SensorCheck, ImpossibleValues) {
  SensorCheck t(kTemp);
  EXPECT_EQ(t.update(85.0f), Fault::OutOfRange);
  EXPECT_FALSE(t.ok());
  t.update(20.0f);
  EXPECT_EQ(t.update(20.5f), Fault::None);
}

TEST(SensorCheck, AStuckSensor) {
  SensorCheck t(kTemp);
  for (int i = 0; i < 4; i++) EXPECT_EQ(t.update(22.0f), Fault::None);
  EXPECT_EQ(t.update(22.0f), Fault::Stuck);  // fifth identical reading
  EXPECT_EQ(t.update(22.1f), Fault::Stuck);
  EXPECT_EQ(t.update(22.2f), Fault::None);
}

TEST(SensorCheck, MissesInsideAStuckRunDoNotResetIt) {
  SensorCheck t(kTemp);
  t.update(22.0f);
  t.update(22.0f);
  t.update(kNaN);
  t.update(22.0f);
  t.update(22.0f);
  EXPECT_EQ(t.update(22.0f), Fault::Stuck);
}

TEST(SensorCheck, StuckDetectionCanBeOff) {
  SensorCheck light({0.0f, 4095.0f, 3, 0, 1});  // a light sensor in the dark reads 0 for hours
  for (int i = 0; i < 1000; i++) EXPECT_EQ(light.update(0.0f), Fault::None);
}
