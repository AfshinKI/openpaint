#!/usr/bin/env python3
"""Build an audited AppImage on Ubuntu 24.04; never publish or install it."""
from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tarfile
import urllib.request

ROOT = Path(__file__).resolve().parents[1]
# The portal passes a socket. PipeWire still loads its supported client modules at runtime.
CAPTURE_MODULES = (
    'pipewire-0.3/libpipewire-module-protocol-native.so',
    'pipewire-0.3/libpipewire-module-client-node.so',
    'spa-0.2/support/libspa-support.so',
    'spa-0.2/support/libspa-dbus.so',
)
CAPTURE_ROOT = Path('usr/lib/openpaint-capture')


def digest(path: Path) -> str:
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def fetch(entry: dict, cache: Path) -> Path:
    target = cache / entry['name']
    if not target.exists():
        temporary = target.with_suffix(target.suffix + '.partial')
        try:
            with urllib.request.urlopen(entry['url'], timeout=120) as response, temporary.open('wb') as out:
                shutil.copyfileobj(response, out)
            if digest(temporary) != entry['sha256']:
                raise ValueError('Download digest mismatch: ' + entry['name'])
            temporary.replace(target)
        finally:
            temporary.unlink(missing_ok=True)
    if digest(target) != entry['sha256']:
        raise ValueError('Cached digest mismatch: ' + entry['name'])
    return target


def license_files(archive: Path, destination: Path) -> None:
    """Copy only regular license/attribution text; never extract archive links."""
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
            target = destination / path
            target.parent.mkdir(parents=True, exist_ok=True)
            with source.extractfile(member) as src, target.open('wb') as out:
                shutil.copyfileobj(src, out)


def stage_capture_runtime(appdir: Path, system_lib: Path) -> None:
    capture = appdir / CAPTURE_ROOT
    for relative in CAPTURE_MODULES:
        target = capture / relative
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(system_lib / relative, target)
    shutil.copyfile(ROOT / 'packaging/pipewire/client.conf', capture / 'client.conf')


def audit(appdir: Path, private_prefixes: list[bytes], require_capture: bool = False) -> list[dict]:
    records = []
    for path in sorted(appdir.rglob('*')):
        if path.is_symlink():
            if not path.resolve().is_relative_to(appdir.resolve()):
                raise ValueError('Package symlink escapes staging directory')
            continue
        if not path.is_file():
            continue
        data = path.read_bytes()
        if any(prefix and prefix in data for prefix in private_prefixes):
            raise ValueError('Local build path found in ' + str(path.relative_to(appdir)))
        records.append({'path': str(path.relative_to(appdir)), 'sha256': digest(path), 'bytes': len(data)})
    for required in ['usr/bin/openpaint', 'usr/plugins/platforms/libqwayland.so',
                     'usr/plugins/platforms/libqxcb.so', 'usr/plugins/platformthemes/libqxdgdesktopportal.so',
                     'usr/plugins/imageformats/libqwebp.so',
                     'usr/plugins/imageformats/libqtiff.so', 'usr/plugins/imageformats/libqico.so',
                     'usr/plugins/printsupport/libcupsprintersupport.so',
                     'usr/lib/libQt6PrintSupport.so.6', 'usr/lib/libQt6Widgets.so.6', 'usr/lib/libQt6Svg.so.6',
                     'usr/plugins/tls/libqopensslbackend.so',
                     'usr/lib/libssl.so.3', 'usr/lib/libcrypto.so.3',
                     'usr/plugins/wayland-graphics-integration-client/libqt-plugin-wayland-egl.so',
                     'usr/plugins/wayland-shell-integration/libxdg-shell.so']:
        if not (appdir / required).is_file():
            raise ValueError('Missing runtime component: ' + required)
    capture = appdir / CAPTURE_ROOT
    if require_capture:
        for relative in (*CAPTURE_MODULES, 'client.conf'):
            if not (capture / relative).is_file():
                raise ValueError('Missing PipeWire capture component: ' + relative)
        if not (appdir / 'usr/lib/libpipewire-0.3.so.0').is_file():
            raise ValueError('Missing bundled PipeWire client library')
    return records


