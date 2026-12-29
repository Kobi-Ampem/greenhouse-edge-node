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
