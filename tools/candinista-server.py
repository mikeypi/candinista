#!/usr/bin/env python3
"""Loopback-only Candinista configuration service; use an SSH tunnel."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import difflib
import subprocess
import tempfile
from datetime import datetime, timezone
from http.server import BaseHTTPRequestHandler, HTTPServer
from urllib.parse import urlsplit, unquote, parse_qs
import re
import secrets
import stat
from candinista_live import LiveCAN
from candinista_version import VERSION

ROOT = Path(__file__).resolve().parent.parent
LIMIT = 2 * 1024 * 1024
MAX_BACKUPS = 200
MAX_DIFF_LINES = 4000
MAX_DIFF_CHARS = 256 * 1024
DUMP_LIMIT = 64 * 1024 * 1024
BROWSE_LIMIT = 2000
CONFIG_SUFFIXES = {'.yaml', '.yml'}
DUMP_SUFFIXES = {'.out', '.dump', '.candump', '.txt', '.log'}

FONT_PATH = '/assets/dseg7-classic'
FONT_LIMIT = 2 * 1024 * 1024
FONT_MAGIC = {
    b'\x00\x01\x00\x00': 'font/ttf',
    b'OTTO': 'font/otf',
    b'wOFF': 'font/woff',
    b'wOF2': 'font/woff2',
}


def read_web_font(path):
    """Read one operator-selected or fontconfig-discovered local font."""
    path = Path(path).expanduser().resolve(strict=True)
    with os.fdopen(os.open(path, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK), 'rb') as f:
        st = os.fstat(f.fileno())
        if not stat.S_ISREG(st.st_mode) or not 12 <= st.st_size <= FONT_LIMIT:
            raise ValueError('Expected a regular TTF, OTF, WOFF or WOFF2 file up to 2 MiB')
        content = f.read(FONT_LIMIT + 1)
    if len(content) > FONT_LIMIT or content[:4] not in FONT_MAGIC:
        raise ValueError('Unsupported font file; expected TTF, OTF, WOFF or WOFF2')
    return path, content, FONT_MAGIC[content[:4]]


def discover_web_font():
    """Never serve fontconfig's generic fallback as DSEG7."""
    for family in ('DSEG7Classic', 'DSEG7 Classic'):
        try:
            result = subprocess.run(
                ['fc-match', '-f', '%{family}\n%{style}\n%{file}\n', family + ':style=Regular'],
                capture_output=True, text=True, timeout=3, check=True)
            names, style, filename = result.stdout.splitlines()
            normalized = {re.sub(r'\s+', '', name).lower() for name in names.split(',')}
            if 'dseg7classic' not in normalized or style.lower() not in ('regular', 'book', 'normal'):
                continue
            return read_web_font(filename)
        except (OSError, ValueError, subprocess.SubprocessError):
            continue
    return None


def quiet_snapshot_request(quiet, method, path, code):
    # Preserve failed requests (including 4xx/5xx snapshot responses), all
    # start/stop events, config loads, validation, saves and restores.
    return (quiet and method == 'GET' and code in (200, '200')
            and urlsplit(path).path.startswith('/api/live/snapshot/'))


def revision(content):
    return hashlib.sha256(content).hexdigest()

def read_regular(path, limit=LIMIT, dir_fd=None):
    """Bounded read of a regular file, never follow a replaced symlink."""
    with os.fdopen(os.open(path, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK, dir_fd=dir_fd), 'rb') as f:
        st = os.fstat(f.fileno())
        if not stat.S_ISREG(st.st_mode) or st.st_size > limit:
            raise ValueError('File is too large or not a regular file')
        data = f.read(limit + 1)
        if len(data) > limit:
            raise ValueError('File is too large')
        return data


def matching_file(path, kind, default_config):
    if kind == 'config':
        return path == default_config or path.suffix.lower() in CONFIG_SUFFIXES
    if kind == 'dump':
        return (path.suffix.lower() in DUMP_SUFFIXES or
                path.name.lower() == 'candump')
    raise ValueError('Unknown file type')


def relative_visible(path, roots):
    """Permit only visible descendants of explicitly allowed directories."""
    for root in roots:
        try:
            relative = path.relative_to(root)
        except ValueError:
            continue
        if not any(part.startswith('.') for part in relative.parts):
            return True
    return False


