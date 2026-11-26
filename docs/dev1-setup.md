# Dev 1 – Smart Room firmware / test guide

## Scope and actual status

- `node_sensor`: generated readings (`MOCK_SENSOR=true`) or DHT20 I2C sensor;
  broadcasts a versioned 20-byte `SensorPacket` every 5 seconds over ESP-NOW.
- `node_control`: ESP-NOW receive queue; packet range and duplicate checks;
  timeout handling; a locally hosted web dashboard; fan/light command handling;
  USB Serial (newline-delimited JSON) transport to the Dev 2 PC Gateway.
- Before hardware: **code and logic tests only**. Build success / a PC simulator do **not** verify T06 or T07 on real devices.

## Build in VS Code / PlatformIO

1. Open the **repository root** as the VS Code folder.
2. Select `node_sensor -> Build` and `node_control -> Build` in PlatformIO Project Tasks.
3. Equivalent terminal commands, with PlatformIO in `PATH`:

   ```shell
   pio run -e node_sensor
   pio run -e node_control
   ```

   Board in `platformio.ini` is a generic `esp32-s3-devkitc-1` baseline (8 MB flash, no PSRAM). Confirm the *actual* Yolo UNO board, pin mapping, upload interface, partitions, and USB CDC mode before flashing.

## Run PC-only automated tests (no kit)

```shell
python -m unittest discover -s tests -v
```

This checks the mock device's HTTP and TCP JSON-lines contract and, **if `g++` is installed**, compiles/tests the actual portable `RoomState` C++ logic used by Node 2. On a PC without `g++`, the native C++ test is skipped, not failed. Python tests need no third-party packages.

## Simulate Node 2 to unblock Dev 2

Terminal A:

```shell
python tools/mock_node_control.py --http-port 8080 --tcp-port 7777
```

Local dashboard: `http://127.0.0.1:8080`  
JSON-line TCP port: `127.0.0.1:7777`

Terminal B (requires `pyserial`):

```shell
python -m pip install pyserial
python tools/test_gateway_serial.py socket://127.0.0.1:7777
```

For Dev 2, `serial.serial_for_url('socket://127.0.0.1:7777', baudrate=115200, timeout=1)` can connect to this fake serial device. **The Gateway must use `serial_for_url` for this testing option**; code that opens only `serial.Serial('COM5')` will not connect to a socket. On real hardware, use the normal `COMx` path and one serial client at a time.

The simulator is independent Python logic. It exercises only the *interface contract* and does not run Arduino firmware, Wi-Fi, ESP-NOW, an ESP32 web server, or GPIO. Demonstrate T06/T07 **only** on real boards.

## Device-to-Gateway contract (agreed `docs/protocol.md`)

USB Serial 115200 baud. Exactly **one UTF-8 JSON object per line**, terminated by `\n`:

- Node 2 -> PC: `{"type":"telemetry","node":"room01","temperature":27.0,"humidity":61.0,"fan":false,"light":false,"sensor_ok":true,"simulated":true,"sequence":1}`
- PC -> Node 2: `{"type":"command","target":"room01","fan":true}`
- Node 2 -> PC: `{"type":"ack","target":"room01","fan":true,"light":false,"ok":true}`

Also accepts `light` boolean, or both `fan` and `light` in one command. Invalid JSON, unsupported target/type, non-boolean controls and oversized lines result in `ok:false` + an `error` field. Telemetry is generated every 5 seconds. Stale/invalid/unreceived sensor values produce `temperature:null`, `humidity:null` and `sensor_ok:false`; Dev 2 must **not** publish these as actual measurements. `simulated:true` signals fake sensor data.

The device reports local fan/light changes as `ack` over Serial as well. If the Gateway expects acknowledgements only after remote commands, Dev 2 should instead treat local acknowledgements as unsolicited state updates.

## Web server (T07)

Node 2 creates a demo AP named `SmartRoom-ESP32` with password `smartroom123` on channel 1, subject to hardware verification. It hosts:

- `GET /` : local web view with sensor states, fan and light buttons.
- `GET /api/status` : snapshot JSON.
- `POST /api/control` : form (`fan=on/off`, `light=on/off`) or JSON (`{"fan":true,"light":false}`), validates fields.

The local AP is **not** the PC Gateway link. The Gateway uses the USB Serial link. ESP-NOW must use the same radio channel as the local AP. Do not mix in infrastructure Wi-Fi without revisiting the channel design.

## After borrowing Yolo UNO kits

1. Verify model/revision, 3.3 V I2C pins, 2 USB data cables, correct USB-CDC interface. Back up `platformio.ini` before hardware-specific changes.
2. Flash Node 2; connect to its AP from a laptop/phone and test browser/control endpoints at `http://192.168.4.1` (IP is typical, verify via device logs or DHCP).
3. Flash Node 1. Confirm real ESP-NOW packets arrive and `rx_count` increases on Node 2; Node 1 queuing a send is not proof of receipt.
4. Identify the exact sensor supplied. For **DHT20**, set `firmware/node_sensor/config.h:MOCK_SENSOR=false` and the verified SDA/SCL pins. The driver validates status, CRC8 and ranges. If supplied sensor is not DHT20, replace the driver instead of pretending it is compatible.
5. Set valid fan/light GPIOs and safe external driver hardware in `firmware/node_control/config.h`. `-1` means **software-only state**, not an actual actuator. Never drive a motor directly from GPIO.
6. Run `python tools/test_gateway_serial.py COMx` against Node 2, then Dev 2's PC Gateway on the same COM port (sequentially). Test two-way CoreIOT commands, logs, 10+ readings, disconnection/recovery and recorded measurements.
7. Replace the sample AP password before using it outside a controlled demonstration.

## Known limitations

- ESP-NOW broadcast is **unencrypted** and T06 cannot be proven without two ESP32s.
- Board GPIOs, DHT20 startup behavior, native USB CDC, sleep/power, actuator polarity and RF stability all need real-kit validation.
- Firmware current target has no retry/ACK protocol for lost ESP-NOW packets; a subsequent 5-second packet updates the reading. The sequence/timeout counters help measure loss.
- The PC mock is only an integration aid. Real evidence (logs, photos, demo) must be collected for coursework grading.
