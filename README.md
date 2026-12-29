# greenhouse-edge-node

ESP32 greenhouse and irrigation-tank node in modern C++: FreeRTOS tasks, sensors with hysteresis
and fault detection, MQTT with an offline buffer and replay, storing every reading in
[tsdb-crashsafe](https://github.com/Kobi-Ampem/tsdb-crashsafe). Work in progress.

## Build and test

```
make test     # CMake + GoogleTest, with AddressSanitizer and UndefinedBehaviorSanitizer
```

## Licence

MIT
