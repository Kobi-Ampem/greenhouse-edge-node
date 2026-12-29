// greenhouse-edge-node firmware. Every decision lives in the portable core (../core); this file
// holds the tasks: sensing (1 Hz, fixed schedule) -> queue -> control (core Controller, outputs,
// record). Networking is added by the network task.

#include <Arduino.h>

#include "board.hpp"
#include "gh/controller.hpp"
#include "gh/record.hpp"
#include "gh/version.hpp"

namespace {

struct Sample {
  float temp_c, humidity_pct, tank_mm, light_raw;
  uint32_t ms;
};

QueueHandle_t samples;
gh::Controller controller;
uint32_t boot_count = 0;
uint32_t seq = 0;

// Reads every sensor once a second, on a fixed schedule: vTaskDelayUntil keeps the period
// exact even though a DHT22 read takes several milliseconds.
void sensing_task(void*) {
  TickType_t wake = xTaskGetTickCount();
  for (;;) {
    Sample s;
    s.temp_c = board::dht.readTemperature();   // NaN on a failed read
    s.humidity_pct = board::dht.readHumidity();
    s.tank_mm = board::tank_level_mm();
    s.light_raw = board::light_raw();
    s.ms = millis();
    xQueueSend(samples, &s, 0);  // if control is behind, drop rather than block sensing
    vTaskDelayUntil(&wake, pdMS_TO_TICKS(1'000));
  }
}

void show(const Sample& s, const gh::Outputs& o) {
  digitalWrite(board::kFanRelay, o.fan);
  digitalWrite(board::kPumpRelay, o.pump);
  digitalWrite(board::kGreen, o.state == gh::State::Normal);
  digitalWrite(board::kYellow, o.state == gh::State::Warning);
  digitalWrite(board::kRed, o.state == gh::State::Critical);
  // Critical: beep every other second.
  digitalWrite(board::kBuzzer, o.state == gh::State::Critical && (s.ms / 1'000) % 2 == 0);
  char line[17];
  board::lcd.setCursor(0, 0);
  snprintf(line, sizeof line, "%4.1fC %3.0f%% %s", s.temp_c, s.humidity_pct, o.fan ? "FAN" : "   ");
  board::lcd.print(line);
  board::lcd.setCursor(0, 1);
  snprintf(line, sizeof line, "%4.0fmm %s %s", s.tank_mm, o.pump ? "PUMP" : "    ",
           o.state == gh::State::Critical ? "CRIT" : o.state == gh::State::Warning ? "WARN" : "OK  ");
  board::lcd.print(line);
}

void control_task(void*) {
  for (;;) {
    Sample s;
    if (xQueueReceive(samples, &s, portMAX_DELAY) != pdTRUE) continue;
    const gh::Outputs o = controller.step({s.temp_c, s.humidity_pct, s.tank_mm, s.light_raw, s.ms});
    show(s, o);
    gh::Record r;
    r.boot = boot_count;
    r.seq = seq++;
    r.uptime_ms = s.ms;
    r.temp_c = s.temp_c;
    r.humidity_pct = s.humidity_pct;
    r.tank_level_mm = s.tank_mm;
    r.light_raw = s.light_raw;
    r.state = static_cast<uint8_t>(o.state);
    r.alarms = o.alarms;
    r.fan = o.fan;
    r.pump = o.pump;
    char json[gh::kMaxRecordJson];
    if (gh::encode(r, json, sizeof json)) Serial.println(json);
  }
}

}  // namespace

void setup() {
  Serial.begin(115200);
  Serial.printf("greenhouse-edge-node %s\n", gh::kVersion);
  board::begin();
  samples = xQueueCreate(8, sizeof(Sample));
  // Sensing outranks control, so readings stay on schedule; both run on core 1 (Wi-Fi uses 0).
  xTaskCreatePinnedToCore(sensing_task, "sensing", 4096, nullptr, 3, nullptr, 1);
  xTaskCreatePinnedToCore(control_task, "control", 6144, nullptr, 2, nullptr, 1);
}

void loop() { vTaskDelete(nullptr); }  // the Arduino loop task is not needed