def browser_path(value, roots):
    if not isinstance(value, str) or not value or len(value) > 4096 or '\x00' in value:
        raise ValueError('Expected an absolute remote path')
    path = Path(value)
    if not path.is_absolute() or '..' in path.parts:
        raise ValueError('Expected an absolute remote path without traversal')
    if not relative_visible(path, roots):
        raise PermissionError('Path is outside the allowed remote directories or hidden')
    # Do not follow symlink files or symlink directories, including links to
    # another allowed directory. The final file open also uses O_NOFOLLOW.
    try:
        resolved = path.resolve(strict=True)
    except RuntimeError as exc:
        raise PermissionError('Symbolic links are not browsable') from exc
    if resolved != path:
        raise PermissionError('Symbolic links are not browsable')
    return path


def selected_config(value, default, roots):
    if value is None or value == str(default):
        # The explicit --config argument remains available for legacy clients.
        if default.resolve() != default:
            raise PermissionError('Configuration path is a symbolic link')
        return default
    path = browser_path(value, roots)
    if not matching_file(path, 'config', default) or not stat.S_ISREG(path.lstat().st_mode):
        raise ValueError('Select a regular YAML configuration')
    return path


def save_as_path(value, default, roots):
    """Resolve a visible YAML destination, allowing only the last entry to be absent."""
    if not isinstance(value, str) or not value or len(value) > 4096 or '\x00' in value:
        raise ValueError('Expected an absolute remote YAML path')
    path = Path(value)
    if not path.is_absolute() or '..' in path.parts:
        raise ValueError('Expected an absolute remote path without traversal')
    if not relative_visible(path, roots):
        raise PermissionError('Path is outside the allowed remote directories or hidden')
    if not matching_file(path, 'config', default):
        raise ValueError('Choose a .yaml or .yml configuration filename')
    parent = browser_path(str(path.parent), roots)
    if not parent.is_dir():
        raise ValueError('Select an existing directory')
    try:
        st = path.lstat()
    except FileNotFoundError:
        return path
    if stat.S_ISLNK(st.st_mode):
        raise PermissionError('Symbolic links are not writable')
    if not stat.S_ISREG(st.st_mode):
        raise ValueError('Select a regular YAML configuration')
    return path


def optional_config_bytes(path, dir_fd=None):
    try:
        return read_regular(path.name if dir_fd is not None else path, dir_fd=dir_fd)
    except FileNotFoundError:
        return None


def directory_identity(st):
    return st.st_dev, st.st_ino


def save_as_directory(path):
    """Anchor operations on the selected directory; don't follow symlink components."""
    fd = os.open('/', os.O_RDONLY | os.O_DIRECTORY)
    try:
        for part in path.parts[1:]:
            next_fd = os.open(part, os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW, dir_fd=fd)
            os.close(fd)
            fd = next_fd
        return fd
    except BaseException:
        os.close(fd)
        raise


def anchored_temp(directory_fd, prefix, content, mode=0o600):
    name = prefix + secrets.token_hex(16)
    fd = os.open(name, os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW, 0o600,
                 dir_fd=directory_fd)
    try:
        with os.fdopen(fd, 'wb') as f:
            f.write(content)
            f.flush()
            os.fchmod(f.fileno(), mode)
            os.fsync(f.fileno())
            identity = directory_identity(os.fstat(f.fileno()))
        return name, identity
    except BaseException:
        os.unlink(name, dir_fd=directory_fd)
        raise


def browse_directory(value, kind, default, roots, initial):
    if kind not in ('config', 'dump'):
        raise ValueError('Unknown file type')
    path = browser_path(str(initial) if value is None else value, roots)
    if not path.is_dir():
        raise ValueError('Select a directory')
    rows = []
    truncated = False
    limit = LIMIT if kind == 'config' else DUMP_LIMIT
    # Bound listing memory. The explicit path field can still reach a
    # directory omitted from a very large listing.
    with os.scandir(path) as entries:
        for entry in entries:
            if entry.name.startswith('.') or entry.is_symlink():
                continue
            try:
                st = entry.stat(follow_symlinks=False)
            except OSError:
                continue
            directory = stat.S_ISDIR(st.st_mode)
            if not directory and (not stat.S_ISREG(st.st_mode) or
                                  not matching_file(Path(entry.path), kind, default)):
                continue
            if len(rows) >= BROWSE_LIMIT:
                truncated = True
                break
            rows.append(dict(name=entry.name, path=entry.path,
                             type='directory' if directory else 'file',
                             size=None if directory else st.st_size,
                             too_large=not directory and st.st_size > limit))
    rows.sort(key=lambda row: (row['type'] != 'directory', row['name'].casefold(), row['name']))
    parent = path.parent if path.parent != path and relative_visible(path.parent, roots) else None
    return dict(path=str(path), parent=str(parent) if parent else None,
                roots=[str(root) for root in roots], entries=rows, truncated=truncated,
                default_config=str(default))


