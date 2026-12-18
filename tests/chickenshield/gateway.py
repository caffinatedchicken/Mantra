# SPDX-License-Identifier: GPL-3.0-or-later
"""Packaged Windows Proxy Lock. Only the disposable TLS fixture is reachable through this test proxy."""
from contextlib import contextmanager
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import os
from pathlib import Path
import select
import socket
import subprocess
import sys
import threading
import winreg

from status_ui import (until, find, post, send, child, control_id, submenu, labels,
                       command, state, is_window, verify_blocked_web)
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from brainz_package import local_service

exe = Path(sys.argv[1]).resolve()
version = Path("releases/portable-version").read_text().strip()
key = r"Software\MANTRA\ChickenShield"
hostname = "mantra-nas.invalid"
tunnels, methods, direct = [], [], []


class MusicServer(BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path != "/test" or self.headers["Host"] != hostname + ":8443":
            return self.send_error(400)
        if self.command == "POST" and self.rfile.read(int(self.headers["Content-Length"])) != b"fixture=1":
            return self.send_error(400)
        methods.append(self.command)
        data = b"MANTRA:" + self.command.encode()
        self.send_response(200)
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    do_POST = do_GET


class Proxy(BaseHTTPRequestHandler):
    target = hostname + ":8443"

    def do_CONNECT(self):
        tunnels.append(self.path)
        if self.path != self.target or self.headers.get("Proxy-Authorization"):
            return self.send_error(403)
        with socket.create_connection(("127.0.0.1", 443), timeout=10) as tls:
            self.send_response_only(200, "Connection established")
            self.end_headers()
            peers = {self.connection: tls, tls: self.connection}
            while True:
                ready = select.select(list(peers), [], [], 10)[0]
                if not ready:
                    return
                for peer in ready:
                    data = peer.recv(16384)
                    if not data:
                        return
                    peers[peer].sendall(data)


def trap(connection, address, server):
    direct.append(address)


@contextmanager
def listener(port, handler):
    with ThreadingHTTPServer(("127.0.0.1", port), handler) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        try:
            yield
        finally:
            server.shutdown()


def toggle(enable):
    with subprocess.Popen([str(exe)]) as app:
        try:
            window = until(lambda: find(None, "MANTRA   /   Local listening preview " + version))
            button = until(lambda: child(window, None, "BUTTON", "Status"))
            post(window, 273, control_id(button), 0)
            popup = until(lambda: find("#32768", None))
            menu = submenu(until(lambda: send(popup, 0x1e1, 0, 0)), 0)
            rows = labels(menu)
            if enable:
                assert "Disabled" in rows[0], rows
                action = "Enable CLUCKIFY Proxy Lock (127.0.0.1:3687)…"
            else:
                assert rows[0] == "CLUCKIFY Proxy Lock: ON (127.0.0.1:3687)", rows
                assert state(menu, 0, 0x400) & 3  # Read-only status
                assert "Verify VPN in CLUCKIFY." in rows
                assert not any("OpenDNS" in row or "Adapter for" in row for row in rows)
                action = "Disable CLUCKIFY Proxy Lock…"
            pos = rows.index(action)
            assert not state(menu, pos, 0x400) & 0x0b, rows  # Enabled, unchecked
            cmd = command(menu, pos)
            post(window, 0x1f, 0, 0)
            until(lambda: not find("#32768", None))
            if not enable:
                verify_blocked_web(window, app.pid)
            post(window, 273, cmd, 0)
            dialog = until(lambda: find("#32770", "ChickenShield"))
            until(lambda: child(dialog, None, "Button", None))
            post(dialog, 273, 6, 0)  # IDYES
            until(lambda: not is_window(dialog))
            post(window, 16, 0, 0)
            assert app.wait(20) == 0
        finally:
            if app.poll() is None:
                app.kill()


def check():
    return subprocess.run([str(exe), "--verify-gateway"], timeout=35).returncode


if __name__ == "__main__":
    if os.environ.get("GITHUB_ACTIONS") != "true" or os.environ.get("RUNNER_ENVIRONMENT") != "github-hosted":
        raise RuntimeError("Requires a disposable GitHub-hosted desktop")

    with winreg.CreateKey(winreg.HKEY_CURRENT_USER, key) as handle:
        try:
            winreg.QueryValueEx(handle, "Adapter")
        except FileNotFoundError:
            pass
        else:
            raise AssertionError("Expected a fresh profile")
        try:
            toggle(True)
            assert winreg.QueryValueEx(handle, "Adapter") == ("CLUCKIFY-v1", winreg.REG_SZ)
            # Hosts points at our trap. A direct retry is visible even if TLS fails.
            with local_service([hostname], MusicServer), listener(8443, trap):
                with listener(3687, Proxy):
                    assert check() == 0
                    assert tunnels == [hostname + ":8443"] * 2, tunnels
                    assert methods == ["GET", "POST"], methods
                assert check() == 1, "Proxy loss must fail closed"
                assert not direct, "Unexpected direct connection"
            toggle(False)
            try:
                winreg.QueryValueEx(handle, "Adapter")
            except FileNotFoundError:
                pass
            else:
                raise AssertionError("Explicit unlock failed")
        finally:
            try:
                winreg.DeleteValue(handle, "Adapter")
            except FileNotFoundError:
                pass
    print("PASS Proxy Lock persistence, WebView blocking, hostname CONNECT, HTTPS GET/POST and proxy loss")
