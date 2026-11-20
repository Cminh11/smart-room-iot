# Dev 1 firmware — build now, test with kit later

## Scope
- `node_sensor`: simulated temperature/humidity (default) or DHT20 I2C measurements; ESP-NOW broadcast every 5 seconds.
- `node_control`: ESP-NOW receiver, local Wi-Fi AP + self-hosted web server, software fan/light states, and **USB Serial JSON-lines** protocol to Dev 2's PC Gateway.
- The software is prepared, **not hardware-tested**. Build success does not earn T06/T07 points without real device logs and demo.

## Develop without hardware
1. Open repo root with VS Code + PlatformIO.
2. Build `node_sensor` and `node_control` separately from Project Tasks or `pio run -e node_sensor` and `pio run -e node_control`.
3. `MOCK_SENSOR=true` in `firmware/node_sensor/config.h` simulates values. It still requires a real ESP32 radio to test ESP-NOW; this is not a PC-based ESP-NOW emulator.
4. Both environments currently use generic `esp32-s3-devkitc-1` board and native USB-CDC flags as a development baseline. **Verify board and USB interface before flashing Yolo UNO.**

## With the kit
1. Confirm exact Yolo UNO board revision, 3.3 V I2C pinout, and upload/USB-C port.
2. Flash Node 2 and check its AP `SmartRoom-ESP32`, password `smartroom123`, website `http://192.168.4.1` and `GET /api/status`.
3. Flash Node 1. Both nodes must have `ESPNOW_CHANNEL=1`. Node 2's `sensor_ok` should become true. The Node 1 `queued=yes` log **does not prove receipt**.
4. Confirm actual Grove DHT20; set `MOCK_SENSOR=false`, `I2C_SDA_PIN` and `I2C_SCL_PIN` after checking schematic. If kit has another sensor type, replace driver first.
5. Choose safe fan/light pins and driver circuits; set `FAN_GPIO` and `LIGHT_GPIO` in `node_control/config.h`. `-1` means software state only; DO NOT wire a motor directly to GPIO. `ACTUATOR_ACTIVE_HIGH` depends on driver.
6. PC Gateway and Node 2 connect by USB cable, **not by the local AP**. Confirm whether the board's USB port maps to Arduino `Serial` with the configured `ARDUINO_USB_*` flags.

## USB Serial contract (matches docs/protocol.md)
Each line is one UTF-8 JSON object, baud 115200. For example:

Node 2 -> PC: `{"type":"telemetry","node":"room01","temperature":27.0,"humidity":61.0,"fan":false,"light":false,"sensor_ok":true,"simulated":true,"sequence":1}`

PC -> Node 2: `{"type":"command","target":"room01","fan":true}`

Node 2 -> PC: `{"type":"ack","target":"room01","fan":true,"light":false,"ok":true}`

The PC must append `\n`. Newline-delimited JSON is separate from the web server's HTTP endpoints. Invalid/missing/stale sensor values result in `null` for temperature/humidity and `sensor_ok:false`; Dev 2 should ignore invalid telemetry rather than sending it to CoreIOT as actual measurements. USB serial must be opened by the gateway OR PlatformIO Serial Monitor, not both at once.

## Local HTTP interface
- `GET /`: dashboard with values, sensor status, on/off buttons.
- `GET /api/status`: JSON snapshot.
- `POST /api/control`: HTML form `fan=on`/`fan=off` or `light=on`/`light=off`; also accepts JSON `{"fan":true,"light":false}`.
- The built-in AP/web server is for T07 local testing; CoreIOT commands use the **Serial** path above.

## Limitations / tests pending
- ESP-NOW callback/packet delivery, Wi-Fi channel compatibility, real pin mapping, DHT20 I2C readings, native USB serial, actuator polarity and endurance must be checked with hardware.
- Demo AP credentials are public example credentials; change the password before using in an untrusted environment.
- Broadcast ESP-NOW is unencrypted. Fine for a controlled classroom demonstration, not a secure production design.
- DHT20 command/CRC is based on the DHT20 datasheet; some variants may need further initialization/driver changes after hardware inspection.