def system_packages(appdir: Path) -> list[dict]:
    result = {}
    libraries = list((appdir / 'usr/lib').glob('*.so*'))
    libraries.extend((appdir / CAPTURE_ROOT).rglob('*.so'))
    for library in sorted(libraries):
        if library.name.startswith(('libQt6', 'libicu')):
            continue
        system_name = library.relative_to(appdir / CAPTURE_ROOT) if library.is_relative_to(appdir / CAPTURE_ROOT) else library.name
        matches = subprocess.run(['dpkg-query', '-S', '*/x86_64-linux-gnu/' + str(system_name)],
                                 capture_output=True, text=True, check=True)
        packages = sorted({line.split(': /')[0] for line in matches.stdout.splitlines() if ': /' in line})
        packages = [package for package in packages if not ':' in package or package.endswith(':amd64')]
        if len(packages) != 1:
            raise ValueError('Cannot identify dependency: ' + library.name)
        package = packages[0]
        fields = subprocess.check_output(['dpkg-query', '-W', '-f=${binary:Package}\t${Version}\t${source:Package}\t${source:Version}', package], text=True).split('\t')
        result[package] = dict(zip(['package', 'version', 'source', 'sourceVersion'], fields))
        copyright_file = Path('/usr/share/doc') / package.split(':')[0] / 'copyright'
        if not copyright_file.is_file():
            raise ValueError('Missing dependency copyright: ' + package)
        target = appdir / 'usr/share/licenses/dependencies' / package.split(':')[0]
        target.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(copyright_file, target / 'copyright')
    return list(result.values())


def public_tar_info(info: tarfile.TarInfo) -> tarfile.TarInfo:
    info.uid = info.gid = 0
    info.uname = info.gname = ''
    info.mtime = 0
    return info


