# Smart Room Monitoring & Control

IoT Course Project — Ho Chi Minh City University of Technology (HCMUT), semester 261, academic year 2026–2027.

A two-member project using two Yolo:UNO ESP32-S3 boards, a Python PC gateway and CoreIOT to monitor room temperature and humidity and control a light and a motor locally or remotely.

## Project status and freeze

The firmware and gateway are the demo-tested baseline ([4b6686d](https://github.com/Cminh11/smart-room-iot/commit/4b6686d4260c50902eaff3541a719dc94fddb52b)). The team completed a hardware demonstration of the main functions. This submission retains that implementation, including its documented limitations; an unverified reconnect patch was reverted. No further functional changes are planned for the submission.

**Configuration status:** four Dev2 JSON exports are archived under [coreiot/](coreiot/README.md): the revised post-demo dashboard, default device profile, RuleChain and notification template. Notification rule and recipient settings are not included. The dashboard revision has not been hardware-tested after export; the frozen firmware and gateway are unchanged.

## Architecture

```text
DHT20 -- I2C --> Node 1: Yolo:UNO (sensor)
                      | ESP-NOW broadcast, channel 1
                      v
                 Node 2: Yolo:UNO (control)
                   |-- GPIO --> 4 RGB LEDs / motor driver module
                   |<-> Wi-Fi SoftAP / HTTP <-> phone (local Web UI)
                   |<-> USB CDC Serial, 115200 baud, JSON Lines
                   v
                 PC Gateway (Python)
                   |<-> HTTP(S) device API (telemetry, attributes, RPC)
                   v
                 CoreIOT server <-> remote dashboard / RuleChain / alerts
```

Node 1 sends readings every 5 seconds. Node 2 validates the packets, maintains the latest sensor and actuator states, and emits serial telemetry every 5 seconds. The PC gateway forwards data to CoreIOT and translates remote RPC commands into USB Serial commands to Node 2. The local Web UI works without the PC gateway or Internet access; the gateway PC can stay connected to its normal Internet network. Node 1 has no direct cloud connection. The cloud transport is HTTP(S), not MQTT.

## Features and course technology elements

| Feature | Implementation | Element | Points |
| --- | --- | --- | ---: |
| F01 | DHT20 temperature/humidity acquisition and ESP-NOW transfer | T06 | 1.5 |
| F02 | ESP32-hosted Web UI, local sensor display and motor/light control | T07 | 1.0 |
| F03 | Python PC gateway, telemetry upload and remote command forwarding | T08 | 1.0 |
| F04 | CoreIOT dashboard, historical readings and remote RPC controls | T11 | 1.0 |
| F05 | RuleChain threshold processing and alert notification | T12, T13 | 1.5 |
| | Technology self-assessment target (subject to lecturer review and report evidence) | | 6.0 / 8 |

DHT20 uses I2C with Arduino firmware, not Tasmota; T01 is not claimed. No TinyML, OTA or advanced-feature points are claimed. The final report should reference the actual demo timestamps, screenshots and cloud configuration for each claimed element; T11 template evidence should be supplied by the cloud-side owner.

## Team responsibilities

| Role | Primary responsibility |
| --- | --- |
| Dev1 | Sensor and control firmware, wiring, DHT20, ESP-NOW, on-device web server and serial interface (T06, T07) |
| Dev2 | PC gateway and CoreIOT configuration: dashboard, remote control, RuleChain and alerts (T08, T11–T13) |
| Both | Integration, testing, demo and report |

Individual names and contribution percentages belong in the report's task assignment table.

## Hardware and wiring

| Component | Quantity | Connection / role |
| --- | ---: | --- |
| Yolo:UNO ESP32-S3 | 2 | Sensor node and control node |
| DHT20 module | 1 | Node 1 I2C1: SDA GPIO11, SCL GPIO12 |
| 4-addressable-RGB-LED module | 1 | Node 2 D4-D3 connector: data GPIO6 |
| Motor module with integrated driver | 1 | Node 2 D8-D7: GPIO10 and GPIO17 |
| USB data cable | 1 | Node 2 to gateway PC; also required when flashing either board |
| Compatible regulated board power supply | 1 | Standalone power for Node 1 via the board's supported power input |
| PC and phone/browser | 1 each | PC gateway and local Web UI client |

Follow the board/module voltage and connector markings. Use a common ground where required. Never connect a bare motor directly to GPIO or apply adapter voltage to an I2C/GPIO/USB pin. The demo motor has no fan blade, so it demonstrates rotation/control rather than actual cooling. The actuator state fields and ACKs indicate commanded state, not independent physical feedback.

## Repository layout

```text
firmware/
  node_sensor/       DHT20 driver, ESP-NOW sender, sample config
  node_control/      ESP-NOW receiver, local web server, actuators, sample config
  shared/            SensorPacket and RoomState validation
gateway/
  main.py            HTTP(S) CoreIOT gateway
  serial_discovery.py  Auto-detection of Node Control
  requirements.txt
  .env.example
  test_gateway_e2e.py
coreiot/
  smart_room_dashboard.json  Revised dashboard export (4 widgets)
  default_device_profile.json
  root_rule_chain.json
  smart_room_notification_template.json
  README.md          Export status and import notes
docs/
  protocol.md        Serial protocol and local HTTP endpoints
  dev1-setup.md      Earlier development guide
  dev1-test-matrix.md
  dev1-test-results.txt
tools/               Serial smoke test, mock node, native C++ test
tests/               Python mock and optional native C++ tests
platformio.ini       Separate node_sensor and node_control environments
```

Use this README for installation. `INSTALL_DEV1_PATCH.md` and the older Dev1 guides are historical development records, not the final deployment instructions.

## Installation (Windows CMD)

### 1. Prerequisites

- Git or GitHub Desktop, VS Code with PlatformIO, a USB data cable and the two boards.
- Python 3 with `venv` and `pip` (the team used Python 3.14); optional `g++` for native tests.
- CoreIOT tenant access, a device access token, and an Internet connection on the gateway PC.
- PlatformIO uses `espressif32`, Arduino and the `esp32-s3-devkitc-1` board profile. Confirm the actual board revision and pins before flashing. The control build uses ArduinoJson ^7.4.2 and Adafruit NeoPixel; PlatformIO installs the dependencies. The platform and some dependency versions are not fully pinned.

```bat
git clone https://github.com/Cminh11/smart-room-iot.git
cd smart-room-iot
py -m venv .venv
.venv\Scripts\activate.bat
python -m pip install -r gateway\requirements.txt
```

If the repository is private, the reviewer needs GitHub access. If `py` is unavailable, use a working Python installation to create the virtual environment.

### 2. Local firmware configuration

Create local configs **only if they do not already exist**:

```bat
if not exist firmware\node_sensor\config.h copy firmware\node_sensor\config.example.h firmware\node_sensor\config.h
if not exist firmware\node_control\config.h copy firmware\node_control\config.example.h firmware\node_control\config.h
```

- Sensor: `MOCK_SENSOR=false` for real measurements, SDA 11, SCL 12, send interval 5000 ms.
- Control: set a private `AP_PASSWORD` (8–63 characters), `AP_SSID=SmartRoom-ESP32`, `NODE_ID=room01`, actuator pins per the wiring table.
- Keep both ESP-NOW channels identical (default 1). Telemetry interval is 5000 ms and sensor freshness timeout is 15000 ms.

### 3. Build and flash

Open the repository root in VS Code. Connect only the intended board to the PC while uploading, and close serial clients. If `pio` is not on PATH, use the full executable shown below (default Windows PlatformIO installation).

```bat
pio run -e node_sensor
pio run -e node_control
```

Connect the sensor board and upload it, then disconnect it from the PC and connect the control board:

```bat
pio run -e node_sensor -t upload
pio run -e node_control -t upload
```

Full-path example:

```bat
"%USERPROFILE%\.platformio\penv\Scripts\platformio.exe" run -e node_control -t upload
```

Use `pio device list` or the VS Code PlatformIO Device list and `--upload-port COMx` if automatic upload-port selection is ambiguous. Replace COMx with the actual port. Do not hardcode a previous COM number. The same firmware stays on the board after unplugging.

### 4. CoreIOT setup

1. Import or configure the supplied default device profile and create/select the CoreIOT device named `smart-room-gateway`. Obtain its device access token locally.
2. Import `coreiot/smart_room_dashboard.json`. Rebind the `Smart Room Gateway` entity alias to your own device ID; the existing export references the original device.
3. Configure telemetry keys `temperature`, `humidity`, `sensor_ok`, `simulated` and device state attributes `fan_state`, `light_state`, `sensor_ok`, `simulated`, `node_online` (published as client-side attributes through the device API; configure dashboard data sources accordingly). Use RPC methods `setFan` and `setLight`, with boolean or integer 0/1 parameters. The gateway maps states to integer 0/1 attributes.
4. Import the supplied RuleChain and ensure device telemetry is routed to it. The hot filter triggers above 29 °C, creating a CRITICAL High Temperature alarm and sending `setFan(1)` on alarm creation. The cool filter clears at or below 28 °C for `smart-room-gateway`, sending `setFan(0)` on clearing. The notification template enables WEB and EMAIL; configure the alarm notification rule, recipients and mail delivery separately. See the CoreIOT README for scope and import cautions.

See [CoreIOT export notes](coreiot/README.md) for status. Do not expose tokens, private recipient data or passwords in screenshots or commits.

### 5. Power on and verify the hardware

1. Power Node 1 through its supported board power input and wait for DHT20/ESP-NOW initialization.
2. Connect Node 2 to the PC using a USB data cable and let it initialize. If recovering from an independent Node 1 reset, reset Node 2 after Node 1 is running (see limitations).
3. Open Node 2's monitor:

```bat
pio device monitor -e node_control
```

Expect `node=room01`, numeric temperature/humidity, `sensor_ok=true`, `simulated=false`, and advancing `sequence`/`rx_count` values. A send queued at Node 1 alone is not proof of ESP-NOW reception. Close the monitor with Ctrl+C before opening another serial client.

Run the hardware serial smoke test:

```bat
python tools\test_gateway_serial.py
```

Expected final line: `PASS: telemetry received, fan ON/OFF acknowledged`. This script checks the node ID and fan ACKs; manually confirm fresh real sensor data and observe actual motor/LED behavior. A PASS alone does not verify the sensor or LED.

On a phone, join the configured `SmartRoom-ESP32` Wi-Fi AP and open `http://192.168.4.1/`. Verify the readings and light/motor controls with the gateway stopped. This is a local network, so the phone may report no Internet access.

### 6. Start the PC gateway

Optional: create a local `.env` under `gateway/` if it does not exist, and edit the URL/token as appropriate. The default serial port is `auto`.

```bat
if not exist gateway\.env copy gateway\.env.example gateway\.env
python gateway\main.py
```

The gateway prompts securely for the token if it is missing or still `replace-me`. With native ESP32 USB, auto mode probes Espressif VID 0x303A ports for `room01` telemetry without sending commands. A port with no matching telemetry or multiple matching control boards requires manual selection. On a disconnected link, the gateway retries serial discovery.

```bat
python gateway\main.py --list-ports
python gateway\main.py --port COM12
python gateway\main.py --coreiot-url https://app.coreiot.io
```

`COM12` is an example only. Use the actual control board port; close PlatformIO Monitor and any serial test before starting the gateway. Keep the gateway running while using CoreIOT. Confirm `Serial connected` and `Published telemetry` in the logs, live readings on CoreIOT, RPC fan/light actions, and local Web UI ↔ cloud state synchronization. Stop with Ctrl+C.

## Protocol and data mapping

| Link | Details |
| --- | --- |
| Node 1 → Node 2 | Unencrypted 20-byte ESP-NOW broadcast packet, channel 1, sequence and validity checks |
| Node 2 ↔ PC | USB CDC Serial 115200, one UTF-8 JSON object per line |
| Node 2 ↔ phone | Local HTTP `GET /`, `GET /api/status`, `POST /api/control` |
| PC ↔ CoreIOT | HTTP(S) device API `/api/v1/{token}/telemetry`, `/attributes`, `/rpc?timeout=8000`, `/rpc/{id}` |

Example serial command: `{"type":"command","target":"room01","fan":true}`. The ACK returns both current actuator states. See [protocol specification](docs/protocol.md). Missing/stale measurements are represented as null at the node; the gateway does not publish these as numeric readings. CoreIOT may retain the last historical reading; use `sensor_ok` and `node_online` to interpret it. `simulated=true` must never be treated as real sensor data.

## Testing and evidence

Hardware demo and functional integration were completed by the team; the report/video are the authoritative evidence. A recorded serial smoke test connected on COM12 and returned 25.0473 °C, 59.02834% RH, `sensor_ok=true`, `simulated=false`, sequence 521 and successful fan ON/OFF ACKs. `rx_count=180` and `rx_rejected=94` are cumulative counters, not a measured packet loss percentage.

Software-only regression commands (do not require hardware):

```bat
python -m unittest discover -s tests -v
python gateway\test_gateway_e2e.py
```

The first command includes mock HTTP/TCP tests and an optional native C++ test (skipped without `g++`). The second uses a simulated node and local fake cloud to check telemetry, RPC/ACK, invalid requests, state sync, offline readings and connection recovery. Neither demonstrates physical ESP-NOW, real cloud connectivity or actuator movement. The existing native C++ assertions passed during final repository review using source files whose Git blob hashes matched the demo baseline; the full E2E suite and hardware were not rerun during this review.

## Known limitations and troubleshooting

- **Independent sensor restart:** Node 1 restarts its sequence counter while Node 2 retains the previous value. Lower sequences may be rejected until the sender catches up. The 15-second sensor timeout marks data stale but does not reset the sequence baseline. Workaround: restart Node 1, allow it to initialize, then reset Node 2. This clears Node 2's remembered sequence and actuator state; reconnect the local UI/gateway as needed. A boot-session ID or timeout-based resynchronization is future work, not part of this frozen version.
- **Sensor initialization:** DHT20 initialization is attempted at startup; if it fails, check wiring/power and restart Node 1. There is no automatic initialization retry.
- **ESP-NOW:** broadcast is unencrypted and there is no application-layer ACK/retransmission mechanism. A subsequent valid packet can replace lost readings. `rx_rejected` is not an RF loss count.
- **Serial:** only one application may own the COM port. Auto detection is limited to native Espressif USB ports; manual selection is supported. Simultaneous local and remote commands can complicate ACK matching because serial ACKs do not have request IDs.
- **Prototype scope:** one room, one sensor node and one control node; no independent actuator feedback, calibrated accuracy/latency guarantees or production security validation. The motor without a blade is not evidence of cooling.
- **Cloud reproduction:** the four supplied exports are included, but the notification rule and recipients must be configured separately. Import and live execution of the revised exports were not rerun after freeze. The hot filter does not restrict device name, whereas the cool filter does; use an isolated project tenant or review scope before deploying.

## Credentials and submission

Real `config.h` and `.env` files are ignored by Git. Never commit actual Wi-Fi passwords, access tokens, API keys or private notification recipients. Replace any example/demo passwords if reused. Repository access must be granted to the lecturer or made public only after checking privacy and credentials. The report should contain the repository link, one demo video link with technology-specific timestamps, self-assessment, contribution table, limitations and AI-use declaration.
