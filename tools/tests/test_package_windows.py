"""Audit generated Windows runtime fixtures without executing Windows binaries."""
import importlib.util
from pathlib import Path
import sys
import tempfile
import unittest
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


if __name__ == '__main__':
    unittest.main()
