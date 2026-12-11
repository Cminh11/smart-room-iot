"""PC Gateway (T08): Node 2 USB Serial JSON Lines <-> CoreIoT device HTTP API.

Node 2 -> CoreIoT : telemetry (temperature, humidity, sensor_ok, simulated) and
                    attributes (fan_state, light_state, node_online ...).
CoreIoT -> Node 2 : RPC setFan / setLight with params 0/1 (or true/false).

    python gateway/main.py --list-ports
    python gateway/main.py --port COM5
    python gateway/main.py --port socket://127.0.0.1:7777     # Dev1 PC mock

Only one program may open a physical COM port at a time: close PlatformIO
Monitor and tools/test_gateway_serial.py first.
"""

import argparse
import json
import logging
import os
import queue
import threading
import time
from getpass import getpass
from http.client import HTTPException
from math import isfinite
from urllib.error import HTTPError
from urllib.parse import quote
from urllib.request import HTTPRedirectHandler, Request, build_opener

try:
    import serial
    from serial.tools import list_ports
except ImportError:
    raise SystemExit("Missing pyserial: python -m pip install -r gateway/requirements.txt")

try:
    from dotenv import load_dotenv
    load_dotenv()
except ImportError:  # .env support is optional
    pass


NODE_ID = "room01"
DEFAULT_COREIOT_URL = "https://app.coreiot.io"
CLOUD_TIMEOUT = 3          # seconds, per HTTP request
RPC_WAIT_MS = 8000         # long-poll window for CoreIoT RPC
ACK_TIMEOUT = 3            # seconds to wait for Node 2 ACK
RECONNECT_DELAY = 3        # seconds between serial reconnect attempts
MAX_BUFFER = 4096          # drop garbage (e.g. boot logs) without newline
COMMANDS = {"setFan": "fan", "setLight": "light"}
logger = logging.getLogger("smart-room")


# --------------------------------------------------------------------------
# CoreIoT HTTP device API
# --------------------------------------------------------------------------
class NoRedirect(HTTPRedirectHandler):
    def redirect_request(self, *args, **kwargs):
        return None


class RequestFailed(RuntimeError):
    def __init__(self, message, status=None):
        super().__init__(message)
        self.status = status


class JsonApi:
    def __init__(self, origin, name, timeout):
        self.origin = origin
        self.name = name
        self.timeout = timeout
        self.opener = build_opener(NoRedirect())

    def request(self, path, payload=None, *, wait_for_rpc=False):
        label = f"{self.name} {path.split('?')[0]}"
        body = None if payload is None else json.dumps(payload, allow_nan=False).encode()
        request = Request(
            self.origin + path,
            data=body,
            headers={"Content-Type": "application/json", "Accept": "application/json"},
        )
        timeout = RPC_WAIT_MS / 1000 + self.timeout if wait_for_rpc else self.timeout
        try:
            with self.opener.open(request, timeout=timeout) as response:
                raw = response.read()
        except HTTPError as error:
            status = error.code
            error.close()
            if wait_for_rpc and status == 408:
                return None
            raise RequestFailed(f"{label}: HTTP {status}", status) from None
        except (OSError, HTTPException) as error:
            raise RequestFailed(f"{label}: {type(error).__name__}") from None

        if not raw.strip():
            return None
        try:
            result = json.loads(raw)
        except ValueError:
            raise RequestFailed(f"{label}: invalid JSON") from None
        if not isinstance(result, dict):
            raise RequestFailed(f"{label}: expected a JSON object")
        return result


# --------------------------------------------------------------------------
# Mapping between Node 2 messages and CoreIoT data
# --------------------------------------------------------------------------
def number_in(value, low, high):
    return type(value) in (int, float) and isfinite(value) and low <= value <= high


def states_from(message):
    """fan/light booleans -> CoreIoT attributes (0/1 to match the dashboard)."""
    fan, light = message.get("fan"), message.get("light")
    if type(fan) is not bool or type(light) is not bool:
        return None
    return {"fan_state": int(fan), "light_state": int(light)}


def map_telemetry(message):
    """Return (telemetry, attributes) or None for an invalid telemetry line.

    Never publishes null/0 as a measurement: temperature and humidity are only
    sent when the sensor is fresh and the values are plausible. `simulated`
    keeps mock data distinguishable from live data.
    """
    states = states_from(message)
    if states is None:
        return None
    readings = {}
    if message.get("sensor_ok") is True:
        if number_in(message.get("temperature"), -40, 125) and number_in(message.get("humidity"), 0, 100):
            readings = {
                "temperature": round(message["temperature"], 2),
                "humidity": round(message["humidity"], 2),
            }
    sensor_ok = bool(readings)
    simulated = message.get("simulated") is True
    telemetry = {"sensor_ok": sensor_ok, "simulated": simulated, **readings}
    attributes = {**states, "sensor_ok": sensor_ok, "simulated": simulated, "node_online": True}
    return telemetry, attributes


