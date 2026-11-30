#!/usr/bin/env python3
"""Stage, audit and test Windows x64 ZIP/installer candidates; never publish."""
from __future__ import annotations
import argparse
from contextlib import contextmanager
import ctypes
from ctypes import wintypes
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import shutil
import subprocess
import tarfile
import tempfile
import time
import zipfile

from package_appimage import digest, fetch, public_tar_info

ROOT = Path(__file__).resolve().parents[1]
VERSION = re.compile(r'(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)(?:-[0-9A-Za-z]+(?:[.-][0-9A-Za-z]+)*)?')
REQUIRED = ['openpaint.exe', 'Qt6Core.dll', 'Qt6Gui.dll', 'Qt6Qml.dll', 'Qt6Quick.dll',
            'Qt6Widgets.dll', 'Qt6PrintSupport.dll', 'Qt6Svg.dll', 'Qt6Network.dll',
            'platforms/qwindows.dll', 'imageformats/qtiff.dll', 'imageformats/qico.dll',
            'imageformats/qwebp.dll',
            'tls/qschannelbackend.dll',
            'vcruntime140.dll', 'msvcp140.dll', 'libz.dll']
REQUIRED = ['openpaint.exe', 'openpaint-portable.json'] + ['app/' + name for name in REQUIRED]
# Qt 6.12 compiles the Windows printer engine into Qt6PrintSupport.dll; unlike
# Linux CUPS there is no separate windowsprintersupport plugin to deploy.


def validate_version(version):
    if not VERSION.fullmatch(version):
        raise ValueError('Invalid Windows package version')
    return version.split('-', 1)[0]


def audit(stage, private_prefixes=()):
    records = []
    files = {p.relative_to(stage).as_posix().lower(): p for p in stage.rglob('*') if p.is_file()}
    for required in REQUIRED:
        if required.lower() not in files:
            raise ValueError('Missing Windows runtime component: ' + required)
    if not any(name in files for name in ('app/archive.dll', 'app/libarchive.dll')):
        raise ValueError('Missing Windows libarchive runtime')
    if not any(name.startswith('app/qml/qtquick/') for name in files):
        raise ValueError('Missing deployed QtQuick QML modules')
    for path in sorted(stage.rglob('*')):
        if path.is_symlink():
            raise ValueError('Windows package must not contain symbolic links')
        if not path.is_file():
            continue
        if path.suffix.lower() in ('.pdb', '.lib', '.obj'):
            raise ValueError('Build-only file in Windows runtime')
        data = path.read_bytes()
        if any(prefix and prefix in data for prefix in private_prefixes):
            raise ValueError('Local build path in Windows runtime: ' + path.relative_to(stage).as_posix())
        records.append({'path': path.relative_to(stage).as_posix(), 'bytes': len(data), 'sha256': digest(path)})
    return records


def audit_gui_subsystems(stage):
    # Read only bounded PE headers; both entrypoints must use the GUI subsystem.
    # A hidden console still creates a conhost process outside the package.
    for relative in ('openpaint.exe', 'app/openpaint.exe'):
        with (stage / relative).open('rb') as stream:
            dos = stream.read(64)
            if len(dos) != 64 or dos[:2] != b'MZ':
                raise ValueError('Invalid Windows DOS header: ' + relative)
            offset = int.from_bytes(dos[60:64], 'little')
            if not 64 <= offset <= 1024 * 1024:
                raise ValueError('Invalid Windows PE header offset: ' + relative)
            stream.seek(offset)
            header = stream.read(24)
            if (len(header) != 24 or header[:4] != b'PE\0\0'
                    or int.from_bytes(header[4:6], 'little') != 0x8664):
                raise ValueError('Invalid Windows x64 PE header: ' + relative)
            optional_size = int.from_bytes(header[20:22], 'little')
            if not 112 <= optional_size <= 4096:
                raise ValueError('Invalid Windows optional header size: ' + relative)
            optional = stream.read(optional_size)
            if len(optional) != optional_size or int.from_bytes(optional[:2], 'little') != 0x20B:
                raise ValueError('Invalid Windows PE32+ optional header: ' + relative)
            subsystem = int.from_bytes(optional[68:70], 'little')
            if subsystem != 2:  # IMAGE_SUBSYSTEM_WINDOWS_GUI
                raise ValueError(f'Windows executable must use GUI subsystem: {relative} (got {subsystem})')


