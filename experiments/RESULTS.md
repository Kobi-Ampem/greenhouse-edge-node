# Experiment results

Every run with its settings and results, failures included, newest last. Raw outputs go to
`experiments/out/` (not committed).

## 2026-12-02: experiment 1, fan hysteresis band and minimum on/off time

- **Command.** `cmake --build build-rel --target control-sweep && build-rel/control-sweep`
  (Release, no sanitizers). The real `Controller` against the greenhouse model
  (`host/sim.hpp`, seed 42) for 7 simulated days per setting. Fan on at 30 C, off at 30 C minus
  the band; the same minimum time for on and off. Temperatures are the model's true air
  temperature, not the noisy sensor.
- **First run invalid.** It showed a band of 0 giving 282 minutes a day above 35 C: the
  hysteresis inferred its direction from its levels and inverted the fan when they were equal
  (docs/LOG.md). Fixed; the table is the rerun.

| band C | min on/off s | fan switches/day | minutes above 35 C/day | hottest C | fan on h/day |
|---|---|---|---|---|---|
| 0.0 | 0 | 5328.9 | 0.0 | 31.90 | 6.8 |
| 0.0 | 30 | 327.1 | 0.0 | 31.90 | 6.8 |
| 0.0 | 60 | 176.6 | 0.0 | 31.90 | 6.7 |
| 0.0 | 180 | 68.9 | 0.0 | 31.90 | 6.7 |
| 0.5 | 0 | 1377.4 | 0.0 | 31.90 | 7.2 |
| 0.5 | 30 | 231.1 | 0.0 | 31.90 | 7.2 |
| 0.5 | 60 | 126.0 | 0.0 | 31.90 | 7.1 |
| 0.5 | 180 | 51.1 | 0.0 | 31.90 | 7.2 |
| 1.0 | 0 | 147.4 | 0.0 | 31.90 | 7.5 |
| 1.0 | 30 | 120.3 | 0.0 | 31.90 | 7.5 |
| 1.0 | 60 | 83.7 | 0.0 | 31.90 | 7.5 |
| 1.0 | 180 | 35.7 | 0.0 | 31.90 | 7.5 |
| 2.0 | 0 | 17.1 | 0.0 | 31.90 | 8.6 |
| 2.0 | 30 | 17.1 | 0.0 | 31.90 | 8.6 |
| 2.0 | 60 | 17.1 | 0.0 | 31.90 | 8.6 |
| 2.0 | 180 | 16.0 | 0.0 | 31.90 | 8.6 |
| 3.0 | 0 | 8.0 | 0.0 | 31.90 | 9.6 |
| 3.0 | 30 | 8.0 | 0.0 | 31.90 | 9.6 |
| 3.0 | 60 | 8.0 | 0.0 | 31.90 | 9.6 |
| 3.0 | 180 | 8.0 | 0.0 | 31.90 | 9.6 |
| 4.0 | 0 | 4.0 | 0.0 | 31.90 | 10.7 |
| 4.0 | 30 | 4.0 | 0.0 | 31.90 | 10.7 |
| 4.0 | 60 | 4.0 | 0.0 | 31.90 | 10.7 |
| 4.0 | 180 | 4.0 | 0.0 | 31.90 | 10.7 |

**Reading.**
- Without a band the fan relay chatters: 5,329 switches a day with no minimum time (sensor noise
  of 0.2 C around 30 C), still 69 a day with a 3-minute minimum. A motor relay rated for about
  100,000 operations would last under three weeks.
- A 2 C band brings it to 17 switches a day, and the minimum time hardly matters from there.
  3 and 4 C halve that again but keep the fan running 1 to 2 hours a day longer.
- Heat is not the deciding factor in this model: every setting with the fan working keeps the
  air at or below 31.9 C. The model's fan is very effective (one time constant of 5 minutes); a
  real greenhouse would show more difference between bands.
- **Chosen (the defaults already in `Settings`): on at 30 C, off at 28 C, 60 s minimum on and
  off**: 17 switches a day, at least a minute between any two switches, and 8.6 fan
  hours a day.

## 2026-12-02: experiment 2, ring buffer size against outage length

- **Command.** `python experiments/buffer_sweep.py` (Release node-sim, local amqtt broker, the
  ingestor accounting for every reading). 90 simulated minutes per run, one reading a second,
  the outage starting at minute 10. RAM is slots x 56 bytes (`sizeof(gh::Record)`; the first
  run of the script assumed 48 and the column was recomputed).

