"""PC-only Node 2 simulator for integration before the Yolo UNO kits arrive.

Uses localhost HTTP and newline-delimited JSON over TCP. TCP is a *simulation*
of the firmware's USB Serial link; it is not ESP-NOW or an ESP32 emulator.

    python tools/mock_node_control.py --http-port 8080 --tcp-port 7777

With pyserial installed, a gateway using ``serial.serial_for_url`` can use
``socket://127.0.0.1:7777`` instead of a physical COM port.
"""
from __future__ import annotations

import argparse
import json
import select
import socketserver
import threading
import time
from http import HTTPStatus
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs


NODE_ID = "room01"
MAX_LINE = 255


class MockState:
    def __init__(self, temperature: float = 27.5, humidity: float = 61.0,
                 online: bool = True):
        self.lock = threading.RLock()
        self.temperature = temperature
        self.humidity = humidity
        self.online = online
        self.fan = False
        self.light = False
        self.sequence = 1
        self.started_at = time.monotonic()

    def snapshot(self):
        with self.lock:
            return {
                "node": NODE_ID,
                "temperature": self.temperature if self.online else None,
                "humidity": self.humidity if self.online else None,
                "sensor_ok": self.online,
                "simulated": True,
                "sequence": self.sequence,
                "fan": self.fan,
                "light": self.light,
                "rx_count": self.sequence if self.online else 0,
                "rx_rejected": 0,
            }

    def telemetry(self):
        return {"type": "telemetry", **self.snapshot()}

    def command(self, data):
        if not isinstance(data, dict):
            return self.ack(False, "invalid_json")
        if data.get("type") != "command" or data.get("target") != NODE_ID:
            return self.ack(False, "invalid_type_or_target")
        return self.set_outputs({k: data[k] for k in ("fan", "light") if k in data})

    def set_outputs(self, values):
        if not values or any(type(v) is not bool for v in values.values()):
            return self.ack(False, "invalid_control")
        with self.lock:
            if "fan" in values:
                self.fan = values["fan"]
            if "light" in values:
                self.light = values["light"]
        return self.ack(True)

    def ack(self, ok, error=None):
        with self.lock:
            result = {
                "type": "ack", "target": NODE_ID, "fan": self.fan,
                "light": self.light, "ok": ok,
            }
        if error:
            result["error"] = error
        return result


def _web_handler(state):
    class Handler(BaseHTTPRequestHandler):
        def log_message(self, fmt, *args):
            return  # Keep mock console clean

        def reply(self, code, payload):
            body = json.dumps(payload).encode("utf-8")
            self.send_response(code)
            self.send_header("Content-Type", "application/json; charset=utf-8")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def do_GET(self):
            if self.path == "/api/status":
                return self.reply(HTTPStatus.OK, state.snapshot())
            if self.path == "/":
                snap = state.snapshot()
                t = "--" if snap["temperature"] is None else str(snap["temperature"])
                h = "--" if snap["humidity"] is None else str(snap["humidity"])
                body = ("<!doctype html><meta charset='utf-8'><title>Mock Smart Room</title>"
                        "<h2>Smart Room (PC mock - NOT an ESP32)</h2>"
                        f"<p>Temperature: {t} °C | Humidity: {h} %</p>"
                        f"<p>Fan: {snap['fan']} | Light: {snap['light']}</p>"
                        "<form action='/api/control' method='post'>"
                        "<button name='fan' value='on'>Fan ON</button>"
                        "<button name='fan' value='off'>Fan OFF</button>"
                        "<button name='light' value='on'>Light ON</button>"
                        "<button name='light' value='off'>Light OFF</button></form>")
                body_bytes = body.encode("utf-8")
                self.send_response(HTTPStatus.OK)
                self.send_header("Content-Type", "text/html; charset=utf-8")
                self.send_header("Content-Length", str(len(body_bytes)))
                self.end_headers()
                return self.wfile.write(body_bytes)
            self.reply(HTTPStatus.NOT_FOUND, {"ok": False, "error": "not_found"})

        def do_POST(self):
            if self.path != "/api/control":
                return self.reply(HTTPStatus.NOT_FOUND, {"ok": False, "error": "not_found"})
            try:
                length = int(self.headers.get("Content-Length", "0"))
            except ValueError:
                length = 0
            if length <= 0 or length > 1024:
                return self.reply(HTTPStatus.BAD_REQUEST, {"ok": False, "error": "invalid_control"})
            raw = self.rfile.read(length)
            if "application/json" in self.headers.get("Content-Type", ""):
                try:
                    obj = json.loads(raw)
                except (ValueError, UnicodeDecodeError):
                    return self.reply(HTTPStatus.BAD_REQUEST, {"ok": False, "error": "invalid_json"})
                if not isinstance(obj, dict):
                    return self.reply(HTTPStatus.BAD_REQUEST, {"ok": False, "error": "invalid_json"})
                updates = {k: obj[k] for k in ("fan", "light") if k in obj}
            else:
                try:
                    query = parse_qs(raw.decode("utf-8"), keep_blank_values=True)
                except UnicodeDecodeError:
                    return self.reply(HTTPStatus.BAD_REQUEST, {"ok": False, "error": "invalid_control"})
                updates = {}
                for key in ("fan", "light"):
                    if key in query:
                        if query[key] not in (["on"], ["off"]):
                            return self.reply(HTTPStatus.BAD_REQUEST,
                                              {"ok": False, "error": "invalid_" + key})
                        updates[key] = query[key][0] == "on"
            ack = state.set_outputs(updates)
            if not ack["ok"]:
                return self.reply(HTTPStatus.BAD_REQUEST, {"ok": False, "error": ack["error"]})
            # Firmware returns redirect for forms; mock uses JSON for easy automation.
            self.reply(HTTPStatus.OK, {"ok": True, "fan": ack["fan"], "light": ack["light"]})

    return Handler