def audit_imports(stage, dumpbin):
    available = {p.name.lower() for p in stage.rglob('*.dll')}
    system = Path(os.environ['SystemRoot']) / 'System32'
    for path in sorted(stage.rglob('*')):
        if path.suffix.lower() not in ('.dll', '.exe'):
            continue
        output = subprocess.check_output([str(dumpbin), '/DEPENDENTS', str(path)], text=True)
        for dependency in re.findall(r'^\s+([A-Za-z0-9_.-]+\.dll)\s*$', output, re.MULTILINE | re.IGNORECASE):
            name = dependency.lower()
            if name in available or name.startswith(('api-ms-win-', 'ext-ms-win-')) or (system / name).is_file():
                continue
            raise ValueError('Unbundled Windows dependency: ' + dependency)


def portable_zip(stage, output):
    with zipfile.ZipFile(output, 'x', compression=zipfile.ZIP_DEFLATED, compresslevel=9) as archive:
        for path in sorted(stage.rglob('*')):
            if path.is_symlink():
                raise ValueError('Refusing link in portable ZIP')
            if path.is_file():
                archive.write(path, stage.name + '/' + path.relative_to(stage).as_posix())


def collect_notices(archive, destination):
    """Keep every notice byte and original path without deep installed paths."""
    destination.mkdir(parents=True, exist_ok=True)
    records = []
    with tarfile.open(archive) as source:
        for member in source:
            path = Path(member.name)
            if path.is_absolute() or '..' in path.parts:
                raise ValueError('Unsafe source archive path')
            name = path.name.lower()
            if not member.isfile() or not (name.startswith(('license', 'copying')) or name == 'qt_attribution.json'):
                continue
            if member.size > 4 * 1024 * 1024:
                raise ValueError('Oversized license file')
            with source.extractfile(member) as content:
                data = content.read()
            checksum = hashlib.sha256(data).hexdigest()
            filename = checksum + '.txt'
            (destination / filename).write_bytes(data)
            records.append({'original_path': member.name, 'file': filename,
                            'sha256': checksum, 'bytes': len(data)})
    (destination / 'index.json').write_text(json.dumps(
        {'source_archive': archive.name, 'notices': records}, indent=2) + '\n', encoding='utf-8')


def run_installer(command, diagnostics, name, *, check=False, timeout=60):
    diagnostics.mkdir(parents=True, exist_ok=True)
    log = diagnostics / (name + '.log')
    result = None
    try:
        result = subprocess.run([*command, '/LOG=' + str(log)], timeout=timeout)
    finally:
        if result is None or result.returncode != 0:
            print('Installer diagnostic: ' + name, flush=True)
            if log.is_file():
                data = log.read_bytes()
                encoding = 'utf-16' if data.startswith((b'\xff\xfe', b'\xfe\xff')) else 'utf-8-sig'
                print('\n'.join(data.decode(encoding, errors='replace').splitlines()[-160:]), flush=True)
            else:
                print('The installer did not create its requested log.', flush=True)
    if check:
        result.check_returncode()
    return result


def isolated_environment():
    system = Path(os.environ['SystemRoot'])
    env = dict(os.environ, PATH=str(system / 'System32') + os.pathsep + str(system),
               QT_QPA_PLATFORM='windows', QT_QUICK_BACKEND='software')
    for name in ('QT_PLUGIN_PATH', 'QML2_IMPORT_PATH', 'QML_IMPORT_PATH',
                 'QT_QPA_PLATFORM_PLUGIN_PATH', 'QT_QPA_FONTDIR'):
        env.pop(name, None)
    return env


class ProcessEntry(ctypes.Structure):
    _fields_ = [('dwSize', wintypes.DWORD), ('cntUsage', wintypes.DWORD),
                ('th32ProcessID', wintypes.DWORD), ('th32DefaultHeapID', ctypes.c_size_t),
                ('th32ModuleID', wintypes.DWORD), ('cntThreads', wintypes.DWORD),
                ('th32ParentProcessID', wintypes.DWORD), ('pcPriClassBase', wintypes.LONG),
                ('dwFlags', wintypes.DWORD), ('szExeFile', wintypes.WCHAR * 260)]


