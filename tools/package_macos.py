#!/usr/bin/env python3
"""Bundle and audit an already-tested macOS build; never publish or install."""
import argparse
import json
import os
from pathlib import Path
import platform
import plistlib
import re
import shutil
import signal
import stat
import subprocess
import tarfile
import tempfile
import zipfile

from package_appimage import digest, fetch, license_files, public_tar_info

ROOT = Path(__file__).resolve().parents[1]
REQUIRED_RUNTIME = [
    'Contents/MacOS/OpenPaint',
    'Contents/MacOS/OpenPaintEditor',
    'Contents/Resources/openpaint-update.json',
    'Contents/PlugIns/platforms/libqcocoa.dylib',
    'Contents/PlugIns/imageformats/libqtiff.dylib',
    'Contents/PlugIns/imageformats/libqico.dylib',
    *[f'Contents/Frameworks/Qt{module}.framework/Versions/A/Qt{module}'
      for module in ('Svg', 'Widgets', 'PrintSupport')],
]


def prepare_launcher(bundle, launcher, version):
    """Finish bundle metadata before deployment and the final integrity signature."""
    if not re.fullmatch(r'(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)(?:-[A-Za-z0-9]+(?:[.-][A-Za-z0-9]+)*)?', version):
        raise ValueError('Invalid version')
    plist_path = bundle / 'Contents/Info.plist'
    with plist_path.open('rb') as source:
        metadata = plistlib.load(source)
    if (metadata.get('CFBundleIdentifier') != 'io.github.AfshinKI.OpenPaint'
            or metadata.get('CFBundleExecutable') != 'OpenPaint'):
        raise ValueError('Unexpected application bundle identity')
    executable = bundle / 'Contents/MacOS/OpenPaint'
    executable.rename(executable.with_name('OpenPaintEditor'))
    shutil.copy2(launcher, executable)
    executable.chmod(0o755)
    # Apple's standard version keys allow only numeric components. Keep the
    # complete prerelease version in the OpenPaint marker and custom plist key.
    metadata.update(CFBundleShortVersionString=version.split('-', 1)[0],
                    CFBundleVersion=version.split('-', 1)[0], OpenPaintVersion=version)
    with plist_path.open('wb') as destination:
        plistlib.dump(metadata, destination)
    resources = bundle / 'Contents/Resources'
    resources.mkdir(exist_ok=True)
    (resources / 'openpaint-update.json').write_text(json.dumps(
        dict(schema=1, version=version, architecture='arm64', platform='macos')) + '\n', encoding='utf-8')


def update_archive(bundle, output):
    """Preserve the signed bundle, executable modes and relative framework links."""
    with zipfile.ZipFile(output, 'x', compression=zipfile.ZIP_DEFLATED, compresslevel=9) as archive:
        for path in [bundle, *sorted(bundle.rglob('*'))]:
            mode = path.lstat().st_mode
            name = path.relative_to(bundle.parent).as_posix()
            if stat.S_ISDIR(mode):
                name += '/'
            info = zipfile.ZipInfo(name, (2020, 1, 1, 0, 0, 0))
            info.create_system = 3
            info.external_attr = mode << 16
            info.compress_type = zipfile.ZIP_DEFLATED
            if stat.S_ISLNK(mode):
                target = os.readlink(path)
                if Path(target).is_absolute() or not path.resolve().is_relative_to(bundle.resolve()):
                    raise ValueError('Update archive link escapes application')
                archive.writestr(info, target.encode('utf-8'))
            elif stat.S_ISDIR(mode):
                info.external_attr |= 0x10
                archive.writestr(info, b'')
            elif stat.S_ISREG(mode) and not mode & (stat.S_ISUID | stat.S_ISGID):
                with path.open('rb') as source, archive.open(info, 'w') as destination:
                    shutil.copyfileobj(source, destination)
            else:
                raise ValueError('Unsupported file in update archive')


def verify_update_archive(archive, expected_files):
    """Exercise native extraction and verify that the signed bytes survived ZIP."""
    with tempfile.TemporaryDirectory(prefix='openpaint-update-archive-') as temporary:
        subprocess.run(['ditto', '-x', '-k', str(archive), temporary], check=True)
        bundle = Path(temporary) / 'OpenPaint.app'
        subprocess.run(['codesign', '--verify', '--deep', '--strict', str(bundle)], check=True)
        if audit_bundle(bundle) != expected_files:
            raise ValueError('Update ZIP changed the audited bundle')
        smoke_fresh_copy(bundle)