# --------------------------------------------------------------------------
# USB Serial link to Node 2
# --------------------------------------------------------------------------
class NodeError(RuntimeError):
    pass


class NodeLink:
    def __init__(self, url, baud, stop, on_telemetry, on_ack, on_connection):
        self.url = url
        self.baud = baud
        self.stop = stop
        self.on_telemetry = on_telemetry
        self.on_ack = on_ack
        self.on_connection = on_connection
        self.serial = None
        self.write_lock = threading.Lock()
        self.command_lock = threading.Lock()   # one outstanding command at a time
        self.acks = queue.Queue(maxsize=16)

    # ---- reader thread -------------------------------------------------
    def run(self):
        while not self.stop.is_set():
            try:
                self._open()
                self._read_loop()
            except (serial.SerialException, OSError) as error:
                logger.warning("Serial link lost: %s", error)
            finally:
                self._close()
            self.stop.wait(RECONNECT_DELAY)

    def _open(self):
        port = serial.serial_for_url(self.url, baudrate=self.baud, timeout=1)
        if not self.url.startswith("socket://"):
            self.stop.wait(2)  # ESP32 native USB may reset when the port opens
            port.reset_input_buffer()
        with self.write_lock:
            self.serial = port
        logger.info("Serial connected: %s", self.url)
        self.on_connection(True)

    def _close(self):
        with self.write_lock:
            port, self.serial = self.serial, None
        if port is not None:
            try:
                port.close()
            except (serial.SerialException, OSError):
                pass
            logger.warning("Serial disconnected")
            self.on_connection(False)

    def _read_loop(self):
        buffer = bytearray()
        while not self.stop.is_set():
            chunk = self.serial.read(self.serial.in_waiting or 1)
            if not chunk:
                continue
            buffer.extend(chunk)
            while b"\n" in buffer:
                line, _, rest = bytes(buffer).partition(b"\n")
                buffer = bytearray(rest)
                self._handle_line(line)
            if len(buffer) > MAX_BUFFER:
                buffer.clear()

    def _handle_line(self, raw):
        text = raw.decode("utf-8", errors="replace").strip()
        if not text.startswith("{"):
            return  # boot log or empty line
        try:
            message = json.loads(text)
        except ValueError:
            logger.debug("Ignored non-JSON line: %.60s", text)
            return
        if not isinstance(message, dict) or message.get("target", message.get("node")) != NODE_ID:
            return
        kind = message.get("type")
        if kind == "telemetry":
            self.on_telemetry(message)
        elif kind == "ack":
            try:
                self.acks.put_nowait(message)
            except queue.Full:
                try:
                    self.acks.get_nowait()
                except queue.Empty:
                    pass
                self.acks.put_nowait(message)
            self.on_ack(message)

    # ---- command path (called from the RPC thread) ---------------------
    def send_command(self, controls):
        """Send {"fan": bool} and/or {"light": bool}; return the matching ACK."""
        line = json.dumps({"type": "command", "target": NODE_ID, **controls}, separators=(",", ":")) + "\n"
        with self.command_lock:
            while not self.acks.empty():
                self.acks.get_nowait()
            with self.write_lock:
                port = self.serial
                if port is None:
                    raise NodeError("node_disconnected")
                try:
                    port.write(line.encode())
                    port.flush()
                except (serial.SerialException, OSError):
                    raise NodeError("node_write_failed") from None
            deadline = time.monotonic() + ACK_TIMEOUT
            while True:
                remaining = deadline - time.monotonic()
                try:
                    ack = self.acks.get(timeout=max(remaining, 0.01))
                except queue.Empty:
                    raise NodeError("ack_timeout") from None
                if ack.get("ok") is False:
                    return ack
                if all(ack.get(key) is value for key, value in controls.items()):
                    return ack
                # Otherwise it is an unsolicited ACK (local web UI): keep waiting.
                if remaining <= 0:
                    raise NodeError("ack_timeout")


