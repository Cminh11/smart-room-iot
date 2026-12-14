# Dev 1 test matrix – keep simulated and hardware evidence separate

| Test | Expected outcome | Before kit | Hardware proof needed |
|---|---|---|---|
| Build Node 1/Node 2 | `pio run -e ...` succeeds | PlatformIO on PC | Build + flash actual board |
| Room state C++ unit tests | Rejects bad/old packets, handles timeout/sequence wrap, control toggles | Native `g++` optional | Not needed for pure logic |
| Mock HTTP dashboard | `GET /api/status`, `POST /api/control` behave per contract | Python simulator | Browser on actual ESP32 AP |
| Mock Serial JSON-lines | Telemetry, fan/light commands, ACK and error cases | Local TCP simulator | USB Serial COM test on actual Node 2 |
| ESP-NOW T06 | Node 1 -> Node 2 receives valid packets; `rx_count` increments | **Not possible** without two radios | Node 2 receive logs and video |
| Sensor | DHT20 reports plausible actual T/H, correctly rejects faults | Only fake data | Wiring photo and multi-run measurement |
| Web T07 | Self-hosted page controls local fan/light states | Python UI is **not evidence** | ESP32-hosted site and actions |
| Actuator | LED or fan responds to GPIO | Only software state | Physical LED/fan video |
| Gateway (Dev 2) | CoreIOT -> PC -> USB Serial -> Node 2 and reverse | Possible with mock if Dev 2 supports `serial_for_url` | End-to-end video and logs |

## Record at least

1. Board type, board profile and wiring photo.
2. Run time, temperature/humidity log samples and packet counts.
3. Time taken from Node 1 sample to web/Gateway display (repeat trials, min/mean/max).
4. Control latency for ON/OFF (repeat trials, min/mean/max).
5. A deliberate disconnect/reconnect scenario, including stale data becoming `sensor_ok=false`.

Do **not** label software-simulator output as real sensor measurements or real ESP-NOW packets in the report.
