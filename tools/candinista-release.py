#!/usr/bin/env python3
"""Create a reproducible, configurator-only source release (no vehicle data)."""

import argparse
import gzip
import hashlib
import io
from pathlib import Path
import stat
import tarfile

from candinista_version import VERSION

ROOT = Path(__file__).resolve().parent.parent
RELEASE_NAME = f'candinista-configurator-{VERSION}'

# Explicit allowlist. Never walk the project tree: it may contain private
# YAML, CAN captures, backups, credentials, or other unrelated files.
RELEASE_FILES = (
    'LICENSE',
    'README.md',
    'analyzer/candinista-analyzer.html',
    'docs/configurator.md',
    'docs/configurator-changelog.md',
    'tools/candinista-configurator.html',
    'tools/candinista-server.py',
    'tools/candinista-release.py',
    'tools/candinista_live.py',
    'tools/candinista_version.py',
    'tools/test_candinista_configurator.js',
    'tools/test_candinista_deployment.py',
    'tools/test_candinista_live.py',
    'tools/test_candinista_release.py',
    'tools/test_candinista_webfont.py',
)


def release_contents(root):
    files = {}
    root = Path(root).resolve()
    for name in sorted(RELEASE_FILES):
        source = root / name
        # Reject linked files or linked parent directories; do not package
        # a different file even if it resolves inside the checkout.
        if source.resolve(strict=True) != source or not stat.S_ISREG(source.lstat().st_mode):
            raise ValueError(f'Expected a regular release source: {name}')
        files[name] = source.read_bytes()
    if f'Candinista Configurator <small>v{VERSION}</small>'.encode() not in files['tools/candinista-configurator.html']:
        raise ValueError('Configurator browser and release versions differ')
    files['SHA256SUMS'] = ''.join(
        f'{hashlib.sha256(content).hexdigest()}  {name}\n'
        for name, content in sorted(files.items())
    ).encode('ascii')
    return files


def create_release(root, output):
    files = release_contents(root)
    output = Path(output)
    output.parent.mkdir(parents=True, exist_ok=True)
    # Refuse to overwrite an existing release; remove only a partial output
    # created by this invocation if archive creation fails.
    with output.open('xb') as raw:
        try:
            with gzip.GzipFile(filename='', fileobj=raw, mode='wb', mtime=0) as compressed:
                with tarfile.open(fileobj=compressed, mode='w', format=tarfile.USTAR_FORMAT) as archive:
                    for name, content in sorted(files.items()):
                        entry = tarfile.TarInfo(f'{RELEASE_NAME}/{name}')
                        entry.size = len(content)
                        entry.mode = 0o644
                        entry.mtime = 0
                        entry.uid = entry.gid = 0
                        archive.addfile(entry, io.BytesIO(content))
        except BaseException:
            raw.close()
            output.unlink()
            raise
    return output


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--version', action='version', version=VERSION)
    parser.add_argument('--output', type=Path, default=ROOT / 'dist' / (RELEASE_NAME + '.tar.gz'))
    args = parser.parse_args()
    try:
        output = create_release(ROOT, args.output)
    except (OSError, ValueError) as exc:
        parser.exit(1, f'Cannot create release: {exc}\n')
    print(output)


if __name__ == '__main__':
    main()
