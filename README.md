# Smart Room Monitoring & Control — IoT Course Project

Course: Internet of Things (IoT) — HCMUT, semester 261  
Team: 2 members

## Goal
Monitor room temperature/humidity, control an LED or fan, and display telemetry on CoreIOT. The project is planned to demonstrate **T06, T07, T08, T11, T12, T13** from the course announcement (target: 6/8 technology points, subject to working implementation and evidence).

## Proposed architecture

```text
DHT11/DHT22 -> ESP32-S3 Node 1 (sensor)
                        | ESP-NOW (T06)
                        v
                 ESP32-S3 Node 2 (actuator + local web server T07)
                        | USB Serial (line-delimited JSON)
                        v
                 PC Gateway (Python, T08)
                        | MQTT/Network
                        v
                 CoreIOT Server (T11 dashboard / T12 RuleChain / T13 alert)
```

Commands from CoreIOT must travel **back through the PC Gateway to Node 2**. The final CoreIOT RPC/telemetry configuration and MQTT topic names will be documented after implementation.

## Team responsibilities

| Person | Primary ownership | Codes |
|---|---|---|
| Member 1 | ESP32 firmware, sensor, ESP-NOW, local web UI, actuator | T06, T07 |
| Member 2 | Python PC Gateway, CoreIOT dashboards, RuleChain and alerts | T08, T11, T12, T13 |

Both members: integration, testing, report, README and demo video. Update this table with actual names and contributions for the final report.

## Repository layout

```text
firmware/
  node_sensor/    ESP32-S3 sensor node
  node_control/   ESP32-S3 actuator + local web server + PC link
 gateway/         PC gateway code and example configuration
 coreiot/         Exported Dashboard/RuleChain configuration (after setup)
 docs/            Protocol, evidence, screenshots and diagrams
```

## Initial setup

1. Create a **private, empty** GitHub repository called `smart-room-iot` (do not initialize a README on GitHub).
2. Clone or download this starter repository and push to GitHub (see instructions in chat).
3. Member 1: implement `firmware/node_sensor/` and `firmware/node_control/` using the board's correct ESP32-S3 SDK/Arduino setup. **The current `.ino` files are placeholders, not working firmware.**
4. Member 2: implement `gateway/main.py`, test data ingestion, then connect CoreIOT.
5. Agree on `docs/protocol.md` before integration.

## Planned functions
- F01: measure temperature and humidity.
- F02: send sensor readings between ESP32 nodes over ESP-NOW.
- F03: local web page to display status and control an LED/fan.
- F04: send telemetry to CoreIOT and receive remote control commands through the PC Gateway.
- F05: RuleChain checks thresholds and sends alerts.

## Security
Do **not** commit Wi-Fi passwords, CoreIOT device tokens, API keys or real credentials. Use `gateway/.env.example` as a template; keep `gateway/.env` local.

## Status
Starter skeleton only. **No features are implemented yet.** Collect screenshots, serial logs, test measurements, and demo timestamps for each claimed technology element once working.