def stage_plugins(qt, bundle):
    """Select GUI/image/network plugins without unused external database clients."""
    selected = [qt / 'plugins/platforms/libqcocoa.dylib']
    for kind in ('imageformats', 'iconengines', 'styles', 'printsupport',
                 'tls', 'networkinformation', 'platforminputcontexts'):
        selected.extend(sorted((qt / 'plugins' / kind).glob('*.dylib')))
    # macdeployqt also copies QtQuick.LocalStorage; retain its self-contained driver.
    sqlite = qt / 'plugins/sqldrivers/libqsqlite.dylib'
    if sqlite.is_file():
        selected.append(sqlite)
    deployed = []
    for source in selected:
        if source.name.endswith('_debug.dylib'):
            continue
        target = bundle / 'Contents/PlugIns' / source.relative_to(qt / 'plugins')
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(source, target)
        deployed.append(target)
    return deployed


def collect_sources(upstream, cache, sources, notices):
    cache.mkdir(parents=True, exist_ok=True)
    sources.mkdir(parents=True, exist_ok=True)
    notices.mkdir(parents=True, exist_ok=True)
    for entry in upstream:
        source = fetch(entry, cache)
        shutil.copyfile(source, sources / source.name)
        license_files(source, notices / source.name)


def audit_bundle(bundle):
    records = []
    for path in sorted(bundle.rglob('*')):
        if path.is_symlink():
            if not path.resolve().is_relative_to(bundle.resolve()):
                raise ValueError('Bundle symlink escapes application')
            continue
        if not path.is_file():
            continue
        data = path.read_bytes()
        if str(ROOT).encode() in data:
            raise ValueError('Build path leaked into bundle: ' + str(path.relative_to(bundle)))
        if data[:4] in (b'\xcf\xfa\xed\xfe', b'\xce\xfa\xed\xfe', b'\xca\xfe\xba\xbe',
                         b'\xbe\xba\xfe\xca', b'\xfe\xed\xfa\xcf'):
            output = subprocess.check_output(['otool', '-L', str(path)], text=True)
            for line in output.splitlines():
                # Universal binaries repeat unindented per-architecture file headings.
                if not line or not line[0].isspace():
                    continue
                dependency = line.strip().split(' (')[0]
                if not dependency.startswith(('@rpath/', '@loader_path/', '@executable_path/',
                                               '/System/Library/', '/usr/lib/')):
                    raise ValueError('External runtime dependency in ' + str(path.relative_to(bundle))
                                     + ': ' + dependency)
        records.append({'path': str(path.relative_to(bundle)), 'bytes': len(data), 'sha256': digest(path)})
    for required in REQUIRED_RUNTIME:
        if not (bundle / required).is_file():
            raise ValueError('Missing runtime component: ' + required)
    return records


