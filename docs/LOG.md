# Engineering log

Real bugs (symptom, root cause, fix, lesson) and failed ideas (with numbers), newest last.

## 2 Dec 2026: a record with extreme values did not fit its buffer

- **Symptom.** `Record.WidestRecordFits` failed: `encode` returned 0 (did not fit) for a record
  with every float at -3.4e38.
- **Root cause.** `%.2f` prints the full integer part: -3.4e38 becomes a 42-character number,
  and four of them overflow the 256-byte record. A sensor never reads that, but a corrupted
  value can, and the device would then fail to send anything for that reading.
- **Fix.** Values of 10^9 or more use exponent form (`%.6e`), still valid JSON; NaN and
  infinity are written as `null` (JSON has neither). The widest record now fits with room.
- **Lesson.** Size buffers for the worst value the type can hold, not the values you expect.

## 2 Dec 2026: dropping the reading in flight would have lost the next one silently

- **Symptom.** Found while writing the uplink, then reproduced by a test. With the buffer full
  and its oldest reading in flight, a new reading drops that oldest one. When its PUBACK
  arrives, the uplink matched the packet id and popped the buffer's front, which is now the
  next reading, never sent. The reading vanishes with no gap in the record: exactly the silent
  loss this project exists to prevent.
- **Root cause.** The in-flight state named a packet id, not a buffer slot; the buffer moved
  under it.
- **Fix.** When a push will drop the reading in flight, the uplink forgets its packet id, so
  the late PUBACK is ignored. `Uplink.DroppingTheReadingInFlightDoesNotLoseTheNextOne` fails
  without the fix ("reading 1 was never sent") and passes with it. My first version of that
  test passed even without the fix: it turned acknowledgements off, so the late PUBACK never
  came. The bug needs the PUBACK already on its way when the drop happens.
- **Lesson.** A test for a race must make the bad interleaving happen; check it fails without
  the fix.

## 2 Dec 2026: the simulator's clock outran the network

- **Symptom.** The first node-sim run (30 simulated minutes, a 5-minute outage) delivered 600
  of 1,800 readings and dropped 1,200, in 0.08 s of real time, with one successful connection.
- **Root cause.** node-sim runs simulated time as fast as it can, and only waited for the broker
  when a reading was in flight. While the client waited for CONNACK it kept advancing simulated
  time, so the 5-second CONNACK timeout passed in microseconds of real time, before the broker
  could answer; the client gave up, backed off and tried again, for the whole run. The buffer
  filled and dropped readings. Only the final drain (which did wait) delivered the last 600.
  The firmware was never at risk (its clock is real); the test rig was wrong.
- **Fix.** Wait in real time whenever the broker owes an answer (200 ms for CONNACK, 20 ms for a
  PUBACK). Result: 1,800 of 1,800 delivered, 0 dropped, reconnected after the outage; 30
  simulated minutes in 0.35 s.
- **Lesson.** Simulated time is only valid if every external party lives on the same clock;
  anything real (a broker, a disk) has to be waited for.

## 2 Dec 2026: failed assumption, a 10-minute buffer for a 10-minute outage

- **What I assumed.** The scope asks that every reading of a 10-minute outage survive; at one
  reading a second, a 600-slot buffer looked exactly right.
- **Numbers.** End to end (node-sim, real broker, ingestor), a 600-second outage lost readings
  600 to 607: 1,792 of 1,800 delivered, 8 dropped, all 8 reported by the node, so 0
  unexplained. The drops happened after the network came back: during the outage the
  reconnect backoff had grown to its 32-second cap, so the node reconnected up to 32 s late,
  while still taking a reading every second.
- **Fix.** The buffer must cover the outage plus the reconnect backoff plus the replay time:
  720 slots (12 minutes) for now, sized properly in experiment 2.
- **Lesson.** Retry backoff extends every outage by up to its cap; size buffers for the outage
  the device experiences, not the one the network has. The gap accounting did its job: the loss
  was visible and explained, not silent.

## 2 Dec 2026: with no hysteresis band the fan ran only when it was cool

- **Symptom.** Experiment 1 swept the fan's band from 0 to 4 degrees. Every band above 0 kept the
  greenhouse below 32 degrees; a band of 0 (fan on and off at the same 30 degrees, a setting a
  grower could well choose) gave 282 minutes a day above 35 degrees and a peak of 39.1.
- **Root cause.** `Hysteresis` inferred its direction from its two levels: rising when on > off,
  falling otherwise. With on == off it decided "falling" and switched the fan on below 30 and off
  above it: exactly backwards.
- **Fix.** The direction is stated (`Hysteresis::rising`, `Hysteresis::falling`), never inferred.
  `Hysteresis.NoBandKeepsItsDirection` covers it.
- **Lesson.** Do not infer intent from values that can legitimately be equal. The unit tests
  only used sensible bands; the sweep tried the edge.

## 2 Dec 2026: failed idea, statistical detectors for a drifting sensor

- **What I tried.** A rolling z-score and an EWMA band on the temperature, expecting them to flag
  a sensor that slowly drifts away from the truth (+6 C an hour).
- **Numbers.** Experiment 4: 0 of 3 drifts caught by any setting without false alarms; the one
  setting that caught 2 of 3 (window 300, z 4) raised 6.3 false alarms a day. My first scoring
  also counted the moment the fault ended, which made every detector look perfect at exactly
  3,600 s; fixed to count only flags during the fault.
- **Why.** Both methods compare a value with the recent past; a slow drift becomes the recent
  past. They see sudden changes, not slow ones.
- **Next.** Compare against an independent reference: a second sensor, or a physical model of
  the expected temperature (the residual drifts even when the reading looks normal). A v2 item.
