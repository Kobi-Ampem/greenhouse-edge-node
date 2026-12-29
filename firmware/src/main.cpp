// greenhouse-edge-node firmware. Every decision lives in the portable core (../core); this file
// holds three tasks: sensing (1 Hz, fixed schedule) -> queue -> control (core Controller,
// outputs, record into the uplink) and network (Wi-Fi, MQTT, replay), sharing the uplink under a
// mutex.
//
// Build flags (platformio.ini or PLATFORMIO_BUILD_FLAGS) choose the network; the defaults suit
// the Wokwi simulator: its open "Wokwi-GUEST" Wi-Fi and a public test broker (simulated data
// only: anyone can read a public broker).

#include <Arduino.h>
#include <Preferences.h>
#include <WiFi.h>
#include <sys/time.h>

#include "board.hpp"
#include "gh/controller.hpp"
#include "gh/record.hpp"
#include "gh/uplink.hpp"
#include "gh/version.hpp"
#include "wifi_transport.hpp"

#ifndef GH_WIFI_SSID
#define GH_WIFI_SSID "Wokwi-GUEST"
#endif
#ifndef GH_WIFI_PASS
#define GH_WIFI_PASS ""
#endif
#ifndef GH_BROKER_HOST
#define GH_BROKER_HOST "test.mosquitto.org"
#endif
#ifndef GH_BROKER_PORT
#define GH_BROKER_PORT 1883
#endif
#ifndef GH_DEVICE
#define GH_DEVICE "node01"
#endif

namespace {

struct Sample {
  float temp_c, humidity_pct, tank_mm, light_raw;
  uint32_t ms;
};

// 900 readings, 15 minutes at 1 Hz (experiment 2): 49 KB of static RAM.
constexpr std::size_t kBuffer = 900;

QueueHandle_t samples;
SemaphoreHandle_t uplink_lock;
gh::Controller controller;
uint32_t boot_count = 0;
uint32_t seq = 0;

WifiTransport net(GH_BROKER_HOST, GH_BROKER_PORT);
gh::mqtt::Client mqtt_client(net, {GH_DEVICE, "gh/" GH_DEVICE "/status"});
gh::Uplink<kBuffer> uplink(mqtt_client, "gh/" GH_DEVICE "/r");

// Wall-clock milliseconds once SNTP has set the clock, else 0 (the ingestor then places the
// reading from its uptime).
int64_t epoch_ms() {
  timeval tv;
  gettimeofday(&tv, nullptr);
  if (tv.tv_sec < 1'700'000'000) return 0;  // before Nov 2023: the clock is not set
  return static_cast<int64_t>(tv.tv_sec) * 1'000 + tv.tv_usec / 1'000;
}

// Counts device starts in flash, so readings from different boots never share a number.
uint32_t next_boot() {
  Preferences p;
  p.begin("gh", false);
  const uint32_t n = p.getUInt("boot", 0) + 1;
  p.putUInt("boot", n);
  p.end();
  return n;
}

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
    r.epoch_ms = epoch_ms();
    r.temp_c = s.temp_c;
    r.humidity_pct = s.humidity_pct;
    r.tank_level_mm = s.tank_mm;
    r.light_raw = s.light_raw;
    r.state = static_cast<uint8_t>(o.state);
    r.alarms = o.alarms;
    r.fan = o.fan;
    r.pump = o.pump;
    xSemaphoreTake(uplink_lock, portMAX_DELAY);
    uplink.add(r);
    xSemaphoreGive(uplink_lock);
  }
}

// Keeps Wi-Fi up and drives the uplink ten times a second. It is the only task that may block
// (a TCP connect waits up to 3 s), which is why it is separate from sensing and control.
void network_task(void*) {
  WiFi.mode(WIFI_STA);
  WiFi.begin(GH_WIFI_SSID, GH_WIFI_PASS);
  configTime(0, 0, "pool.ntp.org");  // UTC, which is also Ghana time
  for (;;) {
    if (WiFi.status() != WL_CONNECTED) WiFi.reconnect();
    // The lock is held through poll(), which may include a TCP connect of up to 3 s. Control
    // then waits; the 8-deep sample queue covers 8 s, so sensing never stops. A finer lock
    // (around the buffer only) would avoid the wait; not needed at 1 Hz.
    xSemaphoreTake(uplink_lock, portMAX_DELAY);
    uplink.poll(millis());
    const std::size_t pending = uplink.pending();
    xSemaphoreGive(uplink_lock);
    vTaskDelay(pdMS_TO_TICKS(pending > 1 ? 10 : 100));  // drain a backlog faster
  }
}

}  // namespace

void setup() {
  Serial.begin(115200);
  Serial.printf("greenhouse-edge-node %s\n", gh::kVersion);
  board::begin();
  boot_count = next_boot();
  Serial.printf("boot %u\n", boot_count);
  samples = xQueueCreate(8, sizeof(Sample));
  uplink_lock = xSemaphoreCreateMutex();
  // Sensing outranks control, so readings stay on schedule; both run on core 1 (Wi-Fi uses 0).
  xTaskCreatePinnedToCore(sensing_task, "sensing", 4096, nullptr, 3, nullptr, 1);
  xTaskCreatePinnedToCore(control_task, "control", 6144, nullptr, 2, nullptr, 1);
  xTaskCreatePinnedToCore(network_task, "network", 8192, nullptr, 1, nullptr, 0);
}

void loop() { vTaskDelete(nullptr); }  // the Arduino loop task is not needed
