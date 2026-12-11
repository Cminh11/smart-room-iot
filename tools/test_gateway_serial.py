"""Smoke test USB Serial JSON-lines against Node 2 or the PC mock.

Install:  python -m pip install pyserial
Hardware: python tools/test_gateway_serial.py       # auto-detect
Manual:   python tools/test_gateway_serial.py COM5
PC mock: python tools/test_gateway_serial.py socket://127.0.0.1:7777

Only the hardware run can verify ESP32 USB Serial. Never run two serial
clients against the same physical COM port simultaneously.
"""
import argparse
import json
import time
import sys
from pathlib import Path

try:
    import serial
except ImportError as exc:
    raise SystemExit("Missing pyserial: python -m pip install pyserial")

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from gateway.serial_discovery import open_node_port from exc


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
    parser.add_argument("port", nargs="?", default="auto",
                        help="auto, COM5 or socket://127.0.0.1:7777")
    args = parser.parse_args()
    with open_node_port(args.port, 115200) as port:
        print(f"Connected to {port.port}")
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