def windows_process_api():
    kernel = ctypes.WinDLL('kernel32', use_last_error=True)
    kernel.CreateToolhelp32Snapshot.argtypes = [wintypes.DWORD, wintypes.DWORD]
    kernel.CreateToolhelp32Snapshot.restype = wintypes.HANDLE
    for name in ('Process32FirstW', 'Process32NextW'):
        function = getattr(kernel, name)
        function.argtypes = [wintypes.HANDLE, ctypes.POINTER(ProcessEntry)]
        function.restype = wintypes.BOOL
    kernel.OpenProcess.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
    kernel.OpenProcess.restype = wintypes.HANDLE
    kernel.QueryFullProcessImageNameW.argtypes = [wintypes.HANDLE, wintypes.DWORD,
                                                wintypes.LPWSTR, ctypes.POINTER(wintypes.DWORD)]
    kernel.QueryFullProcessImageNameW.restype = wintypes.BOOL
    kernel.GetSystemTimeAsFileTime.argtypes = [ctypes.POINTER(wintypes.FILETIME)]
    kernel.GetSystemTimeAsFileTime.restype = None
    kernel.GetProcessTimes.argtypes = [wintypes.HANDLE] + [ctypes.POINTER(wintypes.FILETIME)] * 4
    kernel.GetProcessTimes.restype = wintypes.BOOL
    kernel.WaitForSingleObject.argtypes = [wintypes.HANDLE, wintypes.DWORD]
    kernel.WaitForSingleObject.restype = wintypes.DWORD
    kernel.TerminateProcess.argtypes = [wintypes.HANDLE, wintypes.UINT]
    kernel.TerminateProcess.restype = wintypes.BOOL
    kernel.CloseHandle.argtypes = [wintypes.HANDLE]
    kernel.CloseHandle.restype = wintypes.BOOL
    return kernel


def smoke_image_in_package(image, package_root):
    if image.is_relative_to(package_root):
        return True
    # Windows realpath retains an input \\?\ prefix, so two canonical strings
    # can name the same directory. Compare directory identity, not prefix text.
    parent = image.parent
    for _ in range(65):
        try:
            if os.path.samefile(parent, package_root):
                return True
        except OSError:
            return False  # An uninspectable ancestor cannot establish ownership.
        if parent.parent == parent:
            return False
        parent = parent.parent
    return False


def capture_smoke_processes(kernel, root_pid, package_root):
    canonical_package = package_root.resolve()
    started = wintypes.FILETIME()
    kernel.GetSystemTimeAsFileTime(ctypes.byref(started))
    snapshot_time = (started.dwHighDateTime << 32) | started.dwLowDateTime
    snapshot = kernel.CreateToolhelp32Snapshot(0x00000002, 0)  # TH32CS_SNAPPROCESS
    if not snapshot or snapshot == ctypes.c_void_p(-1).value:
        raise ctypes.WinError(ctypes.get_last_error())
    parents = {}
    try:
        entry = ProcessEntry()
        entry.dwSize = ctypes.sizeof(entry)
        found = kernel.Process32FirstW(snapshot, ctypes.byref(entry))
        while found:
            parents[entry.th32ProcessID] = entry.th32ParentProcessID
            found = kernel.Process32NextW(snapshot, ctypes.byref(entry))
        if ctypes.get_last_error() != 18:  # ERROR_NO_MORE_FILES
            raise ctypes.WinError(ctypes.get_last_error())
    finally:
        kernel.CloseHandle(snapshot)
    children = {}
    for pid, parent in parents.items():
        children.setdefault(parent, []).append(pid)
    pending = [(root_pid, None)]
    seen = set()
    handles = []
    try:
        for pid, parent_creation in pending:
            if pid in seen:
                continue
            seen.add(pid)
            # Retain terminate/synchronize/query access to this exact process.
            handle = kernel.OpenProcess(0x0001 | 0x00100000 | 0x1000, False, pid)
            if not handle:
                error = ctypes.get_last_error()
                if error == 87:  # Process has already exited; there is no live PID to open.
                    continue
                raise ctypes.WinError(error)
            handles.append((pid, handle))
            state = kernel.WaitForSingleObject(handle, 0)
            if state == 0:
                kernel.CloseHandle(handle)
                handles.pop()
                continue
            if state != 258:
                raise OSError(f'Inspecting smoke process {pid} failed with result {state}')
            creation, exited, system, user = (wintypes.FILETIME() for _ in range(4))
            if not kernel.GetProcessTimes(handle, ctypes.byref(creation), ctypes.byref(exited),
                                          ctypes.byref(system), ctypes.byref(user)):
                error = ctypes.get_last_error()
                if kernel.WaitForSingleObject(handle, 0) == 0:
                    continue
                raise ctypes.WinError(error)
            created = (creation.dwHighDateTime << 32) | creation.dwLowDateTime
            if created > snapshot_time:
                raise ValueError('Smoke descendant PID changed after the process snapshot')
            if parent_creation is not None and created < parent_creation:
                # Creator PIDs survive creator exit and can refer to a newer,
                # unrelated process. Never traverse that stale orphan's branch.
                kernel.CloseHandle(handle)
                handles.pop()
                continue
            path = ctypes.create_unicode_buffer(32768)
            length = wintypes.DWORD(len(path))
            if not kernel.QueryFullProcessImageNameW(handle, 0, path, ctypes.byref(length)):
                error = ctypes.get_last_error()
                if kernel.WaitForSingleObject(handle, 0) == 0:
                    continue  # Already terminated; no image mapping remains to inspect.
                raise ctypes.WinError(error)
            canonical_image = Path(path.value).resolve()
            if not smoke_image_in_package(canonical_image, canonical_package):
                diagnostic = json.dumps({'root_pid': root_pid, 'pid': pid,
                    'parent_pid': parents.get(pid), 'queried_image': path.value,
                    'created': created, 'parent_creation': parent_creation,
                    'snapshot_time': snapshot_time,
                    'canonical_image': str(canonical_image),
                    'canonical_package_root': str(canonical_package)}, ensure_ascii=True)
                raise ValueError('Smoke descendant executable is outside the generated package: ' + diagnostic)
            pending.extend((child, created) for child in sorted(children.get(pid, [])))
        return handles
    except BaseException:
        for _, handle in handles:
            kernel.CloseHandle(handle)
        raise


