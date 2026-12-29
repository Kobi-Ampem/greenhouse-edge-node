# 0002: buffer every reading, remove it only on PUBACK, and number readings by boot and sequence

Date: 2 Dec 2026

## Context

Power and network both drop out (dumsor, weak signal). The grower needs a record with no silent
gaps: every reading either stored or known to be missing.

## Options

1. Publish each reading once as it is taken (MQTT QoS 0), as the earlier telemetry-iot-engine
   did. Anything taken during an outage is gone, and nobody can tell.
2. QoS 1 with PubSubClient: that library publishes only at QoS 0.
3. QoS 2 (exactly once): two more packets per reading, and the receiver still has to handle a
   device that restarts mid-handshake.
4. A RAM ring buffer, QoS 1, one reading in flight, removal only on PUBACK; every reading
   numbered (boot counter in flash, sequence since boot); the receiver deduplicates and names
   every missing number; the device reports how many it had to drop.

## Choice

Option 4, with an MQTT client written for it (about 300 lines, tested byte for byte) and 900 slots
(49 KB).

## Why

- Experiment 3: with drops every 30 s on average, up to 9.4% of readings are taken while the link
  is down; option 1 loses them all, option 4 delivered 7,200 of 7,200 at every drop rate.
- Experiment 2: 900 slots survive outages up to about 14.5 minutes (the target is 10, plus up to
  32 s of reconnect backoff and the replay); every reading lost to a longer outage was reported
  by the node, 0 unexplained across 25 runs.
- At-least-once plus deduplication by (boot, seq) gives the effect of exactly-once at the receiver
  for the price of one PUBACK per reading.
- Numbering by boot makes even a power cut visible: the RAM buffer is lost, but the next boot's
  numbers start again and the ingestor reports what the last boot never delivered.

## Trade-off accepted

- Readings in RAM are lost in a power cut (visible as a gap, not silent). Keeping them in flash
  would survive it, at the cost of flash wear and complexity: a v2 item.
- One reading in flight limits replay to the poll rate (about 9 a second net); 222 s to clear a
  30-minute backlog. Enough at one reading a second.
- An outage longer than about 14.5 minutes drops the oldest readings.
