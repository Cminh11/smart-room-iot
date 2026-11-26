"""Smoke test USB Serial JSON-lines against Node 2 or the PC mock.

Install:  python -m pip install pyserial
Hardware: python tools/test_gateway_serial.py COM5
PC mock: python tools/test_gateway_serial.py socket://127.0.0.1:7777

Only the hardware run can verify ESP32 USB Serial. Never run two serial
clients against the same physical COM port simultaneously.
"""
import argparse
import json
import time

try:
    import serial
except ImportError as exc:
    raise SystemExit("Missing pyserial: python -m pip install pyserial") from exc


def wait_type(port, kind, timeout=12):
    until = time.monotonic() + timeout
    while time.monotonic() < until:
        raw = port.readline().decode("utf-8", errors="replace").strip()
        if not raw:
            continue
        try:
            data = json.loads(raw)
        except json.JSONDecodeError:
            continue
        print("<", json.dumps(data, ensure_ascii=False))
        if data.get("type") == kind:
            return data
    raise TimeoutError(f"Timed out waiting for {kind}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port", help="COM5 or socket://127.0.0.1:7777")
    args = parser.parse_args()
    with serial.serial_for_url(args.port, baudrate=115200, timeout=1) as port:
        if not args.port.startswith("socket://"):
            time.sleep(2)  # ESP32 native USB often resets when a port opens.
            port.reset_input_buffer()
        first = wait_type(port, "telemetry", timeout=15)
        assert first.get("node") == "room01", first
        for next_state in (True, False):
            command = {"type": "command", "target": "room01", "fan": next_state}
            print(">", json.dumps(command))
            port.write((json.dumps(command) + "\n").encode("utf-8"))
            ack = wait_type(port, "ack", timeout=6)
            if not ack.get("ok") or ack.get("fan") is not next_state:
                raise AssertionError(f"Unexpected acknowledgement: {ack}")
    print("PASS: telemetry received, fan ON/OFF acknowledged")


if __name__ == "__main__":
    main()
