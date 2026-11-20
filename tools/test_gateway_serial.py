"""Dev 1 smoke test for the USB serial protocol; requires pyserial and a connected Node 2.

Usage: python tools/test_gateway_serial.py COM5
Not intended to replace Dev 2's gateway.
"""
import json
import sys
import time

try:
    import serial
except ImportError:
    raise SystemExit("Install pyserial: py -m pip install pyserial")


def main():
    if len(sys.argv) != 2:
        raise SystemExit("Usage: python tools/test_gateway_serial.py COM5")
    with serial.Serial(sys.argv[1], 115200, timeout=1) as port:
        time.sleep(2)
        port.reset_input_buffer()
        print("Read 2 telemetry messages and toggle fan on/off")
        count = 0
        end = time.monotonic() + 20
        while count < 2 and time.monotonic() < end:
            line = port.readline().decode("utf-8", errors="replace").strip()
            if not line:
                continue
            try:
                data = json.loads(line)
            except json.JSONDecodeError:
                print("Ignoring boot/debug text:", line)
                continue
            print(data)
            if data.get("type") == "telemetry":
                count += 1
        for state in (True, False):
            command = {"type": "command", "target": "room01", "fan": state}
            port.write((json.dumps(command) + "\n").encode("utf-8"))
            deadline = time.monotonic() + 5
            while time.monotonic() < deadline:
                line = port.readline().decode("utf-8", errors="replace").strip()
                if not line:
                    continue
                try:
                    data = json.loads(line)
                except json.JSONDecodeError:
                    continue
                print(data)
                if data.get("type") == "ack":
                    break


if __name__ == "__main__":
    main()
