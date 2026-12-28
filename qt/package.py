"""Produce and smoke-test the native package on its target runner."""
from pathlib import Path
import hashlib
import os
import re
import shutil
import subprocess
import sys
import tempfile

build = Path(os.environ.get('TL_BUILD_DIR', 'build')).resolve()
version = sys.argv[1]
if not re.fullmatch(r'[0-9]+\.[0-9]+\.[0-9]+', version):
    raise SystemExit('Expected X.Y.Z')
if 'TL_CHECK:BOOL=OFF' not in (build/'CMakeCache.txt').read_text():
    raise SystemExit('Refusing to package a test executable')
output = Path(os.environ.get('TL_PACKAGES_DIR', 'packages')).resolve()
output.mkdir(exist_ok=True)
name = 't-launcher-qt'


def run(*args, **kwargs):
    return subprocess.run(args, check=True, timeout=180, **kwargs)


def licenses(folder):
    for dep in ('leveldb', 'snappy'):
        shutil.copy2(build/f'LICENSE-{dep}', folder)
    shutil.copy2('qt/LICENSE-lucide', folder)
    shutil.copy2('qt/LICENSE-material', folder)
    shutil.copy2(Path(os.environ.get('VTERM_SOURCE', build/'_deps/vterm-src'))/'LICENSE', folder/'LICENSE-libvterm')


def windows(folder):
    shutil.copy2(build/'terminal.exe', folder/'t-launcher-qt.exe')
    shutil.copy2(build/'tl-files.exe', folder)
    run('windeployqt', '--release', '--no-translations', '--compiler-runtime',
        folder/'t-launcher-qt.exe', folder/'tl-files.exe')
    (folder/'qt-version.txt').write_text(version, encoding='ascii')
    licenses(folder)


def test_zip(archive, root, mac, old_path=False):
    # Use the production installer, including the restart path, inside a temporary folder.
    work = root/('legacy update smoke' if old_path else 'update smoke')
    work.mkdir()
    stage = work/'stage'
    stage.mkdir()
    current = work/('t-launcher Qt.app' if mac else name)
    shutil.copyfile(archive, stage/'update.zip')
    binary = 'Contents/MacOS/t-launcher-qt' if mac else 't-launcher-qt.exe'
    # Qt installed by an earlier Electron update may still use the old path.
    previous_binary = binary
    if old_path:
        current = work/('t-launcher.app' if mac else 't-launcher')
        previous_binary = 'Contents/MacOS/t-launcher' if mac else 't-launcher.exe'
        if not mac:
            binary = previous_binary
    (current/previous_binary).parent.mkdir(parents=True, exist_ok=True)
    (current/previous_binary).write_text('previous')
    env = dict(os.environ, TL_MODE='check', TL_PID='2147483646',
               TL_STAGE=str(stage), TL_CURRENT=str(current), TL_VERSION=version)
    if not mac:
        env['PATH'] = os.pathsep.join(str(Path(os.environ['SystemRoot'])/sub) for sub in
                                     ('System32', 'System32/WindowsPowerShell/v1.0', 'System32/OpenSSH', ''))
        for key in ('QT_PLUGIN_PATH', 'QT_QPA_PLATFORM_PLUGIN_PATH'):
            env.pop(key, None)
    for action in ('prepare', 'replace'):
        if mac:
            run('/bin/sh', 'qt/mac-update.sh', action, current, stage, version, env['TL_PID'], 'check')
        else:
            env['TL_ACTION'] = action
            ps = Path(os.environ['SystemRoot'])/'System32/WindowsPowerShell/v1.0/powershell.exe'
            run(ps, '-NoProfile', '-NonInteractive', '-Command',
                Path('qt/windows-update.ps1').read_text(), env=env)
    if mac:
        assert not list(work.glob('*.backup-*'))
    else:
        previous, = work.glob('*.backup-*')
        assert (previous/previous_binary).read_text() == 'previous'
    assert (current/binary).stat().st_size > 1000