def query_path(query):
    values = parse_qs(query, keep_blank_values=True)
    value = values.get('path')
    if value is not None and len(value) != 1:
        raise ValueError('Specify one path')
    return value[0] if value else None


def backup_created(config, name):
    if not isinstance(name, str):
        return None
    match = re.fullmatch(re.escape(config.name) + r'\.(\d{8}T\d{12}Z)\.bak', name)
    if not match:
        return None
    try:
        return datetime.strptime(match.group(1), '%Y%m%dT%H%M%S%fZ').replace(tzinfo=timezone.utc)
    except ValueError:
        return None


def backup_path(config, name):
    if backup_created(config, name) is None:
        raise FileNotFoundError('Configuration backup not found')
    return config.with_name(name)


def list_backups(config):
    rows = []
    for path in config.parent.iterdir():
        created = backup_created(config, path.name)
        if created is None:
            continue
        try:
            st = path.lstat()
        except FileNotFoundError:
            continue
        if stat.S_ISREG(st.st_mode) and st.st_size <= LIMIT:
            rows.append(dict(name=path.name, created=created.isoformat(), size=st.st_size))
    rows.sort(key=lambda row: row['created'], reverse=True)
    return dict(backups=rows[:MAX_BACKUPS], truncated=len(rows) > MAX_BACKUPS)


def sync_directory(directory):
    fd = os.open(directory, os.O_RDONLY | os.O_DIRECTORY)
    try:
        os.fsync(fd)
    finally:
        os.close(fd)


def create_backup(config, current, mode, dir_fd=None):
    """Store the exact bytes checked against the expected revision."""
    path = config.with_name(config.name + '.' + datetime.now(timezone.utc).strftime('%Y%m%dT%H%M%S%fZ') + '.bak')
    if dir_fd is not None:
        name, _ = anchored_temp(dir_fd, '.candinista-backup-', current, mode)
        try:
            os.link(name, path.name, src_dir_fd=dir_fd, dst_dir_fd=dir_fd, follow_symlinks=False)
        finally:
            os.unlink(name, dir_fd=dir_fd)
        os.fsync(dir_fd)
        return path
    temp = None
    try:
        with tempfile.NamedTemporaryFile(dir=config.parent, prefix='.candinista-backup-', delete=False) as f:
            temp = Path(f.name)
            f.write(current)
            f.flush()
            os.fchmod(f.fileno(), mode)
            os.fsync(f.fileno())
        # Link only after the file is complete; unlike replace(), this cannot
        # overwrite an older backup if its timestamp happens to collide.
        os.link(temp, path, follow_symlinks=False)
    finally:
        if temp is not None:
            temp.unlink(missing_ok=True)
    sync_directory(config.parent)
    return path


