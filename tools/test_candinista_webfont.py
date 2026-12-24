"""Web-font discovery, fixed-route delivery and quiet log regression tests."""
import contextlib
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import time
import unittest
from unittest.mock import patch
from urllib.error import HTTPError
from urllib.request import Request, urlopen

SERVER = Path(__file__).with_name('candinista-server.py')
spec = importlib.util.spec_from_file_location('candinista_server_test', SERVER)
server_module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(server_module)

# The HTTP test checks MIME type and exact opaque bytes, not glyph shapes.
FONT = b'wOF2' + b'\x00' * 8 + b'font-test-payload'
OLD = b'sensors:\n- register: OLD\n'
NEW = b'sensors:\n- register: NEW\n'


class FontDiscoveryTests(unittest.TestCase):
    def test_discovery_matches_only_dseg7_regular(self):
        with tempfile.TemporaryDirectory() as path:
            font = Path(path) / 'DSEG7Classic-Regular.woff2'
            font.write_bytes(FONT)
            with patch.object(server_module.subprocess, 'run') as run:
                run.return_value.stdout = f'DSEG7 Classic,DSEG7Classic\nRegular\n{font}\n'
                found = server_module.discover_web_font()
                self.assertEqual(found, (font, FONT, 'font/woff2'))
                run.return_value.stdout = f'DejaVu Sans\nRegular\n{font}\n'
                self.assertIsNone(server_module.discover_web_font())
                run.return_value.stdout = f'DSEG7Classic\nBold\n{font}\n'
                self.assertIsNone(server_module.discover_web_font())
                run.side_effect = FileNotFoundError('fc-match')
                self.assertIsNone(server_module.discover_web_font())

    def test_font_signatures_and_size_limit(self):
        with tempfile.TemporaryDirectory() as path:
            font = Path(path) / 'font'
            for magic, mime in server_module.FONT_MAGIC.items():
                content = magic + b'\x00' * 8
                font.write_bytes(content)
                self.assertEqual(server_module.read_web_font(font), (font, content, mime))
            font.write_bytes(b'not-a-font-file')
            with self.assertRaises(ValueError):
                server_module.read_web_font(font)
            font.write_bytes(FONT)
            with font.open('ab') as f:
                f.truncate(server_module.FONT_LIMIT + 1)
            with self.assertRaises(ValueError):
                server_module.read_web_font(font)


# Inject a tiny receive-only monitor in the HTTP server process. The real
# SocketCAN implementation is covered by test_candinista_live.py.
BOOTSTRAP = """
import sys, runpy
sys.path.insert(0, sys.argv[1])
import candinista_live
class FakeLive:
    def snapshot(self, token):
        if token != 'ok':
            raise RuntimeError('expired')
        return {'interface':'can0', 'frames':[], 'mux':[]}
candinista_live.LiveCAN = FakeLive
sys.argv = sys.argv[2:]
runpy.run_path(sys.argv[0], run_name='__main__')
"""


class WebFontHTTPTests(unittest.TestCase):
    @contextlib.contextmanager
    def running_server(self, quiet, font_available=True):
        with tempfile.TemporaryDirectory() as path:
            root = Path(path)
            config = root / 'config.yaml'
            config.write_bytes(OLD)
            font = root / 'DSEG7Classic-Regular.woff2'
            font.write_bytes(FONT)
            validator = root / 'validator'
            validator.write_text('#!/bin/sh\nexit 0\n')
            validator.chmod(0o700)
            with socket.socket() as sock:
                sock.bind(('127.0.0.1', 0))
                port = sock.getsockname()[1]
            base = f'http://127.0.0.1:{port}'
            command = [sys.executable, '-c', BOOTSTRAP, str(SERVER.parent), str(SERVER),
                       '--port', str(port), '--config', str(config), '--binary', str(validator)]
            env = dict(os.environ)
            if font_available:
                command.extend(['--dseg-font', str(font)])
            else:
                # Force absence of fc-match even on systems with DSEG installed.
                env['PATH'] = str(root)
            if quiet:
                command.append('--quiet')
            stdout, stderr = root / 'stdout', root / 'stderr'
            with stdout.open('wb') as out, stderr.open('wb') as err:
                proc = subprocess.Popen(command, stdout=out, stderr=err, env=env)
                def stop():
                    if proc.poll() is None:
                        proc.terminate()
                        try:
                            proc.wait(timeout=3)
                        except subprocess.TimeoutExpired:
                            proc.kill()
                            proc.wait()
                    return stdout.read_text(), stderr.read_text()
                try:
                    for _ in range(100):
                        if proc.poll() is not None:
                            self.fail('Test server exited during startup: ' + stderr.read_text())
                        try:
                            self.request(base, '/api/config')
                            break
                        except OSError:
                            time.sleep(.03)
                    else:
                        self.fail('Test server did not start')
                    yield base, config, stop
                finally:
                    stop()

    @staticmethod
    def request(base, path, method='GET', body=None, headers=None):
        req = Request(base + path, method=method,
                      headers=headers or {},
                      data=None if body is None else json.dumps(body).encode())
        try:
            with urlopen(req, timeout=5) as response:
                return response.status, response.headers, response.read()
        except HTTPError as exc:
            with exc:
                return exc.code, exc.headers, exc.read()

    def test_quiet_only_suppresses_successful_snapshot_requests(self):
        for quiet in (False, True):
            with self.subTest(quiet=quiet), self.running_server(quiet) as (base, config, stop):
                status, headers, content = self.request(base, server_module.FONT_PATH)
                self.assertEqual(status, 200)
                self.assertEqual(headers['Content-Type'], 'font/woff2')
                self.assertEqual(content, FONT)
                self.assertEqual(self.request(base, server_module.FONT_PATH, headers={'Host': 'evil.example'})[0], 403)
                self.assertEqual(self.request(base, '/assets/other-font')[0], 404)
                for _ in range(3):
                    self.assertEqual(self.request(base, '/api/live/snapshot/ok')[0], 200)
                self.assertEqual(self.request(base, '/api/live/snapshot/expired')[0], 409)
                status, _, body = self.request(base, '/api/config', 'PUT',
                    {'yaml':NEW.decode(), 'revision':hashlib.sha256(OLD).hexdigest()},
                    {'Content-Type':'application/json', 'Origin':base})
                self.assertEqual(status, 200)
                self.assertTrue(json.loads(body)['changed'])
                self.assertEqual(config.read_bytes(), NEW)
                out, err = stop()
                self.assertIn('Candinista server:', out)
                self.assertIn(f'(v{server_module.VERSION})', out)
                self.assertIn('DSEG7 web font:', out)
                self.assertEqual('Quiet mode:' in out, quiet)
                self.assertEqual(err.count('GET /api/live/snapshot/ok HTTP/1.1'), 0 if quiet else 3)
                self.assertIn('GET /api/live/snapshot/expired HTTP/1.1" 409', err)
                self.assertIn('PUT /api/config HTTP/1.1" 200', err)
                self.assertIn('GET /api/config HTTP/1.1" 200', err)
                self.assertIn('GET /assets/other-font HTTP/1.1" 404', err)

    def test_absent_font_is_reported_and_does_not_prevent_server_start(self):
        with self.running_server(True, font_available=False) as (base, config, stop):
            status, _, body = self.request(base, server_module.FONT_PATH)
            self.assertEqual(status, 404)
            self.assertIn('not installed', json.loads(body)['error'])
            self.assertEqual(self.request(base, '/api/config')[0], 200)
            self.assertIn('DSEG7 web font unavailable:', stop()[0])


if __name__ == '__main__':
    unittest.main()
