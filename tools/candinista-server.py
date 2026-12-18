#!/usr/bin/env python3
"""Loopback-only Candinista configuration service; use an SSH tunnel."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
from datetime import datetime, timezone
from http.server import BaseHTTPRequestHandler, HTTPServer
from urllib.parse import urlsplit, unquote
import re
import stat
from candinista_live import LiveCAN

ROOT = Path(__file__).resolve().parent.parent
LIMIT = 2 * 1024 * 1024

def revision(content):
    return hashlib.sha256(content).hexdigest()

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--port', type=int, default=8080)
    p.add_argument('--config', type=Path, default=ROOT / 'config.yaml')
    p.add_argument('--binary', type=Path, default=ROOT / 'build/candinista')
    args = p.parse_args()
    config, binary = args.config.resolve(), args.binary.resolve()
    host = f'localhost:{args.port}'
    live = LiveCAN()
    def recordings():
        result = {}
        for folder, kind in ((ROOT, 'dump'), (ROOT / 'datalogs', 'log')):
            if folder.is_symlink() or not folder.is_dir(): continue
            for f in folder.iterdir():
                if kind == 'dump' and f.suffix.lower() not in ('.out', '.dump', '.candump', '.txt'): continue
                if kind == 'log' and not re.fullmatch(r'Candata\.\d+\.\d+\.csv', f.name): continue
                if f.is_symlink() or not f.is_file(): continue
                st = f.stat()
                result[kind + '/' + f.name] = (f, {'id':kind+'/'+f.name, 'name':f.name, 'kind':kind, 'size':st.st_size, 'modified':datetime.fromtimestamp(st.st_mtime, timezone.utc).isoformat()})
        return result
    class Handler(BaseHTTPRequestHandler):
        def reply(self, status, body, kind='application/json'):
            if isinstance(body, dict): body = json.dumps(body).encode()
            self.send_response(status)
            self.send_header('Content-Type', kind)
            self.send_header('Content-Length', str(len(body)))
            self.send_header('Cache-Control', 'no-store')
            self.send_header('X-Content-Type-Options', 'nosniff')
            self.end_headers()
            self.wfile.write(body)
        def allowed(self, write=False):
            if self.headers.get('Host') not in (host, f'127.0.0.1:{args.port}'):
                self.reply(403, {'error':'Invalid Host'}); return False
            if write and self.headers.get('Origin') not in (f'http://{host}', f'http://127.0.0.1:{args.port}'):
                self.reply(403, {'error':'Invalid Origin'}); return False
            return True
        def do_GET(self):
            if not self.allowed(): return
            path = urlsplit(self.path).path
            try:
                if path == '/api/config':
                    b = config.read_bytes(); self.reply(200, {'yaml':b.decode(), 'revision':revision(b), 'path':str(config)})
                elif path.startswith('/api/live/snapshot/'):
                    try:
                        self.reply(200, live.snapshot(path.rsplit('/', 1)[-1]))
                    except RuntimeError as e:
                        self.reply(409, {'error': str(e)})
                elif path == '/api/recordings':
                    self.reply(200, {'files':[v[1] for v in recordings().values()]})
                elif path.startswith('/api/recordings/'):
                    entry = recordings().get(unquote(path[len('/api/recordings/'):]))
                    if entry is None: self.reply(404, {'error':'Recording not found'}); return
                    with os.fdopen(os.open(entry[0], os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK), 'rb') as f:
                        st = os.fstat(f.fileno())
                        if not stat.S_ISREG(st.st_mode) or st.st_size > 64*1024*1024:
                            self.reply(413, {'error':'Recording too large or not a regular file'}); return
                        b = f.read(st.st_size)
                    self.reply(200, b, 'text/plain; charset=utf-8')
                elif path in ('/', '/analyzer'):
                    f = ROOT / ('tools/candinista-configurator.html' if path == '/' else 'analyzer/candinista-analyzer.html')
                    self.reply(200, f.read_bytes(), 'text/html; charset=utf-8')
                else: self.reply(404, {'error':'Not found'})
            except (OSError, UnicodeError) as e: self.reply(500, {'error':str(e)})
        def do_POST(self):
            if self.path in ('/api/live/start', '/api/live/stop'):
                self.live_command()
            else:
                self.change(False)
        def live_command(self):
            if not self.allowed(True): return
            if self.headers.get_content_type() != 'application/json':
                self.reply(415, {'error': 'Expected JSON'}); return
            try:
                n = int(self.headers.get('Content-Length', '0'))
                if not 0 < n <= 65536:
                    self.reply(413, {'error': 'Invalid request size'}); return
                payload = json.loads(self.rfile.read(n))
                if not isinstance(payload, dict):
                    raise ValueError('Expected JSON object')
                if self.path == '/api/live/start':
                    result = live.start(payload.get('interface', 'can0'), payload.get('mux', []))
                else:
                    result = live.stop(payload.get('token'))
                self.reply(200, result)
            except (ValueError, TypeError) as e: self.reply(400, {'error': str(e)})
            except RuntimeError as e: self.reply(409, {'error': str(e)})
            except (OSError, AttributeError) as e: self.reply(503, {'error': str(e)})
        def do_PUT(self): self.change(True)
        def change(self, save):
            if not self.allowed(True): return
            if self.path != ('/api/config' if save else '/api/config/validate'):
                self.reply(404, {'error':'Not found'}); return
            if self.headers.get_content_type() != 'application/json':
                self.reply(415, {'error':'Expected JSON'}); return
            tmp = None
            try:
                n = int(self.headers.get('Content-Length', '0'))
                if not 0 < n <= LIMIT: self.reply(413, {'error':'Invalid request size'}); return
                payload = json.loads(self.rfile.read(n))
                b = payload['yaml'].encode('utf-8')
                current = config.read_bytes()
                if save and payload.get('revision') != revision(current):
                    self.reply(409, {'error':'Configuration changed on Pi; reload before saving'}); return
                with tempfile.NamedTemporaryFile(dir=config.parent, prefix='.candinista-', delete=False) as f:
                    tmp = Path(f.name); f.write(b); f.flush(); os.fsync(f.fileno())
                env = dict(os.environ, CANDINISTA_WORKING_DIRECTORY=str(config.parent))
                env['config.yaml'] = tmp.name
                result = subprocess.run([str(binary), '-p'], cwd=ROOT, env=env, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, timeout=15)
                if result.returncode:
                    self.reply(422, {'error':'Native validation failed', 'details':result.stderr.decode(errors='replace')[-12000:]}); return
                if not save: self.reply(200, {'valid':True}); return
                if config.read_bytes() != current:
                    self.reply(409, {'error':'Configuration changed during validation'}); return
                backup = config.with_name(config.name + '.' + datetime.now(timezone.utc).strftime('%Y%m%dT%H%M%S%fZ') + '.bak')
                shutil.copy2(config, backup)
                shutil.copymode(config, tmp)
                os.replace(tmp, config); tmp = None
                self.reply(200, {'valid':True, 'revision':revision(b), 'backup':backup.name, 'restart_required':True})
            except (ValueError, KeyError, TypeError, AttributeError) as e: self.reply(400, {'error':str(e)})
            except (OSError, subprocess.TimeoutExpired) as e: self.reply(500, {'error':str(e)})
            finally:
                if tmp is not None: tmp.unlink(missing_ok=True)
    server = HTTPServer(('127.0.0.1', args.port), Handler)
    print(f'Candinista server: http://{host} — {config}', flush=True)
    server.serve_forever()

if __name__ == '__main__': main()
