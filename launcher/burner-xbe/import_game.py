"""Verified local ISO import and isolated D3D12 launch; release has no disc payloads."""
from pathlib import Path
from collections import deque
from contextlib import contextmanager, ExitStack
import argparse
import importlib.util
import json
import os
import re
import shutil
import stat
import subprocess
import sys
import uuid
import tomllib
# Recovery uses its independent interpreter before importing replaceable worker modules.
if __name__ == '__main__':
    import release_update
    if release_update.bootstrap(Path(__file__).resolve().parent.parent):
        raise SystemExit(0)
import shader_seed
import spanish_text
import custom_translations
import diagnostics
import setup_feedback

from disc import Disc, XisoError, BLOCK, sha, supported_hash, progress, check_cancel, safe_name

ROOT = Path(__file__).resolve().parent.parent
RUNTIME_NAME = 'UrbanChaosXbeTrial.exe'
RUNTIME_FILES = (RUNTIME_NAME, 'zlib1.dll', 'libusb-1.0.dll', 'msvcp140.dll',
                 'msvcp140_atomic_wait.dll', 'vcruntime140.dll', 'vcruntime140_1.dll')
ARTWORK_LIMIT = 32 * 1024 * 1024
SOURCE_FILES = frozenset(('Default.xbe', 'shield.lst', *spanish_text.FILES))


def read_record(path, root):
    unlinked_path(path, root=root)
    if not path.is_file() or not 0 < path.stat().st_size <= 65536:
        raise ValueError('The installation record is missing or damaged. Select your game again.')
    value = json.loads(path.read_text(encoding='utf-8'))
    if not isinstance(value, dict):
        raise ValueError('Invalid installation record.')
    return value


def state_root():
    if os.environ.get('RECOMPLAUNCHER') == '1':
        value = os.environ.get('RECOMPLAUNCHER_DATA', '')
        path = Path(value)
        if not value or not path.is_absolute() or '..' in path.parts:
            raise ValueError('RecompLauncher must supply an absolute data directory.')
        unlinked_path(path, root=path)
        return path
    return ROOT


def selected_data(explicit=None):
    if os.environ.get('RECOMPLAUNCHER') == '1':
        return state_root() / 'GameData'
    if explicit is not None:
        data = Path(explicit).absolute()
    else:
        pointer = ROOT / 'installation.json'
        unlinked_path(pointer, root=ROOT)
        if not pointer.exists():
            return ROOT / 'GameData'
        record = read_record(pointer, ROOT)
        value = record.get('data')
        if record.get('version') != 1 or not isinstance(value, str) or not value:
            raise ValueError('The selected installation is invalid. Select your existing installation again.')
        data = Path(value)
        if value == 'GameData':
            data = ROOT / 'GameData'
        elif not data.is_absolute() or '..' in data.parts:
            raise ValueError('Invalid selected installation path.')
    unlinked_path(data, root=data)
    return data


def select_installation(path, cancel=None):
    data = Path(path).absolute()
    unlinked_path(data, root=data)
    if not (data / 'installed/installed.json').is_file():
        data = data / 'GameData'
    verify_installation(data, cancel)
    pointer = ROOT / 'installation.json'
    unlinked_path(pointer, root=ROOT)
    value = 'GameData' if data.resolve() == (ROOT / 'GameData').resolve() else str(data)
    temporary = ROOT / ('.installation-' + uuid.uuid4().hex)
    try:
        with temporary.open('x', encoding='utf-8') as stream:
            json.dump({'version': 1, 'data': value}, stream)
            stream.flush()
            os.fsync(stream.fileno())
        if cancel is not None:
            check_cancel(cancel)
        os.replace(temporary, pointer)
    finally:
        temporary.unlink(missing_ok=True)
    return data


@contextmanager
def setup_lock(directory):
    """The shared worker holds this lock throughout setup and the running game."""
    directory = Path(directory).absolute()
    unlinked_path(directory, root=directory)
    directory.mkdir(parents=True, exist_ok=True)
    path = directory / '.burner.lock'
    unlinked_path(path, root=directory)
    with path.open('a+b') as stream:
        if os.fstat(stream.fileno()).st_nlink != 1:
            raise ValueError('The setup lock must not be linked.')
        if os.fstat(stream.fileno()).st_size == 0:
            stream.write(b'0')
            stream.flush()
        stream.seek(0)
        try:
            if os.name == 'nt':
                import msvcrt
                msvcrt.locking(stream.fileno(), msvcrt.LK_NBLCK, 1)
            else:
                import fcntl
                fcntl.flock(stream.fileno(), fcntl.LOCK_EX | fcntl.LOCK_NB)
        except OSError:
            raise ValueError('Close the game or other setup window before changing this installation.') from None
        try:
            yield
        finally:
            stream.seek(0)
            if os.name == 'nt':
                msvcrt.locking(stream.fileno(), msvcrt.LK_UNLCK, 1)
            else:
                fcntl.flock(stream.fileno(), fcntl.LOCK_UN)


def source_record(data):
    record = read_record(data / 'installed/installed.json', data)
    mode = record.get('source_mode', 'extracted')
    if record.get('version') != 1 or mode not in ('iso', 'extracted'):
        raise ValueError('Invalid game source. Select your game again.')
    if mode == 'iso':
        path = record.get('iso_path')
        if (not isinstance(path, str) or not Path(path).is_absolute() or
                type(record.get('iso_size')) is not int or record['iso_size'] <= 0 or
                type(record.get('iso_mtime_ns')) is not int):
            raise ValueError('Invalid ISO source. Select the ISO again with Use ISO directly.')
    return record


@contextmanager
def source_disc(record):
    path = Path(record['iso_path'])
    unlinked_path(path, root=path)
    if not path.is_file():
        raise ValueError('The game ISO is unavailable. Reconnect its drive or select its new location with Use ISO directly. Your saves are kept.')
    before = path.stat()
    if (before.st_size, before.st_mtime_ns) != (record['iso_size'], record['iso_mtime_ns']):
        raise ValueError('The game ISO changed. Select it again with Use ISO directly to verify it. Your saves are kept.')
    with Disc(path) as disc:
        yield disc
        after = os.fstat(disc._f.fileno())
        current = path.stat()
        identity = lambda info: (info.st_dev, info.st_ino, info.st_size, info.st_mtime_ns)
        if identity(before) != identity(after) or identity(before) != identity(current):
            raise ValueError('The source ISO changed during setup. Retry with an unchanged file.')


def read_disc_files(disc, required, cancel, target=None, names=(), *, verify_all=True):
    """Authenticate original bytes; only requested host inputs are materialized."""
    import hashlib
    entries = disc.entries()
    for name, row in required.items():
        if name.lower() not in entries or entries[name.lower()][1].size != row['size']:
            raise ValueError('This ISO is not a supported Urban Chaos disc revision.')
    names = set(names)
    selected = required if verify_all else {name: required[name] for name in names}
    total = sum(row['size'] for row in selected.values())
    done = 0
    for name, row in selected.items():
        if cancel is not None:
            check_cancel(cancel)
        entry = entries[name.lower()][1]
        with ExitStack() as stack:
            output = None
            if target is not None and name in names:
                destination = target.joinpath(*name.split('/'))
                destination.parent.mkdir(parents=True, exist_ok=True)
                output = stack.enter_context(destination.open('xb'))
            disc._f.seek(disc.base + entry.sector * 2048)
            digest, left = hashlib.sha256(), entry.size
            while left:
                if cancel is not None:
                    check_cancel(cancel)
                chunk = disc._f.read(min(BLOCK, left))
                if not chunk:
                    raise ValueError('Truncated ISO')
                if output is not None:
                    output.write(chunk)
                digest.update(chunk)
                left -= len(chunk)
                done += len(chunk)
            if not supported_hash(name, digest.hexdigest(), row['sha256']):
                raise ValueError('Disc verification failed: ' + name)
        progress('Importing game files' if len(names) == len(required) and target else
                 'Verifying Xbox ISO', 2 + int(done * 96 / max(1, total)))