# --------------------------------------------------------------------------
# Gateway
# --------------------------------------------------------------------------
class Gateway:
    def __init__(self, cloud, serial_url, baud):
        self.cloud = cloud
        self.stop = threading.Event()
        self.fatal = None
        self.outbox = queue.Queue(maxsize=100)
        self.node = NodeLink(serial_url, baud, self.stop,
                             self.on_telemetry, self.on_ack, self.on_connection)

    def enqueue(self, telemetry, attributes):
        item = (telemetry, attributes)
        try:
            self.outbox.put_nowait(item)
        except queue.Full:
            try:
                self.outbox.get_nowait()  # drop the oldest, keep the freshest
            except queue.Empty:
                pass
            self.outbox.put_nowait(item)

    # callbacks from the serial thread: never block on the network here
    def on_telemetry(self, message):
        mapped = map_telemetry(message)
        if mapped is None:
            logger.warning("Ignored telemetry without boolean fan/light")
            return
        self.enqueue(*mapped)

    def on_ack(self, message):
        if message.get("ok") is not True:
            logger.warning("Node 2 rejected a command: %s", message.get("error"))
            return
        states = states_from(message)
        if states:
            self.enqueue(None, states)

    def on_connection(self, up):
        self.enqueue(None, {"node_online": up})

    def publish_loop(self):
        while not self.stop.is_set():
            try:
                telemetry, attributes = self.outbox.get(timeout=0.5)
            except queue.Empty:
                continue
            try:
                if attributes:
                    self.cloud.request("/attributes", attributes)
                if telemetry:
                    self.cloud.request("/telemetry", telemetry)
                logger.info("Published telemetry=%s attributes=%s", telemetry, attributes)
            except RequestFailed as error:
                if error.status in (401, 403):
                    self.fatal = "CoreIoT rejected the device access token."
                    self.stop.set()
                logger.warning("CoreIoT publish failed: %s", error)

    def apply_rpc(self, rpc):
        method, value = rpc.get("method"), rpc.get("params")
        device = COMMANDS.get(method) if isinstance(method, str) else None
        if device is None or type(value) not in (bool, int) or value not in (0, 1):
            return {"ok": False, "error": "invalid_command"}
        try:
            ack = self.node.send_command({device: bool(value)})
        except NodeError as error:
            logger.warning("RPC %s failed: %s", method, error)
            return {"ok": False, "error": str(error)}
        states = states_from(ack)
        if ack.get("ok") is not True or states is None:
            return {"ok": False, "error": ack.get("error", "node_rejected")}
        return {"ok": True, **states}  # attributes are synced by on_ack

    def receive_rpc(self):
        rpc = self.cloud.request(f"/rpc?timeout={RPC_WAIT_MS}", wait_for_rpc=True)
        if rpc is None:
            return
        request_id = rpc.get("id")
        if type(request_id) is not int:
            logger.warning("CoreIoT RPC did not include an integer request ID")
            return
        result = self.apply_rpc(rpc)
        self.cloud.request(f"/rpc/{request_id}", result)
        logger.info("RPC #%s %s(%s) -> %s", request_id, rpc.get("method"), rpc.get("params"), result)

    def run(self):
        for target in (self.node.run, self.publish_loop):
            threading.Thread(target=target, daemon=True).start()
        try:
            while not self.stop.is_set():
                try:
                    self.receive_rpc()
                except RequestFailed as error:
                    if error.status in (401, 403):
                        self.fatal = "CoreIoT rejected the device access token."
                        break
                    logger.warning("RPC transport: %s", error)
                    self.stop.wait(2)
        finally:
            self.stop.set()
        if self.fatal:
            raise SystemExit(self.fatal)


# --------------------------------------------------------------------------
def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--port", default=os.getenv("SERIAL_PORT"),
                        help="Node 2 COM port (COM5, /dev/ttyACM0) or socket://127.0.0.1:7777 for the PC mock")
    parser.add_argument("--baud", type=int, default=int(os.getenv("SERIAL_BAUD", "115200")))
    parser.add_argument("--coreiot-url", default=os.getenv("COREIOT_URL", DEFAULT_COREIOT_URL))
    parser.add_argument("--list-ports", action="store_true", help="List serial ports and exit")
    args = parser.parse_args()

    if args.list_ports:
        for port in list_ports.comports():
            print(f"{port.device}\t{port.description}")
        return
    if not args.port:
        parser.error("--port is required (or set SERIAL_PORT); use --list-ports to find it")

    token = os.getenv("COREIOT_DEVICE_TOKEN", "").strip()
    if not token or token == "replace-me":
        token = getpass("CoreIoT smart-room-gateway access token: ").strip()
    if not token:
        raise SystemExit("A device access token is required.")

    logging.basicConfig(level=logging.INFO, format="%(asctime)s %(levelname)s %(message)s")
    cloud = JsonApi(f"{args.coreiot_url.rstrip('/')}/api/v1/{quote(token, safe='')}", "CoreIoT", CLOUD_TIMEOUT)
    gateway = Gateway(cloud, args.port, args.baud)
    logger.info("PC Gateway started on %s. Press Ctrl+C to stop.", args.port)
    try:
        gateway.run()
    except KeyboardInterrupt:
        logger.info("PC Gateway stopped.")


if __name__ == "__main__":
    main()
