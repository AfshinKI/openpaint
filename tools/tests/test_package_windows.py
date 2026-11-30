"""Audit generated Windows runtime fixtures without executing Windows binaries."""
import importlib.util
import contextlib
import io
import json
from pathlib import Path, PureWindowsPath
import subprocess
import sys
import tarfile
import tempfile
import unittest
from unittest.mock import Mock, patch
import zipfile
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
SPEC = importlib.util.spec_from_file_location('package_windows', Path(__file__).parents[1] / 'package_windows.py')
PACKAGE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(PACKAGE)


class WindowsPackageTests(unittest.TestCase):
    def capture_kernel(self, image, creation_time=100):
        kernel = Mock()
        kernel.CreateToolhelp32Snapshot.return_value = 33
        def first(snapshot, pointer):
            pointer._obj.th32ProcessID = 101
            pointer._obj.th32ParentProcessID = 1
            return True
        def next_process(snapshot, pointer):
            if pointer._obj.th32ProcessID == 101:
                pointer._obj.th32ProcessID = 102
                pointer._obj.th32ParentProcessID = 101
                return True
            return False
        kernel.Process32FirstW.side_effect = first
        kernel.Process32NextW.side_effect = next_process
        kernel.OpenProcess.side_effect = lambda access, inherit, pid: pid + 1000
        kernel.WaitForSingleObject.return_value = 258
        kernel.GetSystemTimeAsFileTime.side_effect = lambda pointer: setattr(pointer._obj, 'dwLowDateTime', 200)
        def times(handle, created, exited, system, user):
            created._obj.dwLowDateTime = creation_time
            return True
        kernel.GetProcessTimes.side_effect = times
        def image_name(handle, flags, buffer, length):
            buffer.value = str(image)
            return True
        kernel.QueryFullProcessImageNameW.side_effect = image_name
        return kernel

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

    def test_cleanup_retries_transient_lock_and_removes_generated_tree(self):
        with tempfile.TemporaryDirectory() as temporary:
            fixture = Path(temporary) / 'smoke'
            fixture.mkdir()
            (fixture / 'generated.dll').write_bytes(b'generated fixture')
            real_remove = PACKAGE.shutil.rmtree
            attempts = 0
            def transient(path):
                nonlocal attempts
                attempts += 1
                if attempts == 1:
                    raise PermissionError('Generated DLL is still mapped')
                real_remove(path)
            with patch.object(PACKAGE.shutil, 'rmtree', side_effect=transient), \
                 patch.object(PACKAGE.time, 'sleep') as sleep:
                PACKAGE.remove_generated_tree(fixture)
            self.assertEqual(attempts, 2)
            sleep.assert_called_once()
            self.assertFalse(fixture.exists())

    def test_cleanup_permanent_lock_fails_at_deadline(self):
        failure = PermissionError('Generated fixture remains locked')
        with patch.object(PACKAGE.shutil, 'rmtree', side_effect=failure) as remove, \
             patch.object(PACKAGE.time, 'monotonic', side_effect=[0, 0, 10]), \
             patch.object(PACKAGE.time, 'sleep') as sleep:
            with self.assertRaises(PermissionError) as raised:
                PACKAGE.remove_generated_tree(Path('generated-fixture'))
        self.assertIs(raised.exception, failure)
        self.assertEqual(remove.call_count, 2)
        sleep.assert_called_once_with(0.1)

    def test_cleanup_does_not_retry_other_failures(self):
        with patch.object(PACKAGE.shutil, 'rmtree', side_effect=OSError('fixture I/O error')), \
             patch.object(PACKAGE.time, 'sleep') as sleep:
            with self.assertRaises(OSError):
                PACKAGE.remove_generated_tree(Path('generated-fixture'))
        sleep.assert_not_called()

    def test_smoke_handle_waits_share_deadline(self):
        kernel = Mock()
        kernel.WaitForSingleObject.return_value = 0
        with patch.object(PACKAGE.time, 'monotonic', side_effect=[1.0, 7.0]):
            PACKAGE.wait_smoke_processes(kernel, [(101, 'parent'), (102, 'editor')], 10.0)
        self.assertEqual(kernel.WaitForSingleObject.call_args_list,
                         [unittest.mock.call('parent', 9000), unittest.mock.call('editor', 3000)])

    def test_smoke_capture_keeps_exact_descendant_handles(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            kernel = self.capture_kernel(root / 'app/openpaint.exe')
            with patch.object(PACKAGE.ctypes, 'get_last_error', return_value=18, create=True):
                handles = PACKAGE.capture_smoke_processes(kernel, 101, root)
            self.assertEqual(handles, [(101, 1101), (102, 1102)])
            kernel.CloseHandle.assert_called_once_with(33)

    def test_smoke_capture_rejects_pid_reuse_and_foreign_images(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            for image, created, error in ((root / 'openpaint.exe', 201, 'PID changed'),
                                           (root.parent / 'foreign.exe', 100, 'outside')):
                with self.subTest(error=error):
                    kernel = self.capture_kernel(image, created)
                    with patch.object(PACKAGE.ctypes, 'get_last_error', return_value=18, create=True):
                        with self.assertRaisesRegex(ValueError, error) as raised:
                            PACKAGE.capture_smoke_processes(kernel, 101, root)
                    if error == 'outside':
                        details = json.loads(str(raised.exception).split(': ', 1)[1])
                        self.assertEqual(details, {'root_pid': 101, 'pid': 101,
                            'parent_pid': 1, 'queried_image': str(image),
                            'canonical_image': str(image.resolve()),
                            'canonical_package_root': str(root.resolve())})
                    self.assertEqual(kernel.CloseHandle.call_args_list,
                                     [unittest.mock.call(33), unittest.mock.call(1101)])

    def test_smoke_namespace_alias_requires_matching_directory_identity(self):
        root = PureWindowsPath('C:/generated/package')
        image = PureWindowsPath('//?/C:/generated/package/app/openpaint.exe')
        self.assertFalse(image.is_relative_to(root))
        with patch.object(PACKAGE.os.path, 'samefile',
                          side_effect=lambda parent, package: parent == image.parents[1] and package == root) as samefile:
            self.assertTrue(PACKAGE.smoke_image_in_package(image, root))
        self.assertEqual(samefile.call_count, 2)
        with patch.object(PACKAGE.os.path, 'samefile', return_value=False):
            self.assertFalse(PACKAGE.smoke_image_in_package(image, root))
        with patch.object(PACKAGE.os.path, 'samefile', side_effect=PermissionError):
            self.assertFalse(PACKAGE.smoke_image_in_package(image, root))

    def test_smoke_capture_skips_exited_handles_before_querying_images(self):
        kernel = self.capture_kernel(Path('unused'))
        kernel.WaitForSingleObject.return_value = 0
        with patch.object(PACKAGE.ctypes, 'get_last_error', return_value=18, create=True):
            self.assertEqual(PACKAGE.capture_smoke_processes(kernel, 101, Path('unused')), [])
        self.assertEqual(kernel.CloseHandle.call_count, 3)
        kernel.GetProcessTimes.assert_not_called()
        kernel.QueryFullProcessImageNameW.assert_not_called()

    def test_smoke_handle_timeout_fails_and_closes_all_handles(self):
        kernel = Mock()
        kernel.WaitForSingleObject.side_effect = [0, 258]
        process = Mock(pid=101)
        handles = [(101, 'parent'), (102, 'editor')]
        with patch.object(PACKAGE, 'windows_process_api', return_value=kernel), \
             patch.object(PACKAGE, 'capture_smoke_processes', return_value=handles), \
             patch.object(PACKAGE.subprocess, 'run', return_value=subprocess.CompletedProcess([], 0)) as run:
            with self.assertRaises(TimeoutError):
                PACKAGE.terminate_smoke_tree(process, Path('generated-package'))
        self.assertEqual(run.call_args.args[0], ['taskkill', '/PID', '101', '/T', '/F'])
        self.assertEqual(kernel.CloseHandle.call_args_list,
                         [unittest.mock.call('parent'), unittest.mock.call('editor')])

    def test_smoke_already_exited_tree_can_explain_taskkill_failure(self):
        kernel = Mock()
        kernel.WaitForSingleObject.return_value = 0
        process = Mock(pid=101)
        with patch.object(PACKAGE, 'windows_process_api', return_value=kernel), \
             patch.object(PACKAGE, 'capture_smoke_processes', return_value=[(101, 'parent'), (102, 'editor')]), \
             patch.object(PACKAGE.subprocess, 'run', return_value=
                          subprocess.CompletedProcess([], 128, stderr='generated process already exited')), \
             contextlib.redirect_stdout(io.StringIO()) as output:
            PACKAGE.terminate_smoke_tree(process, Path('generated-package'))
        self.assertEqual(kernel.WaitForSingleObject.call_count, 2)
        self.assertEqual(kernel.CloseHandle.call_count, 2)
        self.assertIn('all captured smoke processes have exited', output.getvalue())

    def test_smoke_capture_failure_still_terminates_exact_fixture_root(self):
        process = Mock(pid=101)
        with patch.object(PACKAGE, 'windows_process_api', return_value=Mock()), \
             patch.object(PACKAGE, 'capture_smoke_processes', side_effect=ValueError('foreign image')), \
             patch.object(PACKAGE.subprocess, 'run', return_value=subprocess.CompletedProcess([], 0)) as run:
            with self.assertRaisesRegex(ValueError, 'foreign image'):
                PACKAGE.terminate_smoke_tree(process, Path('generated-package'))
        self.assertEqual(run.call_args.args[0], ['taskkill', '/PID', '101', '/T', '/F'])
        process.wait.assert_called_once()


if __name__ == '__main__':
    unittest.main()