@contextmanager
def original_sources(data, names, cancel):
    """Optional converters borrow originals without keeping a second disc copy."""
    original = data / 'installed/game_files'
    marker = data / 'installed/installed.json'
    if not marker.exists() or source_record(data).get('source_mode') != 'iso':
        yield original
        return
    required = manifest()['files']
    names = set(names)
    if not names <= required.keys():
        raise ValueError('Unknown original conversion source.')
    record = source_record(data)
    stage = data / ('.source-' + uuid.uuid4().hex)
    unlinked_path(stage, root=data)
    if shutil.disk_usage(data).free < sum(required[name]['size'] for name in names) + 256 * BLOCK:
        raise ValueError('Not enough free space for temporary original conversion files.')
    stage.mkdir()
    try:
        with source_disc(record) as disc:
            read_disc_files(disc, required, cancel, stage, names, verify_all=False)
        yield stage
    finally:
        unlinked_path(stage, root=data)
        if stage.exists():
            assert stage.parent == data and stage.name.startswith('.source-')
            shutil.rmtree(stage)


def unlinked_path(path, *, root=None):
    """Check managed descendants without rejecting the host's mapped ancestors."""
    shader_seed.unlinked(path, root=root)


def copy_state(source, dest, cancel, *, source_root=None, dest_root=None):
    """Copy the allowlisted save/config tree without following filesystem links."""
    check_cancel(cancel)
    unlinked_path(source, root=source_root)
    unlinked_path(dest, root=dest_root)
    info = source.stat(follow_symlinks=False)
    if stat.S_ISDIR(info.st_mode):
        dest.mkdir()
        for entry in source.iterdir():
            safe_name(entry.name)
            copy_state(entry, dest / entry.name, cancel, source_root=source_root, dest_root=dest_root)
    elif stat.S_ISREG(info.st_mode) and info.st_nlink == 1:
        shutil.copy2(source, dest, follow_symlinks=False)
        unlinked_path(source, root=source_root)
        unlinked_path(dest, root=dest_root)
        after = source.stat(follow_symlinks=False)
        copied = dest.stat(follow_symlinks=False)
        if (not stat.S_ISREG(copied.st_mode) or copied.st_size != info.st_size or
                (after.st_dev, after.st_ino, after.st_size, after.st_mtime_ns) !=
                (info.st_dev, info.st_ino, info.st_size, info.st_mtime_ns)):
            raise ValueError('Previous game data changed during import. Close the game and try again.')
    else:
        raise ValueError('Previous game data contains an unsupported linked or special file: ' + str(source))
    check_cancel(cancel)


def stage_legacy_state(data, stage, cancel):
    """First ISO import may copy old saves; launch/status never consult AppData."""
    if data.resolve() != (ROOT / 'GameData').resolve():
        return None
    runtime = data / 'xbe-runtime'
    unlinked_path(runtime, root=data)
    if runtime.exists():
        return None
    local = os.environ.get('LOCALAPPDATA')
    if not local or not Path(local).is_absolute():
        return None
    legacy = Path(local) / 'UrbanChaosBurnerEdition'
    source = legacy / 'xbe-runtime'
    unlinked_path(source, root=legacy)
    if not source.exists():
        return None
    if not source.is_dir() or not ready(legacy):
        raise ValueError('The previous game data is incomplete or incompatible. Your old saves were kept; repair the previous install before importing them.')
    check_cancel(cancel)
    staged = stage / '.portable-runtime'
    staged.mkdir()
    progress('Copying previous saves and settings into GameData', 99)
    for entry in source.iterdir():
        is_directory = (entry.name == 'shader-cache' or
                        re.fullmatch(r'hdd(?:[1-9][0-9]*)?', entry.name))
        if not is_directory and entry.name not in ('settings.toml', 'xboxrecomp.ini'):
            continue
        unlinked_path(entry, root=legacy)
        if entry.is_dir() != bool(is_directory):
            raise ValueError('Invalid previous game state: ' + entry.name)
        copy_state(entry, staged / entry.name, cancel, source_root=legacy, dest_root=data)
    return staged


def publish_import(data, stage, staged_runtime, cancel):
    """Commit assets and optional first-import state together, restoring on failure."""
    install = data / 'installed'
    runtime = data / 'xbe-runtime'
    backup = data / ('.previous-' + uuid.uuid4().hex)
    unlinked_path(install, root=data)
    unlinked_path(runtime, root=data)
    if staged_runtime is not None and runtime.exists():
        raise ValueError('Portable saves appeared during import. Retry to keep that existing state.')
    previous = copied_runtime = installed = False
    try:
        check_cancel(cancel)
        if install.exists():
            install.rename(backup)
            previous = True
        if staged_runtime is not None:
            staged_runtime.rename(runtime)
            copied_runtime = True
        check_cancel(cancel)
        stage.rename(install)
        installed = True
        check_cancel(cancel)
    except BaseException:
        try:
            if installed:
                install.rename(stage)
            if copied_runtime:
                runtime.rename(staged_runtime)
        finally:
            if previous and not install.exists():
                backup.rename(install)
        raise


def manifest():
    unlinked_path(ROOT / 'tools/disc-manifest.json', root=ROOT)
    data = json.loads((ROOT / 'tools/disc-manifest.json').read_text())
    # The bundled manifest is a trust boundary too; never allow it to escape the stage.
    seen = set()
    for name, row in data['files'].items():
        parts = name.split('/')
        for part in parts:
            safe_name(part)
        if name.lower() in seen or not isinstance(row['size'], int) or row['size'] < 0:
            raise ValueError('Invalid bundled disc manifest')
        if len(row['sha256']) != 64 or any(c not in '0123456789abcdef' for c in row['sha256']):
            raise ValueError('Invalid bundled disc hash')
        seen.add(name.lower())
    if 'Default.xbe' not in data['files']:
        raise ValueError('The bundled disc manifest has no executable')
    return data


