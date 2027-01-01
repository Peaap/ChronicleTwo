"""Integration smoke test with a local stand-in for the vision model."""
import argparse
import base64
from http.server import BaseHTTPRequestHandler, HTTPServer
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import threading
import unittest


class Controller(BaseHTTPRequestHandler):
    def do_POST(self):
        body = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
        url = body["messages"][-1]["content"][-1]["image_url"]["url"]
        self.server.images.append(base64.b64decode(url.split(",")[1])[:8])
        self.send_response(200)
        self.end_headers()
        self.wfile.write(json.dumps({"choices": [{"message": {"content": "menu | cross 128 128 128 128"}}]}).encode())


@unittest.skipUnless(__name__ == "__main__", "run directly with the native executable and --data")
class NativePlaytest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.options = ["--run-dir", self.root, "--data", args.data.resolve()]

    def invoke(self, command, expected=0):
        result = subprocess.run(command, cwd=args.exe.resolve().parent, capture_output=True, timeout=120)
        self.assertEqual(result.returncode, expected, result.stderr[-2000:])

    def test_reject_debug(self):
        script = self.root / "debug.input"
        script.write_text("0 key:grave\n")
        for flags in (["--timescale=nan"], ["--jump", "dungeon:0:1"], ["--invincible"], ["--input", script]):
            self.invoke([args.exe.resolve(), *self.options, "--ai-playtest", "--frames", "1", *flags], 2)

    def test_vision(self):
        with HTTPServer(("127.0.0.1", 0), Controller) as server:
            server.images = []
            thread = threading.Thread(target=server.serve_forever, daemon=True)
            thread.start()
            try:
                self.invoke([sys.executable, Path(__file__).with_name("ai_playtest.py").resolve(),
                             args.exe.resolve(), *self.options, "--frames", "100", "--model", "mock",
                             "--port", str(server.server_port)])
            finally:
                server.shutdown()
                thread.join()
            self.assertEqual(server.images, [b"\x89PNG\r\n\x1a\n"] * 3)
        report, = self.root.glob("playtests/*/run.json")
        self.assertEqual(json.loads(report.read_text())["status"], "completed")
        self.assertIn("90\tmenu\t", report.with_name("vision.tsv").read_text())
        self.assertIn("90 cross", report.with_name("actions.input").read_text())
        self.assertFalse(list(self.root.glob("playtests/*/*.dc2repro")))

    def test_capture_error(self):
        self.invoke([args.exe.resolve(), *self.options, "--ai-playtest", "--no-present",
                     "--frames", "91", "--screenshot", self.root], 7)
        report, = self.root.glob("playtests/*/run.json")
        result = json.loads(report.read_text())
        self.assertTrue(result["capture_requested"])
        self.assertEqual(result["status"], "capture_error")
        self.assertFalse(list(self.root.glob("playtests/*/*.dc2repro")))

    def test_assert_replay(self):
        self.invoke([args.exe.resolve(), *self.options, "--ai-playtest", "--no-present",
                     "--timescale=4.0", "--frames", "120", "--crash-test", "assert"], 4)
        incident, = self.root.glob("playtests/*/*.dc2repro")
        self.assertFalse(json.loads(incident.read_text())["verified"])
        self.invoke([sys.executable, Path(__file__).with_name("ai_playtest.py").resolve(),
                     args.exe.resolve(), *self.options, "--replay", incident])
        self.assertEqual(len(list(self.root.glob("playtests/*/*.dc2repro"))), 2)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exe", type=Path)
    parser.add_argument("--data", required=True, type=Path)
    args = parser.parse_args()
    unittest.main(argv=[sys.argv[0]])