def wait_smoke_processes(kernel, handles, deadline):
    for pid, handle in handles:
        milliseconds = max(0, int((deadline - time.monotonic()) * 1000))
        result = kernel.WaitForSingleObject(handle, milliseconds)
        if result == 258:  # WAIT_TIMEOUT
            raise TimeoutError(f'Smoke process {pid} did not exit before teardown deadline')
        if result != 0:  # WAIT_OBJECT_0
            raise OSError(f'Waiting for smoke process {pid} failed with result {result}')


def terminate_smoke_tree(process, package_root):
    kernel = windows_process_api()
    handles = []
    try:
        try:
            handles = capture_smoke_processes(kernel, process.pid, package_root)
        except Exception as error:
            # Popen retains its original process handle. Do not reconstruct an
            # unverified tree from PIDs when ownership capture has failed.
            try:
                process.terminate()
                process.wait(timeout=10)
            except Exception as cleanup_error:
                error.add_note(f'Original smoke process cleanup failed: {cleanup_error}')
            raise
        deadline = time.monotonic() + 10
        termination_error = None
        # Stop supervisors before children so a launcher cannot start a rollback
        # replacement after its captured editor is terminated.
        for pid, handle in handles:
            state = kernel.WaitForSingleObject(handle, 0)
            if state == 0:
                continue
            if state != 258:
                termination_error = termination_error or OSError(
                    f'Inspecting smoke process {pid} before termination failed with result {state}')
            elif not kernel.TerminateProcess(handle, 1):
                termination_error = termination_error or ctypes.WinError(ctypes.get_last_error())
        try:
            wait_smoke_processes(kernel, handles, deadline)
            process.wait(timeout=max(0, deadline - time.monotonic()))
        except Exception:
            if termination_error is not None:
                raise termination_error
            raise
        # A concurrent exit can make TerminateProcess fail. Accept it only after
        # every retained handle and the original Popen child prove termination.
    finally:
        for _, handle in handles:
            kernel.CloseHandle(handle)