def read_game_folder(folder, required, target, cancel):
    """Copy only authenticated disc files; tolerate Xbox filename casing."""
    unlinked_path(folder, root=folder)
    if not folder.is_dir():
        raise ValueError('Choose the extracted Xbox game folder containing Default.xbe.')
    directories = {}
    for index, (name, row) in enumerate(required.items()):
        check_cancel(cancel)
        source = folder
        for part in name.split('/'):
            unlinked_path(source, root=folder)
            if source not in directories:
                entries = {}
                for entry in source.iterdir():
                    key = entry.name.lower()
                    if key in entries:
                        raise ValueError('Duplicate extracted game filename: ' + entry.name)
                    entries[key] = entry
                directories[source] = entries
            source = directories[source].get(part.lower())
            if source is None:
                raise ValueError('Missing original game file: ' + name)
        unlinked_path(source, root=folder)
        if not source.is_file() or source.stat().st_size != row['size']:
            raise ValueError('Unsupported original game file: ' + name)
        dest = target / name
        dest.parent.mkdir(parents=True, exist_ok=True)
        with source.open('rb') as reader, dest.open('xb') as writer:
            remaining = row['size']
            while remaining:
                check_cancel(cancel)
                chunk = reader.read(min(1024 * 1024, remaining))
                if not chunk:
                    raise ValueError('Original game file changed during import: ' + name)
                writer.write(chunk)
                remaining -= len(chunk)
            if reader.read(1):
                raise ValueError('Original game file changed during import: ' + name)
        if not supported_hash(name, sha(dest), row['sha256']):
            raise ValueError('Original game file verification failed: ' + name)
        progress('Importing original game files', 5 + int(80 * (index + 1) / len(required)))


def import_iso(iso_path, data, cancel, *, direct=False, extracted=False):
    """Verify the disc, then publish assets while preserving existing portable saves."""
    check_cancel(cancel)
    required = manifest()['files']
    unlinked_path(data, root=data)
    data.mkdir(parents=True, exist_ok=True)
    stage = data / ('.import-' + uuid.uuid4().hex)
    stage.mkdir()
    game = stage / 'game_files'
    game.mkdir()
    try:
        progress('Checking Xbox disc', 1)
        iso_path = Path(iso_path).absolute()
        unlinked_path(iso_path, root=iso_path)
        if direct and extracted:
            raise ValueError('Extracted folders must be imported.')
        if not extracted and not iso_path.is_file():
            raise ValueError('Select a supported Xbox ISO/XISO file.')
        if iso_path.resolve().is_relative_to((data / 'installed').resolve()):
            raise ValueError('Keep the source ISO outside the managed installed folder before selecting it.')
        source = iso_path.stat()
        marker = {'version': 1, 'disc_manifest': sha(ROOT / 'tools/disc-manifest.json'),
                  'files': len(required), 'importer': 'burner-xbe-0.5.2',
                  'source_mode': 'iso' if direct else 'extracted'}
        if direct:
            marker.update(iso_path=str(iso_path), iso_size=source.st_size,
                          iso_mtime_ns=source.st_mtime_ns)
        names = set(required) & SOURCE_FILES if direct else set(required)
        if shutil.disk_usage(data).free < sum(required[name]['size'] for name in names) + 256 * BLOCK:
            raise ValueError('Not enough free space to prepare the game while keeping your current install.')
        record = dict(iso_path=str(iso_path), iso_size=source.st_size, iso_mtime_ns=source.st_mtime_ns)
        if extracted:
            read_game_folder(iso_path, required, game, cancel)
        else:
            with source_disc(record) as disc:
                read_disc_files(disc, required, cancel, game, names)
        check_cancel(cancel)
        _ensure_coop_assets(game, data, cancel=cancel)
        after = iso_path.stat()
        if not extracted and ((source.st_dev, source.st_ino, source.st_size, source.st_mtime_ns) !=
                (after.st_dev, after.st_ino, after.st_size, after.st_mtime_ns)):
            raise ValueError('The source ISO changed during setup. Retry with an unchanged file.')
        (stage / 'installed.json').write_text(json.dumps(marker), encoding='utf-8')
        staged_runtime = stage_legacy_state(data, stage, cancel)
        publish_import(data, stage, staged_runtime, cancel)
        progress('Ready to play', 100)
    finally:
        if stage.exists():
            # Only remove this operation's private staging directory.
            assert stage.resolve().parent == data.resolve() and stage.name.startswith('.import-')
            shutil.rmtree(stage)


def check_installation(data, *, full=False, cancel=None):
    record = source_record(data)
    required = manifest()['files']
    if record['disc_manifest'] != sha(ROOT / 'tools/disc-manifest.json'):
        raise ValueError('The installed disc revision differs. Select your supported Xbox ISO again.')
    direct = record.get('source_mode') == 'iso'
    names = set(required) & SOURCE_FILES if direct else set(required)
    source_xbe = None
    if direct:
        with source_disc(record) as disc:
            if full:
                read_disc_files(disc, required, cancel)
            import hashlib
            entries = disc.entries()
            row = required['Default.xbe']
            entry = entries.get('default.xbe', (None, None))[1]
            if entry is None or entry.size != row['size']:
                raise ValueError('The selected ISO has an unsupported Xbox executable.')
            source_xbe = hashlib.sha256(disc.read(entry)).hexdigest()
            if not supported_hash('Default.xbe', source_xbe, row['sha256']):
                raise ValueError('The selected ISO has an unsupported Xbox executable.')
    for name in names:
        if cancel is not None:
            check_cancel(cancel)
        row = required[name]
        path = data / 'installed/game_files' / name
        unlinked_path(path, root=data)
        # Older direct-ISO installs did not need this small conversion source.
        if direct and name == 'shield.lst' and not path.exists():
            continue
        if not path.is_file() or path.stat().st_size != row['size']:
            raise ValueError('Installed game files need repair. Select your Xbox ISO again: ' + name)
        if full or name == 'Default.xbe':
            digest = sha(path)
            if (not supported_hash(name, digest, row['sha256']) or
                    (name == 'Default.xbe' and source_xbe is not None and digest != source_xbe)):
                raise ValueError('Installed game verification failed: ' + name)
    return record


def ready(data):
    """Existing extracted installs and authenticated direct-ISO sources are accepted."""
    try:
        check_installation(data)
        return True
    except (OSError, ValueError, KeyError, TypeError):
        return False


def asset_images(*, verify_prototypes=False, cancel=None):
    """Pair each image with its optional Roll Call edition, independent of filename."""
    assets = ROOT / 'assets'
    unlinked_path(assets, root=ROOT)
    if not assets.is_dir():
        return []
    images = [p for p in assets.iterdir() if p.suffix.lower() in ('.iso', '.xiso')]
    if not images:
        return []
    try:
        from roll_call_dlc import DISCS
    except ImportError:
        # A missing optional converter must not block Xbox setup.
        DISCS = {}
    by_size = {size: (edition, digest) for edition, (size, digest) in DISCS.items()}
    result = []
    for path in images:
        edition = None
        if path.suffix.lower() == '.iso':
            try:
                unlinked_path(path, root=ROOT)
                info = path.stat(follow_symlinks=False)
                if stat.S_ISREG(info.st_mode) and info.st_size in by_size:
                    edition, expected = by_size[info.st_size]
                    # Status uses size only. Exclude only verified discs from Xbox
                    # auto-setup. The DLC installer checks its own SHA-256.
                    if verify_prototypes:
                        if cancel is not None:
                            check_cancel(cancel)
                        if sha(path) != expected:
                            edition = None
            except (OSError, ValueError):
                edition = None
        result.append((path, edition))
    return result


def roll_call_installed(data, edition):
    marker = data / 'xbe-runtime/roll-call' / edition / 'manifest.json'
    try:
        record = read_record(marker, data)
        return (marker.stat().st_nlink == 1 and record.get('edition') == edition
                and isinstance(record.get('maps'), dict) and '2-01' in record['maps'])
    except (OSError, ValueError, RecursionError):
        return False


