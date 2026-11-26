# Dev 1 code patch – Smart Room IoT

This package contains **only Dev 1 code, docs and tests**. The project still requires Yolo UNO hardware to verify the ESP-NOW and on-device web server grading items.

## Install in the existing repository

1. In GitHub Desktop select the current `smart-room-iot` repository and **branch `dev1`**.
2. In VS Code close any open PlatformIO terminals.
3. Extract this ZIP and **copy its contents into the root** of your existing `D:\\smart-room-iot` checkout. Confirm you see `firmware/`, `docs/`, `tools/`, `tests/`, and `platformio.ini` in the same folder. **Do not replace `.git`, `gateway/`, or `coreiot/`**; none are included in this patch.
4. Build `node_sensor` and `node_control` with PlatformIO. If the builds fail, report the full terminal output (hardware toolchain isn't installed in this runtime).
5. Run `python -m unittest discover -s tests -v`. This needs no kit. An optional C++ test skips if `g++` is unavailable.
6. Run `python tools/mock_node_control.py --http-port 8080 --tcp-port 7777` to start the fake device. In another terminal, with `pyserial` installed, run `python tools/test_gateway_serial.py socket://127.0.0.1:7777`.
7. In GitHub Desktop **Commit to `dev1`** and **Push origin**. Do not merge until Dev 2 agrees on the Serial protocol.

## Important constraints

- Do not claim test coverage of real ESP32 peripherals, ESP-NOW delivery, DHT20 readings or GPIO controls from this ZIP alone.
- `MOCK_SENSOR=true`, `FAN_GPIO=-1` and `LIGHT_GPIO=-1` deliberately make firmware safe to prepare before inspecting actual board wiring.
- The simulator runs Python on a PC, **not Arduino firmware**. It supports HTTP and TCP JSON-lines for Gateway integration; Dev 2 can use pyserial `serial_for_url` with `socket://127.0.0.1:7777`.
- The PC Gateway source, CoreIOT dashboard and RuleChain are Dev 2's responsibilities and are not changed here.

See `docs/dev1-setup.md` and `docs/dev1-test-matrix.md` for detailed operation and pending hardware checks.
