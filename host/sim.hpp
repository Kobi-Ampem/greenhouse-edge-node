#pragma once

// A simple greenhouse and tank model, and sensors with realistic noise and faults, so the core
// can be run for simulated days on the laptop. It is a model, not a greenhouse: the numbers are
// plausible for a small tunnel greenhouse in southern Ghana, not measured.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <random>

namespace sim {

constexpr float kNaN = std::numeric_limits<float>::quiet_NaN();
constexpr double kPi = 3.14159265358979323846;

enum class FaultKind { None, TempStuck, TempDead, TempSpike, TempDrift, TankLeak, LevelDead };

struct Fault {
  FaultKind kind = FaultKind::None;
  uint32_t from_s = 0, to_s = 0;  // active while from_s <= t < to_s (simulated seconds)
};

struct Truth {
  double temp_c = 26.0;
  double humidity_pct = 70.0;
  double tank_mm = 600.0;
  double light = 0.0;  // 0 to 1, sun intensity
};

class Greenhouse {
 public:
  explicit Greenhouse(uint32_t seed = 1) : rng_(seed) {}

  // Advances one second of simulated time; t_s is seconds since midnight of day 0.
  void step(uint32_t t_s, bool fan, bool pump, const Fault& fault) {
    const double hour = std::fmod(t_s / 3600.0, 24.0);
    const double sun = std::max(0.0, std::sin((hour - 6.0) / 12.0 * kPi));  // 06:00 to 18:00
    const double outside = 25.0 + 6.0 * std::sin((hour - 9.0) / 24.0 * 2 * kPi);  // max 15:00
    x_.light = sun;
    // Temperature: drawn toward outside air, heated by sun, cooled hard by the fan.
    const double toward_outside = (outside - x_.temp_c) / (fan ? 300.0 : 2'400.0);
    x_.temp_c += toward_outside + sun * 0.004;
    // Humidity falls as the air warms, rises at night (a rough relative-humidity behaviour).
    const double target_rh = std::clamp(95.0 - 2.2 * (x_.temp_c - 20.0), 35.0, 98.0);
    x_.humidity_pct += (target_rh - x_.humidity_pct) / 600.0;
    // Tank: drip irrigation drains it in the day, the pump refills it fast.
    x_.tank_mm -= 0.025 * sun;
    if (pump) x_.tank_mm += 0.5;
    if (active(fault, FaultKind::TankLeak, t_s)) x_.tank_mm -= 0.3;
    x_.tank_mm = std::clamp(x_.tank_mm, 0.0, 1'000.0);
  }

  const Truth& truth() const { return x_; }

  // What the sensors report this second (noise, quantisation, occasional failed reads, faults).
  struct Reading {
    float temp_c, humidity_pct, tank_mm, light_raw;
  };
  Reading read(uint32_t t_s, const Fault& fault) {
    std::normal_distribution<double> temp_noise(0.0, 0.2), rh_noise(0.0, 1.0), level_noise(0.0, 3.0);
    std::uniform_real_distribution<double> u(0.0, 1.0);
    Reading r{};
    // DHT22: 0.1 degree resolution; about 1 read in 100 fails (returns NaN).
    double temp = x_.temp_c + temp_noise(rng_);
    if (active(fault, FaultKind::TempDrift, t_s)) temp += (t_s - fault.from_s) / 600.0;  // +6 C an hour
    if (active(fault, FaultKind::TempSpike, t_s) && u(rng_) < 0.05) temp += 15.0;
    r.temp_c = static_cast<float>(std::round(temp * 10.0) / 10.0);
    r.humidity_pct = static_cast<float>(std::round(std::clamp(x_.humidity_pct + rh_noise(rng_), 0.0, 100.0) * 10.0) / 10.0);
    if (u(rng_) < 0.01) r.temp_c = r.humidity_pct = kNaN;
    if (active(fault, FaultKind::TempStuck, t_s)) {
      if (!stuck_) stuck_value_ = r.temp_c, stuck_ = true;
      r.temp_c = stuck_value_;
    } else {
      stuck_ = false;
    }
    if (active(fault, FaultKind::TempDead, t_s)) r.temp_c = r.humidity_pct = kNaN;
    // Ultrasonic level: millimetre resolution, rare missed echo.
    r.tank_mm = static_cast<float>(std::round(x_.tank_mm + level_noise(rng_)));
    if (u(rng_) < 0.005 || active(fault, FaultKind::LevelDead, t_s)) r.tank_mm = kNaN;
    // Light-dependent resistor on a 12-bit ADC.
    r.light_raw = static_cast<float>(std::round(200.0 + 3'500.0 * x_.light + 20.0 * (u(rng_) - 0.5)));
    return r;
  }

  static bool active(const Fault& f, FaultKind k, uint32_t t_s) { return f.kind == k && t_s >= f.from_s && t_s < f.to_s; }

 private:
  Truth x_;
  std::mt19937 rng_;
  bool stuck_ = false;
  float stuck_value_ = 0;
};

}  // namespace sim