def installation_status(data):
    result = {'ready': False, 'source_mode': '', 'iso_path': '', 'data': str(data),
              'message': 'Select your supported Xbox ISO or an existing installation.',
              'skip_startup': skip_startup_enabled()}
    result.update(diagnostics.status(state_root()))
    try:
        candidates = {edition for _, edition in asset_images()}
    except (OSError, ValueError):
        candidates = set()
    for edition in ('may', 'october'):
        result[f'roll_call_{edition}_asset'] = edition in candidates
        result[f'roll_call_{edition}_installed'] = roll_call_installed(data, edition)
    try:
        record = source_record(data)
        result['source_mode'] = record.get('source_mode', 'extracted')
        result['iso_path'] = record.get('iso_path', '')
        check_installation(data)
        result.update(ready=True, message='Ready to play from your ISO. Keep it in place.' if
                      result['source_mode'] == 'iso' else 'Ready to play. Your installed game files are available.')
    except (OSError, ValueError, KeyError, TypeError) as error:
        if (data / 'installed/installed.json').exists():
            result['message'] = str(error)
    return result


def verify_installation(data, cancel=None):
    check_installation(data, full=True, cancel=cancel)
    progress('Game files verified. Saves and add-ons were kept.', 100)
    return installation_status(data)


def auto_setup(data, cancel, *, interactive=False):
    """An existing selection always wins over an image dropped into assets."""
    state = installation_status(data)
    if state['ready'] or (data / 'installed').exists() or (ROOT / 'installation.json').exists():
        return state
    images = [path for path, edition in asset_images(verify_prototypes=True, cancel=cancel)
              if edition is None]
    if len(images) > 1:
        state['message'] = 'More than one ISO is in assets. Choose one in Select Game.'
        return state
    if len(images) == 1:
        if interactive:
            import setup_feedback
            setup_feedback.notify('Press OK to use the Xbox ISO in assets directly. Keep it there for play and updates. To copy the game files instead, use Select Game > Install from ISO. Setup may take several minutes.')
        import_iso(images[0], data, cancel, direct=True)
        return installation_status(data)
    return state


def linked(path):
    return path.is_symlink() or path.is_junction()


def artwork_files(info):
    """Old releases have no artwork field; new ones contain only approved PNGs."""
    artwork = info.get('artwork', {})
    if not isinstance(artwork, dict) or len(artwork) > 512:
        raise ValueError('Invalid runtime artwork list')
    seen = set()
    for name, digest in artwork.items():
        if not isinstance(name, str) or not name.startswith('hd-ui/'):
            raise ValueError('Invalid runtime artwork path')
        leaf = name[6:]
        if (not 0 < len(leaf) < 128 or '..' in leaf or
                not re.fullmatch(r'[A-Za-z0-9_.-]+\.png', leaf) or name.lower() in seen):
            raise ValueError('Invalid runtime artwork filename')
        safe_name(leaf)
        if not isinstance(digest, str) or not re.fullmatch(r'[0-9a-f]{64}', digest):
            raise ValueError('Invalid runtime artwork hash')
        path = ROOT / 'runtime' / name
        unlinked_path(path, root=ROOT)
        if (linked(path.parent) or linked(path) or not path.is_file() or
                not 0 < path.stat().st_size <= ARTWORK_LIMIT or sha(path) != digest):
            raise ValueError('The release artwork is incomplete or damaged. Extract the entire ZIP again.')
        seen.add(name.lower())
    return artwork


def runtime_files():
    unlinked_path(ROOT / 'tools/runtime-manifest.json', root=ROOT)
    info = json.loads((ROOT / 'tools/runtime-manifest.json').read_text())
    if not isinstance(info, dict) or not isinstance(info.get('files'), dict) or set(info['files']) != set(RUNTIME_FILES):
        raise ValueError('Invalid runtime package file list')
    for name, digest in info['files'].items():
        unlinked_path(ROOT / 'runtime' / name, root=ROOT)
        if (not isinstance(digest, str) or not re.fullmatch(r'[0-9a-f]{64}', digest) or
                not (ROOT / 'runtime' / name).is_file() or sha(ROOT / 'runtime' / name) != digest):
            raise ValueError('The release runtime is incomplete or damaged. Extract the entire ZIP again.')
    artwork_files(info)
    shader_seed.validate(ROOT / 'runtime/shader-seed', info.get('shader_seed', {}), root=ROOT)
    spanish_bundle(info)
    return info


def spanish_bundle(info=None):
    if info is None:
        unlinked_path(ROOT / 'tools/runtime-manifest.json', root=ROOT)
        info = json.loads((ROOT / 'tools/runtime-manifest.json').read_text())
    files = info.get('spanish', {})
    if not files:
        return None
    if not isinstance(files, dict) or set(files) != {'spanish/text.json', 'spanish/credits.txt'}:
        raise ValueError('Invalid bundled Spanish file list.')
    for name, digest in files.items():
        path = ROOT / 'runtime' / name
        unlinked_path(path, root=ROOT)
        if (not isinstance(digest, str) or not re.fullmatch(r'[0-9a-f]{64}', digest) or
                not path.is_file() or not 0 < path.stat().st_size <= 8 * BLOCK or sha(path) != digest):
            raise ValueError('The bundled Spanish translation is damaged. Extract the entire release again.')
    path = ROOT / 'runtime/spanish/text.json'
    return path, spanish_text.load_bundle(path, root=ROOT)


def ensure_spanish(data, info=None, cancel=None):
    """Generate only the managed translation; keep imported originals and saves untouched."""
    bundled = spanish_bundle(info)
    if bundled is None:
        return
    path, bundle = bundled
    original = data / 'installed/game_files'
    parent = data / 'xbe-runtime/translations'
    dest = parent / 'es-zarf'
    unlinked_path(original, root=data)
    unlinked_path(dest, root=data)
    check = lambda: check_cancel(cancel) if cancel is not None else None
    check()
    expected = ''.join(f"{row['file']} {row['size']}\n" for row in bundle['files'])
    paths = [dest / row['file'] for row in bundle['files']]
    for target in [dest / 'manifest.txt', *paths]:
        unlinked_path(target, root=data)
    if ((dest / 'manifest.txt').is_file() and
            (dest / 'manifest.txt').stat().st_size <= 8192 and
            (dest / 'manifest.txt').read_bytes().replace(b'\r\n', b'\n') == expected.encode('ascii') and
            all(p.is_file() and p.stat().st_size == row['size'] and sha(p) == row['sha256']
                for p, row in zip(paths, bundle['files']))):
        return
    check()
    parent.mkdir(parents=True, exist_ok=True)
    stage = parent / ('.spanish-' + uuid.uuid4().hex)
    backup = parent / ('.previous-es-zarf-' + uuid.uuid4().hex)
    moved = installed = False
    try:
        spanish_text.build(original, path, stage, cancel=check,
                           source_root=data, bundle_root=ROOT, output_root=data)
        check()
        if dest.exists():
            dest.rename(backup)
            moved = True
        stage.rename(dest)
        installed = True
        check()
    except BaseException:
        if installed:
            dest.rename(stage)
        if moved:
            backup.rename(dest)
        raise
    finally:
        if stage.exists():
            assert stage.resolve().parent == parent.resolve() and stage.name.startswith('.spanish-')
            shutil.rmtree(stage)


