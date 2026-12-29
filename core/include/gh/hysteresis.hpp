#pragma once

#include <cstdint>

namespace gh {

// A threshold with two levels, so a value hovering near one level cannot flip the output on
// every reading. Rising, for "too hot": active from `on` upward, inactive again only at `off`
// or below. Falling, for "tank too low": active from `on` downward, inactive again only at
// `off` or above. The direction is stated, never inferred from which level is larger: with
// on == off (no band) inference would pick the wrong one and run a fan only when it is cool
// (docs/LOG.md).
//
// Values are float: the ESP32's FPU does single precision in hardware, double in software.
class Hysteresis {
 public:
  enum class Direction { Rising, Falling };

  static constexpr Hysteresis rising(float on, float off) { return Hysteresis(Direction::Rising, on, off); }
  static constexpr Hysteresis falling(float on, float off) { return Hysteresis(Direction::Falling, on, off); }

  bool update(float value) {
    const bool rising = dir_ == Direction::Rising;
    if (!active_) {
      active_ = rising ? value >= on_ : value <= on_;
    } else {
      active_ = rising ? value > off_ : value < off_;
    }
    return active_;
  }

  bool active() const { return active_; }

 private:
  constexpr Hysteresis(Direction d, float on, float off) : dir_(d), on_(on), off_(off) {}

  Direction dir_;
  float on_;
  float off_;
  bool active_ = false;
};

// A relay (pump, fan) that refuses to change state sooner than a minimum time after the last
// change, which protects motors from rapid cycling. Times are milliseconds from a counter that
// wraps (Arduino's millis() wraps after 49.7 days); unsigned subtraction keeps working across
// the wrap.
class Relay {
 public:
  constexpr Relay(uint32_t min_on_ms, uint32_t min_off_ms)
      : min_on_ms_(min_on_ms), min_off_ms_(min_off_ms) {}

  // Asks for a state; returns the state the relay is actually in afterwards.
  bool request(bool want_on, uint32_t now_ms) {
    if (want_on == on_) return on_;
    const uint32_t held = now_ms - changed_ms_;  // wraps correctly
    if (started_ && held < (on_ ? min_on_ms_ : min_off_ms_)) return on_;
    on_ = want_on;
    changed_ms_ = now_ms;
    started_ = true;
    switches_++;
    return on_;
  }

  bool on() const { return on_; }
  uint32_t switches() const { return switches_; }

 private:
  uint32_t min_on_ms_;
  uint32_t min_off_ms_;
  bool on_ = false;
  bool started_ = false;  // the first change is never delayed
  uint32_t changed_ms_ = 0;
  uint32_t switches_ = 0;
};

}  // namespace gh