def smoke(executable, version):
    actual = subprocess.check_output([str(executable), '--version'], env=isolated_environment(), text=True).strip()
    if actual != 'OpenPaint ' + version:
        raise ValueError('Windows deployed version mismatch')
    with tempfile.TemporaryFile() as output:
        process = subprocess.Popen([str(executable)], env=isolated_environment(), stdout=output, stderr=output)
        try:
            try:
                process.wait(timeout=5)
            except subprocess.TimeoutExpired:
                pass
            else:
                raise ValueError('Windows deployed editor exited during startup')
        finally:
            terminate_smoke_tree(process, executable.parent)
        output.seek(0)
        messages = output.read().decode(errors='replace').lower()
        if any(message in messages for message in ('failed to load component', 'module is not installed',
                                                   'could not load the qt platform plugin', 'is not a type')):
            raise ValueError('Windows deployed QML/runtime failed to load')


def remove_generated_tree(path, timeout=10.0):
    # All retained smoke handles have signalled, but OS scanners can still hold
    # a generated DLL briefly after process teardown.
    deadline = time.monotonic() + timeout
    while True:
        try:
            shutil.rmtree(path)
            return
        except PermissionError:
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                raise
            time.sleep(min(0.1, remaining))


@contextmanager
def temporary_install_directory():
    path = Path(tempfile.mkdtemp(prefix='openpaint-install-'))
    try:
        yield path
    finally:
        remove_generated_tree(path)