def portable_archive(appdir: Path, work: Path, version: str) -> Path:
    # A relocatable download that does not invoke an AppImage/FUSE runtime.
    portable_name = f'OpenPaint-{version}-linux-x86_64'
    portable = work / (portable_name + '.tar.gz')
    shutil.copyfile(appdir / 'AppRun', appdir / 'openpaint')
    (appdir / 'openpaint').chmod(0o755)
    with tarfile.open(portable, 'w:gz') as archive:
        archive.add(appdir, arcname=portable_name, filter=public_tar_info)
    return portable


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--qt', type=Path, required=True)
    parser.add_argument('--work', type=Path, default=ROOT / 'build/appimage')
    parser.add_argument('--suffix', default='dev')
    parser.add_argument('--kind', choices=['appimage', 'portable', 'system'], default='appimage')
    parser.add_argument('--jobs', type=int, default=2)
    parser.add_argument('--collect-system-sources', action='store_true', help='Requires signed deb-src indexes; mandatory before release')
    args = parser.parse_args()
    work = args.work.resolve()
    qt = args.qt.resolve()
    if subprocess.check_output([str(qt / 'bin/qmake'), '-query', 'QT_VERSION'], text=True).strip() != '6.12.1':
        raise ValueError('This recipe requires Qt 6.12.1')
    if (work / 'AppDir').exists():
        raise ValueError('Use a fresh work directory; refusing to mix package builds')
    work.mkdir(parents=True, exist_ok=True)
    cache = ROOT / 'build/package-cache'
    cache.mkdir(parents=True, exist_ok=True)
    tools = json.loads((ROOT / 'packaging/appimage-tools.json').read_text())
    for entry in tools:
        fetch(entry, cache).chmod(0o755)
    sources = json.loads((ROOT / 'packaging/appimage-sources.json').read_text())
    appdir = work / 'AppDir'
    env = dict(os.environ, APPIMAGE_EXTRACT_AND_RUN='1', ARCH='x86_64',
               PATH=str(cache) + os.pathsep + os.environ['PATH'],
               LD_LIBRARY_PATH=str(qt / 'lib'), QMAKE=str(qt / 'bin/qmake'),
               QML_SOURCES_PATHS=str(ROOT / 'qml'), EXTRA_QT_MODULES='svg',
               EXTRA_PLATFORM_PLUGINS='libqwayland.so;libqoffscreen.so')
    def run(command, **kwargs):
        subprocess.run([str(part) for part in command], check=True, env=env, **kwargs)
    run(['cmake', '--fresh', '-S', ROOT, '-B', work / 'compile', '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release',
         '-DBUILD_TESTING=OFF', '-DCMAKE_PREFIX_PATH=' + str(qt), '-DOPENPAINT_INSTALL_KIND=' + args.kind,
         '-DOPENPAINT_VERSION_SUFFIX=' + args.suffix])
    run(['cmake', '--build', work / 'compile', '--parallel', args.jobs])
    install_env = dict(env, DESTDIR=str(appdir))
    subprocess.run(['cmake', '--install', str(work / 'compile'), '--prefix', '/usr', '--strip'], env=install_env, check=True)
    # Explicitly include Wayland helpers and the TLS backend needed for release checks.
    for directory in ['wayland-graphics-integration-client', 'wayland-shell-integration', 'wayland-decoration-client', 'tls', 'printsupport', 'imageformats']:
        shutil.copytree(qt / 'plugins' / directory, appdir / 'usr/plugins' / directory)
    if args.kind == 'system':
        capture_args = ['--exclude-library', 'libpipewire-0.3.so*']
    else:
        system_lib = Path('/usr/lib/x86_64-linux-gnu')
        stage_capture_runtime(appdir, system_lib)
        capture_args = ['--library', system_lib / 'libpipewire-0.3.so.0',
                        '--deploy-deps-only', appdir / CAPTURE_ROOT,
                        '--exclude-library', 'libpipewire-module-*.so']
    run([cache / 'linuxdeploy-x86_64.AppImage', '--appdir', appdir, '--plugin', 'qt', *capture_args,
         '--library', '/usr/lib/x86_64-linux-gnu/libOpenGL.so.0',
         '--library', '/usr/lib/x86_64-linux-gnu/libssl.so.3',
         '--library', '/usr/lib/x86_64-linux-gnu/libcrypto.so.3'])
    if args.kind != 'system':
        # Ubuntu's client-node module otherwise searches a host directory first.
        for relative in CAPTURE_MODULES:
            module = appdir / CAPTURE_ROOT / relative
            libdir = os.path.relpath(appdir / 'usr/lib', module.parent)
            run(['patchelf', '--set-rpath', '$ORIGIN:$ORIGIN/' + libdir, module])
    launcher = appdir / 'AppRun'
    launcher.unlink()
    shutil.copyfile(ROOT / 'packaging/AppRun', launcher)
    launcher.chmod(0o755)
    licenses = appdir / 'usr/share/licenses/dependencies'
    source_dir = work / 'sources'
    source_dir.mkdir()
    for entry in sources:
        archive = fetch(entry, cache)
        license_files(archive, licenses)
        shutil.copyfile(archive, source_dir / archive.name)
    packages = system_packages(appdir)
    if args.collect_system_sources:
        for name, version in sorted({(p['source'], p['sourceVersion']) for p in packages}):
            run(['apt-get', 'source', '--download-only', name + '=' + version], cwd=source_dir)
    shutil.copytree('/usr/share/common-licenses', licenses / 'common-licenses', dirs_exist_ok=True)
    notices = json.loads((ROOT / 'packaging/appimage-notices.json').read_text())
    for entry in notices:
        notice = fetch(entry, cache)
        shutil.copyfile(notice, licenses / notice.name)
        shutil.copyfile(notice, source_dir / notice.name)
    # Upstream metadata uses the current .metainfo suffix; older appimagetool also expects .appdata.
    metadata = appdir / 'usr/share/metainfo'
    (metadata / 'io.github.AfshinKI.OpenPaint.appdata.xml').symlink_to('io.github.AfshinKI.OpenPaint.metainfo.xml')
    version_env = dict(env, QT_QPA_PLATFORM='offscreen')
    version = subprocess.check_output([str(appdir / 'AppRun'), '--version'], env=version_env, text=True).strip().split()[-1]
    if args.kind == 'portable':
        (appdir / 'openpaint-portable.json').write_text(json.dumps({
            'schema': 1, 'version': version, 'architecture': 'x86_64',
        }) + '\n')
        (appdir / 'openpaint-portable.json').chmod(0o644)
    # A controlled root-level /src checkout is not a private developer path.
    private_prefixes = [] if Path.home() == Path('/root') else [str(Path.home()).encode()]
    if len(ROOT.parts) > 2:
        private_prefixes.append(str(ROOT).encode())
    files = audit(appdir, private_prefixes, require_capture=args.kind != 'system')
    commit = subprocess.check_output(['git', '-C', str(ROOT), 'rev-parse', 'HEAD'], text=True).strip()
    inventory = {'version': version, 'source_commit': commit, 'architecture': 'x86_64', 'qt': '6.12.1', 'icu': '73.2',
                 'tools': tools, 'upstreamSources': sources, 'notices': notices, 'systemPackages': packages,
                 'systemSourcesIncluded': args.collect_system_sources, 'files': files}
    (work / 'dependency-inventory.json').write_text(json.dumps(inventory, indent=2) + '\n')
    shutil.copyfile(work / 'dependency-inventory.json', appdir / 'usr/share/doc/OpenPaint/dependency-inventory.json')
    image = work / f'OpenPaint-{version}-x86_64.AppImage'
    run([cache / 'appimagetool-x86_64.AppImage', '--runtime-file', cache / 'runtime-x86_64', appdir, image])
    source_bundle = work / f'OpenPaint-{version}-third-party-sources.tar'
    with tarfile.open(source_bundle, 'w') as archive:
        for source in sorted(source_dir.iterdir()):
            if source.is_file():
                archive.add(source, arcname=source.name, filter=public_tar_info)
        archive.add(work / 'dependency-inventory.json', arcname='dependency-inventory.json', filter=public_tar_info)
    components = [{'type': 'framework', 'name': 'Qt', 'version': '6.12.1'},
                  {'type': 'library', 'name': 'ICU', 'version': '73.2'},
                  {'type': 'library', 'name': 'AppImage type2-runtime',
                   'version': tools[-1]['source'].rsplit('/', 1)[-1],
                   'hashes': [{'alg': 'SHA-256', 'content': tools[-1]['sha256']}]}]
    components.extend({'type': 'library', 'name': p['package'], 'version': p['version'],
                       'properties': [{'name': 'ubuntu:source', 'value': p['source']},
                                      {'name': 'ubuntu:source-version', 'value': p['sourceVersion']}]}
                      for p in packages)
    bom = {'bomFormat': 'CycloneDX', 'specVersion': '1.6', 'version': 1,
           'metadata': {'component': {'type': 'application', 'name': 'OpenPaint', 'version': version,
                                     'hashes': [{'alg': 'SHA-256', 'content': digest(image)}]}},
           'components': components}
    bom_path = work / 'bom.cdx.json'
    bom_path.write_text(json.dumps(bom, indent=2) + '\n')
    if args.kind == 'system':
        from package_deb import build_deb
        portable = build_deb(appdir, work, version)
        bom['metadata']['component']['hashes'] = [{'alg': 'SHA-256', 'content': digest(portable)}]
        bom_path.write_text(json.dumps(bom, indent=2) + '\n')
    else:
        portable = portable_archive(appdir, work, version)
    # Keep public downloads small in number, retaining all corresponding sources.
    own_source = work / 'openpaint-source.tar'
    with own_source.open('wb') as output:
        subprocess.run(['git', '-C', str(ROOT), 'archive', '--format=tar', 'HEAD'], stdout=output, check=True)
    compliance = work / f'OpenPaint-{version}-sources-and-notices.tar'
    compliance_files = [source_bundle, own_source, work / 'dependency-inventory.json', bom_path]
    if args.kind == 'system':
        compliance_files.append(work / 'deb-inventory.json')
    with tarfile.open(compliance, 'w') as archive:
        for path in compliance_files:
            archive.add(path, arcname=path.name, filter=public_tar_info)
    public = work / 'public'
    public.mkdir()
    for path in [portable, compliance]:
        shutil.copyfile(path, public / path.name)
    (public / 'SHA256SUMS').write_text(''.join(digest(path) + '  ' + path.name + '\n'
                                              for path in [public / portable.name, public / compliance.name]))
    (work / 'SHA256SUMS').write_text(''.join(digest(path) + '  ' + path.name + '\n'
                                          for path in [image, source_bundle, work / 'dependency-inventory.json', bom_path]))
    print('Built ' + image.name + '; no release was published.')


if __name__ == '__main__':
    main()
