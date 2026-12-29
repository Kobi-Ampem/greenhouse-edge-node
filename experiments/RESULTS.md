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

## 2026-12-02: experiment 4, anomaly detectors on labelled faults

- **Command.** `python experiments/detector_sweep.py` (about 90 s). node-sim (Release) through the
  broker and ingestor. Fault runs: 6 simulated hours, the fault from hour 3 to hour 4, seeds 11
  to 13: a stuck temperature sensor, temperature spikes (+15 C on 5% of reads), temperature drift
  (+6 C an hour), a tank leak (0.3 mm/s). Clean runs: 24 hours, same seeds, for false alarms
  (episodes: flags under a minute apart count once).
- **First run invalid.** It counted flags up to a minute after the fault ended, and the jump when
  a stuck or drifting sensor snaps back looked like a detection exactly 3,600 s in (every
  detector "caught" stuck sensors and drift that way). The rerun counts only flags raised while
  the fault is active.


temp_c
| detector | false alarms per day | temp_stuck caught (median delay s) | temp_spike caught (median delay s) | temp_drift caught (median delay s) |
|---|---|---|---|---|
| rules step 2.0 stuck 300 | 0.0 | 3/3 (299) | 3/3 (4) | 0/3 |
| rules step 2.0 stuck 600 | 0.0 | 3/3 (599) | 3/3 (4) | 0/3 |
| rules step 3.0 stuck 300 | 0.0 | 3/3 (299) | 3/3 (4) | 0/3 |
| rules step 3.0 stuck 600 | 0.0 | 3/3 (599) | 3/3 (4) | 0/3 |
| rules step 5.0 stuck 300 | 0.0 | 3/3 (299) | 3/3 (4) | 0/3 |
| rules step 5.0 stuck 600 | 0.0 | 3/3 (599) | 3/3 (4) | 0/3 |
| z-score window 300 z 4.0 | 6.3 | 0/3 | 3/3 (4) | 2/3 (1163) |
| z-score window 300 z 6.0 | 0.0 | 0/3 | 3/3 (4) | 0/3 |
| z-score window 300 z 8.0 | 0.0 | 0/3 | 3/3 (4) | 0/3 |
| z-score window 900 z 4.0 | 7.7 | 0/3 | 3/3 (4) | 1/3 (315) |
| z-score window 900 z 6.0 | 0.0 | 0/3 | 3/3 (4) | 0/3 |
| z-score window 900 z 8.0 | 0.0 | 0/3 | 3/3 (4) | 0/3 |
| EWMA alpha 0.01 k 4.0 | 6.0 | 0/3 | 3/3 (4) | 0/3 |
| EWMA alpha 0.01 k 6.0 | 0.0 | 0/3 | 3/3 (4) | 0/3 |
| EWMA alpha 0.01 k 8.0 | 0.0 | 0/3 | 3/3 (4) | 0/3 |
| EWMA alpha 0.002 k 4.0 | 1.0 | 0/3 | 3/3 (4) | 0/3 |
| EWMA alpha 0.002 k 6.0 | 0.0 | 0/3 | 3/3 (4) | 0/3 |
| EWMA alpha 0.002 k 8.0 | 0.0 | 0/3 | 3/3 (4) | 0/3 |

tank_level_mm
| detector | false alarms per day | tank_leak caught (median delay s) |
|---|---|---|
| rate threshold -8.0 mm/min | 412.0 | 3/3 (6) |
| rate threshold -12.0 mm/min | 189.3 | 3/3 (20) |
| rate threshold -20.0 mm/min | 0.0 | 3/3 (46) |
| rate z-score window 900 z 4.0 | 5.7 | 3/3 (37) |
| rate EWMA alpha 0.002 k 4.0 | 5.3 | 3/3 (39) |
| rate z-score window 900 z 6.0 | 1.7 | 2/3 (1057) |
| rate EWMA alpha 0.002 k 6.0 | 0.0 | 0/3 |

**Reading.**
- A stuck sensor is invisible to statistics (its value is perfectly ordinary); only the "no
  change for N readings" rule finds it, after N seconds.
- Spikes are easy: every detector flags them within 4 s.
- **Drift is not detected.** A slow, steady error moves the rolling mean and the EWMA along with
  it. The only setting that caught it (z-score, window 300, z 4: 2 of 3, after 19 minutes) also
  raises 6.3 false alarms a day, mostly when the fan switches and the air cools fast. Catching
  drift needs something to compare against: a second sensor, or the expected temperature from a
  model of the greenhouse (v2).
- Leaks: the tank's level falls about 1.5 mm a minute through irrigation, but readings carry
  3 mm of noise, so a 60-second difference is noisy. A fixed limit of 20 mm a minute gives 0
  false alarms and catches every leak in 46 s (median); tighter limits drown in false alarms
  (189 to 412 a day).
- **Chosen:** temperature, the rules (jump over 3 C between readings, or 300 identical readings):
  0 false alarms a day, stuck sensors in 5 minutes, spikes in 4 s. Tank, the rate limit of 20 mm a
  minute. The z-score and EWMA detectors add nothing on these faults without false alarms; they
  stay in the code for the comparison.

**Firmware check (day 4).** With the 900-slot buffer, Wi-Fi and every task, the ESP32 build uses
96.6 KB of its 327.7 KB of static RAM (29.5%) and 792 KB of 1,310 KB of flash. A 1,200-slot
buffer would add 16.8 KB and still fit; 900 stays the choice (the 10-minute target with about 45%
margin), and the measured headroom is noted for v2.
