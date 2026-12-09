"""End-to-end test: Gateway <-> Dev1 PC mock (TCP) and a fake CoreIoT server.

Run from the repo root (needs tools/mock_node_control.py from dev1):
    python gateway/test_gateway_e2e.py
This proves the Gateway logic only; it is NOT hardware or CoreIoT evidence.
"""
import json
import os
import subprocess
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from mock_node_control import MockService  # noqa: E402

TOKEN = "TESTTOKEN"


class FakeCloud:
    def __init__(self):
        self.telemetry, self.attributes, self.replies, self.rpcs = [], [], {}, []
        self.lock = threading.Lock()
        cloud = self

        class Handler(BaseHTTPRequestHandler):
            def log_message(self, *a):
                pass

            def _send(self, code, body=b""):
                self.send_response(code)
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)

            def do_GET(self):
                if f"/api/v1/{TOKEN}/rpc" not in self.path:
                    return self._send(401)
                with cloud.lock:
                    rpc = cloud.rpcs.pop(0) if cloud.rpcs else None
                if rpc:
                    return self._send(200, json.dumps(rpc).encode())
                time.sleep(0.5)
                self._send(408)

            def do_POST(self):
                body = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
                if not self.path.startswith(f"/api/v1/{TOKEN}/"):
                    return self._send(401)
                kind = self.path.split("/", 4)[4]
                with cloud.lock:
                    if kind == "telemetry":
                        cloud.telemetry.append(body)
                    elif kind == "attributes":
                        cloud.attributes.append(body)
                    elif kind.startswith("rpc/"):
                        cloud.replies[int(kind[4:])] = body
                self._send(200)

        self.server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        threading.Thread(target=self.server.serve_forever, daemon=True).start()
        self.url = f"http://127.0.0.1:{self.server.server_address[1]}"


def wait_for(cond, timeout=10, what=""):
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        if cond():
            return
        time.sleep(0.1)
    raise AssertionError(f"timeout waiting for {what}")


def track_connections(mock):
    """Remember accepted sockets so a test can really cut the 'cable'."""
    conns, original = [], mock.tcp.get_request

    def get_request():
        sock, addr = original()
        conns.append(sock)
        return sock, addr

    mock.tcp.get_request = get_request
    return conns


def cut_cable(mock, conns):
    import socket
    mock.close()
    for sock in conns:
        try:
            sock.shutdown(socket.SHUT_RDWR)
            sock.close()
        except OSError:
            pass


def start_gateway(cloud, tcp_port):
    env = dict(os.environ, COREIOT_DEVICE_TOKEN=TOKEN)
    return subprocess.Popen(
        [sys.executable, str(ROOT / "gateway" / "main.py"),
         "--port", f"socket://127.0.0.1:{tcp_port}", "--coreiot-url", cloud.url],
        env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)


def main():
    cloud = FakeCloud()
    mock = MockService(http_port=0, tcp_port=17777, interval=0.5).start()
    conns = track_connections(mock)
    gw = start_gateway(cloud, 17777)
    try:
        # 1. live telemetry reaches CoreIoT; simulated flag is kept
        wait_for(lambda: any("temperature" in t for t in cloud.telemetry), what="telemetry")
        t = next(t for t in cloud.telemetry if "temperature" in t)
        assert t["sensor_ok"] is True and t["simulated"] is True and t["temperature"] == 27.5, t
        assert "light" not in t and "fan" not in t, t
        wait_for(lambda: any(a.get("fan_state") == 0 for a in cloud.attributes), what="attributes")
        print("PASS 1: telemetry + attributes (simulated flag kept)")

        # 2. RPC setFan(1) with an int, then setLight(true) with a bool
        cloud.rpcs.append({"id": 1, "method": "setFan", "params": 1})
        wait_for(lambda: 1 in cloud.replies, what="rpc 1 reply")
        assert cloud.replies[1] == {"ok": True, "fan_state": 1, "light_state": 0}, cloud.replies[1]
        assert mock.state.fan is True
        cloud.rpcs.append({"id": 2, "method": "setLight", "params": True})
        wait_for(lambda: 2 in cloud.replies, what="rpc 2 reply")
        assert cloud.replies[2]["ok"] and mock.state.light is True
        wait_for(lambda: any(a.get("fan_state") == 1 and a.get("light_state") == 1 for a in cloud.attributes),
                 what="attribute sync")
        print("PASS 2: setFan/setLight reach Node 2, ACK returned, attributes synced")

        # 3. invalid commands are rejected without touching the node
        for rid, rpc in ((3, {"method": "setFan", "params": 5}), (4, {"method": "reboot", "params": 1}),
                         (5, {"method": "setFan", "params": "on"})):
            cloud.rpcs.append({"id": rid, **rpc})
            wait_for(lambda rid=rid: rid in cloud.replies, what=f"rpc {rid}")
            assert cloud.replies[rid] == {"ok": False, "error": "invalid_command"}, cloud.replies[rid]
        assert mock.state.fan is True
        print("PASS 3: invalid RPC rejected")

        # 4. local-UI change (unsolicited state change) is synced to CoreIoT
        before = len(cloud.attributes)
        mock.state.set_outputs({"fan": False})
        mock.state.fan = False
        wait_for(lambda: any(a.get("fan_state") == 0 for a in cloud.attributes[before:]), what="state resync")
        print("PASS 4: state change on node appears in CoreIoT attributes")

        # 5. sensor offline: no null/zero measurements, sensor_ok False
        mock.state.online = False
        n = len(cloud.telemetry)
        wait_for(lambda: any(t["sensor_ok"] is False for t in cloud.telemetry[n:]), what="offline telemetry")
        off = next(t for t in cloud.telemetry[n:] if t["sensor_ok"] is False)
        assert "temperature" not in off and "humidity" not in off, off
        cloud.rpcs.append({"id": 6, "method": "setFan", "params": 1})
        wait_for(lambda: 6 in cloud.replies, what="rpc while sensor offline")
        assert cloud.replies[6]["ok"] is True
        print("PASS 5: sensor offline -> no fake measurements, commands still work")

        # 6. serial link drops, gateway reports node_online=false and recovers
        cut_cable(mock, conns)
        wait_for(lambda: any(a.get("node_online") is False for a in cloud.attributes), what="node_online false")
        cloud.rpcs.append({"id": 7, "method": "setFan", "params": 0})
        wait_for(lambda: 7 in cloud.replies, what="rpc while disconnected")
        assert cloud.replies[7] == {"ok": False, "error": "node_disconnected"}, cloud.replies[7]
        mock = MockService(http_port=0, tcp_port=17777, interval=0.5).start()
        n = len(cloud.telemetry)
        wait_for(lambda: any("temperature" in t for t in cloud.telemetry[n:]), timeout=15, what="reconnect")
        print("PASS 6: disconnect reported, RPC fails cleanly, auto-reconnect works")
    finally:
        gw.terminate()
        out = gw.communicate(timeout=5)[0]
        mock.close()
        if os.getenv("SHOW_LOG"):
            print(out)
    print("ALL PASS")


if __name__ == "__main__":
    main()
