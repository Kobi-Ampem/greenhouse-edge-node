#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace gh {

// A fixed-capacity FIFO with no heap: the memory is reserved at compile time, so a long outage
// can never exhaust the ESP32's heap. When full, a push drops the oldest item and counts it;
// the dropped readings show up downstream as gaps in the sequence numbers, never silently.
//
// Not thread-safe: the firmware guards it with a FreeRTOS mutex.
template <typename T, std::size_t N>
class RingBuffer {
  static_assert(N > 0, "capacity must be positive");

 public:
  void push(const T& item) {
    if (size_ == N) {
      head_ = next(head_);  // drop the oldest
      size_--;
      dropped_++;
    }
    items_[(head_ + size_) % N] = item;
    size_++;
  }

  bool empty() const { return size_ == 0; }
  std::size_t size() const { return size_; }
  static constexpr std::size_t capacity() { return N; }
  uint32_t dropped() const { return dropped_; }

  // The oldest item. Only valid when not empty.
  const T& front() const { return items_[head_]; }

  // The i-th oldest item (0 is front). Only valid for i < size().
  const T& at(std::size_t i) const { return items_[(head_ + i) % N]; }

  void pop() {
    if (size_ == 0) return;
    head_ = next(head_);
    size_--;
  }

 private:
  static std::size_t next(std::size_t i) { return (i + 1) % N; }

  std::array<T, N> items_{};
  std::size_t head_ = 0;
  std::size_t size_ = 0;
  uint32_t dropped_ = 0;
};

}  // namespace gh
