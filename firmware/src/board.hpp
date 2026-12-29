#pragma once

// Pins and sensor drivers. The pin map matches firmware/diagram.json (the Wokwi circuit) and the
// wiring sheet in the README.

#include <Arduino.h>
#include <DHT.h>
#include <LiquidCrystal_I2C.h>

#include <cmath>

namespace board {

constexpr uint8_t kDht = 15;          // DHT22 data
constexpr uint8_t kTrig = 5;          // HC-SR04 trigger
constexpr uint8_t kEcho = 18;         // HC-SR04 echo
constexpr uint8_t kLight = 34;        // photoresistor module, analogue out (ADC1)
constexpr uint8_t kFanRelay = 26;
constexpr uint8_t kPumpRelay = 27;
constexpr uint8_t kGreen = 25, kYellow = 33, kRed = 32;
constexpr uint8_t kBuzzer = 13;

// The ultrasonic sensor sits above the tank, looking down; the water surface is this far below
// it when the tank is empty (1,000 mm of water when full, 100 mm of air gap above).
constexpr float kSensorToBottomMm = 1'100.0f;

inline DHT dht(kDht, DHT22);
inline LiquidCrystal_I2C lcd(0x27, 16, 2);

inline void begin() {
  pinMode(kTrig, OUTPUT);
  pinMode(kEcho, INPUT);
  for (uint8_t p : {kFanRelay, kPumpRelay, kGreen, kYellow, kRed, kBuzzer}) {
    pinMode(p, OUTPUT);
    digitalWrite(p, LOW);
  }
  analogReadResolution(12);
  dht.begin();
  lcd.init();
  lcd.backlight();
}

// Water depth in mm, or NaN if no echo came back (out of range, or the sensor is disconnected).
inline float tank_level_mm() {
  digitalWrite(kTrig, LOW);
  delayMicroseconds(2);
  digitalWrite(kTrig, HIGH);
  delayMicroseconds(10);
  digitalWrite(kTrig, LOW);
  const unsigned long echo_us = pulseIn(kEcho, HIGH, 30'000);  // about 5 m of travel at most
  if (echo_us == 0) return NAN;
  const float distance_mm = static_cast<float>(echo_us) * 0.343f / 2.0f;  // sound: 0.343 mm/us
  return std::round(kSensorToBottomMm - distance_mm);
}

inline float light_raw() { return static_cast<float>(analogRead(kLight)); }

}  // namespace board
