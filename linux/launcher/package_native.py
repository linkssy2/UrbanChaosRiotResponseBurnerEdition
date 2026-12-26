"""Build private native Linux artifacts from the project's existing CMake Release target."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import tarfile
import tempfile

from stage import HERE, IMAGE, ROOT, shared, stage

# AppImage/type2-runtime fedfad51acc2860b2916a1eef32ba4a500ff31ef, x86-64
RUNTIME = '617aa77314d57c8b8e4fae9c3f0b35af7b30d5529cb69e98f64f92510ed98a46'
NOTICE = 'aa154fc9070614bbe7921f89db11efd1dba7a1f3a41685958110e2230f9c0ca1'
ARCHIVE = IMAGE.removesuffix('.AppImage') + '.tar.gz'


def digest(stream):
    sha = hashlib.sha256()
    for chunk in iter(lambda: stream.read(1024 * 1024), b''):
        sha.update(chunk)
    return sha.hexdigest()


def sha(path):
    with path.open('rb') as stream:
        return digest(stream)


def build_inputs(build):
    cache = (build / 'CMakeCache.txt').read_text()
    info = dict(re.findall(r'^([A-Z_]+):\w+=(.+)$', cache, re.M))
    if (info.get('CMAKE_BUILD_TYPE') != 'Release' or
            Path(info['CMAKE_HOME_DIRECTORY']).resolve() != ROOT / 'linux'):
        raise ValueError('Use the native Urban Chaos Release build directory.')
    deps = Path(info['DEPS'])
    sdl = Path(info['SDL_SOURCE'])
    notices = {
        'XboxXBERecomp.txt': shared.SDK / 'LICENSE',
        'XboxXBERecomp-third-party.txt': shared.SDK / 'THIRD_PARTY.txt',
        'XboxXBERecompLinux.txt': Path(info['XBE_LINUX']) / 'LICENSE',
        'RexLiveless-Guide.md': ROOT / 'scripts/rexliveless/README.md',
        'Selawik-OFL.txt': ROOT / 'scripts/rexliveless/OFL.txt',
        'nlohmann-json.md': ROOT / 'docs/NLOHMANN-JSON-LICENSE.md',
        'Artwork.md': ROOT / 'artwork/README.md',
        'SDL3.txt': sdl / 'LICENSE.txt',
        'HIDAPI.txt': sdl / 'src/hidapi/LICENSE.txt',
        'HIDAPI-BSD.txt': sdl / 'src/hidapi/LICENSE-bsd.txt',
        'tomlplusplus.txt': Path(info['TOML_SOURCE']) / 'LICENSE',
        'stb.txt': deps / 'stb/LICENSE',
        'glslang.txt': deps / 'glslang/LICENSE.txt',
        'ImGui.txt': deps / 'imgui/LICENSE.txt',
        'AppImage.txt': deps / 'appimage-license.txt',
    }
    for lib in ('libcairo2', 'libpng16-16', 'zlib1g', 'libssl3', 'libvulkan1', 'libcurl4'):
        notices[lib + '.txt'] = Path('/usr/share/doc') / lib / 'copyright'
    runtime = deps / 'runtime-x86_64'
    if sha(runtime) != RUNTIME or sha(notices['AppImage.txt']) != NOTICE:
        raise ValueError('Unexpected AppImage runtime or license.')
    return runtime, notices


def desktop(app):
    # Reuse the embedded 256-pixel PNG unchanged.
    icon = (ROOT / 'launcher/burner/burner.ico').read_bytes()
    count, = struct.unpack_from('<H', icon, 4)
    for index in range(count):
        w, h, size, offset = struct.unpack_from('<BB6xII', icon, 6 + 16 * index)
        png = icon[offset:offset + size]
        if not w and not h and len(png) == size and png.startswith(b'\x89PNG\r\n\x1a\n'):
            (app / 'urbanchaos.png').write_bytes(png)
            break
    else:
        raise ValueError('Missing approved application icon')
    (app / 'urbanchaos.desktop').write_text(
        '[Desktop Entry]\nType=Application\nName=Urban Chaos Burner Edition\n'
        'Exec=AppRun\nIcon=urbanchaos\nCategories=Game;ActionGame;\nTerminal=false\n')
    readme = (HERE / 'README.md').read_text(encoding='utf-8')
    (app / 'README.md').write_text(
        readme.replace('UrbanChaos-BurnerEdition-Linux-x64.AppImage', IMAGE), encoding='utf-8')


def check(app):
    env = dict(PATH='/usr/bin:/bin', LC_ALL='C')
    binary = app / 'bin/urbanchaos'
    with binary.open('rb') as stream:
        header = stream.read(20)
    if (header[:7] != b'\x7fELF\x02\x01\x01' or header[18:20] != b'\x3e\x00' or
            not os.access(binary, os.X_OK)):
        raise ValueError('Expected a native Linux x86-64 game.')
    linked = subprocess.check_output(['ldd', binary], text=True, env=env)
    if re.search(r'not found|\.dll\b|^\s*(?:lib)?(?:wine|proton)', linked, re.I | re.M):
        raise ValueError('Unsupported Linux dependencies\n' + linked)
    help_text = subprocess.check_output([app / 'AppRun', '--help'], cwd='/', env=env,
                                        timeout=15, text=True)
    config = json.loads((app / 'recomplauncher.json').read_text())
    if json.loads((app / 'tools/runtime-manifest.json').read_text()).get('version') != shared.VERSION:
        raise ValueError('The native package and shared runtime versions differ.')
    if IMAGE not in (app / 'README.md').read_text(encoding='utf-8'):
        raise ValueError('The bundled instructions name a different AppImage.')
    for action in ('start', 'prepare'):
        if config[action]['program'] != [IMAGE, 'AppRun'] or config[action]['args'][0] not in help_text:
            raise ValueError(f'Invalid RecompLauncher {action} command')
    originals = json.loads((app / 'tools/disc-manifest.json').read_text())['files']
    private = {item['sha256'] for item in originals.values()}
    private.add('c6f0c99ad57eafa2fc9caedb5ab2a7b192ff5fdde7e5faddc5e62a1730f044d1')
    hashes = {}
    for path in app.rglob('*'):
        if path.is_symlink():
            raise ValueError(f'Unexpected link {path}')
        if path.is_dir():
            continue
        name = path.relative_to(app).as_posix()
        with path.open('rb') as stream:
            magic = stream.read(4)
        # No game archives, converted prototype media, player state or host tools.
        allowed = (name in ('AppRun', 'bin/urbanchaos', 'README.md', 'urbanchaos.png',
                            'urbanchaos.desktop', 'recomplauncher.json',
                            'tools/runtime-manifest.json', 'tools/disc-manifest.json',
                            'runtime/spanish/text.json', 'runtime/spanish/credits.txt') or
                   (path.parent == app / 'hd-ui' and path.suffix == '.png') or
                   (path.parent == app / 'tools' and path.suffix == '.py') or
                   (path.parent == app / 'licenses' and path.suffix in ('.txt', '.md')))
        if (not allowed or magic[:2] == b'MZ' or magic in (b'XBEH', b'PK\x03\x04') or
                (magic == b'\x7fELF' and path != binary)):
            raise ValueError(f'Unexpected payload {name}')
        hashes[name] = sha(path)
        if hashes[name] in private:
            raise ValueError(f'Original disc file detected in {name}')
    return hashes


def compress(app, folder, runtime):
    image, archive = folder / IMAGE, folder / ARCHIVE
    squash = folder / 'payload.squashfs'
    subprocess.run(['mksquashfs', app, squash, '-noappend', '-all-root', '-no-xattrs',
                    '-all-time', '0', '-mkfs-time', '0', '-processors', '3', '-no-progress',
                    '-comp', 'zstd', '-Xcompression-level', '8'], check=True)
    with image.open('xb') as out, squash.open('rb') as payload:
        out.write(runtime.read_bytes())
        shutil.copyfileobj(payload, out)
    image.chmod(0o755)
    with tarfile.open(archive, 'x:gz', compresslevel=5) as output:
        for path in sorted(app.rglob('*')):
            if path.is_file():
                output.add(path, arcname=path.relative_to(app).as_posix(), recursive=False)
    return image, archive


def package(build, output):
    runtime, notices = build_inputs(build)
    output.parent.mkdir(parents=True, exist_ok=True)
    if output.exists() or output.is_symlink():
        raise ValueError('Choose a new output directory.')
    with tempfile.TemporaryDirectory(dir=output.parent, prefix='urbanchaos-pack-') as directory:
        folder = Path(directory)
        app = folder / 'AppDir'
        stage(app)
        desktop(app)
        (app / 'licenses').mkdir()
        for name, source in notices.items():
            shutil.copyfile(source, app / 'licenses' / name)
        subprocess.run(['strip', '--strip-unneeded', '-o', app / 'bin/urbanchaos',
                        build / 'urbanchaos'], check=True)
        expected = check(app)
        image, archive = compress(app, folder, runtime)
        subprocess.run([image, '--appimage-extract'], cwd=folder, stdout=subprocess.DEVNULL,
                       timeout=180, check=True)
        if check(folder / 'squashfs-root') != expected:
            raise ValueError('Unpacked AppImage differs from verified AppDir')
        with tarfile.open(archive, 'r:gz') as file:
            members = file.getmembers()
            if len(members) != len(expected) or {entry.name for entry in members} != expected.keys():
                raise ValueError('Unexpected archive entries')
            for entry in members:
                if not entry.isfile() or digest(file.extractfile(entry)) != expected[entry.name]:
                    raise ValueError(f'Archive verification failed for {entry.name}')
        ready = folder / 'ready'
        ready.mkdir()
        (ready / 'audit.json').write_text(json.dumps(expected, indent=2, sort_keys=True) + '\n')
        (ready / 'SHA256SUMS').write_text(''.join(f'{sha(p)}  {p.name}\n' for p in (image, archive)))
        for path in (image, archive):
            path.rename(ready / path.name)
        ready.rename(output)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    package(args.build.resolve(), args.output.absolute())
