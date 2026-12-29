#include "gh/record.hpp"

#include <gtest/gtest.h>

#include <fstream>
#include <limits>
#include <sstream>
#include <string>

using gh::Record;

namespace {
std::string json(const Record& r, std::size_t n = gh::kMaxRecordJson) {
  char buf[512];
  const std::size_t len = gh::encode(r, buf, n);
  return std::string(buf, len);
}
}  // namespace

// The exact bytes are a contract with the Python ingestor: tests/golden_record.json holds the
// same line and the ingestor's tests decode it.
TEST(Record, GoldenEncoding) {
  Record r;
  r.boot = 3;
  r.seq = 17;
  r.uptime_ms = 12'345;
  r.epoch_ms = 1'798'761'600'000;  // 2027-01-01T00:00:00Z
  r.temp_c = 24.3f;
  r.humidity_pct = 61.25f;
  r.tank_level_mm = 812.0f;
  r.light_raw = 1023.0f;
  r.state = 1;
  r.alarms = gh::kHumid;
  r.pump = true;
  r.dropped = 2;
  std::ifstream f(GOLDEN_RECORD);
  std::stringstream want;
  want << f.rdbuf();
  std::string w = want.str();
  if (!w.empty() && w.back() == '\n') w.pop_back();
  EXPECT_EQ(json(r), w);
}

TEST(Record, FailedReadIsNull) {
  Record r;
  r.temp_c = std::numeric_limits<float>::quiet_NaN();
  EXPECT_NE(json(r).find("\"temp_c\":null"), std::string::npos);
}

TEST(Record, InfinityIsNull) {
  Record r;
  r.light_raw = std::numeric_limits<float>::infinity();
  EXPECT_NE(json(r).find("\"light_raw\":null"), std::string::npos);
}

TEST(Record, WidestRecordFits) {
  Record r;
  r.boot = r.seq = r.uptime_ms = r.dropped = 4'294'967'295u;
  r.epoch_ms = std::numeric_limits<int64_t>::min();
  r.temp_c = r.humidity_pct = r.tank_level_mm = r.light_raw = -3.4e38f;
  r.state = 255;
  r.alarms = 65'535;
  EXPECT_GT(json(r).size(), 0u);
  EXPECT_LT(json(r).size(), gh::kMaxRecordJson);
}

TEST(Record, TooSmallABufferGivesZero) {
  Record r;
  for (std::size_t n = 0; n < 40; n++) EXPECT_EQ(json(r, n), "") << n;
}

// Buffer RAM is slots x this size (experiment 2). Padding included: a uint32 before the int64
// costs 4 bytes, so a field reordering shows up here.
TEST(Record, SizeIsKnown) { EXPECT_EQ(sizeof(Record), 56u); }
