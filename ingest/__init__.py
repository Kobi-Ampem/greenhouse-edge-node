"""Host side of the greenhouse node: receive readings over MQTT, account for every one, store
them in tsdb-crashsafe, and raise alerts."""
