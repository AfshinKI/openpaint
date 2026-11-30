#!/usr/bin/env python3
"""Stage, audit and test Windows x64 ZIP/installer candidates; never publish."""
from __future__ import annotations
import argparse
import json
import os
from pathlib import Path
import platform
import re
import shutil
import subprocess
import tarfile
import tempfile
import zipfile

from package_appimage import digest, fetch, license_files, public_tar_info

ROOT = Path(__file__).resolve().parents[1]
VERSION = re.compile(r'(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)(?:-[0-9A-Za-z]+(?:[.-][0-9A-Za-z]+)*)?')
REQUIRED = ['openpaint.exe', 'Qt6Core.dll', 'Qt6Gui.dll', 'Qt6Qml.dll', 'Qt6Quick.dll',
            'Qt6Widgets.dll', 'Qt6PrintSupport.dll', 'Qt6Svg.dll', 'Qt6Network.dll',
            'platforms/qwindows.dll', 'imageformats/qtiff.dll', 'imageformats/qico.dll',
            'imageformats/qwebp.dll', 'printsupport/windowsprintersupport.dll',
            'vcruntime140.dll', 'msvcp140.dll', 'zlib1.dll']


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
    if not any(name in files for name in ('archive.dll', 'libarchive.dll')):
        raise ValueError('Missing Windows libarchive runtime')
    if not any(name.startswith('qml/qtquick/') for name in files):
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


def isolated_environment():
    system = Path(os.environ['SystemRoot'])
    env = dict(os.environ, PATH=str(system / 'System32') + os.pathsep + str(system),
               QT_QPA_PLATFORM='offscreen', QT_QUICK_BACKEND='software')
    for name in ('QT_PLUGIN_PATH', 'QML2_IMPORT_PATH', 'QML_IMPORT_PATH', 'QT_QPA_PLATFORM_PLUGIN_PATH'):
        env.pop(name, None)
    return env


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
            process.terminate()
            process.wait(timeout=10)
        output.seek(0)
        messages = output.read().decode(errors='replace').lower()
        if any(message in messages for message in ('failed to load component', 'module is not installed',
                                                   'could not load the qt platform plugin', 'is not a type')):
            raise ValueError('Windows deployed QML/runtime failed to load')


def lifecycle(installer, portable, version):
    with tempfile.TemporaryDirectory(prefix='openpaint-install-') as temporary:
        root = Path(temporary)
        install = root / 'installed'
        artwork = root / 'generated-artwork.bin'
        artwork.write_bytes(b'generated fixture retained outside installation')
        command = [str(installer), '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART', '/SP-', '/DIR=' + str(install)]
        for _ in range(2):
            subprocess.run(command, check=True, timeout=120)
            smoke(install / 'openpaint.exe', version)
        subprocess.run([str(install / 'unins000.exe'), '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART'],
                       check=True, timeout=120)
        if (install / 'openpaint.exe').exists() or artwork.read_bytes() != b'generated fixture retained outside installation':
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
    shutil.copyfile(args.build / 'openpaint.exe', stage / 'openpaint.exe')
    for dll in (args.installed / 'x64-windows/bin').glob('*.dll'):
        shutil.copy2(dll, stage / dll.name)
    for kind in ('imageformats', 'printsupport'):
        destination = stage / kind
        destination.mkdir()
        for plugin in (args.qt / 'plugins' / kind).glob('*.dll'):
            if not plugin.stem.endswith('d'):
                shutil.copy2(plugin, destination / plugin.name)
    subprocess.run([str(args.qt / 'bin/windeployqt.exe'), '--release', '--no-compiler-runtime',
                    '--qmldir', str(ROOT / 'qml'), '--dir', str(stage),
                    str(stage / 'openpaint.exe')], check=True)
    redist = Path(os.environ['VCToolsRedistDir']) / 'x64/Microsoft.VC143.CRT'
    if not redist.is_dir():
        raise ValueError('Designated Visual C++ redistributable CRT directory is unavailable')
    for dll in redist.glob('*.dll'):
        shutil.copy2(dll, stage / dll.name)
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
        license_files(source, notices / source.name)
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
    audit_imports(stage, shutil.which('dumpbin.exe') or 'dumpbin.exe')
    prefixes = [str(ROOT).encode(), str(ROOT).encode('utf-16le')]
    records = audit(stage, prefixes)
    smoke(stage / 'openpaint.exe', args.version)
    portable = public / (stage.name + '-portable.zip')
    portable_zip(stage, portable)
    subprocess.run([str(args.iscc), '/DSourceDir=' + str(stage), '/DOutputDir=' + str(public),
                    '/DAppVersion=' + args.version, '/DVersionCore=' + core,
                    str(ROOT / 'packaging/windows/OpenPaint.iss')], check=True)
    installer = public / f'OpenPaint-{args.version}-windows-x64-setup.exe'
    lifecycle(installer, portable, args.version)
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
