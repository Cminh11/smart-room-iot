"""Discover the native USB ESP32-S3 Node Control by its serial telemetry."""

import json
import logging
import time

import serial
from serial.tools import list_ports

ESPRESSIF_VID = 0x303A
PROBE_TIMEOUT = 12.0
logger = logging.getLogger("smart-room")


def _is_node_control(raw):
    try:
        data = json.loads(raw)
    except (ValueError, UnicodeError):
        return False
    return (
        isinstance(data, dict)
        and data.get("type") == "telemetry"
        and data.get("node") == "room01"
        and type(data.get("fan")) is bool
        and type(data.get("light")) is bool
    )


def _close(port):
    try:
        port.close()
    except (serial.SerialException, OSError):
        pass


def open_node_port(port="auto", baud=115200, stop=None):
    """Return an open serial connection. Auto mode never sends probe commands.

    Probe native Espressif USB ports only. A Node Sensor emits text logs, not
    room01 telemetry, and is skipped. If several Control boards respond, fail
    rather than selecting one arbitrarily. Manual COM and TCP mock still work.
    """
    port = (port or "auto").strip() or "auto"

    def cancelled():
        return stop is not None and stop.is_set()

    if port.lower() != "auto":
        connection = serial.serial_for_url(port, baudrate=baud, timeout=1)
        try:
            if not port.startswith("socket://"):
                if stop is None:
                    time.sleep(2)
                elif stop.wait(2):
                    raise serial.SerialException("Serial discovery stopped")
                connection.reset_input_buffer()
            return connection
        except BaseException:
            _close(connection)
            raise

    candidates = sorted({p.device for p in list_ports.comports()
                         if p.vid == ESPRESSIF_VID})
    if not candidates:
        raise serial.SerialException(
            "No native Espressif USB serial port found; check USB or use a manual port"
        )

    matches = []
    try:
        for device in candidates:
            if cancelled():
                raise serial.SerialException("Serial discovery stopped")
            connection = None
            keep = False
            try:
                logger.info("Probing %s for room01 telemetry", device)
                connection = serial.serial_for_url(device, baudrate=baud, timeout=0.5)
                deadline = time.monotonic() + PROBE_TIMEOUT
                buffer = bytearray()
                while time.monotonic() < deadline and not cancelled():
                    chunk = connection.read_until(b"\n", size=4096)
                    if not chunk:
                        continue
                    buffer.extend(chunk)
                    if len(buffer) > 4096:
                        buffer.clear()
                    elif buffer.endswith(b"\n"):
                        if _is_node_control(buffer):
                            matches.append(connection)
                            keep = True
                            break
                        buffer.clear()
            except (serial.SerialException, OSError) as exc:
                logger.warning("Cannot probe %s: %s", device, exc)
            finally:
                if connection is not None and not keep:
                    _close(connection)

        if cancelled():
            raise serial.SerialException("Serial discovery stopped")
        if len(matches) != 1:
            if matches:
                raise serial.SerialException(
                    "Multiple room01 Control boards found; select a manual port"
                )
            raise serial.SerialException(
                "Node Control not detected; check firmware, USB and close Serial Monitor"
            )
        connection = matches[0]
        connection.timeout = 1
        matches.clear()  # transfer ownership to caller
        return connection
    finally:
        for connection in matches:
            _close(connection)
