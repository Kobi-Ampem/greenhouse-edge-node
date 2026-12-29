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