def smoke_fresh_copy(bundle):
    """Launch the deployed app via Cocoa from a fresh path, without editing artwork."""
    with tempfile.TemporaryDirectory(prefix='openpaint-package-') as temporary:
        installed = Path(temporary) / 'OpenPaint.app'
        shutil.copytree(bundle, installed, symlinks=True)
        environment = dict(os.environ, QT_QPA_PLATFORM='cocoa', QT_QUICK_BACKEND='rhi',
                           QSG_RHI_BACKEND='metal', XDG_CONFIG_HOME=str(Path(temporary) / 'settings'))
        marker = json.loads((installed / 'Contents/Resources/openpaint-update.json').read_text())
        actual = subprocess.check_output([str(installed / 'Contents/MacOS/OpenPaint'), '--version'],
                                         env=environment, text=True, timeout=15).strip()
        if actual != 'OpenPaint ' + marker['version']:
            raise ValueError('Deployed launcher version mismatch')
        with tempfile.TemporaryFile() as output:
            process = subprocess.Popen([str(installed / 'Contents/MacOS/OpenPaint')],
                env=environment,
                stdout=output, stderr=output, start_new_session=True)
            try:
                try:
                    process.wait(timeout=8)
                except subprocess.TimeoutExpired:
                    pass
                else:
                    raise ValueError('Fresh-copy Cocoa application exited during startup')
            finally:
                try:
                    os.killpg(process.pid, signal.SIGTERM)
                except ProcessLookupError:
                    pass
                try:
                    process.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    try:
                        os.killpg(process.pid, signal.SIGKILL)
                    except ProcessLookupError:
                        pass
                    process.wait()
            output.seek(0)
            log = output.read().decode(errors='replace')
            if any(message in log for message in ('failed to load component',
                    'module is not installed', 'Could not load the Qt platform plugin',
                    'Failed to create', 'Symbol not found')):
                raise ValueError('Fresh-copy Cocoa startup reported a runtime failure')
    print('Fresh-copy Cocoa startup smoke passed; visual appearance requires separate review.')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--qt', type=Path, required=True)
    parser.add_argument('--build', type=Path, default=ROOT / 'build/release')
    parser.add_argument('--version', required=True)
    args = parser.parse_args()
    if platform.system() != 'Darwin' or platform.machine() != 'arm64':
        raise SystemExit('This recipe requires a native Apple Silicon Mac')
    if not re.fullmatch(r'\d+\.\d+\.\d+(?:-[A-Za-z0-9.-]+)?', args.version):
        raise ValueError('Invalid version')
    work = ROOT / 'build/macos'
    public = work / 'public'
    stage = work / 'stage'
    if work.exists():
        shutil.rmtree(work)
    public.mkdir(parents=True)
    stage.mkdir()
    bundle = stage / 'OpenPaint.app'
    shutil.copytree(args.build / 'OpenPaint.app', bundle, symlinks=True)
    prepare_launcher(bundle, args.build / 'openpaint_mac_launcher', args.version)
    plugins = stage_plugins(args.qt, bundle)
    print('Deploying GUI, image and network plugins with Qt/QML dependencies.', flush=True)
    subprocess.run([str(args.qt / 'bin/macdeployqt'), str(bundle),
                    '-qmldir=' + str(ROOT / 'qml'), '-always-overwrite', '-no-plugins',
                    '-verbose=1', '-executable=' + str(bundle / 'Contents/MacOS/OpenPaintEditor'),
                    *['-executable=' + str(p) for p in plugins]], check=True)
    iconset = work / 'OpenPaint.iconset'
    subprocess.run([str(args.build / 'openpaint_icon_tool'), str(ROOT / 'qml/icons/app.svg'),
                    str(iconset)], env=dict(os.environ, QT_QPA_PLATFORM='offscreen'), check=True)
    resources = bundle / 'Contents/Resources'
    resources.mkdir(exist_ok=True)
    subprocess.run(['iconutil', '-c', 'icns', str(iconset),
                    '-o', str(resources / 'OpenPaint.icns')], check=True)
    # Ad-hoc signatures provide bundle integrity on Apple Silicon, not Developer ID trust.
    subprocess.run(['codesign', '--force', '--deep', '--sign', '-', str(bundle)], check=True)
    subprocess.run(['codesign', '--verify', '--deep', '--strict', str(bundle)], check=True)
    files = audit_bundle(bundle)
    smoke_fresh_copy(bundle)
    update_zip = public / f'OpenPaint-{args.version}-macos-arm64-update.zip'
    update_archive(bundle, update_zip)
    verify_update_archive(update_zip, files)
    (stage / 'Applications').symlink_to('/Applications')
    dmg = public / f'OpenPaint-{args.version}-macos-arm64.dmg'
    subprocess.run(['hdiutil', 'create', '-volname', 'OpenPaint', '-srcfolder', str(stage),
                    '-ov', '-format', 'UDZO', str(dmg)], check=True)
    sources = work / 'sources'
    notices = work / 'notices'
    upstream = [entry for entry in json.loads((ROOT / 'packaging/appimage-sources.json').read_text())
                if entry['name'].startswith(('qtbase-', 'qtdeclarative-', 'qtsvg-', 'qtimageformats-'))]
    collect_sources(upstream, ROOT / 'build/download-cache', sources, notices)
    subprocess.run(['git', 'archive', '--format=tar', '--output=' + str(sources / 'openpaint-source.tar'),
                    'HEAD'], cwd=ROOT, check=True)
    inventory = dict(version=args.version, source_commit=subprocess.check_output(
        ['git', 'rev-parse', 'HEAD'], cwd=ROOT, text=True).strip(), architecture='arm64',
        minimum_macos='14.4', signing='ad-hoc; not Developer ID signed or notarized',
        bundle_sha256=digest(dmg), update_sha256=digest(update_zip), upstreamSources=upstream, files=files,
        system_dependencies='Apple SDK libarchive, zlib and system frameworks; not redistributed')
    (work / 'macos-inventory.json').write_text(json.dumps(inventory, indent=2) + '\n')
    compliance = public / f'OpenPaint-{args.version}-macos-sources-and-notices.tar'
    with tarfile.open(compliance, 'w') as output:
        for path in (sources, notices, work / 'macos-inventory.json', ROOT / 'LICENSE'):
            output.add(path, arcname=path.name, filter=public_tar_info)
    (public / 'SHA256SUMS').write_text(''.join(f'{digest(p)}  {p.name}\n'
                                             for p in sorted(public.iterdir())))
    print('Audited macOS bundle, sources and disk image staged.')


if __name__ == '__main__':
    main()
