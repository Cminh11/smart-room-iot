# Smart Room: device–gateway protocol

This document describes the current Dev1 firmware contract for integration with Dev2. CoreIOT mapping and end-to-end integration still require testing.

## Transport

- Node 2 (Control) <-> PC Gateway: USB Serial, 115200 baud, 8N1.
- UTF-8 JSON Lines: one JSON object per line, terminated by LF. CR is ignored by the firmware. Maximum incoming line length: 255 bytes excluding CR/LF.
- Use the currently detected COM port; do not hardcode a machine-specific port. Only one application may open the physical port at a time. Close PlatformIO Monitor before running Gateway.
- Node 1 uses ESP-NOW channel 1 to send sensor packets to Node 2; the Gateway does not connect directly to Node 1.
- Node 2 rejects duplicate/out-of-order sequence numbers while the elapsed time since the last accepted packet is less than the configured sensor timeout (default 15000 ms). Once the timeout elapses, the next structurally valid packet establishes a new sequence baseline, allowing Node 1 to reboot independently. Rejections do not extend the timeout. A packet with valid=0 still reports a sensor error. This is timeout-based recovery, not replay protection; the wire format remains unchanged.

## Node 2 -> Gateway: telemetry

Emitted every 5000 ms. Example of live sensor data:

```json
{"type":"telemetry","node":"room01","temperature":27.83508,"humidity":59.10778,"sensor_ok":true,"simulated":false,"sequence":82,"fan":false,"light":false,"rx_count":6,"rx_rejected":0}
```

| Field | Type | Meaning |
| --- | --- | --- |
| type | string | telemetry |
| node | string | room01 |
| temperature | number or null | Degrees Celsius |
| humidity | number or null | Relative humidity percent |
| sensor_ok | boolean | Valid, fresh sensor reading (timeout 15000 ms) |
| simulated | boolean | Last accepted packet came from mock sensor |
| sequence | integer | Last accepted sensor sequence, 0 before first packet |
| fan, light | boolean | Commanded actuator states, not physical feedback |
| rx_count | integer | Accepted ESP-NOW packets since boot |
| rx_rejected | integer | Packets rejected by RoomState validation since boot; not all radio losses |

Example with Node Sensor disconnected:

```json
{"type":"telemetry","node":"room01","temperature":null,"humidity":null,"sensor_ok":false,"simulated":false,"sequence":0,"fan":false,"light":false,"rx_count":0,"rx_rejected":0}
```

Gateway must continue processing actuator states when sensor readings are null. Do not publish null or substituted zero as real temperature/humidity measurements; keep sensor status and simulated flag available to the dashboard. Mock measurements must remain distinguishable from live data.

## Gateway -> Node 2: command

Send a newline-terminated JSON object with type command, target room01 and at least one non-null boolean control. Omitted or null controls remain unchanged. Strings and numbers are not accepted as booleans.

```json
{"type":"command","target":"room01","fan":true}
{"type":"command","target":"room01","light":false}
{"type":"command","target":"room01","fan":false,"light":false}
```

Commands are state-setting, not toggles.

## Node 2 -> Gateway: acknowledgement

```json
{"type":"ack","target":"room01","fan":true,"light":false,"ok":true}
```

Both current actuator states are returned even when only one changes. The ACK means the firmware accepted and applied the command; it does not measure physical actuator movement or illumination.

Example failure:

```json
{"type":"ack","target":"room01","fan":false,"light":false,"ok":false,"error":"invalid_control"}
```

Error values: invalid_json, invalid_type_or_target, invalid_control, line_too_long. Empty lines are ignored. Oversized lines are discarded through the next newline. Rejected commands leave actuator states unchanged.

Local Web UI changes also emit ACK messages over USB Serial. ACKs have no request ID; process unsolicited ACKs as state updates and serialize outstanding commands. Periodic telemetry can arrive between command and ACK. Do not assume every ACK corresponds to a Gateway request, especially while local controls are in use.

## Local web interface

Node 2 runs its own SoftAP (SmartRoom-ESP32, channel 1), typically at http://192.168.4.1/.
- GET /: local dashboard.
- GET /api/status: telemetry snapshot without type.
- POST /api/control: JSON boolean fan/light or form values on/off.

The PC Gateway uses USB Serial, not this AP. The PC can retain its normal Internet connection for CoreIOT; a phone can access the local AP independently.

## Integration checklist

1. Copy each firmware/node_sensor/config.example.h and firmware/node_control/config.example.h to config.h in its own directory only if config.h does not already exist. Set the local AP password. Do not commit real credentials.
2. On hardware, use DHT20 at I2C1 (GPIO11/12), four RGB LEDs at D4-D3 (GPIO6), and a motor module with integrated driver at D8-D7 (GPIO10/17). Never connect a bare motor directly to GPIO. Motor without a blade demonstrates rotation only, not cooling.
3. Close Serial Monitor; run `python -m pip install pyserial` and `python tools/test_gateway_serial.py COMx` with the actual Control COM port. This existing smoke test checks telemetry and fan ACKs; observe the motor and test light commands separately.
4. Start Dev2 Gateway after closing the smoke test. Verify local state changes reach CoreIOT and CoreIOT commands reach the physical outputs.
5. Sensor-offline integration can proceed without DHT20. Before final demo, reconnect the actual sensor and verify live readings, ESP-NOW reception, both actuators and notification/rule behavior together.

No firmware behavior is changed by this document. CoreIOT dashboard, RPC mapping, rules and notifications must be verified with Dev2.