def _serial_handler(state, interval):
    class Handler(socketserver.BaseRequestHandler):
        def handle(self):
            pending = bytearray()
            discarding = False
            self.request.setblocking(True)
            next_tick = 0.0
            while True:
                now = time.monotonic()
                if now >= next_tick:
                    if not self.send_json(state.telemetry()):
                        return
                    next_tick = now + interval
                readable, _, _ = select.select([self.request], [], [], min(0.1, max(0, next_tick - now)))
                if not readable:
                    continue
                try:
                    chunk = self.request.recv(1024)
                except OSError:
                    return
                if not chunk:
                    return
                for byte in chunk:
                    if byte == 13:
                        continue
                    if byte == 10:
                        if discarding:
                            result = state.ack(False, "line_too_long")
                        elif pending:
                            try:
                                result = state.command(json.loads(pending))
                            except (ValueError, UnicodeDecodeError):
                                result = state.ack(False, "invalid_json")
                        else:
                            result = None
                        if result is not None and not self.send_json(result):
                            return
                        pending.clear()
                        discarding = False
                        continue
                    if discarding:
                        continue
                    if len(pending) >= MAX_LINE:
                        pending.clear()
                        discarding = True
                    else:
                        pending.append(byte)

        def send_json(self, payload):
            try:
                self.request.sendall((json.dumps(payload, separators=(",", ":")) + "\n").encode("utf-8"))
            except OSError:
                return False
            return True

    return Handler


class _TcpServer(socketserver.ThreadingMixIn, socketserver.TCPServer):
    allow_reuse_address = True
    daemon_threads = True


class MockService:
    def __init__(self, http_port=8080, tcp_port=7777, interval=1.0, host="127.0.0.1", online=True):
        self.state = MockState(online=online)
        self.http = ThreadingHTTPServer((host, http_port), _web_handler(self.state))
        self.tcp = _TcpServer((host, tcp_port), _serial_handler(self.state, interval))
        self.threads = []

    def start(self):
        for server in (self.http, self.tcp):
            thread = threading.Thread(target=server.serve_forever, daemon=True)
            thread.start()
            self.threads.append(thread)
        return self

    def close(self):
        for server in (self.http, self.tcp):
            server.shutdown()
            server.server_close()
        for thread in self.threads:
            thread.join(timeout=2)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--http-port", type=int, default=8080)
    parser.add_argument("--tcp-port", type=int, default=7777)
    parser.add_argument("--interval", type=float, default=1.0)
    parser.add_argument("--offline", action="store_true", help="Send null sensor values")
    args = parser.parse_args()
    if args.interval <= 0:
        parser.error("--interval must be positive")
    svc = MockService(args.http_port, args.tcp_port, args.interval,
                      online=not args.offline).start()
    print(f"PC mock started: http://127.0.0.1:{svc.http.server_address[1]}")
    print(f"JSON-lines TCP: 127.0.0.1:{svc.tcp.server_address[1]}")
    print("Do not present PC mock output as evidence of ESP-NOW or ESP32 hardware.")
    try:
        while True:
            time.sleep(1)
    except KeyboardInterrupt:
        print("Stopping PC mock")
    finally:
        svc.close()


if __name__ == "__main__":
    main()