def coop_recipe(info=None, key='coop_assets'):
    """An optional local-derivation recipe, never bundled original resources."""
    if info is None:
        unlinked_path(ROOT / 'tools/runtime-manifest.json', root=ROOT)
        info = json.loads((ROOT / 'tools/runtime-manifest.json').read_text())
    if not isinstance(info, dict):
        raise ValueError('Invalid runtime package metadata.')
    if key not in info:
        return None  # Older packages do not derive these resources.
    recipe = info[key]
    if (not isinstance(recipe, dict) or set(recipe) != {'version', 'size', 'sha256'} or
            type(recipe['version']) is not int or recipe['version'] != 1 or
            type(recipe['size']) is not int or not 0xC8 < recipe['size'] <= 16 * BLOCK or
            not isinstance(recipe['sha256'], str) or
            not re.fullmatch('[0-9a-f]{64}', recipe['sha256'])):
        raise ValueError('Invalid co-op resource recipe.')
    return recipe


def _ensure_coop_archive(game, data, key, info, cancel, rows, verified, *, skin=None):
    """Derive a managed LST; original disc files and player state stay untouched."""
    recipe = coop_recipe(info, key)
    if recipe is None:
        return
    check = lambda: check_cancel(cancel) if cancel is not None else None
    check()
    level = {'coop_turrets03': '3-01', 'coop_turrets08': '8-01'}.get(key)
    turret = level is not None
    injection = key == 'coop_injection'
    corpse_shield = key == 'corpse_shield'
    names = ((skin[1], '40-01.ent') if skin else
             ('shield.lst', '40-01.ent', '12-01.ent') if corpse_shield else
             (level + '.ent',) if turret else (('1-01.ent',) if injection else ('40-01.ent',)))
    sources = [game / name for name in names]
    dest = game / (f'coopskin{skin[0]:02d}.lst' if skin else 'corpseshield.lst' if corpse_shield else
                   key.replace('coop_', 'coop') + '.lst' if turret or injection else 'coopcharacters.lst')
    for path in (*sources, dest):
        unlinked_path(path, root=data)
    if (corpse_shield and not sources[0].exists() and game == data / 'installed/game_files' and
            source_record(data).get('source_mode') == 'iso'):
        # Borrow the authenticated disc source without reimporting or touching saves.
        with original_sources(data, ('shield.lst',), cancel) as borrowed:
            temporary = game / ('.coop-characters-' + uuid.uuid4().hex)
            try:
                with (borrowed / 'shield.lst').open('rb') as source, temporary.open('xb') as target:
                    shutil.copyfileobj(source, target)
                check()
                unlinked_path(sources[0], root=data)
                os.replace(temporary, sources[0])
            finally:
                temporary.unlink(missing_ok=True)
    for source in sources:
        if source in verified:
            continue
        row = rows.get(source.name)
        if (row is None or not source.is_file() or source.stat().st_size != row['size'] or
                sha(source) != row['sha256']):
            raise ValueError('An original co-op resource archive is missing or changed. Import your supported Xbox ISO again.')
    verified.update(sources)
    if dest.exists() and not dest.is_file():
        raise ValueError('Invalid managed co-op resource path.')
    if dest.is_file() and dest.stat().st_size == recipe['size'] and sha(dest) == recipe['sha256']:
        return
    helper_name = ('corpse_shield_assets.py' if corpse_shield else 'coop_turret_assets.py' if turret else
                   'coop_injection_assets.py' if injection else 'coop_assets.py')
    helpers = (helper_name, 'analyze_frontend.py')
    if corpse_shield:
        helpers += ('coop_injection_assets.py',)
    for name in helpers:
        helper = ROOT / 'tools' / name
        unlinked_path(helper, root=ROOT)
        if not helper.is_file():
            raise ValueError('The co-op resource setup is incomplete. Extract the entire build again.')
    temporary = game / ('.coop-characters-' + uuid.uuid4().hex)
    try:
        progress('Preparing corpse shield' if corpse_shield else 'Preparing co-op turret resources' if turret else
                 'Preparing partner healing animation' if injection else 'Preparing co-op character resources', 99)
        spec = importlib.util.spec_from_file_location('burner_' + key, ROOT / 'tools' / helper_name)
        builder = importlib.util.module_from_spec(spec)
        old_path = sys.path[:]
        try:
            sys.path.insert(0, str(ROOT / 'tools'))
            spec.loader.exec_module(builder)
        finally:
            sys.path[:] = old_path
        report = (builder.build_archive(game, temporary, level=level, cancel=check) if turret else
                  builder.build_archive(game, temporary, cancel=check) if injection or corpse_shield else
                  builder.build_skin(sources[0], temporary, skin[0], cancel=check) if skin else
                  builder.build(sources[0], temporary, cancel=check))
        check()
        if (report['sha256'] != recipe['sha256'] or report['size'] != recipe['size'] or
                temporary.stat().st_size != recipe['size'] or sha(temporary) != recipe['sha256'] or
                any(sha(source) != rows[source.name]['sha256'] for source in sources)):
            raise ValueError('Co-op resource verification failed. Your existing data was kept.')
        unlinked_path(dest, root=data)
        check()
        os.replace(temporary, dest)
    finally:
        if temporary.exists():
            temporary.unlink()


def _ensure_coop_assets(game, data, info=None, cancel=None):
    if info is None:
        unlinked_path(ROOT / 'tools/runtime-manifest.json', root=ROOT)
        info = json.loads((ROOT / 'tools/runtime-manifest.json').read_text())
    if not isinstance(info, dict):
        raise ValueError('Invalid runtime package metadata.')
    keys = ('coop_assets', 'coop_turrets03', 'coop_turrets08', 'coop_injection', 'corpse_shield')
    skins = info.get('coop_skins', [])
    if not isinstance(skins, list) or len(skins) > 100:
        raise ValueError('Invalid co-op skin recipes')
    if not skins and not any(key in info for key in keys):
        return
    # One authenticated disc directory per setup pass. No verification state
    # survives a new launch. Newly built archives still recheck their inputs.
    rows = manifest()['files']
    verified = set()
    for key in keys:
        _ensure_coop_archive(game, data, key, info, cancel, rows, verified)
    for index, row in enumerate(skins):
        if (not isinstance(row, list) or len(row) != 3 or not isinstance(row[0], str)
                or row[0] not in spanish_text.FILES):
            raise ValueError('Invalid co-op skin source')
        recipe = dict(version=1, size=row[1], sha256=row[2])
        _ensure_coop_archive(game, data, 'coop_assets', {'coop_assets': recipe}, cancel,
                             rows, verified, skin=(index, row[0]))


def ensure_coop_assets(data, info=None, cancel=None):
    _ensure_coop_assets(data / 'installed/game_files', data, info, cancel)


