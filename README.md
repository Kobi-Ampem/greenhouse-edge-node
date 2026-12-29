# greenhouse-edge-node

An ESP32 node for a greenhouse and its irrigation tank, in modern C++17 on FreeRTOS. It keeps the
plants safe on its own (fan, refill pump, alarms, fail-safe states when a sensor dies) and sends
every reading over MQTT, buffering through network outages so the record has **no silent gaps**:
every reading is either stored in [tsdb-crashsafe](https://github.com/Kobi-Ampem/tsdb-crashsafe)
or named as missing, with the reason.

Power and network both drop out on farms and school plots in Ghana. A sensor node that loses its
readings whenever the Wi-Fi does, or stops cooling the greenhouse when it cannot reach a server,
is worse than none.

## Results

| Measure | Result |
|---|---|
| 10-minute network outage, end to end | 1,800 of 1,800 readings stored, 0 gaps |
| Random drops every 30 s on average, 2 hours | 7,200 of 7,200 delivered through 208 reconnections |
| Readings missing for any reason, 25 outage runs | every one reported by the node: 0 unexplained |
| Fan relay switches per day, 2 C hysteresis band | 17 (5,329 with no band) |
| Stuck temperature sensor / spike / tank leak detected | after 5 min / 4 s / 46 s, 0 false alarms a day |
| Temperature drift (+6 C an hour) detected | **no** (see below) |
| ESP32 static RAM with a 15-minute buffer and Wi-Fi | 96.6 KB of 327.7 KB |
| Tests | 57 C++ (sanitizers, warnings as errors) and 19 Python |

Settings, every run and the failures are in [experiments/RESULTS.md](experiments/RESULTS.md);
bugs and wrong assumptions in [docs/LOG.md](docs/LOG.md).

## How it works

```
sensing task (1 Hz) --queue--> control task --mutex--> uplink <-- network task (Wi-Fi, MQTT)
DHT22, HC-SR04, LDR             Controller: hysteresis,   900-reading ring buffer, QoS 1,
                                relays, LEDs, LCD, buzzer  removed only on PUBACK
                                                                 |
             broker  -->  ingestor: dedupe by (boot, seq), name every gap, store, alert  -->  tsdbd
```

- **Portable core** (`core/`, decision 0001): hysteresis, sensor health checks, the controller,
  the ring buffer, the record format, an MQTT 3.1.1 client and the uplink are plain C++17 with no
  Arduino or FreeRTOS headers. They build for the ESP32 and for the laptop, where they are tested
  with GoogleTest, AddressSanitizer and UndefinedBehaviorSanitizer.
- **Decisions on the node** (decision 0003): the controller runs every second whatever the
  network does. A dead temperature sensor turns the fan on; a dead level sensor stops the pump.
- **No silent gaps** (decision 0002): readings are numbered by boot (a counter in flash) and
  sequence; the uplink sends one at a time at QoS 1 and deletes it only when the broker
  acknowledges it; the ingestor removes duplicates and names every missing number, and the node
  reports how many its buffer had to drop.
- **Watchdogs**: sensing and control are on the ESP32's hardware task watchdog (5 s); the
  network task, which may block in a connect, has a 30 s heartbeat.
- **node-sim** (`host/`): the same core on Linux against a greenhouse model with sensor noise,
  injected faults and network outages, talking to a real MQTT broker. All end-to-end results
  above come from it.

## Run it

Host (laptop):

```
make test                                   # C++ core tests
pip install -r requirements.txt && pytest   # ingest, end to end with node-sim
python -m ingest.broker 1883 &              # or Mosquitto
tsdbd /tmp/db /tmp/tsdb.sock &              # from tsdb-crashsafe
python -m ingest --broker 127.0.0.1:1883 --tsdbd /tmp/tsdb.sock &
build/node-sim --broker 127.0.0.1:1883 --hours 2 --outage 600:600 --fault tank_leak:3600:4200
```

Firmware: `pio run -d firmware`, then open `firmware/` in Wokwi (`wokwi.toml`, `diagram.json`).
By default it joins Wokwi's guest Wi-Fi and publishes to the public test broker
`test.mosquitto.org`: simulated data only, since anyone can read a public broker. Set
`GH_WIFI_SSID`, `GH_WIFI_PASS`, `GH_BROKER_HOST` and `GH_DEVICE` as build flags for a real site.

## Wiring

| Part | Pin | ESP32 |
|---|---|---|
| DHT22 (temperature, humidity) | data | GPIO 15 |
| HC-SR04 ultrasonic, looking down into the tank | TRIG / ECHO | GPIO 5 / GPIO 18 |
| Photoresistor module | AO | GPIO 34 |
| Fan relay / pump relay | IN | GPIO 26 / GPIO 27 |
| LEDs green / yellow / red (220 ohm each) | anode | GPIO 25 / 33 / 32 |
| Buzzer | + | GPIO 13 |
| LCD 1602, I2C (0x27) | SDA / SCL | GPIO 21 / GPIO 22 |

Sensors on 3.3 V (DHT22, photoresistor) or 5 V (HC-SR04, relays, LCD), all grounds common.

## Limits, stated plainly

- The greenhouse, its sensors and its network are simulated. The model is plausible, not
  measured; real Wi-Fi fails differently.
- The Wokwi circuit and the firmware build, and a test checks the circuit against the pin map,
  but the firmware was not run in Wokwi during development (automated Wokwi runs need a token).
- **Slow sensor drift is not detected**: the statistical detectors adapt to it (experiment 4).
  It needs a second sensor or a model of the expected temperature.
- The buffer is in RAM: a power cut loses what it holds (visible as a gap, never silent).
  Outages over about 14.5 minutes drop the oldest readings, also reported.
- No over-the-air updates; settings change with a new build.

## Layout

```
core/       portable C++17: control, sensor checks, ring buffer, record, MQTT, uplink, heartbeats
host/       node-sim, the greenhouse model, experiments
firmware/   PlatformIO (Arduino on ESP32, FreeRTOS), Wokwi circuit
ingest/     Python: subscriber, gap accounting, tsdbd storage, detectors, alerts, dashboard
tests/      pytest      experiments/   scripts and RESULTS.md      docs/   decisions, LOG.md
```

## Licence

MIT
