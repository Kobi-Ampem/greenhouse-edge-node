#pragma once

#include <cmath>
#include <cstdint>

#include "gh/hysteresis.hpp"
#include "gh/sensor_check.hpp"

namespace gh {

enum class State : uint8_t { Normal = 0, Warning = 1, Critical = 2 };

// Alarm bits, so one reading can report several problems at once.
enum Alarm : uint16_t {
  kHot = 1 << 0,
  kVeryHot = 1 << 1,
  kHumid = 1 << 2,
  kTankLow = 1 << 3,
  kTankDry = 1 << 4,
  kTempFault = 1 << 5,
  kHumidityFault = 1 << 6,
  kTankFault = 1 << 7,
  kLightFault = 1 << 8,
};

struct Inputs {
  float temp_c;         // NaN when the read failed
  float humidity_pct;
  float tank_level_mm;  // water depth in the tank
  float light_raw;      // ADC counts
  uint32_t now_ms;
};

struct Outputs {
  bool fan;
  bool pump;            // refills the tank
  State state;
  uint16_t alarms;
};

// Every number a grower might change, in one place. Defaults for a tomato greenhouse in Ghana;
// the hysteresis bands and relay times are set by experiment 1 (experiments/RESULTS.md).
struct Settings {
  float fan_on_c = 30.0f, fan_off_c = 28.0f;
  float hot_c = 35.0f, hot_clear_c = 33.0f;
  float very_hot_c = 40.0f, very_hot_clear_c = 38.0f;
  float humid_pct = 90.0f, humid_clear_pct = 85.0f;
  float refill_on_mm = 300.0f, refill_off_mm = 800.0f;  // tank 1,000 mm deep
  float tank_low_mm = 200.0f, tank_low_clear_mm = 250.0f;
  float tank_dry_mm = 80.0f, tank_dry_clear_mm = 120.0f;
  uint32_t fan_min_on_ms = 60'000, fan_min_off_ms = 60'000;
  uint32_t pump_min_on_ms = 30'000, pump_min_off_ms = 120'000;
  CheckConfig temp{-40.0f, 80.0f, 5, 600, 3};        // DHT22 range; 10 identical minutes = stuck
  CheckConfig humidity{0.0f, 100.0f, 5, 600, 3};
  CheckConfig tank{0.0f, 1'000.0f, 5, 0, 3};          // a full, still tank is legitimately constant
  CheckConfig light{0.0f, 4'095.0f, 5, 0, 3};         // 12-bit ADC; constant all night
};

// One decision per reading. Fail-safe per actuator when its sensor is faulty: the fan runs
// (overheating kills plants faster than extra ventilation), the pump stops (a refill with no
// level reading could overflow or run dry).
class Controller {
 public:
  explicit Controller(const Settings& s = Settings{})
      : fan_band_(Hysteresis::rising(s.fan_on_c, s.fan_off_c)),
        hot_(Hysteresis::rising(s.hot_c, s.hot_clear_c)),
        very_hot_(Hysteresis::rising(s.very_hot_c, s.very_hot_clear_c)),
        humid_(Hysteresis::rising(s.humid_pct, s.humid_clear_pct)),
        refill_(Hysteresis::falling(s.refill_on_mm, s.refill_off_mm)),
        low_(Hysteresis::falling(s.tank_low_mm, s.tank_low_clear_mm)),
        dry_(Hysteresis::falling(s.tank_dry_mm, s.tank_dry_clear_mm)),
        fan_(s.fan_min_on_ms, s.fan_min_off_ms),
        pump_(s.pump_min_on_ms, s.pump_min_off_ms),
        temp_check_(s.temp),
        humidity_check_(s.humidity),
        tank_check_(s.tank),
        light_check_(s.light) {}

  Outputs step(const Inputs& in) {
    uint16_t alarms = 0;
    const bool temp_ok = temp_check_.update(in.temp_c) == Fault::None;
    const bool humidity_ok = humidity_check_.update(in.humidity_pct) == Fault::None;
    const bool tank_ok = tank_check_.update(in.tank_level_mm) == Fault::None;
    const bool light_ok = light_check_.update(in.light_raw) == Fault::None;
    if (!temp_ok) alarms |= kTempFault;
    if (!humidity_ok) alarms |= kHumidityFault;
    if (!tank_ok) alarms |= kTankFault;
    if (!light_ok) alarms |= kLightFault;

    bool want_fan = true;  // fail-safe
    if (temp_ok && !std::isnan(in.temp_c)) {
      want_fan = fan_band_.update(in.temp_c);
      if (hot_.update(in.temp_c)) alarms |= kHot;
      if (very_hot_.update(in.temp_c)) alarms |= kVeryHot;
    } else if (temp_ok) {
      want_fan = fan_band_.active();  // a single missed read: keep doing what we were doing
    }
    if (humidity_ok && !std::isnan(in.humidity_pct) && humid_.update(in.humidity_pct)) {
      alarms |= kHumid;
    }
    bool want_pump = false;  // fail-safe
    if (tank_ok && !std::isnan(in.tank_level_mm)) {
      want_pump = refill_.update(in.tank_level_mm);
      if (low_.update(in.tank_level_mm)) alarms |= kTankLow;
      if (dry_.update(in.tank_level_mm)) alarms |= kTankDry;
    } else if (tank_ok) {
      want_pump = refill_.active();
    }
    Outputs out;
    out.fan = fan_.request(want_fan, in.now_ms);
    out.pump = pump_.request(want_pump, in.now_ms);
    out.alarms = alarms;
    out.state = (alarms & (kVeryHot | kTankDry)) ? State::Critical
                : alarms                         ? State::Warning
                                                 : State::Normal;
    return out;
  }

  const Relay& fan() const { return fan_; }
  const Relay& pump() const { return pump_; }

 private:
  Hysteresis fan_band_, hot_, very_hot_, humid_, refill_, low_, dry_;
  Relay fan_, pump_;
  SensorCheck temp_check_, humidity_check_, tank_check_, light_check_;
};

}  // namespace gh
