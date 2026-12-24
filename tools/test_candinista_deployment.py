"""HTTP deployment/rollback regression tests; isolated temp files and validator."""
import hashlib
import json
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import time
import unittest
from urllib.error import HTTPError
from urllib.parse import quote
from urllib.request import Request, urlopen


SERVER = Path(__file__).with_name('candinista-server.py')
OLD = b'sensors:\n- register: OLD\n'
NEW = b'sensors:\n- register: NEW\n'


def digest(data):
    return hashlib.sha256(data).hexdigest()


class DeploymentTests(unittest.TestCase):
    def setUp(self):
        self.root = tempfile.TemporaryDirectory()
        self.addCleanup(self.root.cleanup)
        self.directory = Path(self.root.name)
        self.extra = tempfile.TemporaryDirectory()
        self.addCleanup(self.extra.cleanup)
        self.extra_directory = Path(self.extra.name)
        self.config = self.directory / 'config.yaml'
        self.config.write_bytes(OLD)
        self.config.chmod(0o640)
        validator = self.directory / 'validator'
        validator.write_text(
            '#!/usr/bin/env python3\n'
            'import os, sys\n'
            'from pathlib import Path\n'
            'data = (Path(os.environ["CANDINISTA_WORKING_DIRECTORY"]) / os.environ["config.yaml"]).read_bytes()\n'
            'if b"INVALID" in data:\n'
            '    print("invalid candidate", file=sys.stderr)\n'
            '    sys.exit(1)\n'
            'if b"CREATE_RACE" in data:\n'
            '    (Path(os.environ["CANDINISTA_WORKING_DIRECTORY"]) / "race.yaml").write_bytes(b"external creation\\n")\n'
            'if b"EXTERNAL_CHANGE" in data:\n'
            '    (Path(os.environ["CANDINISTA_WORKING_DIRECTORY"]) / "config.yaml").write_bytes(b"external change\\n")\n'
        )
        validator.chmod(0o700)
        with socket.socket() as sock:
            sock.bind(('127.0.0.1', 0))
            port = sock.getsockname()[1]
        self.base = f'http://127.0.0.1:{port}'
        self.proc = subprocess.Popen(
            [sys.executable, str(SERVER), '--port', str(port), '--config', str(self.config), '--binary', str(validator),
             '--browse-root', str(self.extra_directory)],
            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        self.addCleanup(self.stop_server)
        for _ in range(100):
            if self.proc.poll() is not None:
                self.fail('Configuration test server exited during startup')
            try:
                self.call('/api/config')
                break
            except OSError:
                time.sleep(.03)
        else:
            self.fail('Configuration test server did not start')

    def stop_server(self):
        self.proc.terminate()
        try:
            self.proc.wait(timeout=3)
        except subprocess.TimeoutExpired:
            self.proc.kill()
            self.proc.wait()

    def call(self, path, method='GET', body=None, origin=True):
        headers = {}
        if body is not None:
            headers['Content-Type'] = 'application/json'
            if origin:
                headers['Origin'] = self.base
        req = Request(self.base + path, method=method, headers=headers,
                      data=None if body is None else json.dumps(body).encode())
        try:
            with urlopen(req, timeout=5) as response:
                return response.status, json.load(response)
        except HTTPError as e:
            return e.code, json.load(e)

    def test_running_server_reports_release_version(self):
        from candinista_version import VERSION
        status, version = self.call('/api/version')
        self.assertEqual(status, 200)
        self.assertEqual(version, {'version': VERSION})
        self.assertEqual(self.config.read_bytes(), OLD)
        self.assertEqual(self.backups(), [])

    def backups(self):
        status, result = self.call('/api/config/backups')
        self.assertEqual(status, 200)
        return result['backups']

    def save(self, candidate=NEW, expected=OLD):
        return self.call('/api/config', 'PUT', {'yaml':candidate.decode(), 'revision':digest(expected)})

    def restore(self, name, candidate, expected=NEW):
        return self.call('/api/config/restore', 'POST', {
            'backup':name, 'backup_revision':digest(candidate), 'revision':digest(expected)})

    def test_preview_deploy_and_restore_preserve_exact_bytes_and_mode(self):
        status, preview = self.call('/api/config/preview', 'POST', {'yaml':NEW.decode(), 'revision':digest(OLD)})
        self.assertEqual(status, 200)
        self.assertTrue(preview['changed'])
        self.assertIn('-' + '- register: OLD', preview['diff'])
        self.assertIn('+' + '- register: NEW', preview['diff'])
        self.assertEqual(self.config.read_bytes(), OLD)
        self.assertEqual(self.backups(), [])
        status, result = self.save()
        self.assertEqual(status, 200)
        self.assertEqual(result['revision'], digest(NEW))
        self.assertTrue(result['restart_required'])
        self.assertEqual(self.config.read_bytes(), NEW)
        self.assertEqual(self.config.stat().st_mode & 0o777, 0o640)
        first = result['backup']
        self.assertEqual((self.directory / first).read_bytes(), OLD)
        self.assertEqual(self.backups()[0]['name'], first)
        status, backup = self.call('/api/config/backups/' + quote(first))
        self.assertEqual(status, 200)
        self.assertEqual(backup['revision'], digest(OLD))
        self.assertEqual(backup['yaml'].encode(), OLD)
        status, result = self.restore(first, OLD)
        self.assertEqual(status, 200)
        self.assertEqual(self.config.read_bytes(), OLD)
        self.assertEqual((self.directory / result['backup']).read_bytes(), NEW)
        self.assertEqual(len(self.backups()), 2)
        status, result = self.restore(first, OLD, OLD)
        self.assertEqual(status, 200)
        self.assertFalse(result['changed'])
        self.assertFalse(result['restart_required'])
        self.assertEqual(len(self.backups()), 2)

    def test_conflicts_and_native_validation_do_not_replace_file(self):
        self.assertEqual(self.save(b'INVALID')[0], 422)
        self.assertEqual(self.config.read_bytes(), OLD)
        self.assertEqual(self.backups(), [])
        self.assertEqual(self.save(NEW, b'wrong base')[0], 409)
        self.assertEqual(self.call('/api/config/preview','POST',
            {'yaml':NEW.decode(),'revision':digest(b'wrong base')})[0],409)
        self.assertEqual(self.config.read_bytes(), OLD)
        self.assertEqual(self.backups(), [])
        status, result = self.save()
        self.assertEqual(status, 200)
        first = result['backup']
        (self.directory / first).write_bytes(b'INVALID')
        self.assertEqual(self.restore(first, OLD)[0], 409)
        self.assertEqual(self.restore(first, b'INVALID')[0], 422)
        self.assertEqual(self.config.read_bytes(), NEW)
        self.assertEqual(len(self.backups()), 1)

    def test_legacy_backups_are_listed_but_symlinks_and_arbitrary_names_are_not(self):
        legacy = 'config.yaml.20261218T235959123456Z.bak'
        (self.directory / legacy).write_bytes(OLD)
        other = self.directory / 'other.yaml.20261219T000000000000Z.bak'
        other.write_bytes(b'not this configuration')
        symlink = self.directory / 'config.yaml.20261219T000000000000Z.bak'
        symlink.symlink_to(other)
        entries = self.backups()
        self.assertEqual([row['name'] for row in entries], [legacy])
        self.assertEqual(entries[0]['created'], '2026-12-18T23:59:59.123456+00:00')
        self.assertEqual(self.call('/api/config/backups/' + quote(symlink.name))[0], 404)
        self.assertEqual(self.call('/api/config/backups/' + quote(other.name))[0], 404)
        self.assertEqual(self.call('/api/config/backups/..%2Fconfig.yaml')[0], 404)
        self.assertEqual(self.restore('../config.yaml', OLD, OLD)[0], 404)
        self.assertEqual(self.restore(symlink.name, other.read_bytes(), OLD)[0], 404)
        self.assertEqual(self.config.read_bytes(), OLD)

    def test_remote_directory_browsing_and_type_limits(self):
        nested = self.directory / 'track configs'
        nested.mkdir()
        alternate = nested / 'track setup.yml'
        alternate.write_bytes(OLD)
        capture = self.extra_directory / 'can recording.dump'
        capture.write_text('(10.2) can0 123#01\n')
        (nested / '.hidden.yaml').write_bytes(OLD)
        (nested / 'notes.txt').write_text('not yaml')
        (nested / 'escape.yaml').symlink_to(self.config)
        (nested / 'linkdir').symlink_to(self.extra_directory, target_is_directory=True)
        os.mkfifo(nested / 'pipe.yaml')
        with (nested / 'oversized.yaml').open('wb') as f:
            f.truncate(2 * 1024 * 1024 + 1)

        query = lambda path: '?path=' + quote(str(path), safe='')
        status, root = self.call('/api/files?kind=config')
        self.assertEqual(status, 200)
        self.assertEqual(root['path'], str(self.directory))
        self.assertIn(str(self.extra_directory), root['roots'])
        self.assertEqual(root['default_config'], str(self.config))
        self.assertIn(str(nested), [row['path'] for row in root['entries'] if row['type'] == 'directory'])
        status, listing = self.call('/api/files?kind=config&path=' + quote(str(nested), safe=''))
        self.assertEqual(status, 200)
        self.assertEqual(listing['parent'], str(self.directory))
        self.assertEqual([r['name'] for r in listing['entries']], ['oversized.yaml', 'track setup.yml'])
        self.assertTrue(listing['entries'][0]['too_large'])
        status, config = self.call('/api/config' + query(alternate))
        self.assertEqual(status, 200)
        self.assertEqual(config['path'], str(alternate))
        self.assertEqual(config['revision'], digest(OLD))
        status, dumps = self.call('/api/files?kind=dump&path=' + quote(str(self.extra_directory), safe=''))
        self.assertEqual(status, 200)
        self.assertEqual([r['name'] for r in dumps['entries']], [capture.name])
        with urlopen(self.base + '/api/files/dump' + query(capture), timeout=5) as response:
            self.assertEqual(response.read(), capture.read_bytes())
        self.assertEqual(self.call('/api/config' + query(nested / 'oversized.yaml'))[0], 400)
        self.assertEqual(self.call('/api/config' + query(nested / 'notes.txt'))[0], 400)
        self.assertEqual(self.call('/api/config' + query(nested / 'pipe.yaml'))[0], 400)
        self.assertEqual(self.call('/api/config' + query(nested / '.hidden.yaml'))[0], 403)
        self.assertEqual(self.call('/api/config' + query(nested / 'escape.yaml'))[0], 403)
        self.assertEqual(self.call('/api/config' + query(nested / 'linkdir' / 'escape.yaml'))[0], 404)
        self.assertEqual(self.call('/api/files?kind=config&path=' + quote(str(nested / 'linkdir'), safe=''))[0], 403)
        self.assertEqual(self.call('/api/files?kind=config&path=' + quote(str(nested / '..'), safe=''))[0], 400)
        self.assertEqual(self.call('/api/files?kind=other')[0], 400)
        with tempfile.TemporaryDirectory() as outside:
            forbidden = Path(outside) / 'other.yaml'
            forbidden.write_bytes(OLD)
            self.assertEqual(self.call('/api/config' + query(forbidden))[0], 403)
            self.assertEqual(self.call('/api/config', 'PUT', {'path':str(forbidden),
                'yaml':NEW.decode(), 'revision':digest(OLD)})[0], 403)
            self.assertEqual(forbidden.read_bytes(), OLD)

    def test_selected_config_preview_deploy_and_restore_never_touch_default(self):
        nested = self.extra_directory / 'setups'
        nested.mkdir()
        selected = nested / 'alternate.yaml'
        selected.write_bytes(OLD)  # Same bytes/revision as default file.
        selected.chmod(0o600)
        path = str(selected)
        query = '?path=' + quote(path, safe='')
        payload = {'yaml':NEW.decode(), 'revision':digest(OLD), 'path':path}
        status, preview = self.call('/api/config/preview', 'POST', payload)
        self.assertEqual(status, 200)
        self.assertEqual(preview['path'], path)
        self.assertTrue(preview['changed'])
        self.assertEqual(selected.read_bytes(), OLD)
        status, saved = self.call('/api/config', 'PUT', payload)
        self.assertEqual(status, 200)
        self.assertEqual(saved['path'], path)
        self.assertEqual(selected.read_bytes(), NEW)
        self.assertEqual(selected.stat().st_mode & 0o777, 0o600)
        self.assertEqual(self.config.read_bytes(), OLD)
        self.assertEqual(self.backups(), [])
        status, backups = self.call('/api/config/backups' + query)
        self.assertEqual(status, 200)
        self.assertEqual(backups['path'], path)
        backup = saved['backup']
        self.assertEqual(backups['backups'][0]['name'], backup)
        self.assertEqual((nested / backup).read_bytes(), OLD)
        status, read = self.call('/api/config/backups/' + quote(backup) + query)
        self.assertEqual(status, 200)
        self.assertEqual(read['yaml'].encode(), OLD)
        status, restored = self.call('/api/config/restore', 'POST', {
            'path':path, 'backup':backup, 'backup_revision':digest(OLD), 'revision':digest(NEW)})
        self.assertEqual(status, 200)
        self.assertEqual(restored['path'], path)
        self.assertEqual(selected.read_bytes(), OLD)
        self.assertEqual(self.config.read_bytes(), OLD)
        self.assertEqual(self.backups(), [])
        self.assertEqual(self.call('/api/config', 'PUT', dict(payload, revision='stale'))[0], 409)
        self.assertEqual(self.call('/api/config', 'PUT', dict(payload, yaml='INVALID'))[0], 422)
        self.assertEqual(selected.read_bytes(), OLD)

    def test_external_change_during_validation_and_origin_check(self):
        self.assertEqual(self.call('/api/config','PUT',
            {'yaml':NEW.decode(),'revision':digest(OLD)},origin=False)[0],403)
        status, result = self.save(b'EXTERNAL_CHANGE')
        self.assertEqual(status, 409)
        self.assertIn('changed during validation', result['error'])
        self.assertEqual(self.config.read_bytes(), b'external change\n')
        self.assertEqual(self.backups(), [])

    def test_save_as_preview_create_replace_and_noop(self):
        nested = self.extra_directory / 'track setups'
        nested.mkdir()
        dest = nested / 'summer setup.yml'
        payload = {'path': str(dest), 'yaml': NEW.decode()}
        status, preview = self.call('/api/config/save-as/preview', 'POST', payload)
        self.assertEqual(status, 200)
        self.assertFalse(preview['exists'])
        self.assertIsNone(preview['revision'])
        self.assertIsNone(preview['before_yaml'])
        self.assertTrue(preview['changed'])
        self.assertIn('+- register: NEW', preview['diff'])
        self.assertFalse(dest.exists())
        self.assertEqual(self.call('/api/config/save-as', 'POST', payload)[0], 409)
        self.assertEqual(self.call('/api/config/save-as', 'POST', dict(payload, revision=None), origin=False)[0], 403)
        status, result = self.call('/api/config/save-as', 'POST', dict(payload, revision=None))
        self.assertEqual(status, 200)
        self.assertTrue(result['created'])
        self.assertIsNone(result['backup'])
        self.assertEqual(result['revision'], digest(NEW))
        self.assertEqual(dest.read_bytes(), NEW)
        self.assertEqual(dest.stat().st_mode & 0o777, 0o600)
        self.assertEqual(list(nested.iterdir()), [dest])
        self.assertEqual(self.call('/api/config/save-as', 'POST', dict(payload, revision=None))[0], 409)
        dest.chmod(0o640)
        status, preview = self.call('/api/config/save-as/preview', 'POST', payload)
        self.assertEqual(status, 200)
        self.assertTrue(preview['exists'])
        self.assertEqual(preview['before_yaml'], NEW.decode())
        self.assertEqual(preview['revision'], digest(NEW))
        self.assertFalse(preview['changed'])
        status, result = self.call('/api/config/save-as', 'POST', dict(payload, revision=digest(NEW)))
        self.assertEqual(status, 200)
        self.assertFalse(result['changed'])
        self.assertIsNone(result['backup'])
        self.assertEqual(list(nested.iterdir()), [dest])
        payload['yaml'] = OLD.decode()
        status, preview = self.call('/api/config/save-as/preview', 'POST', payload)
        self.assertEqual(status, 200)
        self.assertTrue(preview['changed'])
        self.assertIn('-- register: NEW', preview['diff'])
        status, result = self.call('/api/config/save-as', 'POST', dict(payload, revision=preview['revision']))
        self.assertEqual(status, 200)
        self.assertEqual(dest.read_bytes(), OLD)
        self.assertEqual(dest.stat().st_mode & 0o777, 0o640)
        self.assertEqual((nested / result['backup']).read_bytes(), NEW)
        self.assertEqual(self.config.read_bytes(), OLD)
        self.assertEqual(self.backups(), [])
        status, selected = self.call('/api/config?path=' + quote(str(dest), safe=''))
        self.assertEqual(status, 200)
        self.assertEqual(selected['revision'], digest(OLD))

    def test_save_as_rejects_invalid_paths_stale_reviews_and_native_failure(self):
        nested = self.directory / 'setups'
        nested.mkdir()
        dest = nested / 'new.yaml'
        (nested / 'link.yaml').symlink_to(self.config)
        (nested / 'linkdir').symlink_to(self.extra_directory, target_is_directory=True)
        os.mkfifo(nested / 'pipe.yaml')
        for path in [nested / '.hidden.yml', nested / 'link.yaml',
                     nested / 'linkdir' / 'new.yaml', nested / 'missing' / 'new.yaml',
                     nested / 'pipe.yaml', nested / 'notes.txt', nested / '..' / 'new.yaml',
                     Path('/outside-candinista-test/new.yaml')]:
            with self.subTest(path=path):
                body = {'path': str(path), 'yaml': NEW.decode(), 'revision': None}
                self.assertIn(self.call('/api/config/save-as/preview', 'POST', body)[0], (400, 403, 404))
                self.assertIn(self.call('/api/config/save-as', 'POST', body)[0], (400, 403, 404))
        body = {'path': str(dest), 'yaml': 'INVALID', 'revision': None}
        self.assertEqual(self.call('/api/config/save-as', 'POST', body)[0], 422)
        self.assertFalse(dest.exists())
        body['yaml'] = NEW.decode()
        dest.write_bytes(OLD)
        self.assertEqual(self.call('/api/config/save-as', 'POST', body)[0], 409)
        body['revision'] = digest(OLD)
        dest.write_bytes(b'external edit')
        self.assertEqual(self.call('/api/config/save-as', 'POST', body)[0], 409)
        self.assertEqual(dest.read_bytes(), b'external edit')
        body['revision'] = digest(b'external edit')
        body['yaml'] = 'INVALID'
        self.assertEqual(self.call('/api/config/save-as', 'POST', body)[0], 422)
        self.assertEqual(dest.read_bytes(), b'external edit')
        race = nested / 'race.yaml'
        body = {'path': str(race), 'yaml': 'CREATE_RACE', 'revision': None}
        self.assertEqual(self.call('/api/config/save-as', 'POST', body)[0], 409)
        self.assertEqual(race.read_bytes(), b'external creation\n')
        self.assertEqual(self.config.read_bytes(), OLD)
        self.assertFalse(list(nested.glob('.candinista-*')))
        self.assertFalse(list(nested.glob('*.bak')))
        self.assertFalse((self.extra_directory / 'new.yaml').exists())


if __name__ == '__main__':
    unittest.main()
