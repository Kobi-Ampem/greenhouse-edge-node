# 0001: all logic in a portable C++17 core, tested on the laptop

Date: 2 Dec 2026

## Context

The node runs on an ESP32 (Arduino framework on FreeRTOS), simulated in Wokwi. Firmware is slow
to test: build, flash or simulate, watch the serial port. Bugs in thresholds, buffering or the
network protocol are the expensive kind: they show up as a flooded greenhouse or a silent gap in
the records weeks later.

## Options

1. **Classic Arduino sketch**: `setup()` and `loop()`, logic mixed with `digitalRead` and
   `WiFi`. Fast to start (the earlier telemetry-iot-engine was built this way); testable only on
   the board or in the simulator.
2. **Unit tests on the board** (PlatformIO's Unity runner on the ESP32 or Wokwi): real target,
   but every test run is a flash or a simulation, and no sanitizers.
3. **A portable core**: hysteresis, sensor checks, control, the ring buffer, the record format,
   MQTT and the uplink as plain C++17 with no Arduino or FreeRTOS includes, behind small
   interfaces (a clock value passed in, a byte transport). The firmware supplies drivers, tasks
   and Wi-Fi.

## Choice

Option 3. The core builds twice: with the laptop's g++ (CMake, GoogleTest, AddressSanitizer,
UndefinedBehaviorSanitizer, warnings as errors) and with the ESP32 toolchain inside the firmware.

## Why

- The whole test suite runs in about a second, on every commit and in CI, with sanitizers that
  the ESP32 does not have.
- The same core runs in a host simulator (`node-sim`) against a real MQTT broker and the real
  storage engine, so end-to-end claims (no reading lost in a 10-minute outage) are tested
  without hardware or simulator quotas.
- Interfaces stay honest: time is a parameter (testable at the 49.7-day millis() wrap), the
  network is a byte stream (testable with a scripted fake that drops connections).
- It is how embedded teams ship safety-relevant code: hardware-independent logic with host
  tests, a thin board layer.

## Trade-off accepted

- No heap allocation and no exceptions in the core (the firmware build disables them), which
  makes some code longer than idiomatic desktop C++.
- Timing behaviour of the real tasks (priorities, preemption) is only exercised in the firmware
  and Wokwi, not by the host tests.
