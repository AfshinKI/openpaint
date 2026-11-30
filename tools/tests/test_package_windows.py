"""Audit generated Windows runtime fixtures without executing Windows binaries."""
import importlib.util
import contextlib
import io
import json
from pathlib import Path
import subprocess
import sys
import tarfile
import tempfile
import unittest
from unittest.mock import patch
import zipfile
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
SPEC = importlib.util.spec_from_file_location('package_windows', Path(__file__).parents[1] / 'package_windows.py')
PACKAGE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(PACKAGE)


class WindowsPackageTests(unittest.TestCase):
    def stage(self, root):
        for name in PACKAGE.REQUIRED + ['app/archive.dll', 'app/qml/QtQuick/qmldir']:
            path = root / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(b'generated runtime fixture')

    def test_version_and_injection_rejection(self):
        self.assertEqual(PACKAGE.validate_version('3.0.0-dev.123'), '3.0.0')
        for invalid in ('3.0', 'v3.0.0', '3.0.0\n', '3.0.0/../../x', '3.0.0"/DInjected=x'):
            with self.assertRaises(ValueError):
                PACKAGE.validate_version(invalid)

    def test_required_runtime_inventory(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            self.stage(root)
            records = PACKAGE.audit(root)
            self.assertEqual(len(records), len(PACKAGE.REQUIRED) + 2)
            for required in PACKAGE.REQUIRED + ['app/archive.dll', 'app/qml/QtQuick/qmldir']:
                path = root / required
                saved = path.read_bytes()
                path.unlink()
                with self.assertRaises(ValueError):
                    PACKAGE.audit(root)
                path.write_bytes(saved)

    def test_links_debug_files_and_build_paths_rejected(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            self.stage(root)
            fixture = root / 'generated.pdb'
            fixture.write_bytes(b'debug symbols')
            with self.assertRaisesRegex(ValueError, 'Build-only'):
                PACKAGE.audit(root)
            fixture.unlink()
            (root / 'app/archive.dll').write_bytes(b'generated private-prefix fixture')
            with self.assertRaisesRegex(ValueError, 'Local build path'):
                PACKAGE.audit(root, [b'private-prefix'])
            if sys.platform != 'win32':
                (root / 'escape').symlink_to(root.parent)
                with self.assertRaisesRegex(ValueError, 'symbolic links'):
                    PACKAGE.audit(root)

    def test_portable_retains_single_directory_and_bytes(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            stage = root / 'OpenPaint-3.0.0-windows-x64'
            self.stage(stage)
            output = root / 'portable.zip'
            PACKAGE.portable_zip(stage, output)
            with zipfile.ZipFile(output) as archive:
                self.assertTrue(all(name.startswith(stage.name + '/') for name in archive.namelist()))
                self.assertEqual(archive.read(stage.name + '/openpaint.exe'), b'generated runtime fixture')
            with self.assertRaises(FileExistsError):
                PACKAGE.portable_zip(stage, output)

    def test_notice_index_preserves_original_paths_and_bytes_with_short_names(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            source = root / 'qt-fixture.tar'
            notices = {'source/' + 'deep/' * 50 + 'LICENSE': b'generated license one',
                       'source/other/LICENSE': b'generated license two',
                       'source/duplicate/COPYING': b'generated license one'}
            with tarfile.open(source, 'w') as archive:
                for name, data in notices.items():
                    entry = tarfile.TarInfo(name)
                    entry.size = len(data)
                    archive.addfile(entry, io.BytesIO(data))
                link = tarfile.TarInfo('source/LICENSE-link')
                link.type = tarfile.SYMTYPE
                link.linkname = '/outside'
                archive.addfile(link)
            destination = root / 'licenses/qt'
            PACKAGE.collect_notices(source, destination)
            index = json.loads((destination / 'index.json').read_text())
            self.assertEqual(index['source_archive'], source.name)
            self.assertEqual(len(index['notices']), len(notices))
            for record in index['notices']:
                output = destination / record['file']
                self.assertEqual(output.read_bytes(), notices[record['original_path']])
                self.assertEqual(PACKAGE.digest(output), record['sha256'])
                self.assertLess(len(output.relative_to(root).as_posix()), 90)
            self.assertEqual(len(list(destination.glob('*.txt'))), 2)

    def test_installer_failure_prints_and_retains_unicode_log(self):
        with tempfile.TemporaryDirectory() as temporary:
            diagnostics = Path(temporary)
            def fail(command, **kwargs):
                self.assertEqual(kwargs['timeout'], 120)
                log = Path(next(arg[5:] for arg in command if arg.startswith('/LOG=')))
                log.write_bytes('Generated fixture: installation failed\n'.encode('utf-16'))
                return subprocess.CompletedProcess(command, 5)
            output = io.StringIO()
            with patch.object(PACKAGE.subprocess, 'run', side_effect=fail), contextlib.redirect_stdout(output):
                with self.assertRaises(subprocess.CalledProcessError):
                    PACKAGE.run_installer(['setup.exe'], diagnostics, 'initial', check=True, timeout=120)
            self.assertTrue((diagnostics / 'initial.log').is_file())
            self.assertIn('Generated fixture: installation failed', output.getvalue())


if __name__ == '__main__':
    unittest.main()