def language_settings(data, selected=None, *, packs=None):
    """Read/write only the portable language key; preserve every other setting."""
    runtime=Path(data)/'xbe-runtime'
    config=runtime/'settings.toml'
    unlinked_path(config, root=data)
    text=config.read_text(encoding='utf-8') if config.exists() else ''
    settings=tomllib.loads(text)
    current=settings.get('language',0)
    if packs is None:
        packs = custom_translations.discover(data, prepare=selected is not None)
    custom, errors = packs
    def supported(value):
        return type(value) is int and (value in range(5) or value in custom.values())
    if not supported(current): current=0
    bundled = spanish_bundle()
    pack=runtime/'translations/es-zarf'
    available=False
    if bundled is None and (pack/'manifest.txt').is_file():
        unlinked_path(pack/'manifest.txt', root=data)
        rows=(pack/'manifest.txt').read_text().splitlines()
        names=set()
        for row in rows:
            fields=row.split()
            if len(fields)!=2 or not re.fullmatch(r'[0-9]{1,2}-01\.ent',fields[0]) or not fields[1].isdigit():break
            name,size=fields[0],int(fields[1]);path=pack/name
            unlinked_path(path, root=data)
            if name in names or not 200<=size<=64*1024*1024 or not path.is_file() or path.stat().st_size!=size:break
            names.add(name)
        else: available=len(names)==27
    if bundled is not None:
        available = ready(data)
    if selected is not None:
        if isinstance(selected, str):
            selected = (int(selected) if re.fullmatch('[0-9]{1,10}', selected) else
                        next((key for name, key in custom.items() if name.lower() == selected.lower()), None))
        if not supported(selected):
            reason = ' ' + errors[0] if errors else ''
            raise ValueError('Invalid or unavailable language. Check your translations folder.' + reason)
        if selected==4 and not available:raise ValueError('Import your supported Xbox ISO before selecting Spanish.')
        if selected==4 and bundled is not None:ensure_spanish(data)
        # Insert a root key before any TOML table; never change a similarly named table key.
        lines=text.splitlines(keepends=True);end=next((i for i,s in enumerate(lines) if s.lstrip().startswith('[')),len(lines))
        matches=[i for i in range(end) if re.match(r'\s*language\s*=',lines[i])]
        if len(matches)>1:raise ValueError('Duplicate language setting.')
        if matches:lines[matches[0]]='language = '+str(selected)+'\n'
        else:lines.insert(0,'language = '+str(selected)+'\n')
        updated=''.join(lines)
        check=tomllib.loads(updated)
        assert check==dict(settings,language=selected)
        runtime.mkdir(parents=True,exist_ok=True)
        temp=runtime/('.language-'+uuid.uuid4().hex)
        try:
            temp.write_text(updated,encoding='utf-8');os.replace(temp,config)
        finally:
            if temp.exists():temp.unlink()
        current=selected
    result = {'language':current,'spanish_available':available}
    if custom:
        result['custom_languages'] = custom
    if errors:
        result['translation_errors'] = errors
    return result


def startup_path():
    root = state_root()
    path = root / 'GameData/.skip-startup'
    unlinked_path(path, root=root)
    if path.exists():
        info = path.stat()
        if not stat.S_ISREG(info.st_mode) or info.st_nlink != 1:
            raise ValueError('The startup preference must be a regular, unlinked file.')
    return path


def skip_startup_enabled():
    try:
        path = startup_path()
        return path.is_file() and path.stat().st_size == 2 and path.read_bytes() == b'1\n'
    except (OSError, ValueError):
        return False


def startup_settings(value=None):
    if value is not None:
        if value not in ('on', 'off'):
            raise ValueError('Choose skip startup on or off.')
        path = startup_path()
        if value == 'off':
            path.unlink(missing_ok=True)
        else:
            path.parent.mkdir(parents=True, exist_ok=True)
            temporary = path.with_name('.skip-startup-' + uuid.uuid4().hex)
            unlinked_path(temporary, root=state_root())
            created = False
            try:
                with temporary.open('xb') as stream:
                    created = True
                    stream.write(b'1\n')
                os.replace(temporary, path)
            finally:
                if created:
                    temporary.unlink(missing_ok=True)
    enabled = skip_startup_enabled()
    return {'skip_startup': enabled, 'message': 'Skip startup is ' + ('on' if enabled else 'off') +
            '. Applies next game session. When on, skips intro videos and Press Start to profile selection; mission videos are unchanged.'}