| buffer slots | RAM KB | outage min | dropped | unexplained | replay s |
|---|---|---|---|---|---|
| 600 | 32.8 | 5 | 0 | 0 | 54 |
| 600 | 32.8 | 10 | 8 | 0 | 73 |
| 600 | 32.8 | 15 | 328 | 0 | 93 |
| 600 | 32.8 | 20 | 616 | 0 | 81 |
| 600 | 32.8 | 30 | 1224 | 0 | 89 |
| 720 | 39.4 | 5 | 0 | 0 | 54 |
| 720 | 39.4 | 10 | 0 | 0 | 74 |
| 720 | 39.4 | 15 | 208 | 0 | 106 |
| 720 | 39.4 | 20 | 496 | 0 | 95 |
| 720 | 39.4 | 30 | 1104 | 0 | 103 |
| 900 | 49.2 | 5 | 0 | 0 | 54 |
| 900 | 49.2 | 10 | 0 | 0 | 74 |
| 900 | 49.2 | 15 | 28 | 0 | 126 |
| 900 | 49.2 | 20 | 316 | 0 | 114 |
| 900 | 49.2 | 30 | 924 | 0 | 123 |
| 1200 | 65.6 | 5 | 0 | 0 | 54 |
| 1200 | 65.6 | 10 | 0 | 0 | 74 |
| 1200 | 65.6 | 15 | 0 | 0 | 130 |
| 1200 | 65.6 | 20 | 16 | 0 | 148 |
| 1200 | 65.6 | 30 | 624 | 0 | 156 |
| 1800 | 98.4 | 5 | 0 | 0 | 54 |
| 1800 | 98.4 | 10 | 0 | 0 | 74 |
| 1800 | 98.4 | 15 | 0 | 0 | 130 |
| 1800 | 98.4 | 20 | 0 | 0 | 150 |
| 1800 | 98.4 | 30 | 24 | 0 | 222 |

**Reading.**
- In all 25 runs every missing reading was one the node reported dropping: 0 unexplained.
- Surviving an outage takes more slots than its length in seconds: 600 slots lose 8 readings in
  a 10-minute outage, because the node reconnects up to 32 s (the backoff cap) after the network
  returns, and keeps measuring during the replay.
- Replay takes 54 s after 5 minutes and up to 222 s after 30: node-sim sends one reading per
  poll, ten polls a simulated second, so the backlog drains at about 9 readings a second net of
  new ones. The firmware polls at the same rate.
- **Chosen: 900 slots, 49.2 KB**: the 10-minute target with about 45% margin (no loss up to about
  14.5 minutes). 1,200 slots (65.6 KB) would reach 15 minutes; the firmware build (day 4) checks
  how much static RAM the ESP32 has left with Wi-Fi, which decides whether that is affordable.
  Longer outages need flash storage, out of scope for v1.

## 2026-12-02: experiment 3, a flaky link

- **Command.** `python experiments/flaky_link.py`. node-sim (Release, 900-slot buffer) for two
  simulated hours per row, with random network drops of 1 to 5 s at exponentially distributed
  intervals (seeded), against a local broker and the ingestor.
- **First version of the table** counted only readings in flight at the moment of a drop; it was
  0 in almost every row, which hid the real difference (below). Rerun with the readings taken
  while the link was down.

| mean time between drops s | connections | taken while down (lost without a buffer) | in flight at a drop (resent) | duplicates removed | delivered | unexplained |
|---|---|---|---|---|---|---|
| 600 | 17 | 48 | 0 | 0 | 7200 of 7200 | 0 |
| 300 | 26 | 77 | 0 | 0 | 7200 of 7200 | 0 |
| 120 | 66 | 195 | 0 | 0 | 7200 of 7200 | 0 |
| 60 | 112 | 357 | 0 | 0 | 7200 of 7200 | 0 |
| 30 | 208 | 679 | 2 | 2 | 7200 of 7200 | 0 |

**Reading.**
- Every reading arrived at every drop rate, through up to 208 reconnections in two hours, with
  0 unexplained gaps.
- What the buffer saves is the readings taken while the link is down: 48 to 679 of 7,200 (up to
  9.4%). A node that sends each reading once as it is taken (the earlier telemetry-iot-engine's
  design, or MQTT QoS 0 without a buffer) loses all of them.
- QoS 1's own contribution is small here: a round trip to the broker is far shorter than the
  one-second reading interval, so a drop almost never catches a reading in flight (2 in the
  worst row, resent with DUP and removed by the ingestor). On a slow or congested link that
  number grows; QoS 1 costs one PUBACK per reading.