def linux(root, archive):
    deb = root/'deb'
    app = deb/'opt'/name
    app.mkdir(parents=True)
    binary = app/'t-launcher'
    shutil.copy2(build/'terminal', binary)
    shutil.copy2('qt/t-launcher-qt', app/name)
    shutil.copy2(build/'tl-files', app)
    licenses(app)
    libs = app/'lib'
    libs.mkdir()
    qt = Path(subprocess.check_output(['qtpaths', '--query', 'QT_INSTALL_PREFIX'], text=True).strip())
    plugins = app/'plugins'
    for group in ['platforms/libqxcb.so', 'platforms/libqoffscreen.so', 'imageformats/libqsvg.so',
                  'iconengines/libqsvgicon.so', 'tls/libqopensslbackend.so', 'xcbglintegrations/*.so']:
        for lib in (qt/'plugins').glob(group):
            dest = plugins/lib.parent.name
            dest.mkdir(parents=True, exist_ok=True)
            shutil.copy2(lib, dest)
    for f in [binary, app/'tl-files', *plugins.rglob('*.so')]:
        deps = subprocess.check_output(['ldd', f], text=True)
        for library, source in re.findall(r'(\S+) => (/\S+) ', deps):
            if library.startswith(('libQt6', 'libicu')) and not (libs/library).exists():
                shutil.copyfile(source, libs/library)
    for f in (binary, app/'tl-files'):
        run('patchelf', '--set-rpath', '$ORIGIN/lib', f)
    for f in libs.iterdir():
        run('patchelf', '--set-rpath', '$ORIGIN', f)
    for f in plugins.rglob('*.so'):
        run('patchelf', '--set-rpath', '$ORIGIN/../../lib', f)
    (app/'qt.conf').write_text('[Paths]\nPrefix=.\nPlugins=plugins\nLibraries=lib\n')
    for sub in ('bin', 'share/applications', 'share/pixmaps'):
        (deb/'usr'/sub).mkdir(parents=True)
    (deb/'usr/bin'/name).symlink_to('/opt/t-launcher-qt/t-launcher-qt')
    shutil.copy2('qt/t-launcher-qt.desktop', deb/'usr/share/applications')
    shutil.copy2('packaging/rocket.png', deb/'usr/share/pixmaps/t-launcher-qt.png')
    (deb/'DEBIAN').mkdir()
    (deb/'DEBIAN/control').write_text(f"""Package: t-launcher-qt
Version: {version}
Architecture: amd64
Maintainer: t-launcher
Depends: libglib2.0-0 | libglib2.0-0t64, libc6 (>= 2.35), libstdc++6, libopengl0, libgl1, libegl1, libfontconfig1, libfreetype6, libdbus-1-3, libx11-xcb1, libxkbcommon-x11-0, libxcb-cursor0, libxcb-icccm4, libxcb-image0, libxcb-keysyms1, libxcb-randr0, libxcb-render-util0, libxcb-shape0, libxcb-shm0, libxcb-sync1, libxcb-xfixes0, libxcb-xkb1, openssh-client, libsecret-tools, ca-certificates, libssl3 | libssl3t64
Recommends: pkexec
Description: Native Qt terminal, command manager and SFTP client
""")
    run('dpkg-deb', '--root-owner-group', '--build', deb, archive)
    assert subprocess.check_output(['dpkg-deb', '-f', archive, 'Version'], text=True).strip() == version
    # Only install into a fresh directory. Do not modify the runner's live package database.
    unpacked = root/'extracted'
    run('dpkg-deb', '-x', archive, unpacked)
    target = unpacked/'opt'/name
    env = dict(os.environ, PATH='/usr/bin:/bin', SHELL='/bin/bash')
    for k in ('LD_LIBRARY_PATH', 'QT_PLUGIN_PATH', 'QT_QPA_PLATFORM_PLUGIN_PATH'):
        env.pop(k, None)
    for f in [target/'t-launcher', target/'tl-files', *target.glob('plugins/*/*.so')]:
        report = subprocess.check_output(['ldd', f], text=True, env=env)
        if 'not found' in report:
            raise RuntimeError(str(f) + ' ' + ', '.join(x.strip() for x in report.splitlines() if 'not found' in x))
    run('xvfb-run', '-a', target/name, '--ui-check', env=env)
    run('xvfb-run', '-a', sys.executable, 'qt/test-restart.py', target/name, env=env)


def main(root):
    if sys.platform == 'darwin':
        bundle = Path(subprocess.check_output(['qt/mac-app.sh', build], text=True, env=dict(os.environ, TL_STAGE_ROOT=str(root))).strip().splitlines()[-1])
        archive = output/f'{name}-{version}-macos-arm64.zip'
        # Existing macOS updaters require this exact directory inside the ZIP.
        bundle = bundle.rename(bundle.with_name('t-launcher Qt.app'))
        run('ditto', '-c', '-k', '--keepParent', bundle, archive)
    elif sys.platform == 'win32':
        folder = root/name
        folder.mkdir()
        windows(folder)
        archive = output/f'{name}-{version}-windows-x64.zip'
        shutil.make_archive(str(archive.with_suffix('')), 'zip', root, name)
    else:
        archive = output/f'{name}-{version}-linux-x64.deb'
        linux(root, archive)
    if sys.platform in ('darwin', 'win32'):
        for old_path in (False, True):
            test_zip(archive, root, sys.platform == 'darwin', old_path)
    if not 0 < archive.stat().st_size <= 512 * 1024 * 1024:
        raise RuntimeError('Invalid update size')
    digest = hashlib.sha256(archive.read_bytes()).hexdigest()
    print(digest, archive.name)
    Path(str(archive)+'.sha256').write_text(f'{digest}  {archive.name}\n', encoding='ascii')


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as tmp:
        main(Path(tmp).resolve())