def preview_diff(current, candidate):
    if current == candidate:
        return dict(changed=False, diff='', truncated=False)
    old, new = current.decode().splitlines(), candidate.decode().splitlines()
    if len(old) + len(new) > 20000:
        return dict(changed=True, diff='Configuration is too large for a complete line diff.', truncated=True)
    lines, chars, truncated = [], 0, False
    for line in difflib.unified_diff(old, new, fromfile='Current remote', tofile='Proposed', lineterm=''):
        if len(lines) >= MAX_DIFF_LINES or chars + len(line) + 1 > MAX_DIFF_CHARS:
            truncated = True
            break
        lines.append(line)
        chars += len(line) + 1
    return dict(changed=True, diff='\n'.join(lines) or 'Line endings or final newline differ.',
                truncated=truncated)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--version', action='version', version=f'Candinista Configurator {VERSION}')
    p.add_argument('--port', type=int, default=8080)
    p.add_argument('--config', type=Path, default=ROOT / 'config.yaml')
    p.add_argument('--binary', type=Path, default=ROOT / 'build/candinista')
    p.add_argument('--browse-root', type=Path, action='append', default=[],
                   help='additional remote file picker directory (repeatable; home, project and config directory are included)')
    p.add_argument('-q', '--quiet', action='store_true',
                   help='suppress successful live snapshot request logging; retain other requests and errors')
    p.add_argument('--dseg-font', type=Path,
                   help='path to DSEG7 Classic Regular font (default: discover using fontconfig)')
    args = p.parse_args()
    if args.dseg_font is not None:
        try:
            web_font = read_web_font(args.dseg_font)
        except (OSError, ValueError) as exc:
            p.error(f'Cannot load DSEG7 font: {exc}')
    else:
        web_font = discover_web_font()
    config, binary = args.config.resolve(), args.binary.resolve()
    roots = []
    for folder in [Path.home(), ROOT, config.parent, *args.browse_root]:
        folder = folder.expanduser().resolve()
        if folder.is_dir() and folder not in roots:
            roots.append(folder)
    if any(not root.expanduser().is_dir() for root in args.browse_root):
        p.error('--browse-root must be an existing directory')
    roots = tuple(roots)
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
                result[kind + '/' + f.name] = (f, {'id':kind+'/'+f.name, 'name':f.name, 'path':str(f), 'kind':kind, 'size':st.st_size, 'modified':datetime.fromtimestamp(st.st_mtime, timezone.utc).isoformat()})
        return result
    class Handler(BaseHTTPRequestHandler):
        def log_request(self, code='-', size='-'):
            if not quiet_snapshot_request(args.quiet, self.command, self.path, code):
                super().log_request(code, size)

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
            url = urlsplit(self.path)
            path = url.path
            try:
                if path == '/api/version':
                    self.reply(200, {'version': VERSION})
                elif path == FONT_PATH:
                    if web_font is None:
                        self.reply(404, {'error': 'DSEG7 Classic Regular is not installed on Remote'})
                    else:
                        self.reply(200, web_font[1], web_font[2])
                elif path == '/api/files':
                    params = parse_qs(url.query, keep_blank_values=True)
                    kinds = params.get('kind', [])
                    if len(kinds) != 1 or kinds[0] not in ('config', 'dump'):
                        raise ValueError('Specify config or dump')
                    self.reply(200, browse_directory(query_path(url.query), kinds[0], config,
                                                     roots, config.parent if kinds[0] == 'config' else ROOT))
                elif path == '/api/files/dump':
                    target = browser_path(query_path(url.query), roots)
                    if not matching_file(target, 'dump', config):
                        raise ValueError('Select a CAN dump file')
                    b = read_regular(target, DUMP_LIMIT)
                    self.reply(200, b, 'text/plain; charset=utf-8')
                elif path == '/api/config':
                    target = selected_config(query_path(url.query), config, roots)
                    b = read_regular(target); self.reply(200, {'yaml':b.decode(), 'revision':revision(b), 'path':str(target)})
                elif path == '/api/config/backups':
                    target = selected_config(query_path(url.query), config, roots)
                    self.reply(200, dict(list_backups(target), path=str(target)))
                elif path.startswith('/api/config/backups/'):
                    name = unquote(path[len('/api/config/backups/'):])
                    target = selected_config(query_path(url.query), config, roots)
                    try:
                        b = read_regular(backup_path(target, name))
                    except (FileNotFoundError, ValueError, OSError):
                        self.reply(404, {'error':'Configuration backup not found or unavailable'}); return
                    self.reply(200, {'yaml':b.decode(), 'revision':revision(b), 'name':name,
                                     'created':backup_created(target, name).isoformat()})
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
            except PermissionError as e: self.reply(403, {'error':str(e)})
            except FileNotFoundError as e: self.reply(404, {'error':str(e)})
            except ValueError as e: self.reply(400, {'error':str(e)})
            except OSError as e: self.reply(500, {'error':str(e)})
        def do_POST(self):
            if self.path in ('/api/live/start', '/api/live/stop'):
                self.live_command()
            elif self.path in ('/api/config/validate', '/api/config/preview', '/api/config/restore'):
                self.change(self.path.rsplit('/', 1)[-1])
            elif self.path == '/api/config/save-as/preview':
                self.change('save-as-preview')
            elif self.path == '/api/config/save-as':
                self.change('save-as')
            else:
                self.reply(404, {'error':'Not found'})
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
        def do_PUT(self):
            if self.path != '/api/config':
                self.reply(404, {'error':'Not found'}); return
            self.change('save')

        def change(self, mode):
            if not self.allowed(True): return
            if self.headers.get_content_type() != 'application/json':
                self.reply(415, {'error': 'Expected JSON'}); return
            tmp = None
            parent_fd = None
            temp_identity = None
            try:
                n = int(self.headers.get('Content-Length', '0'))
                if not 0 < n <= LIMIT:
                    self.reply(413, {'error':'Invalid request size'}); return
                payload = json.loads(self.rfile.read(n))
                if not isinstance(payload, dict):
                    raise ValueError('Expected JSON object')
                save_as = mode in ('save-as-preview', 'save-as')
                target = (save_as_path(payload.get('path'), config, roots) if save_as else
                          selected_config(payload.get('path'), config, roots))
                current = None
                if save_as:
                    parent_fd = save_as_directory(target.parent)
                    current = optional_config_bytes(target, parent_fd)
                    if directory_identity(target.parent.stat()) != directory_identity(os.fstat(parent_fd)):
                        self.reply(409, {'error':'Destination directory changed; preview Save As again'}); return
                    expected = revision(current) if current is not None else None
                    if mode == 'save-as' and ('revision' not in payload or payload['revision'] != expected):
                        self.reply(409, {'error':'Destination changed on Remote; preview Save As again'}); return
                elif mode != 'validate':
                    current = read_regular(target)
                    if payload.get('revision') != revision(current):
                        self.reply(409, {'error':'Configuration changed on Remote; reload and review again'}); return
                if mode == 'restore':
                    try:
                        b = read_regular(backup_path(target, payload.get('backup')))
                    except (OSError, ValueError):
                        self.reply(404, {'error':'Configuration backup not found or unavailable'}); return
                    if payload.get('backup_revision') != revision(b):
                        self.reply(409, {'error':'Backup changed; preview it again'}); return
                else:
                    b = payload['yaml'].encode('utf-8')
                if len(b) > LIMIT:
                    self.reply(413, {'error':'Configuration is too large'}); return
                if mode == 'preview':
                    self.reply(200, dict(preview_diff(current, b), path=str(target))); return
                if mode == 'save-as-preview':
                    self.reply(200, dict(preview_diff(current if current is not None else b'', b),
                                         path=str(target), exists=current is not None,
                                         revision=expected, before_yaml=current.decode() if current is not None else None)); return
                if save_as:
                    if optional_config_bytes(target, parent_fd) != current:
                        self.reply(409, {'error':'Destination changed before validation; preview Save As again'}); return
                    temp_name, temp_identity = anchored_temp(parent_fd, '.candinista-', b)
                    tmp = target.parent / temp_name
                else:
                    with tempfile.NamedTemporaryFile(dir=target.parent, prefix='.candinista-', delete=False) as f:
                        tmp = Path(f.name); f.write(b); f.flush(); os.fsync(f.fileno())
                if save_as and (directory_identity(target.parent.stat()) != directory_identity(os.fstat(parent_fd)) or
                                directory_identity(os.stat(tmp.name, dir_fd=parent_fd, follow_symlinks=False)) != temp_identity):
                    self.reply(409, {'error':'Destination directory changed; preview Save As again'}); return
                env = dict(os.environ, CANDINISTA_WORKING_DIRECTORY=str(target.parent))
                env['config.yaml'] = tmp.name
                result = subprocess.run([str(binary), '-p'], cwd=ROOT, env=env, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, timeout=15)
                if result.returncode:
                    self.reply(422, {'error':'Native validation failed', 'details':result.stderr.decode(errors='replace')[-12000:]}); return
                if mode == 'validate':
                    self.reply(200, {'valid':True}); return
                if save_as:
                    save_as_path(str(target), config, roots)
                    if directory_identity(target.parent.stat()) != directory_identity(os.fstat(parent_fd)):
                        self.reply(409, {'error':'Destination directory changed during validation'}); return
                    if optional_config_bytes(target, parent_fd) != current:
                        self.reply(409, {'error':'Destination changed during validation; preview Save As again'}); return
                    if (directory_identity(os.stat(tmp.name, dir_fd=parent_fd, follow_symlinks=False)) != temp_identity or
                            read_regular(tmp.name, dir_fd=parent_fd) != b):
                        self.reply(409, {'error':'Reviewed temporary configuration changed during validation'}); return
                    if current is None:
                        # A complete, validated private temporary file becomes
                        # visible in one operation, never replacing an entry
                        # that appeared after review.
                        try:
                            os.link(tmp.name, target.name, src_dir_fd=parent_fd,
                                    dst_dir_fd=parent_fd, follow_symlinks=False)
                        except FileExistsError:
                            self.reply(409, {'error':'Destination already exists; preview Save As again'}); return
                        response = {'valid':True, 'changed':True, 'created':True, 'revision':revision(b),
                                    'path':str(target), 'backup':None, 'restart_required':False}
                        try:
                            os.fsync(parent_fd)
                        except OSError as e:
                            response['warning'] = 'Configuration created, but directory sync failed: ' + str(e)
                        self.reply(200, response); return
                else:
                    selected_config(str(target), config, roots)
                    if read_regular(target) != current:
                        self.reply(409, {'error':'Configuration changed during validation'}); return
                if b == current:
                    self.reply(200, {'valid':True, 'changed':False, 'revision':revision(b),
                                     'path':str(target), 'backup':None, 'restart_required':False}); return
                permissions = stat.S_IMODE((os.stat(target.name, dir_fd=parent_fd, follow_symlinks=False)
                                            if save_as else target.stat()).st_mode) & 0o777
                backup = create_backup(target, current, permissions, dir_fd=parent_fd)
                with (os.fdopen(os.open(tmp.name, os.O_RDONLY | os.O_NOFOLLOW, dir_fd=parent_fd), 'rb')
                      if save_as else tmp.open('rb')) as f:
                    os.fchmod(f.fileno(), permissions)
                    os.fsync(f.fileno())
                if save_as:
                    save_as_path(str(target), config, roots)
                    if (directory_identity(target.parent.stat()) != directory_identity(os.fstat(parent_fd)) or
                            optional_config_bytes(target, parent_fd) != current):
                        self.reply(409, {'error':'Destination changed before deployment; preview Save As again'}); return
                    if (directory_identity(os.stat(tmp.name, dir_fd=parent_fd, follow_symlinks=False)) != temp_identity or
                            read_regular(tmp.name, dir_fd=parent_fd) != b):
                        self.reply(409, {'error':'Reviewed temporary configuration changed before deployment'}); return
                    os.replace(tmp.name, target.name, src_dir_fd=parent_fd, dst_dir_fd=parent_fd)
                else:
                    selected_config(str(target), config, roots)
                    if read_regular(target) != current:
                        self.reply(409, {'error':'Configuration changed before deployment; reload and review again'}); return
                    os.replace(tmp, target)
                tmp = None
                response = {'valid':True, 'changed':True, 'revision':revision(b),
                            'path':str(target), 'backup':backup.name, 'restart_required':True}
                try:
                    if save_as:
                        os.fsync(parent_fd)
                    else:
                        sync_directory(target.parent)
                except OSError as e:
                    response['warning'] = 'Configuration replaced, but directory sync failed: ' + str(e)
                self.reply(200, response)
            except (ValueError, KeyError, TypeError, AttributeError) as e:
                self.reply(400, {'error':str(e)})
            except PermissionError as e:
                self.reply(403, {'error':str(e)})
            except FileNotFoundError as e:
                self.reply(404, {'error':str(e)})
            except (OSError, subprocess.TimeoutExpired) as e:
                self.reply(500, {'error':str(e)})
            finally:
                if tmp is not None:
                    if parent_fd is None:
                        tmp.unlink(missing_ok=True)
                    else:
                        # Clean up only our own temporary entry, even if the
                        # visible parent path was renamed during validation.
                        try:
                            if directory_identity(os.stat(tmp.name, dir_fd=parent_fd, follow_symlinks=False)) == temp_identity:
                                os.unlink(tmp.name, dir_fd=parent_fd)
                        except FileNotFoundError:
                            pass
                if parent_fd is not None:
                    os.close(parent_fd)
    server = HTTPServer(('127.0.0.1', args.port), Handler)
    print(f'Candinista server: http://{host} — {config} (v{VERSION})', flush=True)
    if args.quiet:
        print('Quiet mode: successful live snapshot requests are not logged.', flush=True)
    if web_font:
        print(f'DSEG7 web font: {web_font[0]}', flush=True)
    else:
        print('DSEG7 web font unavailable: install fonts-dseg on Remote or use --dseg-font.', flush=True)
    server.serve_forever()

if __name__ == '__main__': main()
