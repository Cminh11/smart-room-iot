import json
import pathlib
import socket
import sys
import unittest
import urllib.error
import urllib.parse
import urllib.request

ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from mock_node_control import MockService  # noqa: E402


class MockDeviceTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.mock = MockService(http_port=0, tcp_port=0, interval=0.25).start()
        cls.http = "http://127.0.0.1:%s" % cls.mock.http.server_address[1]
        cls.port = cls.mock.tcp.server_address[1]

    @classmethod
    def tearDownClass(cls):
        cls.mock.close()

    def setUp(self):
        self.mock.state.set_outputs({"fan": False, "light": False})

    def post(self, content, content_type="application/json"):
        if isinstance(content, dict):
            content = json.dumps(content).encode()
        req = urllib.request.Request(self.http + "/api/control", data=content,
                                     headers={"Content-Type": content_type})
        with urllib.request.urlopen(req, timeout=3) as r:
            return r.status, json.load(r)

    def connect(self):
        s = socket.create_connection(("127.0.0.1", self.port), timeout=3)
        s.settimeout(3)
        return s, s.makefile("rb")

    def wait_for_type(self, reader, kind):
        for _ in range(10):
            msg = json.loads(reader.readline())
            if msg.get("type") == kind:
                return msg
        self.fail("No %s received" % kind)

    def test_http_status(self):
        with urllib.request.urlopen(self.http + "/api/status") as resp:
            status = json.load(resp)
        self.assertEqual(status["node"], "room01")
        self.assertEqual(status["temperature"], 27.5)
        self.assertTrue(status["sensor_ok"])
        self.assertTrue(status["simulated"])

    def test_html_dashboard(self):
        with urllib.request.urlopen(self.http + "/") as resp:
            body = resp.read().decode()
        self.assertIn("PC mock", body)
        self.assertIn("Smart Room", body)

    def test_http_json_controls(self):
        status, response = self.post({"fan": True, "light": False})
        self.assertEqual(status, 200)
        self.assertTrue(response["fan"])
        self.assertFalse(response["light"])

    def test_http_form_controls(self):
        status, response = self.post(b"fan=on", "application/x-www-form-urlencoded")
        self.assertEqual(status, 200)
        self.assertTrue(response["fan"])

    def test_http_invalid_boolean(self):
        with self.assertRaises(urllib.error.HTTPError) as err:
            self.post({"fan": "on"})
        self.assertEqual(err.exception.code, 400)
        self.assertFalse(self.mock.state.snapshot()["fan"])

    def test_http_invalid_json(self):
        with self.assertRaises(urllib.error.HTTPError) as err:
            self.post(b"not json")
        self.assertEqual(err.exception.code, 400)

    def test_tcp_telemetry_and_command(self):
        sock, reader = self.connect()
        with sock, reader:
            telemetry = self.wait_for_type(reader, "telemetry")
            self.assertEqual(telemetry["node"], "room01")
            self.assertIn("temperature", telemetry)
            sock.sendall(b'{"type":"command","target":"room01","fan":true}\n')
            ack = self.wait_for_type(reader, "ack")
            self.assertTrue(ack["ok"])
            self.assertTrue(ack["fan"])

    def test_tcp_wrong_target_and_type(self):
        sock, reader = self.connect()
        with sock, reader:
            self.wait_for_type(reader, "telemetry")
            sock.sendall(b'{"type":"command","target":"wrong","fan":true}\n')
            ack = self.wait_for_type(reader, "ack")
            self.assertFalse(ack["ok"])
            self.assertEqual(ack["error"], "invalid_type_or_target")

    def test_tcp_no_control_or_bad_value(self):
        sock, reader = self.connect()
        with sock, reader:
            self.wait_for_type(reader, "telemetry")
            sock.sendall(b'{"type":"command","target":"room01"}\n')
            ack = self.wait_for_type(reader, "ack")
            self.assertEqual(ack["error"], "invalid_control")
            sock.sendall(b'{"type":"command","target":"room01","fan":1}\n')
            ack = self.wait_for_type(reader, "ack")
            self.assertEqual(ack["error"], "invalid_control")

    def test_tcp_oversized_input_rejected(self):
        sock, reader = self.connect()
        with sock, reader:
            self.wait_for_type(reader, "telemetry")
            sock.sendall(b"a" * 400 + b"\n")
            ack = self.wait_for_type(reader, "ack")
            self.assertEqual(ack["error"], "line_too_long")
            # After oversized input, next command must still be parsed.
            sock.sendall(b'{"type":"command","target":"room01","light":true}\n')
            ack = self.wait_for_type(reader, "ack")
            self.assertTrue(ack["ok"])
            self.assertTrue(ack["light"])

    def test_offline_snapshot(self):
        offline = MockService(http_port=0, tcp_port=0, online=False)
        try:
            snap = offline.state.telemetry()
            self.assertFalse(snap["sensor_ok"])
            self.assertIsNone(snap["temperature"])
            self.assertIsNone(snap["humidity"])
        finally:
            offline.http.server_close()
            offline.tcp.server_close()


if __name__ == "__main__":
    unittest.main()
