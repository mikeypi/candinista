"""Release metadata and exact allowlisted distribution regression tests."""
import hashlib
import importlib.util
import io
from pathlib import Path
import subprocess
import sys
import tarfile
import tempfile
import unittest

from candinista_version import VERSION

TOOLS = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location('candinista_release', TOOLS / 'candinista-release.py')
release = importlib.util.module_from_spec(spec)
spec.loader.exec_module(release)


class ReleaseTests(unittest.TestCase):
    def test_server_and_browser_versions_agree(self):
        result = subprocess.run(
            [sys.executable, str(TOOLS / 'candinista-server.py'), '--version'],
            check=True, capture_output=True, text=True)
        self.assertEqual(result.stdout.strip(), f'Candinista Configurator {VERSION}')
        self.assertIn(f'Candinista Configurator <small>v{VERSION}</small>',
                      (TOOLS / 'candinista-configurator.html').read_text())

    def fixture(self, root):
        for name in release.RELEASE_FILES:
            file = root / name
            file.parent.mkdir(parents=True, exist_ok=True)
            file.write_text(f'Fixture for {name}\n')
        (root / 'tools/candinista-configurator.html').write_text(
            f'<h1>Candinista Configurator <small>v{VERSION}</small></h1>')
        for name in ['config.yaml', 'can.dump', 'config.yaml.bak',
                     'datalogs/secret.csv', 'build/candinista', 'tools/other.py',
                     'tools/__pycache__/test.pyc']:
            private = root / name
            private.parent.mkdir(parents=True, exist_ok=True)
            private.write_text('Do not distribute')

    def test_allowlist_checksum_and_reproducible_archive(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self.fixture(root)
            a, b = root / 'a.tar.gz', root / 'b.tar.gz'
            release.create_release(root, a)
            # Changing source file mode/mtime and output path should not affect the archive.
            (root / 'README.md').chmod(0o600)
            release.create_release(root, b)
            self.assertEqual(a.read_bytes(), b.read_bytes())
            with tarfile.open(fileobj=io.BytesIO(a.read_bytes()), mode='r:gz') as archive:
                prefix = release.RELEASE_NAME + '/'
                members = archive.getmembers()
                self.assertEqual({entry.name for entry in members}, {
                    prefix + name for name in (*release.RELEASE_FILES, 'SHA256SUMS')
                })
                contents = {}
                for entry in members:
                    self.assertTrue(entry.isfile())
                    self.assertEqual(entry.mode, 0o644)
                    self.assertEqual(entry.mtime, 0)
                    contents[entry.name[len(prefix):]] = archive.extractfile(entry).read()
                manifest = contents.pop('SHA256SUMS').decode('ascii')
                self.assertEqual(manifest, ''.join(
                    f'{hashlib.sha256(content).hexdigest()}  {name}\n'
                    for name, content in sorted(contents.items())
                ))
                for name, content in contents.items():
                    self.assertEqual(content, (root / name).read_bytes())
            with self.assertRaises(FileExistsError):
                release.create_release(root, a)
            self.assertEqual(a.read_bytes(), b.read_bytes())

    def test_missing_mismatched_or_symlinked_release_input_fails_closed(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self.fixture(root)
            output = root / 'dist.tar.gz'
            html = root / 'tools/candinista-configurator.html'
            html.write_text('incorrect version')
            with self.assertRaises(ValueError):
                release.create_release(root, output)
            self.assertFalse(output.exists())
            self.fixture(root)
            (root / 'README.md').unlink()
            with self.assertRaises(FileNotFoundError):
                release.create_release(root, output)
            self.assertFalse(output.exists())
            (root / 'README.md').symlink_to(root / 'config.yaml')
            with self.assertRaises(ValueError):
                release.create_release(root, output)
            self.assertFalse(output.exists())


if __name__ == '__main__':
    unittest.main()
