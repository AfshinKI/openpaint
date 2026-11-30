#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise the native Windows launcher in generated, isolated installations."""
import argparse
import ctypes
from ctypes import wintypes
import json
from pathlib import Path
import shutil
import subprocess
import tempfile
import time


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--launcher', type=Path, required=True)
    parser.add_argument('--probe', type=Path, required=True)
    args = parser.parse_args()
    kernel = ctypes.WinDLL('kernel32', use_last_error=True)
    kernel.CreateFileW.argtypes = [wintypes.LPCWSTR, wintypes.DWORD, wintypes.DWORD,
                                  wintypes.LPVOID, wintypes.DWORD, wintypes.DWORD, wintypes.HANDLE]
    kernel.CreateFileW.restype = wintypes.HANDLE
    kernel.CloseHandle.argtypes = [wintypes.HANDLE]
    kernel.CreateMutexW.argtypes = [wintypes.LPVOID, wintypes.BOOL, wintypes.LPCWSTR]
    kernel.CreateMutexW.restype = wintypes.HANDLE
    kernel.GetShortPathNameW.argtypes = [wintypes.LPCWSTR, wintypes.LPWSTR, wintypes.DWORD]
    kernel.GetShortPathNameW.restype = wintypes.DWORD
    invalid = wintypes.HANDLE(-1).value
    with tempfile.TemporaryDirectory(prefix='openpaint-launcher-') as temporary:
        root = Path(temporary) / 'Unicode \u03b1\u6f22\u00e9 with spaces'
        root.mkdir()
        launcher = root / 'openpaint.exe'
        shutil.copy2(args.launcher, launcher)
        app = root / 'app'
        app.mkdir()
        shutil.copy2(args.probe, app / 'openpaint.exe')
        marker = {'schema': 1, 'version': '2.2.0-dev.123', 'architecture': 'x64', 'platform': 'windows'}
        (root / 'openpaint-portable.json').write_text(json.dumps(marker), encoding='utf-8')

        def run(*arguments):
            return subprocess.run([str(launcher), *arguments], capture_output=True, text=True,
                                  encoding='utf-8', timeout=15, check=False)

        baseline = run('--version')
        assert baseline.returncode == 0, baseline.stderr
        assert baseline.stdout == 'OpenPaint launcher probe\n', baseline.stdout
        # Windows preserves the executable path spelling used by its caller.
        # A DOS alias must work without permitting a junction outside the root.
        short_path = ctypes.create_unicode_buffer(32768)
        length = kernel.GetShortPathNameW(str(launcher), short_path, len(short_path))
        assert 0 < length < len(short_path), 'Could not resolve the generated launcher alias'
        alias = subprocess.run([short_path.value, '--version'], capture_output=True, text=True,
                               encoding='utf-8', timeout=15, check=False)
        assert alias.returncode == 0, alias.stderr
        assert alias.stdout == baseline.stdout

        junction = Path(temporary) / 'installation-junction'
        subprocess.run(['cmd.exe', '/d', '/c', 'mklink', '/J', str(junction), str(root)],
                       capture_output=True, check=True)
        try:
            redirected = subprocess.run([str(junction / 'openpaint.exe'), '--version'],
                                        capture_output=True, text=True, encoding='utf-8',
                                        timeout=15, check=False)
            assert redirected.returncode != 0, 'Installation junction was accepted'
        finally:
            junction.rmdir()
        values = ['a b.png', 'quote"value', 'C:\\folder\\', '\u03b1\u6f22\u00e9.png', '']
        forwarded = run(*values)
        assert forwarded.returncode == 0, forwarded.stderr
        assert forwarded.stdout.splitlines() == ['arg=' + value for value in values]
        assert not (root / '.openpaint-updates').exists()

        # Invalid installation metadata fails closed without a modal for CLI calls.
        marker['platform'] = 'linux'
        (root / 'openpaint-portable.json').write_text(json.dumps(marker), encoding='utf-8')
        assert run('--version').returncode != 0
        marker.update(platform='windows', version='3.0.0')
        (root / 'openpaint-portable.json').write_text(json.dumps(marker), encoding='utf-8')
        updates = root / '.openpaint-updates'
        updates.mkdir()

        def slot(version, suffix, mode='healthy'):
            name = f'v{version}-{suffix}'
            directory = updates / name / 'app'
            directory.mkdir(parents=True)
            shutil.copy2(args.probe, directory / 'openpaint.exe')
            (directory / 'mode.txt').write_text(mode, encoding='ascii')
            return name

        def pointer(name, value):
            (updates / name).write_text(value + '\n', encoding='ascii')

        healthy = slot('3.0.1', '0123456789abcdef')
        pointer('current', healthy)
        pointer('previous', '')
        assert run('generated.png').returncode == 0
        assert (updates / 'current').read_text().strip() == healthy
        assert not list(updates.glob('health-*'))

        # A child exiting before the first-frame handshake returns to previous.
        failed = slot('3.0.2', 'fedcba9876543210', 'fail')
        pointer('current', failed)
        pointer('previous', healthy)
        fallback = run('generated.png')
        assert fallback.returncode == 0, fallback.stderr
        assert fallback.stdout == 'arg=generated.png\n'
        assert (updates / 'current').read_text().strip() == healthy
        assert (updates / 'previous').read_text().strip() == ''
        assert (updates / 'failed-version').read_text().strip() == '3.0.2'

        # Failure to create the child also rolls back to the baseline package.
        missing = 'v3.0.3-1111111111111111'
        (updates / missing / 'app').mkdir(parents=True)
        pointer('current', missing)
        pointer('previous', '')
        assert run('fallback.png').returncode == 0
        assert (updates / 'current').read_text().strip() == ''
        assert (updates / 'failed-version').read_text().strip() == '3.0.3'

        # Malformed paths are never interpreted as candidate executables.
        pointer('current', '..\\outside')
        assert run('--version').returncode == 0

        held = slot('3.0.4', '2222222222222222', 'hold')
        pointer('current', held)
        process = subprocess.Popen([str(launcher), 'lease.png'], stdout=subprocess.PIPE,
                                   stderr=subprocess.PIPE, text=True, encoding='utf-8')
        try:
            def healthy_marker():
                for path in updates.glob('health-*'):
                    try:
                        if path.read_bytes() == b'ready\n':
                            return True
                    except OSError:
                        pass  # The child may still be flushing its private marker.
                return False

            deadline = time.monotonic() + 8
            while not healthy_marker():
                assert process.poll() is None, 'Launcher exited before the probe was ready'
                assert time.monotonic() < deadline, 'Probe handshake timed out'
                time.sleep(.02)
            # Cleanup's exclusive lease open must fail for the whole child lifetime.
            lease = kernel.CreateFileW(str(updates / held / '.use.lock'), 0xC0000000, 0,
                                       None, 3, 0x80, None)
            if lease != invalid:
                kernel.CloseHandle(lease)
                raise AssertionError('Running version lease did not block cleanup')
            assert ctypes.get_last_error() in (32, 33)
            # A second healthy CLI launch shares the lease, rather than excluding it.
            assert run('--version').returncode == 0
        finally:
            (updates / held / 'app' / 'release').touch()
            stdout, stderr = process.communicate(timeout=12)
        assert process.returncode == 0, stderr
        assert stdout == 'arg=lease.png\n'
        lease = kernel.CreateFileW(str(updates / held / '.use.lock'), 0xC0000000, 0,
                                   None, 3, 0x80, None)
        assert lease != invalid, 'Lease was not released after the child exited'
        kernel.CloseHandle(lease)

        # Manual setup holds Installing before checking Editor. New launches refuse.
        maintenance = kernel.CreateMutexW(None, False, 'Local\\OpenPaint.Installing')
        assert maintenance
        try:
            blocked = run('--version')
            assert blocked.returncode != 0
            assert 'setup finishes' in blocked.stderr
        finally:
            kernel.CloseHandle(maintenance)
    print('Windows launcher lifecycle checks passed (generated probe child only).')


if __name__ == '__main__':
    main()
