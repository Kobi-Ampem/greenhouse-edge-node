#pragma once

#include <cmath>
#include <cstdint>

namespace gh {

enum class Fault : uint8_t { None, OutOfRange, NoResponse, Stuck };

inline const char* to_string(Fault f) {
  switch (f) {
    case Fault::None: return "none";
    case Fault::OutOfRange: return "out_of_range";
    case Fault::NoResponse: return "no_response";
    case Fault::Stuck: return "stuck";
  }
  return "?";
}

struct CheckConfig {
  float min;                 // physically possible range
  float max;
  uint16_t missing_limit;    // this many missing readings in a row: NoResponse
  uint16_t stuck_limit;      // this many identical readings in a row: Stuck (0 disables)
  uint16_t recover_after;    // this many good readings in a row clear a fault
};

// Decides whether one sensor channel can be trusted. A missing reading is NaN (the DHT22
// library returns NaN on a failed read; the ultrasonic driver does too on an echo timeout).
// One bad reading is not a fault (a single failed DHT22 read is normal); a streak is. Control
// ignores a channel while it is faulty, and the fault is reported so a person can fix it.
class SensorCheck {
 public:
  explicit constexpr SensorCheck(CheckConfig c) : c_(c) {}

  // Returns the channel's fault after this reading.
  Fault update(float value) {
    Fault now = Fault::None;
    if (std::isnan(value)) {
      missing_++;
      if (missing_ >= c_.missing_limit) now = Fault::NoResponse;
    } else {
      missing_ = 0;
      if (value < c_.min || value > c_.max) {
        now = Fault::OutOfRange;
      } else {
        same_ = (have_last_ && value == last_) ? same_ + 1 : 1;
        last_ = value;
        have_last_ = true;
        if (c_.stuck_limit != 0 && same_ >= c_.stuck_limit) now = Fault::Stuck;
      }
    }
    if (std::isnan(value) && now == Fault::None) {
      return fault_;  // a single miss changes nothing either way
    }
    if (now != Fault::None) {
      fault_ = now;
      good_ = 0;
    } else if (fault_ != Fault::None && ++good_ >= c_.recover_after) {
      fault_ = Fault::None;
    }
    return fault_;
  }

  Fault fault() const { return fault_; }
  bool ok() const { return fault_ == Fault::None; }

 private:
  CheckConfig c_;
  Fault fault_ = Fault::None;
  uint16_t missing_ = 0;
  uint16_t same_ = 0;
  uint16_t good_ = 0;
  float last_ = 0;
  bool have_last_ = false;
};

}  // namespace gh
