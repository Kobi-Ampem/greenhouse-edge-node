#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>

#include "gh/controller.hpp"

namespace gh {

// One reading as it travels. `boot` counts device starts (kept in flash), `seq` counts readings
// since this start: together they number every reading the device ever took, so the receiver
// can name every missing one. `epoch_ms` is wall-clock time from SNTP, or 0 before the clock is
// set; `uptime_ms` always exists. `dropped` is how many readings the device's buffer has had to
// throw away this boot, so a gap can be told apart from a loss in transit.
struct Record {
  uint32_t boot = 0;
  uint32_t seq = 0;
  uint32_t uptime_ms = 0;
  int64_t epoch_ms = 0;
  float temp_c = 0, humidity_pct = 0, tank_level_mm = 0, light_raw = 0;
  uint8_t state = 0;
  uint16_t alarms = 0;
  bool fan = false, pump = false;
  uint32_t dropped = 0;
};

constexpr int kRecordVersion = 1;

namespace detail {
// Appends a float with two decimals, or null for a failed read (JSON has no NaN or infinity).
// A huge value (only a corrupted reading could be one) switches to exponent form: "%.2f" of
// 3.4e38 is 42 characters, and four of them would not fit in a record.
inline int put_float(char* out, std::size_t n, const char* key, float v) {
  if (!std::isfinite(v)) return std::snprintf(out, n, ",\"%s\":null", key);
  const char* fmt = std::fabs(v) < 1e9f ? ",\"%s\":%.2f" : ",\"%s\":%.6e";
  return std::snprintf(out, n, fmt, key, static_cast<double>(v));
}
}  // namespace detail

// Writes the record as one JSON object into out (no heap). Returns its length, or 0 if it did
// not fit.
inline std::size_t encode(const Record& r, char* out, std::size_t n) {
  std::size_t len = 0;
  auto add = [&](int written) {
    if (written < 0 || len + static_cast<std::size_t>(written) >= n) return false;
    len += static_cast<std::size_t>(written);
    return true;
  };
  if (!add(std::snprintf(out, n, "{\"v\":%d,\"b\":%lu,\"s\":%lu,\"u\":%lu,\"t\":%lld", kRecordVersion,
                         static_cast<unsigned long>(r.boot), static_cast<unsigned long>(r.seq),
                         static_cast<unsigned long>(r.uptime_ms), static_cast<long long>(r.epoch_ms))))
    return 0;
  if (!add(detail::put_float(out + len, n - len, "temp_c", r.temp_c))) return 0;
  if (!add(detail::put_float(out + len, n - len, "humidity_pct", r.humidity_pct))) return 0;
  if (!add(detail::put_float(out + len, n - len, "tank_level_mm", r.tank_level_mm))) return 0;
  if (!add(detail::put_float(out + len, n - len, "light_raw", r.light_raw))) return 0;
  if (!add(std::snprintf(out + len, n - len, ",\"state\":%u,\"alarms\":%u,\"fan\":%d,\"pump\":%d,\"drop\":%lu}",
                         static_cast<unsigned>(r.state), static_cast<unsigned>(r.alarms), r.fan ? 1 : 0,
                         r.pump ? 1 : 0, static_cast<unsigned long>(r.dropped))))
    return 0;
  return len;
}

// The longest record (every field at its widest) is below this, checked in the tests.
constexpr std::size_t kMaxRecordJson = 256;

}  // namespace gh