def lifecycle(installer, portable, version, diagnostics):
    with temporary_install_directory() as temporary:
        root = Path(temporary)
        install = root / 'install-parent/installed'
        artwork = root / 'generated-artwork.bin'
        artwork.write_bytes(b'generated fixture retained outside installation')
        command = [str(installer), '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART', '/SP-', '/DIR=' + str(install)]
        for attempt in range(2):
            run_installer(command, diagnostics, f'install-{attempt}', check=True, timeout=120)
            smoke(install / 'openpaint.exe', version)
            updates = install / '.openpaint-updates'
            if attempt == 0:
                updates.mkdir(exist_ok=True)
                for name in ('current', 'previous', 'failed-version'):
                    (updates / name).write_text('v0.0.1-0123456789abcdef\n')
            elif any((updates / name).exists() for name in ('current', 'previous', 'failed-version')):
                raise ValueError('Manual reinstall did not reset update pointers')
        kernel = ctypes.WinDLL('kernel32', use_last_error=True)
        kernel.CreateMutexW.argtypes = [ctypes.c_void_p, wintypes.BOOL, wintypes.LPCWSTR]
        kernel.CreateMutexW.restype = wintypes.HANDLE
        kernel.CloseHandle.argtypes = [wintypes.HANDLE]
        before = digest(install / 'app/openpaint.exe')
        for index, mutex in enumerate(('Local\\OpenPaint.Editor', 'Local\\OpenPaint.Installing')):
            handle = kernel.CreateMutexW(None, False, mutex)
            if not handle:
                raise ValueError('Cannot create synthetic maintenance guard')
            try:
                refused = run_installer(command, diagnostics, f'mutex-{index}-setup')
                refused_uninstall = run_installer([str(install / 'unins000.exe'), '/VERYSILENT',
                    '/SUPPRESSMSGBOXES', '/NORESTART'], diagnostics, f'mutex-{index}-uninstall')
                if refused.returncode == 0 or refused_uninstall.returncode == 0 or digest(install / 'app/openpaint.exe') != before:
                    raise ValueError('Installer/uninstaller ignored a maintenance guard')
            finally:
                kernel.CloseHandle(handle)
        for redirected, target in ((install, root / 'outside-install-root'),
                                   (install.parent, root / 'outside-install-parent')):
            redirected.rename(target)
            junction_created = False
            try:
                subprocess.run(['cmd', '/c', 'mklink', '/J', str(redirected), str(target)], check=True)
                junction_created = True
                snapshot = {p.relative_to(target).as_posix(): digest(p)
                            for p in target.rglob('*') if p.is_file()}
                refused = run_installer(command, diagnostics, target.name + '-setup')
                refused_uninstall = run_installer([str(install / 'unins000.exe'), '/VERYSILENT',
                    '/SUPPRESSMSGBOXES', '/NORESTART'], diagnostics, target.name + '-uninstall')
                after = {p.relative_to(target).as_posix(): digest(p)
                         for p in target.rglob('*') if p.is_file()}
                if refused.returncode == 0 or refused_uninstall.returncode == 0 or after != snapshot:
                    raise ValueError('Installer/uninstaller followed an installation-ancestry junction')
            finally:
                if junction_created:
                    os.rmdir(redirected)  # Remove only the generated junction.
                target.rename(redirected)
        outside = root / 'outside-update-fixture'
        outside.mkdir()
        (outside / 'keep.bin').write_bytes(b'outside fixture')
        updates = install / '.openpaint-updates'
        shutil.rmtree(updates, ignore_errors=True)
        subprocess.run(['cmd', '/c', 'mklink', '/J', str(updates), str(outside)], check=True)
        try:
            refused = run_installer(command, diagnostics, 'update-junction-setup')
            refused_uninstall = run_installer([str(install / 'unins000.exe'), '/VERYSILENT',
                '/SUPPRESSMSGBOXES', '/NORESTART'], diagnostics, 'update-junction-uninstall')
            if refused.returncode == 0 or refused_uninstall.returncode == 0 or (outside / 'keep.bin').read_bytes() != b'outside fixture':
                raise ValueError('Installer followed an update-directory junction')
        finally:
            os.rmdir(updates)  # Remove the generated junction itself, never its target.
        generated = install / '.openpaint-updates/generated-slot'
        generated.mkdir(parents=True, exist_ok=True)
        (generated / 'fixture.bin').write_bytes(b'generated update fixture')
        run_installer([str(install / 'unins000.exe'), '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART'],
                      diagnostics, 'uninstall', check=True, timeout=120)
        if (install / 'openpaint.exe').exists() or (install / '.openpaint-updates').exists() or artwork.read_bytes() != b'generated fixture retained outside installation':
            raise ValueError('Windows uninstall lifecycle failed')
        with zipfile.ZipFile(portable) as archive:
            archive.extractall(root / 'portable')  # Archive just created and audited in this process.
        smoke(next((root / 'portable').glob('*/openpaint.exe')), version)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--qt', type=Path, required=True)
    parser.add_argument('--build', type=Path, default=ROOT / 'build/windows')
    parser.add_argument('--vcpkg', type=Path, required=True)
    parser.add_argument('--installed', type=Path, required=True)
    parser.add_argument('--version', required=True)
    parser.add_argument('--iscc', type=Path, required=True)
    args = parser.parse_args()
    core = validate_version(args.version)
    if platform.system() != 'Windows' or platform.machine().lower() not in ('amd64', 'x86_64'):
        raise ValueError('Windows x64 packaging requires a native Windows x64 host')
    work = ROOT / 'build/windows-package'
    stage = work / f'OpenPaint-{args.version}-windows-x64'
    public = work / 'public'
    public.mkdir(parents=True, exist_ok=False)
    stage.mkdir()
    runtime = stage / 'app'
    runtime.mkdir()
    shutil.copyfile(args.build / 'openpaint_launcher.exe', stage / 'openpaint.exe')
    shutil.copyfile(args.build / 'openpaint.exe', runtime / 'openpaint.exe')
    (stage / 'openpaint-portable.json').write_text(json.dumps(
        {'schema': 1, 'version': args.version, 'architecture': 'x64', 'platform': 'windows'}) + '\n')
    for dll in (args.installed / 'x64-windows/bin').glob('*.dll'):
        shutil.copy2(dll, runtime / dll.name)
    for kind in ('imageformats', 'printsupport', 'tls'):
        destination = runtime / kind
        destination.mkdir()
        for plugin in (args.qt / 'plugins' / kind).glob('*.dll'):
            debug_variant = plugin.stem.endswith('d') and plugin.with_name(plugin.stem[:-1] + '.dll').exists()
            if not debug_variant and plugin.stem not in ('qopensslbackend', 'qopensslbackendd'):
                shutil.copy2(plugin, destination / plugin.name)
    subprocess.run([str(args.qt / 'bin/windeployqt.exe'), '--release', '--no-compiler-runtime',
                    '--qmldir', str(ROOT / 'qml'), '--dir', str(runtime),
                    str(runtime / 'openpaint.exe')], check=True)
    (runtime / 'tls/qopensslbackend.dll').unlink(missing_ok=True)
    redist = Path(os.environ['VCToolsRedistDir']) / 'x64/Microsoft.VC143.CRT'
    if not redist.is_dir():
        raise ValueError('Designated Visual C++ redistributable CRT directory is unavailable')
    for dll in redist.glob('*.dll'):
        shutil.copy2(dll, runtime / dll.name)
    for name in ('LICENSE', 'README.md', 'CHANGELOG.md'):
        shutil.copyfile(ROOT / name, stage / name)
    shutil.copyfile(ROOT / 'packaging/windows/README.txt', stage / 'WINDOWS-README.txt')
    notices = stage / 'licenses'
    notices.mkdir()
    for package in (args.installed / 'x64-windows/share').iterdir():
        copyright_file = package / 'copyright'
        if copyright_file.is_file():
            shutil.copyfile(copyright_file, notices / (package.name + '-copyright.txt'))
    source_dir = work / 'sources'
    source_dir.mkdir()
    upstream = [entry for entry in json.loads((ROOT / 'packaging/appimage-sources.json').read_text())
                if entry['name'].startswith(('qtbase-', 'qtdeclarative-', 'qtsvg-', 'qtimageformats-'))]
    cache = ROOT / 'build/package-cache'
    cache.mkdir(exist_ok=True)
    for entry in upstream:
        source = fetch(entry, cache)
        shutil.copyfile(source, source_dir / source.name)
        collect_notices(source, notices / entry['name'].split('-everywhere-', 1)[0])
    for source in (args.vcpkg / 'downloads').iterdir():
        if source.is_file() and source.name.endswith(('.tar.gz', '.tar.xz', '.tar.bz2', '.zip', '.tgz')):
            shutil.copyfile(source, source_dir / source.name)
    manifest = json.loads((ROOT / 'packaging/windows/vcpkg.json').read_text())
    vcpkg_commit = subprocess.check_output(['git', '-C', str(args.vcpkg), 'rev-parse', 'HEAD'], text=True).strip()
    if vcpkg_commit != manifest['builtin-baseline']:
        raise ValueError('Windows dependency checkout differs from reviewed baseline')
    subprocess.run(['git', '-C', str(args.vcpkg), 'archive', '--format=tar',
                    '--output=' + str(source_dir / 'vcpkg-build-recipes.tar'), 'HEAD'], check=True)
    subprocess.run(['git', '-C', str(ROOT), 'archive', '--format=tar',
                    '--output=' + str(source_dir / 'openpaint-source.tar'), 'HEAD'], check=True)
    audit_gui_subsystems(stage)
    audit_imports(stage, shutil.which('dumpbin.exe') or 'dumpbin.exe')
    prefixes = [path.encode(encoding) for path in (str(ROOT), ROOT.as_posix())
                for encoding in ('utf-8', 'utf-16le')]
    records = audit(stage, prefixes)
    smoke(stage / 'openpaint.exe', args.version)
    portable = public / (stage.name + '-portable.zip')
    portable_zip(stage, portable)
    subprocess.run([str(args.iscc), '/DSourceDir=' + str(stage), '/DOutputDir=' + str(public),
                    '/DAppVersion=' + args.version, '/DVersionCore=' + core,
                    str(ROOT / 'packaging/windows/OpenPaint.iss')], check=True)
    installer = public / f'OpenPaint-{args.version}-windows-x64-setup.exe'
    lifecycle(installer, portable, args.version, work / 'diagnostics')
    inventory = {'version': args.version, 'source_commit': subprocess.check_output(
        ['git', '-C', str(ROOT), 'rev-parse', 'HEAD'], text=True).strip(),
        'architecture': 'x64', 'qt': '6.12.1', 'vcpkg_commit': vcpkg_commit,
        'signing': 'unsigned; no Authenticode signing',
        'portable_sha256': digest(portable), 'installer_sha256': digest(installer),
        'files': records, 'upstreamSources': upstream,
        'sourceArchives': [{'name': p.name, 'sha256': digest(p)} for p in sorted(source_dir.iterdir())]}
    inventory_file = work / 'windows-inventory.json'
    inventory_file.write_text(json.dumps(inventory, indent=2) + '\n')
    compliance = public / f'OpenPaint-{args.version}-windows-sources-and-notices.tar'
    with tarfile.open(compliance, 'w') as archive:
        for path in (source_dir, notices, inventory_file):
            archive.add(path, arcname=path.name, filter=public_tar_info)
    (public / 'SHA256SUMS').write_text(''.join(f'{digest(p)}  {p.name}\n' for p in sorted(public.iterdir())))
    print('Windows ZIP, installer, runtime audits and install/reinstall/uninstall smoke passed.')


if __name__ == '__main__':
    main()