def launch(data, language=None, *, interactive=False, prepare_only=False, skip_startup=None,
           support_logging=False, _online_resume=False):
    """Keep new runtime settings/hdd separate; diagnostic environment never leaks in."""
    unlinked_path(data, root=data)
    state = auto_setup(data, ROOT / ('.cancel-auto-' + uuid.uuid4().hex), interactive=interactive)
    if not state['ready']:
        raise ValueError(state['message'])
    info = runtime_files()
    ensure_coop_assets(data, info)
    ensure_spanish(data, info)
    data = data.resolve()
    runtime = data / 'xbe-runtime'
    if linked(runtime) or runtime.resolve().parent != data:
        raise ValueError('The runtime directory must stay inside the game data folder.')
    runtime.mkdir(parents=True, exist_ok=True)
    seed = info.get('shader_seed', {})
    managed = os.environ.get('RECOMPLAUNCHER') == '1'
    files = {**({} if managed else info['files']), **info.get('artwork', {}),
             **{'shader-seed/' + name: digest for name, digest in seed.items()}}
    seed_directory = runtime / 'shader-seed'
    unlinked_path(seed_directory, root=data)
    obsolete_seed = [path for path in seed_directory.glob('v1-*.bin')
                     if shader_seed.filename(path.name) and path.name not in seed]
    for path in obsolete_seed:
        unlinked_path(path, root=data)
        if not path.is_file():
            raise ValueError('Invalid managed shader seed entry.')
    # Validate every destination before copying any part of an update.
    for name in files:
        dest = runtime / name
        unlinked_path(dest, root=data)
        if linked(dest) or linked(dest.parent) or not dest.resolve().is_relative_to(runtime):
            raise ValueError('Runtime update paths must stay inside the runtime folder.')
    for name, digest in files.items():
        dest = runtime / name
        if dest.is_file() and sha(dest) == digest:
            continue
        dest.parent.mkdir(parents=True, exist_ok=True)
        temp = dest.parent / ('.update-' + uuid.uuid4().hex)
        try:
            shutil.copy2(ROOT / 'runtime' / name, temp)
            if sha(temp) != digest:
                raise ValueError('Runtime copy verification failed')
            os.replace(temp, dest)
        finally:
            if temp.exists():
                temp.unlink()
    # Retire only the managed seed; never erase the player's learned shader cache.
    for path in obsolete_seed:
        path.unlink()
    packs = custom_translations.discover(data, prepare=True)
    if language is not None or (runtime / 'translations/es-voices').exists():
        language = language_settings(data, language, packs=packs)['language']
    if (runtime / 'translations/es-voices').exists() and language == 4:
        from spanish_voice_setup import validate
        bundle = spanish_bundle(info)
        if bundle is not None:
            validate(data, sha(bundle[0]))
    if prepare_only:
        return
    env = {k: v for k, v in os.environ.items()
           if not k.upper().startswith(('UCRR_', 'XBE_', 'XBOX_LOG_')) and k.upper() != 'BURNER_AIM_LOG'}
    env['UCRR_GAME_ASSETS'] = str(data / 'installed/game_files')
    import online_setup
    online_setup.prepare(runtime, env, _online_resume)
    if state['source_mode'] == 'iso':
        env['UCRR_GAME_ISO'] = state['iso_path']
    if skip_startup is None:
        skip_startup = skip_startup_enabled()
    if skip_startup:
        env['UCRR_SKIP_STARTUP'] = '1'
    # Only the saved launcher choice enables public logging, never inherited probes.
    session = diagnostics.Session(state_root(), 'game', diagnostics.GAME_LIMIT,
                                  opt_in=support_logging if managed else None)
    if session.stream is not None:
        env['UCRR_SESSION_LOG'] = '1'
        session.append('Version: ' + info['version'] + '\nRuntime SHA256: ' + info['files'][RUNTIME_NAME] + '\n')
        config = runtime / 'settings.toml'
        try:
            unlinked_path(config, root=data)
            if config.is_file() and config.stat().st_size <= 65536:
                session.append(b'Saved settings:\n' + config.read_bytes() + b'\n')
        except (OSError, ValueError) as error:
            session.append('Settings could not be logged: ' + str(error) + '\n')
    try:
        with open(os.devnull, 'wb') as null:
            executable = ROOT / 'runtime' / RUNTIME_NAME if managed else runtime / RUNTIME_NAME
            proc = subprocess.Popen([str(executable)], cwd=runtime, env=env,
                                    stdout=null, stderr=subprocess.PIPE,
                                    creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0))
            tail = deque(maxlen=32)
            with diagnostics.watch_game(session, proc, info['version'], info['files'][RUNTIME_NAME],
                                        state['source_mode']) as watch:
                while True:
                    chunk = proc.stderr.read1(4096)
                    if not chunk:
                        break
                    tail.append(chunk)
                    session.append(chunk)
                    if watch is not None:
                        watch.feed(chunk)
                code = proc.wait()
            session.append('\nExit code: ' + hex(code & 0xffffffff) + '\n')
    finally:
        session.close()
    if (code & 0xffffffff) == online_setup.RESTART_CODE:
        if _online_resume:
            raise RuntimeError('Online setup requested another restart. Please reopen the launcher.')
        online_setup.activate(runtime)
        return launch(data, language, interactive=interactive, skip_startup=skip_startup,
                      support_logging=support_logging, _online_resume=True)
    if code:
        report = data / 'last-error.txt'
        header = ('Version: ' + info['version'] + '\nExit code: ' + hex(code & 0xffffffff) +
                  '\nRuntime SHA256: ' + info['files'][RUNTIME_NAME] + '\n')
        message = 'The game closed unexpectedly (code ' + hex(code & 0xffffffff) + ').'
        if code == 0x55434701:
            message = 'Graphics initialization failed. Check your graphics driver.'
            if env.get('STEAM_COMPAT_DATA_PATH') and b'd3d12: DXGI factory failed' in b''.join(tail):
                # The same HRESULT covers missing features and filtered GPUs.
                message = ('Graphics initialization failed while Proton was creating the DXGI factory. '
                           'Update SteamOS or your Linux Vulkan driver, then restart and retry. '
                           'Check the Proton log for skipped adapters or missing Vulkan features.')
                header += message + '\n'
        try:
            setup_feedback.write_report(report, header.encode('utf-8') + b''.join(tail))
            message += ' Error details were saved to ' + str(report)
        except Exception as failure:
            message += ' Could not save error details: ' + str(failure)
        raise RuntimeError(message)


def install_roll_call(iso, data, edition, cancel):
    """Import only into the selected installation while its setup lock is held."""
    if edition not in ('may', 'october') or (iso is not None and iso.suffix.lower() != '.iso'):
        raise ValueError('Choose May or October and select the matching Roll Call prototype ISO.')
    if cancel is not None:
        check_cancel(cancel)
    check_installation(data, cancel=cancel)
    if iso is None:
        candidates = [path for path, found in asset_images() if found == edition]
        if len(candidates) != 1:
            raise ValueError('Place one matching Roll Call ' + edition.title() +
                             ' 2004 ISO in assets or select its file explicitly.')
        iso = candidates[0]
    iso = iso.absolute()
    unlinked_path(iso, root=iso)
    if not iso.is_file():
        raise ValueError('Select an existing Roll Call prototype ISO.')
    marker = data / 'xbe-runtime/roll-call' / edition / 'manifest.json'
    unlinked_path(marker, root=data)
    if iso.resolve().is_relative_to(marker.parent.resolve()):
        raise ValueError('Keep the source ISO outside its converted map folder.')
    if marker.exists() and (not marker.is_file() or marker.stat().st_nlink != 1):
        raise ValueError('The Roll Call manifest must be a regular, unlinked file.')
    import roll_call_dlc
    roll_call_dlc.install(iso, data, edition, progress, cancel)
    unlinked_path(marker, root=data)
    if not marker.is_file() or not marker.stat().st_size:
        raise ValueError('Roll Call map conversion did not create an installation manifest.')
    progress('Roll Call ' + edition.title() + ' maps installed. Choose Roll Call DLC from the main menu.', 100)


