#pragma once

#include <cstddef>
#include <cstdint>

namespace gh {

// A byte stream to the broker: a TCP socket on the laptop, WiFiClient on the ESP32, a scripted
// fake in tests. Calls must not block for long; read returns 0 when nothing is waiting.
class Transport {
 public:
  virtual ~Transport() = default;
  virtual bool open() = 0;                                   // true once connected
  virtual void close() = 0;
  virtual bool connected() = 0;
  virtual int write(const uint8_t* data, std::size_t len) = 0;  // bytes written, or -1
  virtual int read(uint8_t* data, std::size_t len) = 0;         // bytes read, 0 if none, -1 if closed
};

}  // namespace gh
