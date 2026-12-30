"""Use a loopback-only lobby and synthetic account data, with no external login."""
from http.server import BaseHTTPRequestHandler, HTTPServer
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import threading
import time


class Lobby(BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_POST(self):
        self.rfile.read(int(self.headers["Content-Length"]))
        self.server.paths.append(self.path)
        if self.server.wait_for_retry and len(self.server.paths) == 1:
            # Release the slow response only after the UI call has returned.
            (self.server.folder / "waiting").touch()
            until = time.monotonic() + 4
            while not (self.server.folder / "resumed").exists() and time.monotonic() < until:
                time.sleep(0.01)
        code, data = self.server.replies.pop(0) if self.server.replies else (400, {})
        body = json.dumps(data).encode()
        self.send_response(code)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)


def run(server, folder, scenario, exchanges):
    server.paths = []
    server.wait_for_retry = scenario == "inflight"
    server.folder = Path(folder)
    server.replies = [(code, data) for _, code, data in exchanges]
    subprocess.run([Path(sys.argv[1]).resolve(), str(server.server_port), scenario],
                   cwd=folder, check=True, timeout=12)
    expected = [path for path, _, _ in exchanges]
    if server.paths != expected:
        raise AssertionError((scenario, expected, server.paths))


start, poll = "/auth/discord/start", "/auth/discord/poll"
link = (start, 200, {"url": "https://example.invalid/approve", "code": "test"})
with HTTPServer(("127.0.0.1", 0), Lobby) as lobby, tempfile.TemporaryDirectory() as work:
    thread = threading.Thread(target=lobby.serve_forever, daemon=True)
    thread.start()
    try:
        run(lobby, work, "link", [(start, 200, {})])
        run(lobby, work, "session", [link, (poll, 200, {"handle": "Tester"})])
        run(lobby, work, "does not offer", [(start, 503, {})])
        run(lobby, work, "inflight", [
            link, link, (poll, 200, {"session": "fixture-session", "handle": "Tester"})])
        run(lobby, work, "retry", [
            (start, 502, {}), link, (poll, 202, {}),
            (poll, 200, {"session": "fixture-session", "handle": "Tester",
                         "player_id": "test-id", "netplay_secret": "fixture-only"})])
        resume = [("/auth/challenge", 200, {"nonce": "fixture-nonce"}),
                  ("/auth/session", 200, {"session": "restored", "handle": "Tester"})]
        run(lobby, work, "resume", resume)
        run(lobby, work, "legacy", resume)
        if Path(work, "fixture.key").read_bytes() != Path(work, "netplay_secret").read_bytes():
            raise AssertionError("Saved sign-in was not migrated intact")
    finally:
        lobby.shutdown()
        thread.join()
