import pathlib
import os
import shutil
import subprocess
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]


class RoomStateNativeTests(unittest.TestCase):
    @unittest.skipUnless(shutil.which("g++"), "g++ not installed (optional on Windows)")
    def test_native_firmware_logic(self):
        with tempfile.TemporaryDirectory() as tmp:
            exe = pathlib.Path(tmp) / ("room_state_test.exe" if os.name == "nt" else "room_state_test")
            subprocess.run(["g++", "-std=c++17", "-Wall", "-Wextra", "-Werror",
                            str(ROOT / "tools" / "test_room_state.cpp"), "-o", str(exe)],
                           check=True, capture_output=True, text=True)
            output = subprocess.run([str(exe)], check=True, capture_output=True,
                                    text=True).stdout
            self.assertIn("passed", output)


if __name__ == "__main__":
    unittest.main()
