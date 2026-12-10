import io
import json
import re
from pathlib import Path
import sys
import tarfile
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from release import digest, identity, stage


class ReleaseTests(unittest.TestCase):
    def test_stable_requires_explicit_main_dispatch_and_matching_version(self):
        self.assertEqual(identity('1.0.0', '1.0.0', 'workflow_dispatch', 'refs/heads/main', '42'),
                         {'version': '1.0.0', 'suffix': '', 'publish': 'true'})
        for event, ref, version in [('push', 'refs/heads/main', '1.0.0'),
                                    ('workflow_dispatch', 'refs/heads/topic', '1.0.0'),
                                    ('workflow_dispatch', 'refs/heads/main', '1.1.0'),
                                    ('workflow_dispatch', 'refs/heads/main', 'v1.0.0')]:
            with self.assertRaises(ValueError):
                identity(version, '1.0.0', event, ref, '42')
        self.assertEqual(identity('', '1.0.0', 'push', 'refs/heads/main', '42')['publish'], 'false')

    def fixture(self, root, version='1.0.0'):
        commit = 'a' * 40
        for kind, binary in [('portable', f'OpenPaint-{version}-linux-x86_64.tar.gz'),
                             ('deb', f'OpenPaint-{version}-ubuntu24.04-amd64.deb'),
                             ('flatpak', f'OpenPaint-{version}-x86_64.flatpak'),
                             ('macos', f'OpenPaint-{version}-macos-arm64.dmg'),
                             ('windows', f'OpenPaint-{version}-windows-x64-portable.zip')]:
            directory = root / kind
            directory.mkdir()
            (directory / binary).write_bytes(b'synthetic package')
            inventory = {'version': version, 'source_commit': commit}
            if kind == 'flatpak':
                (directory / 'openpaint-source.tar').write_bytes(b'synthetic source')
                inventory.update(bundle_sha256=digest(directory / binary),
                                 source_sha256=digest(directory / 'openpaint-source.tar'))
                (directory / 'flatpak-inventory.json').write_text(json.dumps(inventory))
                (directory / 'manifest.json').write_text('{}')
            elif kind == 'windows':
                installer = directory / f'OpenPaint-{version}-windows-x64-setup.exe'
                installer.write_bytes(b'synthetic installer')
                inventory.update(architecture='x64', portable_sha256=digest(directory / binary),
                                 installer_sha256=digest(installer))
                with tarfile.open(directory / f'OpenPaint-{version}-windows-sources-and-notices.tar', 'w') as archive:
                    data = json.dumps(inventory).encode()
                    info = tarfile.TarInfo('windows-inventory.json')
                    info.size = len(data)
                    archive.addfile(info, io.BytesIO(data))
            elif kind == 'macos':
                update = directory / f'OpenPaint-{version}-macos-arm64-update.zip'
                update.write_bytes(b'synthetic update bundle')
                inventory.update(architecture='arm64', bundle_sha256=digest(directory / binary),
                                 update_sha256=digest(update))
                with tarfile.open(directory / f'OpenPaint-{version}-macos-sources-and-notices.tar', 'w') as archive:
                    data = json.dumps(inventory).encode()
                    info = tarfile.TarInfo('macos-inventory.json')
                    info.size = len(data)
                    archive.addfile(info, io.BytesIO(data))
            else:
                with tarfile.open(directory / f'OpenPaint-{version}-sources-and-notices.tar', 'w') as archive:
                    data = json.dumps(inventory).encode()
                    info = tarfile.TarInfo('dependency-inventory.json')
                    info.size = len(data)
                    archive.addfile(info, io.BytesIO(data))
            paths = list(directory.iterdir())
            (directory / 'SHA256SUMS').write_text(''.join(f'{digest(p)}  {p.name}\n' for p in paths))
        return commit

    def test_complete_release_retains_all_compliance_material(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            repo = Path(__file__).resolve().parents[2]
            cmake = (repo / 'CMakeLists.txt').read_text()
            version = re.search(r'project\(OpenPaint VERSION ([0-9.]+)', cmake)[1]
            commit = self.fixture(root, version)
            output = root / 'release'
            stage(root, output, version, commit)
            notes = (repo / 'packaging/release-notes.md').read_text().replace('{VERSION}', version)
            listed = set(re.findall(r'`(OpenPaint-[A-Za-z0-9._-]+|SHA256SUMS)`', notes))
            self.assertEqual(len(listed), 9)
            self.assertEqual(listed, {asset.name for asset in output.iterdir()})
            expected_sums = [f'{digest(output / name)}  {name}'
                             for name in sorted(listed - {'SHA256SUMS'})]
            self.assertEqual((output / 'SHA256SUMS').read_text().splitlines(), expected_sums)
            with tarfile.open(output / f'OpenPaint-{version}-sources-and-notices.tar') as archive:
                self.assertEqual(len(archive.getnames()), 7)

    def test_tampered_missing_wrong_version_and_wrong_commit_fail_before_staging(self):
        for failure in ('tampered', 'missing', 'version', 'commit', 'checksum', 'traversal', 'mac-tampered', 'mac-missing', 'mac-update-tampered', 'mac-update-missing', 'win-tampered', 'win-missing', 'win-installer'):
            with self.subTest(failure=failure), tempfile.TemporaryDirectory() as temporary:
                root = Path(temporary)
                commit = self.fixture(root)
                path = root / 'deb/OpenPaint-1.0.0-ubuntu24.04-amd64.deb'
                version = '1.0.0'
                if failure == 'mac-update-tampered':
                    (root / 'macos/OpenPaint-1.0.0-macos-arm64-update.zip').write_bytes(b'changed')
                elif failure == 'mac-update-missing':
                    (root / 'macos/OpenPaint-1.0.0-macos-arm64-update.zip').unlink()
                elif failure == 'win-tampered':
                    (root / 'windows/OpenPaint-1.0.0-windows-x64-portable.zip').write_bytes(b'changed')
                elif failure == 'win-missing':
                    (root / 'windows/SHA256SUMS').unlink()
                elif failure == 'win-installer':
                    (root / 'windows/OpenPaint-1.0.0-windows-x64-setup.exe').unlink()
                elif failure == 'mac-tampered':
                    (root / 'macos/OpenPaint-1.0.0-macos-arm64.dmg').write_bytes(b'changed')
                elif failure == 'mac-missing':
                    (root / 'macos/SHA256SUMS').unlink()
                elif failure == 'tampered':
                    path.write_bytes(b'changed')
                elif failure == 'missing':
                    path.unlink()
                elif failure == 'version':
                    version = '1.1.0'
                elif failure == 'commit':
                    commit = 'b' * 40
                elif failure == 'checksum':
                    (root / 'deb/SHA256SUMS').write_text('')
                else:
                    (root / 'deb/SHA256SUMS').write_text('a' * 64 + '  ../outside\n')
                with self.assertRaises((ValueError, FileNotFoundError)):
                    stage(root, root / 'release', version, commit)
                self.assertFalse((root / 'release').exists())


class PublicationTests(unittest.TestCase):
    def test_published_is_untouched_and_failed_upload_stays_draft(self):
        import os
        import subprocess
        script = Path(__file__).resolve().parents[1] / 'publish_release.sh'
        for mode in ('published', 'upload-failure', 'new', 'resumed', 'wrong-target', 'tag-network-error'):
            with self.subTest(mode=mode), tempfile.TemporaryDirectory() as temporary:
                root = Path(temporary)
                (root / 'packaging').mkdir()
                (root / 'packaging/release-notes.md').write_text('Version {VERSION}')
                (root / 'release').mkdir()
                (root / 'release/SHA256SUMS').write_text('synthetic')
                bin_dir = root / 'bin'
                bin_dir.mkdir()
                fake = '''#!/usr/bin/env python3
import json, os, sys
from pathlib import Path
args = sys.argv[1:]
name = Path(sys.argv[0]).name
with open('calls', 'a') as log:
    log.write(name + ' ' + ' '.join(args) + '\\n')
mode = os.environ['TEST_MODE']
if name == 'git':
    sys.exit(128 if mode == 'tag-network-error' else 2)
if name == 'gh' and args[:2] == ['release', 'view']:
    if mode == 'new':
        sys.exit(1)
    print(json.dumps({'isDraft': mode != 'published', 'targetCommitish': ('b' if mode == 'wrong-target' else 'a') * 40}))
if name == 'gh' and args[:2] == ['release', 'upload'] and mode == 'upload-failure':
    sys.exit(1)
if name == 'gh' and args[:2] == ['release', 'edit']:
    if '--notes-file' in args:
        Path('published-notes').write_text(Path(args[args.index('--notes-file') + 1]).read_text())
'''
                for name in ('gh', 'git', 'sha256sum'):
                    path = bin_dir / name
                    path.write_text(fake)
                    path.chmod(0o755)
                result = subprocess.run(['bash', str(script)], cwd=root, capture_output=True,
                                        env=dict(os.environ, PATH=str(bin_dir) + ':' + os.environ['PATH'],
                                                 RELEASE_VERSION='1.0.0', SOURCE_SHA='a' * 40,
                                                 GH_REPO='example/project', TEST_MODE=mode))
                calls = (root / 'calls').read_text()
                publish = mode in ('new', 'resumed')
                self.assertEqual('release create' in calls, mode == 'new')
                self.assertEqual('release edit' in calls, publish)
                self.assertEqual('release upload' in calls, publish or mode == 'upload-failure')
                self.assertEqual(result.returncode == 0, publish or mode == 'published')
                if publish:
                    self.assertEqual((root / 'published-notes').read_text(), 'Version 1.0.0')


if __name__ == '__main__':
    unittest.main()
