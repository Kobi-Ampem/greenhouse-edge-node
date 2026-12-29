#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace gh {

// Each task calls beat() every time round its loop; check() names the first task that has not
// beaten within its own allowance. The ESP32's hardware task watchdog uses one timeout for every
// task it watches; this lets the network task, which may block for seconds in a connect, have a
// longer allowance than sensing without loosening the watchdog for everything else.
template <std::size_t N>
class Heartbeats {
 public:
  static constexpr int kNone = -1;

  explicit Heartbeats(const std::array<uint32_t, N>& allowance_ms) : allowance_(allowance_ms) {}

  void beat(std::size_t task, uint32_t now_ms) {
    last_[task] = now_ms;
    started_[task] = true;
  }

  // The overdue task, or kNone. A task that never beat yet is not judged (still starting).
  int check(uint32_t now_ms) const {
    for (std::size_t i = 0; i < N; i++) {
      if (started_[i] && now_ms - last_[i] > allowance_[i]) return static_cast<int>(i);  // wrap-safe
    }
    return kNone;
  }

 private:
  std::array<uint32_t, N> allowance_;
  std::array<uint32_t, N> last_{};
  std::array<bool, N> started_{};
};

}  // namespace gh
