"""Prepare or play the native Linux build, with all user state outside the AppImage."""
import argparse
from contextlib import contextmanager
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import stat
import subprocess
import sys
import tempfile
import uuid
import zipfile
import zlib

if sys.version_info < (3, 9):
    raise SystemExit('Urban Chaos setup requires Python 3.9 or newer.')

TOOLS = Path(__file__).resolve().parent
ROOT = TOOLS.parent
sys.path.insert(0, str(TOOLS))
import custom_translations
import diagnostics
import import_game as worker
import online_setup

# Linux exposes eight exit bits. Never interpret a generic exit 1 as a Guide restart.
GUIDE_RESTART = 73


# Canonical v15 manifest hashes of the verified Windows conversions. No DLC ships.
CONVERTED = {
    'may': 'bf2df4781e706b7c3e165075fb38c925b80c3d5ddbb7382941b0ca09fb4f3639',
    'october': '7f699bb08d7b5ce0a29bb85349f5e4ca563d1f187e10575eae49cb5cd3eab63b',
}


def install_edition(data, edition, source):
    source = Path(source).absolute()
    worker.unlinked_path(source, root=source)
    target = data / 'xbe-runtime/roll-call' / edition
    worker.unlinked_path(target, root=data)
    if source.is_file() and source.suffix.lower() == '.iso':
        if sys.version_info < (3, 10):
            raise ValueError('Roll Call ISO conversion requires Python 3.10 or newer.')
        import roll_call_dlc
        roll_call_dlc.install(source, data, edition, progress)
        return
    progress('Checking converted Roll Call ' + edition.title(), 1)
    manifest = worker.read_record(source / 'manifest.json', source)
    canonical = json.dumps(manifest, sort_keys=True, separators=(',', ':')).encode()
    if hashlib.sha256(canonical).hexdigest() != CONVERTED[edition]:
        raise ValueError('Choose a matching unmodified Roll Call edition folder or its original ISO.')
    files = {'sounds.rcpcm': manifest['sounds_sha256'], **manifest['frontend'], **manifest['weapons']}
    for level, row in manifest['maps'].items():
        for ext, key in [('rcmap', 'sha256'), ('rcactors', 'actors_sha256'), ('rcevt', 'events_sha256'),
                         ('rcdia', 'dialogue_sha256'), ('rcdeath', 'deaths_sha256')]:
            files[level + '.' + ext] = row[key]
        files.update({level + '.' + ext: value for ext, value in row['mission'].items()})
    if target.exists():
        if worker.read_record(target / 'manifest.json', data) != manifest:
            raise ValueError('A different Roll Call installation already exists. Keep a backup before replacing it.')
        for name, expected in files.items():
            path = target / name
            worker.unlinked_path(path, root=data)
            if not path.is_file() or worker.sha(path) != expected:
                raise ValueError('Existing Roll Call files have changed. Move this edition before reinstalling.')
        return
    target.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=target.parent, prefix='.import-') as folder:
        staged = Path(folder) / edition
        staged.mkdir()
        for index, (name, expected) in enumerate(files.items(), 1):
            path = source / name
            worker.unlinked_path(path, root=source)
            if not path.is_file() or path.stat().st_size > 64 * 1024 * 1024:
                raise ValueError('Missing or invalid Roll Call file ' + name)
            shutil.copyfile(path, staged / name)
            if worker.sha(staged / name) != expected:
                raise ValueError('Roll Call verification failed for ' + name)
            progress('Copying Roll Call ' + edition.title(), index * 99 // len(files))
        (staged / 'manifest.json').write_text(json.dumps(manifest, indent=2) + '\n', encoding='utf-8')
        staged.rename(target)


def progress(message, percent=0):
    # Publish completion only after data conversion and verification finish.
    if percent >= 100:
        return
    print(f'progress {min(99, percent) / 100:.2f} {message}', flush=True)


def storage_path(path):
    """Resolve the storage location before opening any managed files."""
    # A new install may need directories created. A missing *link target*
    # means the card is offline, never an invitation to recreate it on SSD.
    existing = path
    while True:
        try:
            existing.lstat()
            break
        except FileNotFoundError:
            existing = existing.parent
    try:
        return existing.resolve(strict=True) / path.relative_to(existing)
    except (FileNotFoundError, RuntimeError) as error:
        raise ValueError('Game storage is unavailable. Reconnect the drive or check the folder link.') from error


def data_directory(path=None):
    if path is None:
        path = os.environ.get('RECOMPLAUNCHER_DATA')
    if not path:
        if os.environ.get('RECOMPLAUNCHER') == '1':
            raise ValueError('RecompLauncher must provide its data directory.')
        base = os.environ.get('XDG_DATA_HOME') or Path.home() / '.local/share'
        path = Path(base) / 'urban-chaos-burner-edition'
    path = Path(path)
    if not path.is_absolute() or '..' in path.parts:
        raise ValueError('Choose an absolute data directory.')
    managed = os.environ.get('RECOMPLAUNCHER') == '1'
    location = storage_path(path.parent) / path.name
    container = storage_path(location)
    data = storage_path(container / 'GameData')
    # Check both ends. A link inside the program must not redirect setup
    # into its binaries, and a data root must never contain the program.
    allowed = ROOT / 'recompdata'
    if (any(p.is_relative_to(ROOT) and not (managed and p == allowed) for p in (location, container))
            or ROOT.is_relative_to(data)
            or (data.is_relative_to(ROOT) and not (managed and data == allowed / 'GameData'))):
        raise ValueError('Only the RecompLauncher recompdata folder may sit inside the program.')
    linked_data = data != container / 'GameData'
    if location != container or linked_data:
        # RecompLauncher owns its install tree. Only accept a redirected
        # managed installation if the user has already moved the complete data.
        if data.exists():
            info = data.stat()
            if not stat.S_ISDIR(info.st_mode) or info.st_uid != os.geteuid() or info.st_mode & 0o022:
                raise ValueError('Choose a game data folder you own that other users cannot write to.')
        if managed or (linked_data and any(p.name != '.burner.lock' for p in data.iterdir())):
            record = data / 'installed/installed.json'
            worker.unlinked_path(record, root=data)
            if not record.is_file():
                raise ValueError('Move the entire GameData folder to the card before linking it.')
    return data


def choose_action(dialog, title, prompt, options):
    rows = [item for pair in options.items() for item in pair]
    if dialog == 'kdialog':
        menu = ['--title', title, '--menu', prompt, *rows]
    else:
        menu = ['--title', title, '--list', '--width=520', '--height=320', '--no-markup', '--text', prompt, '--column', 'ID',
                '--column', 'Choose an option', '--hide-column', '1', '--print-column', '1', *rows]
    choice = subprocess.run([dialog, *menu], text=True, stdout=subprocess.PIPE)
    kind = choice.stdout.strip()
    return kind if not choice.returncode and kind in options else None


def picker_environment(dialog, folder):
    """Keep chooser geometry local to this dialog and retain desktop preferences."""
    config = Path(os.environ.get('XDG_CONFIG_HOME') or Path.home() / '.config')
    env = dict(os.environ, XDG_CONFIG_HOME=str(folder))
    if dialog == 'kdialog':
        # Plasma ignores --geometry. KConfig keys use the logical screen size
        # at each Deck scaling step, with different names on KDE 5 and 6.
        hints = ['[FileDialogSize]']
        for scale in (1, 1.25, 1.5, 1.75, 2):
            screen_w, screen_h = round(1280 / scale), round(800 / scale)
            width, height = min(900, round(1120 / scale)), min(580, round(650 / scale))
            screen = f'{screen_w}x{screen_h} screen'
            hints.extend((f'Width {screen_w}={width}', f'Height {screen_h}={height}',
                          f'{screen}: Width={width}', f'{screen}: Height={height}'))
        (folder / 'kdialogrc').write_text('\n'.join(hints) + '\n')
        env['XDG_CONFIG_DIRS'] = str(config) + ':' + (os.environ.get('XDG_CONFIG_DIRS') or '/etc/xdg')
    else:
        # GTK 3 ignores Zenity's size hints unless both geometry keys are set.
        settings = folder / 'glib-2.0/settings/keyfile'
        settings.parent.mkdir(parents=True)
        settings.write_text('[org/gtk/settings/file-chooser]\nwindow-position=(32, 32)\nwindow-size=(900, 580)\n')
        for name in ('gtk-3.0', 'gtk-4.0', 'user-dirs.dirs'):
            if (config / name).exists():
                (folder / name).symlink_to(config / name)
        env['GSETTINGS_BACKEND'] = 'keyfile'
    return env


def choose_path(dialog, title, kind='folder'):
    if dialog == 'kdialog':
        picker = ['--title', title]
        picker += ['--getexistingdirectory', str(Path.home())] if kind == 'folder' else [
            '--getopenfilename', str(Path.home()), 'Xbox disc images (*.iso *.xiso *.ISO *.XISO)']
    else:
        picker = ['--file-selection', '--title', title, '--width=900', '--height=580']
        picker += ['--directory'] if kind == 'folder' else ['--file-filter=*.iso *.xiso *.ISO *.XISO']
    with tempfile.TemporaryDirectory(prefix='burner-picker-') as folder:
        selected = subprocess.run([dialog, *picker], text=True, stdout=subprocess.PIPE,
                                  env=picker_environment(dialog, Path(folder)))
    path = selected.stdout.rstrip('\n')
    return path if not selected.returncode and path else None


def choose_source(dialog):
    title = 'Urban Chaos · First-time setup'
    kind = choose_action(dialog, title, 'Choose your original Xbox copy or a previous installation.',
                         {'iso': 'Xbox ISO or XISO', 'folder': 'Extracted folder or Proton install'})
    return choose_path(dialog, title, kind) if kind else None


def location_file():
    config = Path(os.environ.get('XDG_CONFIG_HOME') or Path.home() / '.config')
    if not config.is_absolute() or '..' in config.parts:
        raise ValueError('Choose an absolute configuration directory.')
    return config / 'urban-chaos-burner-edition/installation.json'


def save_location(data):
    path = location_file()
    worker.unlinked_path(path, root=path.parent)
    path.parent.mkdir(parents=True, exist_ok=True)
    temporary = path.with_name('.location-' + uuid.uuid4().hex)
    try:
        with temporary.open('x', encoding='utf-8') as stream:
            json.dump({'version': 1, 'data': str(data)}, stream)
        os.replace(temporary, path)
    finally:
        temporary.unlink(missing_ok=True)


@contextmanager
def working(dialog, message):
    if dialog and shutil.which('zenity'):
        with subprocess.Popen(['zenity', '--progress', '--title=Urban Chaos', '--pulsate',
                               '--no-cancel', '--auto-close', '--text', message], stdin=subprocess.PIPE) as popup:
            try:
                yield
            finally:
                popup.stdin.close()
    else:
        if dialog:
            subprocess.run([dialog, '--title', 'Urban Chaos', '--passivepopup', message, '5'])
        yield


def copy_files(directory):
    # iterdir propagates unreadable-directory errors. Never silently omit saves.
    for path in directory.iterdir():
        info = path.lstat()
        if stat.S_ISDIR(info.st_mode):
            yield path, None
            yield from copy_files(path)
        elif stat.S_ISREG(info.st_mode) and info.st_nlink == 1:
            yield path, info.st_size
        else:
            raise ValueError('The installation contains linked or special files. The original was kept.')


def copy_installation(source, data):
    if data.exists() or data.is_relative_to(source) or source.is_relative_to(data):
        raise ValueError('Choose a different folder without an existing GameData directory.')
    with worker.setup_lock(source):
        files = list(copy_files(source))
        if shutil.disk_usage(data.parent).free < sum(size or 0 for _, size in files):
            raise ValueError('Not enough space for the full installation. Choose another drive.')
        # Stage on the new volume. No account data goes to a filesystem
        # that cannot keep this directory private.
        with tempfile.TemporaryDirectory(prefix='.burner-copy-', dir=data.parent) as tmp:
            staged = Path(tmp) / 'GameData'
            mode = Path(tmp).stat()
            if mode.st_uid != os.geteuid() or stat.S_IMODE(mode.st_mode) != 0o700:
                raise ValueError('Choose a drive that supports private Linux file permissions.')
            staged.mkdir()
            for src, size in files:
                if src == source / '.burner.lock':
                    continue
                dst = staged / src.relative_to(source)
                if size is None:
                    dst.mkdir()
                else:
                    shutil.copyfile(src, dst, follow_symlinks=False)
                    if dst.is_symlink() or dst.stat().st_size != size or worker.sha(src) != worker.sha(dst):
                        raise ValueError('A file changed during the copy. Close the game and retry.')
            if not current_install(staged):
                prepare(staged, None)
            if not current_install(staged) or data.exists() or data.is_symlink():
                raise ValueError('Could not verify the new installation. The original was kept.')
            staged.rename(data)


def check_updates(dialog=None):
    if os.environ.get('RECOMPLAUNCHER') == '1' or os.environ.get('RECOMPLAUNCHER_DATA'):
        return {'status': 'managed', 'message': 'RecompLauncher manages updates.'}
    import release_check
    with working(dialog, 'Checking GitHub and GitLab for updates…'):
        version = json.loads((TOOLS / 'runtime-manifest.json').read_text())['version']
        info = release_check.check(version, 'appimage')
    if dialog:
        actions = {'back': 'Back'}
        message = info['message']
        if info['status'] == 'available':
            message += f"\n\n{info['asset_name']}\n{info['asset_digest']}\nReplace the AppImage manually. Keep your GameData folder."
            actions['open'] = 'Open release page'
        if choose_action(dialog, 'Urban Chaos · Updates', message, actions) == 'open':
            import webbrowser
            if not webbrowser.open(info['release_url']):
                choose_action(dialog, 'Open this page in a browser', info['release_url'], {'back': 'Back'})
    return info


def standalone_location(dialog, install_dir):
    """Return the resolved data tree and an optional location to commit after setup."""
    pointer = location_file()
    worker.unlinked_path(pointer, root=pointer.parent)
    saved = pointer.is_file()
    if install_dir:
        action, selected = 'custom', install_dir
    else:
        if saved:
            record = worker.read_record(pointer, pointer.parent)
            value = record.get('data')
            if record.get('version') != 1 or not isinstance(value, str) or Path(value).name != 'GameData':
                raise ValueError('Invalid installation location. Choose your existing GameData folder again.')
            data = data_directory(Path(value).parent)
        else:
            data = data_directory()
        installed = (data / 'installed/installed.json').is_file()
        if not dialog or (installed and os.environ.get('SteamAppId')):
            if saved and not installed:
                raise ValueError('Game storage is unavailable. Reconnect the drive before playing.')
            return data, None
        if installed:
            options = {'play': 'Play', 'copy': 'Copy installation to another folder…'}
            prompt = f'Current installation\n{data}\nA copy includes your saves and private account files. The original stays in place.'
        elif saved:
            options = {}
            prompt = f'Reconnect the drive or select a complete installation.\n{data}'
        else:
            options = {'default': 'Install in the default folder', 'custom': 'Choose install folder…'}
            prompt = f'Default location\n{data}\nChoose a folder on another drive to store the game and saves there.'
        options['existing'] = 'Use an existing installation…'
        options['updates'] = 'Check for updates…'
        while True:
            action = choose_action(dialog, 'Urban Chaos · Install location', prompt, options)
            if action != 'updates':
                break
            check_updates(dialog)
        if not action:
            return None, None
        if action in ('play', 'default'):
            return data, None
        selected = choose_path(dialog, 'Install location · Select a folder for GameData')
        if not selected:
            return None, None
    parent = Path(selected)
    if not parent.is_dir():
        raise ValueError('Select an existing folder on a connected drive.')
    if parent.name == 'GameData':
        parent = parent.parent
    target = data_directory(parent)
    if action == 'copy':
        with working(dialog, 'Copying and verifying your game and saves. Keep both drives connected.'):
            copy_installation(data, target)
    elif action == 'existing':
        if not worker.ready(target):
            raise ValueError('Choose the GameData folder of a complete installation.')
    elif target.exists() and any(p.name != '.burner.lock' for p in target.iterdir()):
        raise ValueError('GameData already exists. Choose another folder or use the existing installation.')
    return target, parent / 'GameData'


def check_game():
    program = ROOT / 'bin/urbanchaos'
    worker.unlinked_path(program, root=ROOT)
    if not program.is_file() or not os.access(program, os.X_OK):
        raise ValueError('The native game executable is missing or not executable.')
    with program.open('rb') as stream:
        header = stream.read(20)
    if (len(header) != 20 or header[:7] != b'\x7fELF\x02\x01\x01' or
            header[16:18] not in (b'\x02\x00', b'\x03\x00') or header[18:] != b'\x3e\x00'):
        raise ValueError('The game must be an x86-64 Linux ELF executable.')
    return program


def prior_install(folder, data):
    """Only recognize a previous launcher layout, never a nearby unrelated save tree."""
    folder = Path(folder).absolute()
    # Easy Setup can supply the original storage alias on a subsequent update.
    # Only reuse an alias of this installation, never follow links in another.
    if folder.is_symlink():
        target = folder.resolve(strict=True)
        if target in (data, data.parent):
            folder = target
    worker.unlinked_path(folder, root=folder)
    if not folder.is_dir():
        return None
    # The old launcher's "game" shortcut opens the extracted files. Recognize
    # that exact layout so choosing it also carries over the adjacent profiles.
    if (folder.name == 'game_files' and folder.parent.name == 'installed'
            and (folder.parent / 'installed.json').is_file()):
        worker.unlinked_path(folder, root=folder.parent.parent)
        return folder.parent.parent.resolve()
    pointer = folder / 'installation.json'
    worker.unlinked_path(pointer, root=folder)
    if pointer.is_file() and worker.read_record(pointer, folder).get('data') != 'GameData':
        raise ValueError('This launcher uses another installation. Select its actual GameData folder.')
    found = []
    for root in (folder, folder / 'GameData', folder / 'recompdata/GameData'):
        in_place = root.is_dir() and root.resolve(strict=True) == data
        if in_place:
            root = data
        record = root / 'installed/installed.json'
        worker.unlinked_path(record, root=data if in_place else folder)
        if record.is_file():
            found.append(root.resolve())
    if len(found) > 1:
        raise ValueError('Multiple installations found. Choose the specific GameData folder to import.')
    return found[0] if found else None


def prior_content(source, override):
    record = worker.read_record(source / 'installed/installed.json', source)
    mode = record.get('source_mode', 'extracted')
    if record.get('version') != 1 or mode not in ('iso', 'extracted'):
        raise ValueError('Invalid previous installation record.')
    if override:
        return Path(override).absolute()
    if mode == 'extracted':
        path = source / 'installed/game_files'
        worker.unlinked_path(path, root=source)
        return path
    # Wine normally maps the Linux filesystem to Z:. Never follow prefix
    # drive links or guess the location of an unavailable Windows volume.
    raw = record.get('iso_path')
    if isinstance(raw, str):
        path = Path(raw[2:].replace('\\', '/') if raw[:3].lower() in ('z:\\', 'z:/') else raw)
        if (path.is_absolute() and '..' not in path.parts and path.suffix.lower() in ('.iso', '.xiso')
                and path.is_file() and path.stat().st_size == record.get('iso_size')):
            worker.unlinked_path(path, root=path)
            return path
    raise ValueError('This installation used its ISO directly. Reconnect the disc or use '
                     '--prepare --migrate-from OLD_FOLDER --game DISC.iso.')


def read_local(path, source):
    worker.unlinked_path(path, root=source)
    with os.fdopen(os.open(path, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK), 'rb') as stream:
        before = os.fstat(stream.fileno())
        if not stat.S_ISREG(before.st_mode) or before.st_nlink != 1 or before.st_size > 2**20:
            raise ValueError('Invalid or linked profile file. Close Proton and check your installation.')
        payload = stream.read(before.st_size + 1)
        after = os.fstat(stream.fileno())
        if len(payload) != before.st_size or before.st_ctime_ns != after.st_ctime_ns:
            raise ValueError('Profile changed during migration. Close Proton and retry.')
        return payload


def local_settings(source, runtime):
    # Only shared input sections and known scalar graphics keys. Never copy
    # account names, URLs, arbitrary comments, online state or device IDs.
    allowed = {'keyboardmouse', 'controller', 'controllerplayer2', 'controlleroptionsplayer2',
               'pistolspin', 'pistolspinplayer2', 'firearms', 'healthpacks', 'healthpacksplayer2',
               'aim', 'aimplayer2', 'playeractions', 'playeractions2', 'graphics'}
    bindings = re.compile(r'(?:binding|walk|hud|wheel|meleewheel|scopezoom)[0-9]{1,2}_[01]|'
                          r'(?:stickdeadzone|deadzone|previous|partner)[01]|mode|zoomsensitivity|'
                          r'walkmode|movementinertia|mixedinput|mousesensitivity|invertmouselook|'
                          r'vibration|invertlook|autocentre|crouchmode|thumbsticklayout|'
                          r'horizontalsensitivity|verticalsensitivity', re.I | re.ASCII)
    for name in ('xboxrecomp.ini', 'settings.toml'):
        path = source / 'xbe-runtime' / name
        worker.unlinked_path(path, root=source)
        if not path.exists():
            continue
        raw = read_local(path, source)
        encoding = 'utf-16' if raw.startswith((b'\xff\xfe', b'\xfe\xff')) else 'utf-8-sig'
        rows, section = [], ''
        for line in raw.decode(encoding, errors='replace').splitlines():
            line = line.strip()
            if line.startswith('['):
                section = line[1:-1].lower() if line.endswith(']') else '-'
                if name.endswith('.ini') and section in allowed:
                    rows.append(f'[{section}]')
                continue
            key, _, value = (s.strip() for s in line.partition('='))
            if name.endswith('.ini'):
                if section in allowed and bindings.fullmatch(key) and re.fullmatch('[0-9]{1,5}', value):
                    rows.append(f'{key}={value}')
            elif not section and re.fullmatch('width|height|fps_cap|render_percent|msaa_samples|language|'
                                               'display_mode|vsync|first_person_body|iron_sights|frame_ghosting|hd_ui', key):
                value = value.partition('#')[0].strip()
                if re.fullmatch(r'[0-9]{1,10}|true|false|"(?:windowed|fullscreen|borderless)"', value):
                    rows.append(f'{key} = {value}')
        if rows:
            (runtime / name).write_text('\n'.join(rows) + '\n', encoding='ascii')


def local_profiles(source, runtime):
    # The same title can use multiple emulated hard disks. Only its UDATA
    # files are portable. Partition0.img, online/, caches and logs stay put.
    root = source / 'xbe-runtime'
    worker.unlinked_path(root, root=source)
    if not root.exists():
        return
    local_settings(source, runtime)
    for disk in root.iterdir():
        if not re.fullmatch(r'hdd(?:[1-9][0-9]?)?', disk.name):
            continue
        user = disk / 'E/UDATA'
        worker.unlinked_path(user, root=source)
        if not user.exists():
            continue
        for title in user.iterdir():
            if title.name.lower() != '534300f7':
                continue
            worker.unlinked_path(title, root=source)
            out = runtime / disk.name / 'E/UDATA/534300f7'
            out.mkdir(parents=True)
            for entry in title.iterdir():
                if entry.name.lower() in ('titleimage.xbx', 'titlemeta.xbx'):
                    (out / entry.name).write_bytes(read_local(entry, source))
                elif re.fullmatch('[0-9a-fA-F]{12}', entry.name):
                    worker.unlinked_path(entry, root=source)
                    dest = out / entry.name
                    dest.mkdir()
                    for file in entry.iterdir():
                        if file.name.lower() in ('savemeta.xbx', 'saveimage.xbx', 'save.dat'):
                            (dest / file.name).write_bytes(read_local(file, source))


def migrate(data, source, override, editions, textures):
    if data.is_relative_to(source) or source.is_relative_to(data):
        raise ValueError('Use separate previous and native installation directories.')
    marker = data / 'native-linux-ready.json'
    worker.unlinked_path(marker, root=data)
    if marker.exists() and worker.read_record(marker, data).get('migrated_from') == str(source):
        return prepare(data, None, editions=editions, textures=textures)
    runtime = data / 'xbe-runtime'
    worker.unlinked_path(runtime, root=data)
    # RecompLauncher can write its own graphics defaults before setup.
    # Preserve them. Any existing profiles, controls or other runtime data
    # require a separate destination instead of attempting a destructive merge.
    targets = [data / 'installed', marker]
    if runtime.exists():
        settings = runtime / 'settings.toml'
        worker.unlinked_path(settings, root=data)
        targets.extend(p for p in runtime.iterdir() if p != settings or not p.is_file())
    if any(path.exists() or path.is_symlink() for path in targets):
        raise ValueError('Native game data already exists. Use a new data directory to import a previous installation.')
    content = prior_content(source, override)
    with tempfile.TemporaryDirectory(dir=data, prefix='.migrate-') as temp:
        stage = Path(temp)
        (stage / 'xbe-runtime').mkdir()
        local_profiles(source, stage / 'xbe-runtime')
        prepare(stage, content, editions=editions, textures=textures, migrating=str(source))
        destinations = [runtime]
        if runtime.exists():
            destinations = [runtime / p.name for p in (stage / 'xbe-runtime').iterdir()
                            if p.name != 'settings.toml' or not (runtime / p.name).exists()]
        committed = []
        try:
            for target in (*destinations, data / 'installed', marker):
                if target.exists() or target.is_symlink():
                    raise ValueError('Native files appeared during import. Close all other launchers and retry.')
                (stage / target.relative_to(data)).rename(target)
                committed.append(target)
        except BaseException:
            for target in reversed(committed):
                target.rename(stage / target.relative_to(data))
            raise
    print('progress 1 Ready to play', flush=True)


def prepare(data, game, *, editions=(), textures=None, migrating=None, migrate_from=None):
    if not migrating and (migrate_from or game):
        source = prior_install(migrate_from or game, data)
        if migrate_from and source is None:
            raise ValueError('Choose a previous launcher installation or its GameData folder.')
        if source is not None:
            if source != data:
                return migrate(data, source, game if migrate_from else None, editions, textures)
            # In place, verify an existing extraction directly. For an old
            # direct-ISO setup, extract from the recorded image once instead.
            content = prior_content(source, game if migrate_from else None)
            game = None if content == data / 'installed/game_files' else content
    marker = data / 'native-linux-ready.json'
    installed = data / 'installed'
    worker.unlinked_path(marker, root=data)
    worker.unlinked_path(installed, root=data)
    if not installed.exists():
        # A terminated update may have renamed the last good copy before committing.
        backups = [p for p in data.glob('.previous-*') if (p / 'installed.json').is_file()]
        if len(backups) == 1:
            worker.unlinked_path(backups[0] / 'installed.json', root=data)
            backups[0].rename(installed)
    previous = worker.read_record(marker, data) if marker.exists() else {}
    selected = None
    if game:
        path = Path(game).absolute()
        worker.unlinked_path(path, root=path)
        last = previous.get('input') or {}
        if path.is_file() or path.is_dir():
            stat = path.stat()
            selected = dict(path=str(path), size=stat.st_size, mtime_ns=stat.st_mtime_ns)
        elif not (not path.exists() and ((isinstance(last, dict) and last.get('path') == str(path)) or
                                         (not last and path.suffix.lower() in ('.iso', '.xiso') and installed.exists()))):
            raise ValueError('Choose your Xbox ISO/XISO or extracted game folder.')
    cancel = data / ('.cancel-' + uuid.uuid4().hex)
    # Upgrade the previous extracted installation in place without requiring its ISO.
    replace = selected is not None and selected != previous.get('input')
    if not replace:
        progress('Checking the installed game files', 1)
        try:
            record = worker.check_installation(data, full=True, cancel=cancel)
            if record.get('source_mode') == 'iso':
                raise ValueError('Select the original ISO once to create an extracted Linux installation.')
        except (OSError, ValueError, KeyError, TypeError) as error:
            if selected is None:
                raise ValueError('Select your Xbox ISO/XISO or extracted game folder in Easy Setup.') from error
            replace = True
    if replace:
        worker.import_iso(path, data, cancel, extracted=path.is_dir())
    else:
        worker.ensure_coop_assets(data, cancel=cancel)
    worker.ensure_spanish(data, cancel=cancel)
    custom_translations.discover(data, prepare=True)
    for edition, source in editions:
        if source:
            install_edition(data, edition, source)
    if textures:
        import world_textures
        archive = Path(textures).absolute()
        worker.unlinked_path(archive, root=archive)
        if (archive.suffix.lower() != '.zip' or not archive.is_file() or
                archive.resolve().is_relative_to((data / 'xbe-runtime/world-textures').resolve())):
            raise ValueError('Choose a separate Burner Edition HD game texture ZIP.')
        world_textures.progress = progress
        try:
            world_textures.install(archive, data, cancel)
        except (zipfile.BadZipFile, KeyError, zlib.error) as error:
            raise ValueError('Invalid Burner Edition HD game texture ZIP.') from error
    info = dict(version=1, input=selected or previous.get('input'),
                manifest=worker.sha(TOOLS / 'runtime-manifest.json'))
    if migrating or previous.get('migrated_from'):
        info['migrated_from'] = migrating or previous['migrated_from']
    tmp = marker.with_name('.ready-' + uuid.uuid4().hex)
    try:
        with tmp.open('x', encoding='utf-8') as stream:
            json.dump(info, stream)
        os.replace(tmp, marker)
    finally:
        tmp.unlink(missing_ok=True)
    if not migrating:
        print('progress 1 Ready to play', flush=True)


def current_install(data):
    marker = data / 'native-linux-ready.json'
    return (marker.exists() and worker.read_record(marker, data).get('manifest') ==
            worker.sha(TOOLS / 'runtime-manifest.json') and worker.ready(data) and
            worker.source_record(data).get('source_mode') != 'iso')


def private_entry(runtime, path, *, directory=False):
    worker.unlinked_path(path, root=runtime)
    if not path.exists():
        return None
    info = path.lstat()
    valid = stat.S_ISDIR(info.st_mode) if directory else stat.S_ISREG(info.st_mode) and info.st_nlink == 1
    if info.st_uid != os.geteuid() or not valid:
        raise ValueError('An online file is linked or belongs to a different user. Your profile was preserved.')
    mode = 0o700 if directory else 0o600
    if stat.S_IMODE(info.st_mode) != mode:
        fd = os.open(path, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK)
        try:
            if not os.path.samestat(info, os.fstat(fd)):
                raise ValueError('An online file changed during setup.')
            os.fchmod(fd, mode)
            if stat.S_IMODE(os.fstat(fd).st_mode) != mode:
                raise ValueError('Use a Linux data folder that supports private file permissions.')
        finally:
            os.close(fd)
    return info.st_dev, info.st_ino


def prepare_console(runtime, env, resume=False):
    folder = runtime / 'online'
    worker.unlinked_path(folder, root=runtime)
    folder.mkdir(mode=0o700, exist_ok=True)
    private_entry(runtime, folder, directory=True)
    for filename in ('console.txt', 'account.json', 'transaction.json'):
        private_entry(runtime, folder / filename)
    if (folder / 'account.json').exists() or (folder / 'transaction.json').exists():
        if not (folder / 'console.txt').is_file():
            raise ValueError('The console identity is missing. Existing account data was preserved.')
        private_entry(runtime, runtime / 'hdd/Partition0.img')
    online_setup.prepare(runtime, env, resume)  # Also recovers any interrupted transaction.
    return private_entry(runtime, folder / 'pending.json')


def play(data, program, args):
    if not current_install(data):
        # An update can leave RecompLauncher's done files in place. Revalidate
        # and rebuild changed resources from the imported copy in that case.
        if not worker.ready(data) or worker.source_record(data).get('source_mode') == 'iso':
            raise ValueError('Run Easy Setup, or use --prepare --game=/path/to/your/disc.iso first.')
        prepare(data, None)
    runtime = data / 'xbe-runtime'
    for path in (runtime, runtime / 'settings.toml', runtime / 'hdd', runtime / 'xboxrecomp.ini'):
        worker.unlinked_path(path, root=data)
    runtime.mkdir(exist_ok=True)
    custom_translations.discover(data, prepare=True)
    assets = str(data / 'installed/game_files')
    env = {k: v for k, v in os.environ.items()
           if not k.startswith(('UCRR_', 'XBE_', 'XBOX_LOG_')) and k != 'BURNER_AIM_LOG'}
    env.update(UCRR_GAME_ASSETS=assets, UCRR_GAME_ROOT=assets, UCRR_RUNTIME_ROOT=str(runtime),
               UCRR_PACKAGE_ROOT=str(ROOT))
    if args.skip_startup:
        env['UCRR_SKIP_STARTUP'] = '1'
    pending = runtime / 'online/pending.json'
    previous = prepare_console(runtime, env)
    status = run_game(runtime, program, env, args.diagnostics)
    if status != GUIDE_RESTART:
        return status
    current = private_entry(runtime, pending)
    if current is None or current == previous:
        raise ValueError('The Guide did not create a new activation request. Your profile was preserved.')
    online_setup.activate(runtime)
    prepare_console(runtime, env, resume=True)
    status = run_game(runtime, program, env, args.diagnostics)
    if status == GUIDE_RESTART:
        raise RuntimeError('The Guide requested a second restart. Reopen the game to retry.')
    return status


def run_game(runtime, program, env, enabled):
    if not enabled:
        return subprocess.run([program], cwd=runtime, env=env).returncode
    env['UCRR_SESSION_LOG'] = '1'
    log = diagnostics.Session(runtime.parents[1], 'game', diagnostics.GAME_LIMIT, opt_in=True,
                              data_name=runtime.parent.name)
    try:
        log.append('Native Linux runtime SHA256: ' + worker.sha(program) + '\n')
        with subprocess.Popen([program], cwd=runtime, env=env, stderr=subprocess.PIPE) as process:
            while chunk := process.stderr.read1(4096):
                sys.stderr.buffer.write(chunk)
                log.append(chunk)
            return process.wait()
    finally:
        log.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--prepare', action='store_true')
    mode.add_argument('--play', action='store_true')
    mode.add_argument('--check-updates', action='store_true', help='Print standalone AppImage update information as JSON')
    parser.add_argument('--install-dir', help='Standalone setup folder for GameData')
    parser.add_argument('--game', help='Xbox ISO/XISO, extracted folder or previous Proton installation')
    parser.add_argument('--migrate-from', help='Previous package or GameData folder when supplying a replacement ISO')
    parser.add_argument('--world-textures', help='Optional local HD game texture ZIP')
    for edition in CONVERTED:
        parser.add_argument('--roll-call-' + edition, help='Optional prototype ISO or converted edition folder')
    parser.add_argument('--diagnostics', action='store_true')
    parser.add_argument('--skip-startup', action='store_true')
    args = parser.parse_args()
    editions = [(edition, getattr(args, 'roll_call_' + edition)) for edition in CONVERTED]
    if (args.game or args.migrate_from or args.world_textures or any(source for _, source in editions)) and not args.prepare:
        parser.error('Selecting a game, DLC or texture pack requires --prepare')
    standalone = os.environ.get('RECOMPLAUNCHER') != '1' and not os.environ.get('RECOMPLAUNCHER_DATA')
    if args.install_dir is not None and (not standalone or not args.prepare or not args.install_dir):
        parser.error('--install-dir requires standalone --prepare and a folder')
    desktop = len(sys.argv) == 1 and standalone
    dialog = next((name for name in ('kdialog', 'zenity') if desktop and shutil.which(name)), None)
    try:
        if args.check_updates:
            info = check_updates()
            print(json.dumps(info))
            return int(info['status'] == 'unavailable')
        worker.progress = progress
        program = check_game()
        data, remember = standalone_location(dialog, args.install_dir) if standalone else (data_directory(), None)
        if data is None:
            return 0
        if dialog and not (data / 'installed/installed.json').is_file():
            source = choose_source(dialog)
            if not source:
                return 0
            args.game = source
        with worker.setup_lock(data):
            if not standalone:
                import managed_saves
                hdd = data / 'xbe-runtime/hdd'
                worker.unlinked_path(hdd, root=data)
                managed_saves.recover(hdd)
            if args.prepare or (desktop and not current_install(data)):
                with working(dialog, 'Preparing your game. Keep the installation drive connected.'):
                    prepare(data, args.game, editions=editions, textures=args.world_textures, migrate_from=args.migrate_from)
            if remember:
                save_location(remember)
            if args.prepare:
                return 0
            return play(data, program, args)
    except (OSError, ValueError, RuntimeError, KeyError, TypeError) as error:
        print(str(error), file=sys.stderr, flush=True)
        if dialog:
            flags = ['--error'] if dialog == 'kdialog' else ['--error', '--no-markup', '--text']
            subprocess.run([dialog, *flags, str(error)])
        return 1


if __name__ == '__main__':
    os.umask(0o077)
    raise SystemExit(main())
