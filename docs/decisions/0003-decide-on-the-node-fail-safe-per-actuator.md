# 0003: control decisions on the node, with a fail-safe state per actuator

Date: 2 Dec 2026

## Context

The fan and the refill pump must react to heat and to the tank level. The network is the least
reliable part of the system (experiment 3 assumed drops every 30 s and still delivered
everything, but only because it buffered). Sensors fail too: a DHT22 read fails about 1 time in
100, an ultrasonic echo can be lost, a sensor can stick or die.

## Options

1. Send readings to a server and let it switch the relays: one place for the logic, but a
   network outage leaves the fan in whatever state it was.
2. Decide on the node, with one global safe state on any fault (everything off).
3. Decide on the node, with a safe state chosen per actuator for its own sensor's failure.

## Choice

Option 3. The node runs the controller every second whether or not the network is up. A
temperature fault turns the fan on; a level fault turns the pump off. One failed read changes
nothing; a streak of 5 is a fault (`CheckConfig`).

## Why

- Heat kills plants faster than any outage lasts; a fan that keeps running costs electricity.
- A pump refilling with no level reading can overflow the tank or run dry; stopping is the safe
  error.
- "Everything off" is wrong for the fan, "everything on" is wrong for the pump: safety depends
  on the actuator. Tests cover both (`Controller.FailSafeWhen...`).
- The server's job is to record, explain and alert, not to keep the plants alive.

## Trade-off accepted

- Settings live in firmware; changing a threshold means a new build (over-the-air updates are
  out of scope for v1).
- With a dead temperature sensor the fan runs continuously until someone fixes it; the alert
  (node alarm bit and the ingestor's rule) is what gets someone to fix it.