def main():
    class SetupParser(argparse.ArgumentParser):
        def error(self, message):
            raise ValueError(message)

    parser = SetupParser()
    parser.add_argument('action', choices=['import', 'import-folder', 'use-iso', 'use-installation', 'verify', 'auto-setup', 'status', 'launch', 'textures', 'download-textures', 'voices', 'roll-call', 'language', 'diagnostics', 'startup', 'check-updates', 'update'])
    parser.add_argument('--launcher-pid', type=int)
    parser.add_argument('--logging', choices=['on', 'off'])
    parser.add_argument('--skip-startup', choices=['on', 'off'])
    parser.add_argument('--data', type=Path)
    parser.add_argument('--installation', type=Path)
    parser.add_argument('--iso', type=Path)
    parser.add_argument('--edition', choices=('may', 'october'))
    parser.add_argument('--folder', type=Path)
    parser.add_argument('--pack', type=Path)
    parser.add_argument('--cancel', type=Path)
    parser.add_argument('--language', help='Built-in number or installed translation folder name')
    parser.add_argument('--open-folder', action='store_true')
    parser.add_argument('--interactive', action='store_true',
                        help='Show setup results and errors when launched through Steam')
    interactive = '--interactive' in sys.argv[1:]
    action = 'Setup'
    try:
        diagnostics.start(state_root(), action)
        args = parser.parse_args()
        action = args.action
        diagnostics.record('Action=' + action)
        if args.open_folder and (action != 'language' or args.language is not None):
            raise ValueError('Opening the translations folder requires a language query.')
        if args.edition is not None and action != 'roll-call':
            raise ValueError('The edition option is only valid for Roll Call imports.')
        if action == 'check-updates':
            import release_update
            state = release_update.check(ROOT)
            print(json.dumps(state), flush=True)
            if args.interactive:
                setup_feedback.notify(state['message'])
            return 0
        data = state_root() / 'GameData' if action in ('use-installation', 'startup') else selected_data(args.data)
        if args.interactive and action in ('import', 'import-folder', 'use-iso', 'textures', 'download-textures', 'voices', 'roll-call'):
            setup_feedback.notify('Press OK to start ' + {'import': 'ISO import.', 'import-folder': 'extracted game folder import.', 'use-iso': 'direct ISO setup. Keep the ISO in place for future play.',
                'textures': 'HD texture installation.', 'download-textures': 'HD texture download and installation from GitHub.', 'voices': 'Spanish voice installation.',
                'roll-call': 'Roll Call DLC (early preview). Some missions are incomplete and bugs remain.'}[action] +
                '\n\nThis can take several minutes. Leave Steam running; another message will confirm success or explain any error.')
        read_only = (action == 'status' or (action == 'language' and args.language is None and not args.open_folder) or
                     (action == 'startup' and args.skip_startup is None))
        with ExitStack() as locks:
            if not read_only:
                locks.enter_context(setup_lock(ROOT))
                if data.exists() and data.absolute() != ROOT.absolute():
                    locks.enter_context(setup_lock(data))
            if action == 'update':
                import release_update
                if release_update.platform(ROOT) == 'linux':
                    raise ValueError('Close the Steam shortcut and run ./burner.sh update from the package folder. The native updater preserves Linux file permissions and your existing Steam shortcut.')
                if os.name != 'nt':
                    raise ValueError('Use the bundled setup worker through Steam/Proton to update.')
                if args.launcher_pid is None and release_update.platform(ROOT) == 'windows':
                    raise ValueError('Start the update from Manage in the launcher.')
                if args.launcher_pid is not None and args.launcher_pid <= 0:
                    raise ValueError('Invalid launcher process.')
                if release_update.game_running():
                    raise ValueError('Close the game before updating.')
                info = release_update.check(ROOT)
                if info['status'] != 'available':
                    if args.interactive:
                        setup_feedback.notify(info['message'])
                    print(json.dumps(info), flush=True)
                    return 2
                if args.interactive and not setup_feedback.confirm(
                        'Install Burner Edition ' + info['latest_version'] + '?\n\nThe official update will replace launcher files in this folder. Saves, settings, your ISO and installed add-ons are kept. Leave Steam running until setup confirms completion.'):
                    return 2
                notify = lambda event, message, **fields: progress(message, fields.get('percent', 0))
                cancel_update = lambda: check_cancel(args.cancel) if args.cancel else None
                with release_update.exclusive(release_update.safe(ROOT, '.release-update.lock')):
                    current = release_update.read(release_update.safe(ROOT, release_update.MANIFEST))['version']
                    result = release_update.prepare(ROOT, current, release_update.platform(ROOT), notify, cancel_update)
                    try:
                        cancel_update()
                        release_update.launch_worker(ROOT, data, args.launcher_pid,
                            restart=args.launcher_pid is not None, interactive=args.interactive)
                    except Exception:
                        release_update.recover(ROOT)
                        raise
                print(json.dumps({'event': 'release_ready', 'message': 'Update verified; applying after setup closes.', 'version': result['version']}), flush=True)
                return 0
            elif action == 'diagnostics':
                state = diagnostics.configure(state_root(), args.logging) if args.logging is not None else diagnostics.status(state_root())
                diagnostics.start(state_root(), action)
                print(json.dumps(state))
            elif action == 'startup':
                print(json.dumps(startup_settings(args.skip_startup)))
            elif action == 'import-folder':
                if args.folder is None or args.cancel is None:
                    raise ValueError('Folder import requires a game folder and cancellation path.')
                import_iso(args.folder, data, args.cancel, extracted=True)
            elif action in ('import', 'use-iso'):
                if args.iso is None or args.cancel is None:
                    raise ValueError('Import requires an ISO and cancellation path.')
                import_iso(args.iso, data, args.cancel, direct=(action == 'use-iso'))
            elif action == 'use-installation':
                if args.installation is None:
                    raise ValueError('Choose a previous launcher folder or its GameData folder.')
                chosen = args.installation.absolute()
                if not (chosen / 'installed/installed.json').is_file():
                    chosen = chosen / 'GameData'
                if chosen != data and chosen.exists():
                    locks.enter_context(setup_lock(chosen))
                data = select_installation(args.installation, args.cancel)
                print(json.dumps(installation_status(data)))
            elif action == 'verify':
                print(json.dumps(verify_installation(data, args.cancel)))
            elif action == 'auto-setup':
                state = auto_setup(data, args.cancel or ROOT / ('.cancel-auto-' + uuid.uuid4().hex), interactive=args.interactive)
                print(json.dumps(state))
                return 0 if state['ready'] else 2
            elif action == 'download-textures':
                if args.cancel is None or args.pack is not None:
                    raise ValueError('Start the HD texture download from Manage > Add-ons in the launcher.')
                check_installation(data)
                from world_textures import download_install
                download_install(data, args.cancel)
            elif action == 'textures':
                if args.pack is None or args.cancel is None:
                    raise ValueError('Select the HD texture ZIP download.')
                from world_textures import install
                install(args.pack, data, args.cancel)
            elif action == 'roll-call':
                if args.pack is not None or args.folder is not None or args.installation is not None:
                    raise ValueError('Select a single Roll Call prototype ISO.')
                install_roll_call(args.iso, data, args.edition, args.cancel)
            elif action == 'voices':
                if args.iso is None or args.cancel is None or args.pack is not None:
                    raise ValueError('Select your European PS2 ISO (SLES-53991) to import Spanish voices.')
                from spanish_voice_iso import install
                install(args.iso, data, args.cancel)
            elif action == 'status':
                state = installation_status(data)
                print(json.dumps(state))
                if args.interactive:
                    setup_feedback.notify(state['message'])
                return 0 if state['ready'] else 2
            elif action == 'language':
                result = language_settings(data, args.language)
                if args.open_folder:
                    result['translations_path'] = str(custom_translations.directory(data, create=True))
                print(json.dumps(result))
            else:
                launch(data, args.language, interactive=args.interactive)
        if args.interactive and action != 'launch':
            setup_feedback.notify({'import': 'ISO import completed successfully. Restore the normal play command in Steam.',
                'import-folder': 'Game folder import completed. The source folder and ISO are no longer needed for play.',
                'use-iso': 'Direct ISO setup completed successfully. Keep your ISO in place and restore the normal play command in Steam.',
                'use-installation': 'Existing installation selected. Your files and saves stay there without duplication.',
                'verify': 'Game file verification completed successfully.',
                'textures': 'HD textures installed successfully. Restore the normal play command in Steam.',
                'download-textures': 'HD textures installed successfully. Enable them in Graphics after starting the game.',
                'roll-call': 'Maps installed. Restore the normal play command in Steam and choose Roll Call DLC from the main menu.',
                'voices': 'Spanish voices installed. Select Spanish, then restore the normal play command in Steam.',
                'diagnostics': 'Diagnostic logging is ' + ('on' if diagnostics.enabled(ROOT) else 'off') + '. Applies to the next game session. Local logs: ' + str(ROOT / 'GameData/logs'),
                'startup': startup_settings()['message'],
                'language': 'Language settings are ready. Restore the normal play command in Steam.'}[action])
        return 0
    except Exception as error:
        diagnostics.record(action + ' failed: ' + repr(error))
        message = setup_feedback.report_error(ROOT, action, error)
        try:
            progress(message, 0)
        except (OSError, ValueError):
            pass
        if interactive:
            setup_feedback.notify(message, error=True)
        return 1
    finally:
        diagnostics.finish()


if __name__ == '__main__':
    sys.exit(main())
