#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Generated signed bundles test staging, native activation and Finder opening."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import plistlib
import shutil
import signal
import stat
import subprocess
import sys
import tempfile
import time
import zipfile


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--launcher', type=Path, required=True)
    parser.add_argument('--probe', type=Path, required=True)
    parser.add_argument('--stage', type=Path, required=True)
    args = parser.parse_args()
    previous_umask = os.umask(0o077)
    try:
        with tempfile.TemporaryDirectory(prefix='openpaint-mac-update-') as temporary:
            base = Path(temporary).resolve()
            installed = base / 'Unicode \u03b1\u6f22\u00e9'
            installed.mkdir(mode=0o700)
            root = installed / 'OpenPaint.app'
            state = installed / '.OpenPaint.app.openpaint-updates'

            def communicate(process, timeout, preserve_error=False):
                try:
                    return process.communicate(timeout=timeout)
                except subprocess.TimeoutExpired:
                    # Every directly spawned test command has its own session;
                    # cleanup can only reach this generated process tree.
                    try:
                        os.killpg(process.pid, signal.SIGTERM)
                    except ProcessLookupError:
                        pass
                    try:
                        output = process.communicate(timeout=3)
                    except subprocess.TimeoutExpired:
                        try:
                            os.killpg(process.pid, signal.SIGKILL)
                        except ProcessLookupError:
                            pass
                        output = process.communicate(timeout=3)
                    if not preserve_error:
                        raise
                    return output

            def command(*values, expected=0, timeout=25):
                process = subprocess.Popen([str(value) for value in values], stdout=subprocess.PIPE,
                                           stderr=subprocess.PIPE, text=True, encoding='utf-8',
                                           start_new_session=True)
                stdout, stderr = communicate(process, timeout)
                result = subprocess.CompletedProcess(values, process.returncode, stdout, stderr)
                assert result.returncode == expected, (values, result.returncode,
                                                       result.stdout, result.stderr)
                return result

            def version(app):
                return json.loads((app / 'Contents/Resources/openpaint-update.json').read_text())['version']

            def fixture(path, number, mode='healthy', faulty_bootstrap=False):
                macos = path / 'Contents/MacOS'
                resources = path / 'Contents/Resources'
                macos.mkdir(parents=True)
                resources.mkdir()
                shutil.copy2(args.probe if faulty_bootstrap else args.launcher, macos / 'OpenPaint')
                shutil.copy2(args.probe, macos / 'OpenPaintEditor')
                marker = dict(schema=1, version=number, architecture='arm64', platform='macos')
                (resources / 'openpaint-update.json').write_text(json.dumps(marker), encoding='utf-8')
                (resources / 'mode.txt').write_text(mode, encoding='ascii')
                info = dict(CFBundleIdentifier='io.github.AfshinKI.OpenPaint',
                            CFBundleExecutable='OpenPaint', CFBundleName='OpenPaint',
                            CFBundlePackageType='APPL', CFBundleShortVersionString=number.split('-')[0],
                            CFBundleVersion=number.split('-')[0], OpenPaintVersion=number,
                            LSMinimumSystemVersion='14.4')
                (path / 'Contents/Info.plist').write_bytes(plistlib.dumps(info))
                # Exercise an ordinary relative framework-style internal symlink.
                (resources / 'mode-link').symlink_to('mode.txt')
                for child in [path, *path.rglob('*')]:
                    if not child.is_symlink():
                        child.chmod(0o755 if child.is_dir() or child.parent == macos else 0o644)
                command('/usr/bin/codesign', '--force', '--deep', '--sign', '-', path)
                command('/usr/bin/codesign', '--verify', '--deep', '--strict', path)

            def archive(app, name):
                target = base / name
                with zipfile.ZipFile(target, 'w', zipfile.ZIP_DEFLATED) as output:
                    for path in [app, *sorted(app.rglob('*'))]:
                        relative = 'OpenPaint.app' + ('/' + path.relative_to(app).as_posix()
                                                     if path != app else '')
                        info = zipfile.ZipInfo(relative + ('/' if path.is_dir() and not path.is_symlink() else ''))
                        info.create_system = 3
                        info.external_attr = path.lstat().st_mode << 16
                        if path.is_symlink():
                            data = os.readlink(path).encode()
                        else:
                            data = b'' if path.is_dir() else path.read_bytes()
                        output.writestr(info, data)
                return target

            def make_archive(number, mode='healthy'):
                path = base / number / 'OpenPaint.app'
                fixture(path, number, mode)
                return archive(path, number + '.zip')

            def stage(package, number, extra=None, expected=0):
                values = [args.stage, package, number, root]
                if extra:
                    values.append(extra)
                return command(*values, expected=expected)

            fixture(root, '3.0.0', 'hold')
            executable = root / 'Contents/MacOS/OpenPaint'
            assert command(executable, '--version').stdout == 'OpenPaint 3.0.0\n'
            package = make_archive('3.0.1')
            stage(package, '3.0.1', 'bad-hash', expected=1)
            stage(package, '3.0.1', 'cancel', expected=1)
            assert version(root) == '3.0.0'
            process = subprocess.Popen([str(executable), 'existing-generated.png'],
                                       stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                       text=True, encoding='utf-8', start_new_session=True)
            try:
                deadline = time.monotonic() + 12
                while not (state / 'probe-events.txt').exists():
                    assert process.poll() is None
                    assert time.monotonic() < deadline
                    time.sleep(.05)
                stage(package, '3.0.1')
                assert version(root) == '3.0.0', 'Staging changed a running application'
                pending = (state / 'pending').read_text().strip()
                assert pending == 'v3.0.1-' + hashlib.sha256(package.read_bytes()).hexdigest()[:16]
                # CLI startup shares the running lease and cannot activate the pending bundle.
                assert command(executable, '--version').stdout == 'OpenPaint 3.0.0\n'
                command(state / pending / 'OpenPaint.app/Contents/MacOS/OpenPaint',
                        '--version', expected=1)
            finally:
                pending_error = sys.exc_info()[0] is not None
                release_error = None
                try:
                    (state / 'release').touch()
                except OSError as error:
                    release_error = error
                stdout, stderr = communicate(process, 15,
                                             preserve_error=pending_error or release_error is not None)
                if release_error and not pending_error:
                    raise release_error
            assert process.returncode == 0, (process.returncode, stdout, stderr)
            assert stdout == 'arg=existing-generated.png\n', (stdout, stderr,
                (state / 'probe-events.txt').read_text())
            (state / 'release').unlink()

            values = ['a b.png', 'quote"value', '\u03b1\u6f22\u00e9.png', '']
            forwarded = command(executable, *values)
            assert forwarded.stdout.splitlines() == ['arg=' + value for value in values], (
                forwarded.stdout, forwarded.stderr, values)
            assert version(root) == '3.0.1'
            assert not (state / 'activating').read_text().strip()
            previous = (state / 'previous').read_text().strip()
            assert version(state / previous / 'OpenPaint.app') == '3.0.0'
            command('/usr/bin/codesign', '--verify', '--deep', '--strict', root)

            bad = make_archive('3.0.2', 'fail')
            stage(bad, '3.0.2')
            command(executable, 'rollback-generated.png')
            assert version(root) == '3.0.1'
            assert (state / 'failed-version').read_text().strip() == '3.0.2'

            interrupted = make_archive('3.0.3')
            stage(interrupted, '3.0.3')
            command(args.probe, '--prepare-only', root)
            assert version(root) == '3.0.3'
            # No first-frame confirmation: the next launch must restore the prior bundle.
            command(executable)
            assert version(root) == '3.0.1'
            assert (state / 'failed-version').read_text().strip() == '3.0.3'

            confirmed = make_archive('3.0.4')
            stage(confirmed, '3.0.4')
            command(args.probe, '--prepare-only', root)
            journal = (state / 'activating').read_text()
            (state / 'confirmed').write_text(journal)
            (state / 'confirmed').chmod(0o600)
            # Simulate a crash after the durable acknowledgement but before journal cleanup.
            command(executable)
            assert version(root) == '3.0.4'

            stage(package, '3.0.1', expected=1)  # No automatic downgrade.
            valid = make_archive('3.0.5')
            with zipfile.ZipFile(valid, 'a') as output:
                output.writestr('../escape', b'unsafe')
            stage(valid, '3.0.5', expected=1)
            tampered = base / 'tampered/OpenPaint.app'
            fixture(tampered, '3.0.6')
            (tampered / 'Contents/Resources/mode.txt').write_text('changed after signing')
            stage(archive(tampered, 'tampered.zip'), '3.0.6', expected=1)

            damaged = make_archive('3.0.7')
            stage(damaged, '3.0.7')
            selected = (state / 'pending').read_text().strip()
            (state / selected / 'OpenPaint.app/Contents/Resources/mode.txt').write_text('damaged')
            command(executable, 'baseline-after-damage.png')
            assert version(root) == '3.0.4', 'Corrupt pending update blocked intact baseline'
            assert (state / 'failed-version').read_text().strip() == '3.0.7'
            assert not (state / 'pending').read_text().strip()

            faulty_bootstrap = base / 'faulty-bootstrap/OpenPaint.app'
            fixture(faulty_bootstrap, '3.0.8', 'bootstrap-fail', faulty_bootstrap=True)
            stage(archive(faulty_bootstrap, 'faulty-bootstrap.zip'), '3.0.8')
            command(executable, 'bootstrap-rollback.png')
            assert version(root) == '3.0.4', 'Editor health hid a broken replacement bootstrapper'
            assert (state / 'failed-version').read_text().strip() == '3.0.8'

            # Native Finder/Open With delivery must pass a local file to a fresh editor child.
            generated = base / 'Finder generated \u03b1.png'
            generated.write_bytes(b'generated test fixture; probe does not decode images')
            log = state / 'probe-events.txt'
            before = log.read_text() if log.exists() else ''
            command('/usr/bin/open', '-n', '-W', '-a', root, generated)
            after = log.read_text()[len(before):]
            assert 'arg=' + str(generated) in after, after
            assert after.count('launch ') == 1, 'Finder request created an extra blank editor'
            command('/usr/bin/codesign', '--verify', '--deep', '--strict', root)
    finally:
        os.umask(previous_umask)
    print('macOS update lifecycle checks passed with generated, ad-hoc-signed probe bundles.')


if __name__ == '__main__':
    main()
