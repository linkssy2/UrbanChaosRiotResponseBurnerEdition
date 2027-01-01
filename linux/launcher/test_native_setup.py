"""Native Linux importer and launcher contract checks. No game files required."""
import hashlib
import json
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import unittest
from unittest.mock import patch
import zipfile

from stage import IMAGE, shared, stage
from package_native import ARCHIVE, desktop
from test_disc import image, record


class SetupTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        temp = tempfile.TemporaryDirectory(prefix='native launcher ')
        cls.addClassCleanup(temp.cleanup)
        cls.root = Path(temp.name)
        cls.app = cls.root / 'unpacked application'
        with patch('stage.stage_artwork', return_value={}):
            stage(cls.app)
        tools = cls.app / 'tools'
        cls.staged_version = json.loads((tools / 'runtime-manifest.json').read_text())['version']
        row = dict(size=4, sha256=hashlib.sha256(b'game').hexdigest())
        (tools / 'disc-manifest.json').write_text(json.dumps(dict(files={'Default.xbe': row})))
        (tools / 'runtime-manifest.json').write_text('{}')
        # Only test process handoff, exit code and environment. No gameplay simulation.
        subprocess.run(['cc', '-x', 'c', '-', '-o', cls.app / 'bin/urbanchaos'], check=True,
                       text=True, input=r'''
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
int main(void) {
    char root[4096], path[4096];
    if (!getcwd(root, sizeof(root)) || strcmp(root, getenv("UCRR_RUNTIME_ROOT"))) return 2;
    snprintf(path, sizeof(path), "%s/Default.xbe", getenv("UCRR_GAME_ROOT"));
    if (access(path, R_OK) || strcmp(getenv("UCRR_GAME_ROOT"), getenv("UCRR_GAME_ASSETS"))) return 3;
    snprintf(path, sizeof(path), "%s/AppRun", getenv("UCRR_PACKAGE_ROOT"));
    if (access(path, X_OK) || getenv("UCRR_GAME_ISO") || getenv("XBE_TEST")) return 4;
    if (!getenv("UCRR_XBL_SETUP_DIR") || !getenv("UCRR_XBL_CONSOLE_FILE")) return 5;
    const char *name = getenv("UCRR_XBL_ACCOUNT_NAME"), *ip = getenv("UCRR_XBL_GUEST_IP");
    const char *resume = getenv("UCRR_XBL_RESUME");
    if (getenv("UCRR_XBL_RELAY_SERVER")) return 6;
    if (access("online/account.json", F_OK)) {
        if (name || ip || resume) return 7;
    } else {
        if (!name || strcmp(name,"Fixture") || !ip || strcmp(ip,"192.168.77.42")) return 8;
        if (resume && (strcmp(resume,"1") || !getenv("UCRR_SKIP_STARTUP"))) return 9;
        if ((resume != NULL) != !access("resume.fixture", F_OK)) return 10;
    }
    if (!rename("pending.fixture","online/pending.json") || !access("restart.fixture",F_OK)) return 73;
    fprintf(stderr, "fixture stderr\n");
    return getenv("UCRR_SKIP_STARTUP") && getenv("UCRR_SESSION_LOG") ? 32 : 0;
}''')

    def setUp(self):
        self.base = self.root / self._testMethodName
        self.base.mkdir()
        self.data = self.base / 'User data/GameData'
        self.iso = self.base / 'User copy.iso'
        image(self.iso, record('DEFAULT.XBE'))
        self.env = dict(PATH='/usr/bin:/bin', HOME=str(self.base), RECOMPLAUNCHER='1',
                        RECOMPLAUNCHER_DATA=str(self.data.parent), UCRR_GAME_ISO='old', XBE_TEST='bad')

    def launch(self, *args, expected=0):
        result = subprocess.run([self.app / 'AppRun', *args], cwd='/', env=self.env, timeout=30,
                                text=True, capture_output=True)
        self.assertEqual(result.returncode, expected, result.stderr or result.stdout)
        return result

    def test_standalone_update_check(self):
        self.assertEqual(json.loads(self.launch('--check-updates').stdout)['status'], 'managed')
        self.assertFalse(self.data.exists())
        self.app = Path(shutil.copytree(self.app, self.base / 'Standalone'))
        tools = self.app / 'tools'
        self.assertTrue((tools / 'release_check.py').is_file())
        (tools / 'runtime-manifest.json').write_text(json.dumps(dict(version=self.staged_version)))
        (tools / 'release_check.py').write_text(
            "def check(version, platform):\n"
            f"    assert (version, platform) == ({shared.VERSION!r}, 'appimage')\n"
            "    return dict(status='current', message='No update')\n")
        history = self.desktop_dialog()
        self.assertEqual(json.loads(self.launch('--check-updates').stdout)['status'], 'current')
        self.env['ACTION'] = 'updates'
        (self.base / 'kdialog').write_text(
            '#!/bin/sh\ncase " $* " in\n'
            '   *" updates "*) if [ ! -f "$HISTORY" ]; then echo updates > "$HISTORY"; echo updates; fi ;;\n'
            '   *" No update "*) echo result >> "$HISTORY"; echo back ;;\n'
            'esac\n')
        self.launch()
        self.assertEqual(history.read_text().splitlines(), ['updates', 'result'])
        self.assertFalse(self.data.exists())

    def test_native_version_and_previous_local_install(self):
        self.assertEqual(self.staged_version, shared.VERSION)
        self.assertEqual(IMAGE.replace('-' + shared.VERSION, ''), 'UrbanChaos-BurnerEdition-Linux-x64.AppImage')
        self.assertEqual(ARCHIVE, f'UrbanChaos-BurnerEdition-{shared.VERSION}-Linux-x64.tar.gz')
        self.app = Path(shutil.copytree(self.app, self.base / 'Current build'))
        desktop(self.app)
        self.assertIn(IMAGE, (self.app / 'README.md').read_text(encoding='utf-8'))
        runtime = self.app / 'tools/runtime-manifest.json'
        runtime.write_text(json.dumps(dict(version='0.5.4')))
        self.launch('--prepare', '--game', self.iso)
        self.iso.unlink()
        marker = self.data / 'native-linux-ready.json'
        prior = json.loads(marker.read_text())['manifest']
        save = self.data / 'xbe-runtime/hdd/E/profile'
        save.parent.mkdir(parents=True)
        save.write_bytes(b'previous local profile')
        runtime.write_text(json.dumps(dict(version=shared.VERSION)))
        self.launch('--play')
        self.assertNotEqual(json.loads(marker.read_text())['manifest'], prior)
        self.assertEqual(save.read_bytes(), b'previous local profile')

    def test_restore_previous_windows_hdd_slot(self):
        self.launch('--prepare', '--game', self.iso)
        hdd = self.data / 'xbe-runtime/hdd'
        save = hdd / 'E/UDATA/534300f7/1/save.dat'
        restored = hdd / 'E/E/UDATA/534300F7/1/save.dat'
        for path, blob in [(save, b'current'), (restored, b'old'), (hdd / 'E/Partition0.img', b'foreign')]:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(blob)
        self.launch('--play')
        self.assertFalse((hdd / 'E/Partition0.img').exists())
        self.assertFalse((hdd / 'Partition0.img').exists())
        self.assertEqual(save.read_bytes(), b'current')
        self.assertCountEqual([p.read_bytes() for p in hdd.glob('preserved-restore-*/**/*') if p.is_file()],
                              [b'foreign', b'old'])

    def test_unpacked_launcher(self):
        config = json.loads((self.app / 'recomplauncher.json').read_text())
        for key in ('prepare', 'start'):
            self.assertEqual(config[key]['program'], [IMAGE, 'AppRun'])
        self.assertTrue(config['prepare']['keeps_copy'])
        self.assertNotIn('repo', config)
        self.assertEqual(config['start']['opens'], 'game')
        self.assertEqual(config['start']['args'], ['--play'])
        self.assertEqual(config['config'][0]['new']['fps_cap'], '60')
        self.assertIn('{data}/GameData/xbe-runtime/hdd/E', config['saves'])
        self.assertNotIn('{data}/GameData/xbe-runtime/hdd', config['saves'])
        self.assertEqual([i['id'] for i in config['inputs'] if i.get('optional')],
                         ['roll_call_may', 'roll_call_october', 'world_textures'])
        self.assertFalse(any(p.suffix in ('.exe', '.dll', '.xbe') for p in self.app.rglob('*')))
        self.launch('--play', expected=1)
        self.launch('--prepare', '--game', self.iso)
        self.assertEqual((self.data / 'installed/game_files/Default.xbe').read_bytes(), b'game')
        self.iso.unlink()
        self.launch('--play')
        self.assertFalse((self.data / 'logs').exists())
        self.launch('--play', '--skip-startup', '--diagnostics', expected=32)
        log, = (self.data / 'logs').glob('game-*.log')
        self.assertIn('fixture stderr', log.read_text())
        save = self.data / 'xbe-runtime/hdd/profile'
        save.parent.mkdir()
        save.write_bytes(b'keep this')
        self.launch('--prepare', '--game=')
        self.assertEqual(save.read_bytes(), b'keep this')
        config_link = self.data / 'xbe-runtime/settings.toml'
        config_link.symlink_to(save)
        self.launch('--play', expected=1)
        self.assertEqual(save.read_bytes(), b'keep this')

    def test_optional_prototype_inputs(self):
        self.launch('--prepare', '--game', self.iso, '--roll-call-october=', '--roll-call-may=')
        self.launch('--prepare', '--roll-call-may', self.iso, expected=1)
        (self.base / 'manifest.json').write_text('{"edition":"october","maps":{}}')
        self.launch('--prepare', '--roll-call-october', self.base, expected=1)
        self.assertFalse((self.data / 'xbe-runtime/roll-call').exists())
        self.launch('--play')

    def test_local_texture_pack(self):
        self.launch('--prepare', '--game', self.iso, '--world-textures=')
        pack = self.base / 'HD Game Textures.ZIP'
        target = self.data / 'xbe-runtime/world-textures'
        self.assertFalse(target.exists())
        payload = b'UCWT0001' + struct.pack('<III', 4, 4, 3) + bytes(48)
        digest = hashlib.sha256(payload).hexdigest()
        manifest = f'4 4 12 8 {"a"*64} {digest}\n'
        with zipfile.ZipFile(pack, 'w') as archive:
            archive.writestr('world-textures/manifest.txt', manifest)
            archive.writestr(f'world-textures/{digest}.uctex', payload)
        self.launch('--prepare', '--world-textures', pack)
        self.assertEqual((target / 'manifest.txt').read_text(), manifest)
        with zipfile.ZipFile(pack, 'a') as archive:
            archive.writestr('../invalid', 'reject')
        self.launch('--prepare', '--world-textures', pack, expected=1)
        pack.write_bytes(b'invalid')
        self.launch('--prepare', '--world-textures', pack, expected=1)
        self.assertEqual((target / f'{digest}.uctex').read_bytes(), payload)
        self.launch('--play')

    def test_private_console_and_restart(self):
        import online_setup
        from test_online_setup import OnlineSetupTests
        self.env.update(UCRR_XBL_ACCOUNT_NAME='other', UCRR_XBL_GUEST_IP='invalid',
                        UCRR_XBL_RELAY_SERVER='invalid', UCRR_XBL_RESUME='1')
        self.launch('--prepare', '--game', self.iso)
        self.launch('--play')
        runtime = self.data / 'xbe-runtime'
        console = runtime / 'online/console.txt'
        self.assertEqual(console.stat().st_mode & 0o777, 0o600)
        self.assertEqual(console.parent.stat().st_mode & 0o777, 0o700)
        fixture = OnlineSetupTests()
        fixture.root, fixture.console = runtime, online_setup.identity(console)
        fixture.request()
        restart = runtime / 'restart.fixture'
        restart.touch()
        self.launch('--play', expected=1)  # Exit code alone must not consume stale state.
        self.assertFalse((runtime / 'online/account.json').exists())
        restart.unlink()
        (runtime / 'online/pending.json').rename(runtime / 'pending.fixture')
        (runtime / 'resume.fixture').touch()
        self.launch('--play')
        (runtime / 'resume.fixture').unlink()
        self.launch('--play')
        self.assertEqual((runtime / 'hdd/Partition0.img').stat().st_mode & 0o777, 0o600)
        self.assertEqual((runtime / 'online/account.json').stat().st_mode & 0o777, 0o600)
        self.assertFalse((runtime / 'online/pending.json').exists())
        self.assertTrue(online_setup.identity(console) == fixture.console)
        (runtime / 'alias').hardlink_to(console)
        self.launch('--play', expected=1)

    def desktop_dialog(self, dialog='kdialog'):
        # Never run an installed desktop picker in this fixture.
        for tool in ('python3', 'readlink', 'dirname'):
            if not (self.base / tool).exists():
                (self.base / tool).symlink_to(shutil.which(tool))
        command = self.base / dialog
        history = self.base / (dialog + '.log')
        command.write_text('''#!/bin/sh
case " $* " in
    *" --menu "*|*" --list "*)
        case " $* " in
            *" iso "*) echo source >> "$HISTORY"; echo "$KIND" ;;
            *" $ACTION "*) echo menu >> "$HISTORY"; echo "$ACTION" ;;
            *) exit 2 ;;
        esac ;;
    *" --getopenfilename "*|*" --getexistingdirectory "*|*" --file-selection "*)
        if [ -n "$KDE_LOG" ]; then
            echo "$XDG_CONFIG_HOME" >> "$KDE_LOG"
            echo "$XDG_CONFIG_DIRS" >> "$KDE_LOG"
            while read -r line; do echo "$line"; done < "$XDG_CONFIG_HOME/kdialogrc" >> "$KDE_LOG"
        fi
        if [ -n "$PICKER_LOG" ]; then
            echo "$GSETTINGS_BACKEND" "$XDG_CONFIG_HOME" >> "$PICKER_LOG"
            while read -r line; do echo "$line"; done < "$XDG_CONFIG_HOME/glib-2.0/settings/keyfile" >> "$PICKER_LOG"
            read -r bookmark < "$XDG_CONFIG_HOME/gtk-3.0/bookmarks" || exit 2
            [ "$bookmark" = 'file:///run/media/deck/Card' ] || exit 2
        fi
        case "$*" in
            *"Install location"*) echo destination >> "$HISTORY"; echo "$TARGET" ;;
            *) echo input >> "$HISTORY"; echo "$PICKED" ;;
        esac
        [ "$CANCEL" != "1" ] ;;
    *" --yesno "*|*" --question "*) exit 0 ;;
    *) exit 2 ;;
esac
''')
        command.chmod(0o755)
        self.env.update(PATH=str(self.base), ACTION='default', HISTORY=str(history),
                        KIND='iso', PICKED=str(self.iso), XDG_DATA_HOME=str(self.base / ('home-' + dialog)))
        self.env.pop('RECOMPLAUNCHER')
        self.env.pop('RECOMPLAUNCHER_DATA')
        self.data = Path(self.env['XDG_DATA_HOME']) / 'urban-chaos-burner-edition/GameData'
        return history

    def test_desktop_dialog_contract(self):
        source = self.base / 'extracted folder'
        source.mkdir()
        (source / 'default.xbe').write_bytes(b'game')
        managed = {key: self.env[key] for key in ('RECOMPLAUNCHER', 'RECOMPLAUNCHER_DATA')}
        for dialog, kind, picked in [('kdialog', 'iso', self.iso), ('zenity', 'folder', source)]:
            with self.subTest(dialog=dialog):
                history = self.desktop_dialog(dialog)
                self.env.update(KIND=kind, PICKED=str(picked))
                with patch.dict(self.env, managed):
                    self.launch(expected=1)
                self.launch('--play', expected=1)
                self.launch('--prepare', expected=1)
                self.assertFalse(history.exists())
                self.launch()
                self.assertTrue((self.data / 'installed/installed.json').is_file())
                self.env['ACTION'] = 'play'
                self.launch()
                self.env['SteamAppId'] = '12345'
                self.launch()
                self.env.pop('SteamAppId')
                self.assertEqual(history.read_text().splitlines(), ['menu', 'source', 'input', 'menu'])
                (self.base / dialog).unlink()
                self.env.update(managed)

    def test_zenity_geometry_is_private_to_each_picker(self):
        self.desktop_dialog('zenity')
        config = self.base / 'User preferences'
        (config / 'gtk-3.0').mkdir(parents=True)
        (config / 'gtk-3.0/bookmarks').write_text('file:///run/media/deck/Card\n')
        original = config / 'glib-2.0/settings/keyfile'
        original.parent.mkdir(parents=True)
        original.write_text('unchanged')
        log = self.base / 'picker.log'
        self.env.update(ACTION='custom', TARGET=str(self.base), XDG_CONFIG_HOME=str(config),
                        PICKER_LOG=str(log))
        self.launch()
        lines = log.read_text().splitlines()
        self.assertEqual(len(lines), 8)  # Destination folder, then ISO.
        for index in (0, 4):
            backend, folder = lines[index].split(' ', 1)
            self.assertEqual(backend, 'keyfile')
            self.assertFalse(Path(folder).exists())
            self.assertEqual(lines[index + 1:index + 4], ['[org/gtk/settings/file-chooser]',
                                                         'window-position=(32, 32)', 'window-size=(900, 580)'])
        self.assertEqual(original.read_text(), 'unchanged')
        self.assertTrue((config / 'urban-chaos-burner-edition/installation.json').is_file())

    def test_kdialog_scaled_geometry_and_cancel(self):
        self.desktop_dialog()
        config = self.base / 'User preferences'
        config.mkdir()
        original = config / 'kdialogrc'
        original.write_text('unchanged')
        log = self.base / 'kde.log'
        self.env.update(ACTION='custom', CANCEL='1', TARGET=str(self.base), KDE_LOG=str(log),
                        XDG_CONFIG_HOME=str(config), XDG_CONFIG_DIRS='/custom:/etc/xdg')
        self.launch()
        folder, search_path, *settings = log.read_text().splitlines()
        self.assertFalse(Path(folder).exists())
        self.assertEqual(search_path, f'{config}:/custom:/etc/xdg')
        self.assertEqual(original.read_text(), 'unchanged')
        self.assertFalse(self.data.exists())
        self.assertEqual(settings[0], '[FileDialogSize]')
        hints = dict(line.split('=') for line in settings[1:])
        for w, h in [(1280, 800), (1024, 640), (853, 533), (731, 457), (640, 400)]:
            for key, limit in [('Width', w), ('Height', h)]:
                size = hints[f'{key} {limit}']
                self.assertEqual(size, hints[f'{w}x{h} screen: {key}'])
                self.assertLess(int(size), limit)

    def test_desktop_custom_install_and_offline_card(self):
        managed = {key: self.env[key] for key in ('RECOMPLAUNCHER', 'RECOMPLAUNCHER_DATA')}
        history = self.desktop_dialog('zenity')
        card = self.base / 'Micro SD'
        card.mkdir()
        self.env.update(ACTION='custom', TARGET=str(card))
        self.launch()
        self.assertTrue((card / 'GameData/installed/installed.json').is_file())
        self.assertFalse((self.data / 'installed').exists())
        self.iso.unlink()
        self.launch('--play')
        with patch.dict(self.env, managed):
            self.launch('--play', expected=1)
        self.assertEqual(history.read_text().splitlines(), ['menu', 'destination', 'source', 'input'])
        disconnected = self.base / 'disconnected'
        card.rename(disconnected)
        self.launch('--play', expected=1)
        self.assertFalse(card.exists())
        self.assertFalse((self.data / 'installed').exists())
        disconnected.rename(card)
        self.launch('--play')

    def test_desktop_copy_and_switch_back(self):
        self.desktop_dialog()
        self.launch()
        self.iso.unlink()
        slot = Path('xbe-runtime/hdd/E/UDATA/534300f7/1A0557BD26C8/save.dat')
        (self.data / slot).parent.mkdir(parents=True, exist_ok=True)
        (self.data / slot).write_bytes(b'progress')
        card = self.base / 'Micro SD'
        card.mkdir()
        self.env.update(ACTION='copy', TARGET=str(card))
        self.launch()
        for root in (self.data, card / 'GameData'):
            self.assertEqual((root / slot).read_bytes(), b'progress')
        self.launch('--play', '--diagnostics')
        self.assertTrue(list((card / 'GameData/logs').glob('game-*.log')))
        self.assertFalse((self.data / 'logs').exists())
        disconnected = self.base / 'disconnected'
        card.rename(disconnected)
        self.launch('--play', expected=1)  # Never play from the stale copy on the SSD.
        self.assertFalse(card.exists())
        disconnected.rename(card)
        self.env.update(ACTION='existing', TARGET=str(self.data))
        self.launch()
        card.rename(disconnected)
        self.launch('--play', '--diagnostics')
        self.assertTrue(list((self.data / 'logs').glob('game-*.log')))

    def test_desktop_cancel_and_copy_conflict(self):
        history = self.desktop_dialog()
        card = self.base / 'Micro SD'
        card.mkdir()
        self.env.update(ACTION='custom', TARGET=str(card), CANCEL='1')
        self.launch()
        self.assertEqual(history.read_text().splitlines(), ['menu', 'destination'])
        self.assertFalse((card / 'GameData').exists())
        self.env.pop('CANCEL')
        self.launch('--prepare', '--install-dir', card, '--game', self.iso)
        self.iso.unlink()
        self.launch('--play')
        original = self.base / 'Another installation/GameData'
        original.mkdir(parents=True)
        (original / 'save').write_bytes(b'unrelated')
        self.env.update(ACTION='copy', TARGET=str(original.parent))
        self.launch(expected=1)
        self.assertEqual((original / 'save').read_bytes(), b'unrelated')
        self.assertFalse((original / 'installed').exists())
        self.launch('--play', '--diagnostics')
        self.assertTrue(list((card / 'GameData/logs').glob('game-*.log')))

    def test_desktop_copy_rejects_nested_destination_and_linked_files(self):
        self.desktop_dialog()
        self.launch()
        nested = self.data / 'xbe-runtime'
        self.env.update(ACTION='copy', TARGET=str(nested))
        self.launch(expected=1)
        self.assertFalse((nested / 'GameData').exists())
        card = self.base / 'Card'
        card.mkdir()
        outside = self.base / 'outside'
        outside.write_bytes(b'private')
        (nested / 'unexpected').symlink_to(outside)
        self.env.update(TARGET=str(card))
        self.launch(expected=1)
        self.assertEqual(list(card.iterdir()), [])
        self.assertEqual(outside.read_bytes(), b'private')
        self.launch('--play')

    def test_failed_install_does_not_switch_location(self):
        self.desktop_dialog()
        original = self.base / 'Original'
        original.mkdir()
        self.launch('--prepare', '--install-dir', original, '--game', self.iso)
        card = self.base / 'Card'
        card.mkdir()
        self.iso.write_bytes(b'bad disc')
        self.launch('--prepare', '--install-dir', card, '--game', self.iso, expected=1)
        self.launch('--play', '--diagnostics')
        self.assertTrue(list((original / 'GameData/logs').glob('game-*.log')))

    def test_desktop_existing_link_with_renamed_game_data(self):
        self.launch('--prepare', '--game', self.iso)
        self.iso.unlink()
        link = self.data
        actual = self.base / 'Card' / 'Renamed installation'
        actual.parent.mkdir()
        link.rename(actual)
        link.symlink_to(actual, target_is_directory=True)
        self.desktop_dialog()
        self.env.update(ACTION='existing', TARGET=str(link))
        self.launch()
        self.launch('--play', '--diagnostics')
        self.assertTrue(list((actual / 'logs').glob('game-*.log')))
        self.assertFalse((actual.parent / 'GameData').exists())
        self.assertTrue(link.is_symlink())

    def test_extracted_recovery(self):
        source = self.base / 'original files'
        source.mkdir()
        (source / 'default.xbe').write_bytes(b'game')
        self.launch('--prepare', '--game', source)
        installed = self.data / 'installed'
        installed.rename(self.data / '.previous-123')
        self.launch('--prepare')
        (installed / 'game_files/Default.xbe').write_bytes(b'oops')
        self.launch('--play', expected=1)
        self.launch('--prepare', '--game', source)
        self.launch('--play')
        self.iso.write_bytes(b'bad disc')
        self.launch('--prepare', '--game', self.iso, expected=1)
        self.launch('--play')

    def old_install(self, direct=False):
        import online_setup
        root = self.base / 'Proton Package/GameData'
        game = root / 'installed/game_files'
        game.mkdir(parents=True)
        record = {'version': 1, 'source_mode': 'iso' if direct else 'extracted'}
        if direct:
            record.update(iso_path='Z:' + str(self.iso).replace('/', '\\'), iso_size=self.iso.stat().st_size)
        else:
            (game / 'DEFAULT.XBE').write_bytes(b'game')
        (game.parent / 'installed.json').write_text(json.dumps(record))
        runtime = root / 'xbe-runtime'
        title = runtime / 'hdd/E/UDATA/534300F7'
        slot = title / '1A0557BD26C8'
        slot.mkdir(parents=True)
        (slot / 'save.dat').write_bytes(b'progress')
        (slot / 'SaveMeta.xbx').write_bytes(b'profile')
        (slot / 'Token').write_bytes(b'never copy')
        (title / 'TitleMeta.xbx').write_bytes(b'title')
        (runtime / 'hdd/Partition0.img').write_bytes(b'private')
        online_setup.prepare(runtime, {})
        (runtime / 'xboxrecomp.ini').write_text(
            '[Controller]\nBinding4_1=12\nToken=123\n[ControllerPlayer2]\nStickDeadzone0=20\n'
            '[KeyboardMouse]\nBinding3_0=90\n[Unrelated]\nBinding1_0=11\n')
        (runtime / 'settings.toml').write_text('fps_cap = 120\nlanguage = 1\ncredentials = "private"\n')
        return root

    def test_proton_copy_and_repeated_setup(self):
        source = self.old_install()
        def snapshot():
            return {path: path.read_bytes() for path in source.rglob('*') if path.is_file()}
        before = snapshot()
        self.launch('--prepare', '--game', source.parent)
        runtime = self.data / 'xbe-runtime'
        save = runtime / 'hdd/E/UDATA/534300f7/1A0557BD26C8/save.dat'
        self.assertEqual(save.read_bytes(), b'progress')
        self.assertEqual((save.parent / 'SaveMeta.xbx').read_bytes(), b'profile')
        self.assertFalse((save.parent / 'Token').exists())
        self.assertFalse((runtime / 'hdd/Partition0.img').exists())
        self.assertFalse((runtime / 'online').exists())
        self.assertEqual((runtime / 'xboxrecomp.ini').read_text(),
                         '[controller]\nBinding4_1=12\n[controllerplayer2]\nStickDeadzone0=20\n'
                         '[keyboardmouse]\nBinding3_0=90\n')
        self.assertEqual((runtime / 'settings.toml').read_text(), 'fps_cap = 120\nlanguage = 1\n')
        save.write_bytes(b'new progress')
        self.launch('--prepare', '--game', source)
        self.assertEqual(save.read_bytes(), b'new progress')
        self.assertEqual(snapshot(), before)
        self.launch('--play')

    def test_proton_direct_disc_and_relocation(self):
        source = self.old_install(direct=True)
        self.launch('--prepare', '--game', source.parent)
        self.iso.rename(self.base / 'relocated.iso')
        self.launch('--play')
        self.env['RECOMPLAUNCHER_DATA'] = str(self.base / 'fresh')
        failure = self.launch('--prepare', '--game', source, expected=1)
        self.assertIn('--migrate-from', failure.stderr)
        self.assertFalse((self.base / 'fresh/GameData/xbe-runtime').exists())
        self.launch('--prepare', '--migrate-from', source, '--game', self.base / 'relocated.iso')
        self.launch('--play')

    def test_proton_game_folder_shortcut_keeps_profiles(self):
        source = self.old_install()
        self.iso.unlink()
        self.launch('--prepare', '--game', source / 'installed/game_files')
        source.rename(self.base / 'disconnected')
        self.launch('--prepare')
        self.launch('--play')
        slot = self.data / 'xbe-runtime/hdd/E/UDATA/534300f7/1A0557BD26C8'
        self.assertEqual((slot / 'save.dat').read_bytes(), b'progress')
        self.assertFalse((slot / 'Token').exists())
        self.launch('--prepare', '--game', self.data / 'installed/game_files')

    def test_managed_proton_direct_disc_in_place(self):
        source = self.old_install(direct=True)
        self.env['RECOMPLAUNCHER_DATA'] = str(source.parent)
        slot = source / 'xbe-runtime/hdd/E/UDATA/534300F7/1A0557BD26C8'
        console = source / 'xbe-runtime/online/console.txt'
        before = console.read_bytes()
        self.launch('--prepare', '--game', source)
        self.assertEqual(json.loads((source / 'installed/installed.json').read_text())['source_mode'], 'extracted')
        self.iso.unlink()
        self.launch('--prepare')
        self.launch('--play')
        self.assertEqual((slot / 'save.dat').read_bytes(), b'progress')
        self.assertEqual(console.read_bytes(), before)

    def test_proton_conflicts_and_links(self):
        source = self.old_install()
        slot = source / 'xbe-runtime/hdd/E/UDATA/534300F7/1A0557BD26C8'
        (slot / 'save.dat').unlink()
        (slot / 'save.dat').symlink_to(source / 'xbe-runtime/hdd/Partition0.img')
        self.launch('--prepare', '--game', source, expected=1)
        self.assertFalse((self.data / 'installed').exists())
        self.assertFalse((self.data / 'xbe-runtime').exists())
        (slot / 'save.dat').unlink()
        (slot / 'save.dat').write_bytes(b'original progress')
        runtime = self.data / 'xbe-runtime'
        runtime.mkdir()
        ini = runtime / 'xboxrecomp.ini'
        ini.write_bytes(b'keep me')
        self.launch('--prepare', '--game', source, expected=1)
        self.assertEqual(ini.read_bytes(), b'keep me')
        self.assertFalse((self.data / 'installed').exists())
        (source.parent / 'installation.json').write_text(json.dumps({'version': 1, 'data': str(self.data)}))
        self.assertIn('actual GameData', self.launch('--prepare', '--game', source.parent, expected=1).stderr)

    def test_existing_managed_install_without_native_marker(self):
        self.launch('--prepare', '--game', self.iso)
        marker = self.data / 'native-linux-ready.json'
        marker.unlink()
        self.iso.unlink()
        config = json.loads((self.app / 'recomplauncher.json').read_text())
        done = [Path(p.replace('{data}', str(self.data.parent))) for p in config['prepare']['done']]
        level = self.data / 'installed/game_files/1-01.ent'
        self.assertIn(level, done)
        self.assertFalse(all(p.is_file() for p in done))
        level.write_bytes(b'level archive')
        self.assertTrue(all(p.is_file() for p in done))
        self.launch('--play')
        self.assertTrue(marker.is_file())
        marker.unlink()
        self.launch('--prepare', '--roll-call-may=', '--roll-call-october=', '--world-textures=')
        self.launch('--prepare', '--game', self.iso)
        self.launch('--prepare', '--game', self.iso)
        self.launch('--prepare', '--game', self.data.parent)
        self.launch('--play')

    def test_recomplauncher_migration_with_preexisting_graphics_defaults(self):
        source = self.old_install()
        previous = self.base / 'recompdata'
        previous.mkdir()
        source.rename(previous / 'GameData')
        runtime = self.data / 'xbe-runtime'
        runtime.mkdir(parents=True)
        settings = runtime / 'settings.toml'
        settings.write_bytes(b'fps_cap = 30')
        self.launch('--prepare', '--game', previous)
        self.assertEqual(settings.read_bytes(), b'fps_cap = 30')
        self.assertIn('Binding4_1=12', (runtime / 'xboxrecomp.ini').read_text())
        self.assertEqual((runtime / 'hdd/E/UDATA/534300f7/1A0557BD26C8/save.dat').read_bytes(), b'progress')

    def test_recomplauncher_exact_install_data_directory(self):
        self.app = Path(shutil.copytree(self.app, self.base / 'Installed Program'))
        managed = self.app / 'recompdata'
        self.env['RECOMPLAUNCHER_DATA'] = str(managed)
        other = self.base / 'elsewhere'
        other.mkdir()
        managed.symlink_to(other, target_is_directory=True)
        self.launch('--prepare', '--game', self.iso, expected=1)
        self.assertEqual(list(other.iterdir()), [])
        managed.unlink()
        self.env.pop('RECOMPLAUNCHER')
        self.launch('--prepare', '--game', self.iso, expected=1)
        self.env['RECOMPLAUNCHER'] = '1'
        self.launch('--prepare', '--game', self.old_install().parent)
        self.assertEqual((managed / 'GameData/installed/game_files/Default.xbe').read_bytes(), b'game')
        self.launch('--play')
        self.env['RECOMPLAUNCHER_DATA'] = str(managed / 'other')
        self.launch('--prepare', '--game', self.iso, expected=1)

    def test_update_with_offline_disc_and_mapped_steam_library(self):
        library = self.base / 'library'
        library.mkdir()
        link = self.base / 'steam'
        link.symlink_to(library)
        self.env['RECOMPLAUNCHER_DATA'] = str(link / 'userdata')
        self.data = library / 'userdata/GameData'
        self.launch('--prepare', '--game', self.iso)
        self.iso.unlink()
        self.launch('--play')
        runtime = self.data / 'xbe-runtime'
        console = (runtime / 'online/console.txt').read_bytes()
        save = runtime / 'save.fixture'
        save.write_bytes(b'preserve')
        marker = self.data / 'native-linux-ready.json'
        record = json.loads(marker.read_text())
        marker.write_text(json.dumps({**record, 'manifest': 'prior-build'}))
        self.launch('--play')
        self.assertEqual(json.loads(marker.read_text()), record)
        self.launch('--prepare', '--game', self.iso)
        self.launch('--prepare', '--game', self.base / 'different.iso', expected=1)
        self.assertEqual((runtime / 'online/console.txt').read_bytes(), console)
        self.assertEqual(save.read_bytes(), b'preserve')

    def test_standalone_card_container_and_disconnect(self):
        del self.env['RECOMPLAUNCHER']
        del self.env['RECOMPLAUNCHER_DATA']
        base = self.base / 'Internal SSD'
        self.env['XDG_DATA_HOME'] = str(base)
        folder = base / 'urban-chaos-burner-edition'
        self.launch('--prepare', '--game', self.iso)
        self.iso.unlink()
        moved = self.base / 'Memory Card' / folder.name
        moved.parent.mkdir()
        folder.rename(moved)
        folder.symlink_to(moved, target_is_directory=True)
        self.launch('--play')
        console = moved / 'GameData/xbe-runtime/online/console.txt'
        before = console.read_bytes()
        offline = self.base / 'disconnected'
        moved.parent.rename(offline)
        for mode in ('--play', '--prepare'):
            self.assertIn('Reconnect', self.launch(mode, expected=1).stderr)
            self.assertFalse(moved.parent.exists())
        offline.rename(moved.parent)
        self.launch('--play')
        self.assertEqual(console.read_bytes(), before)

    def test_linked_game_data_and_managed_folder(self):
        self.app = Path(shutil.copytree(self.app, self.base / 'Installed Program'))
        managed = self.app / 'recompdata'
        self.env['RECOMPLAUNCHER_DATA'] = str(managed)
        self.launch('--prepare', '--game', self.iso)
        self.launch('--play')
        self.iso.unlink()
        data = managed / 'GameData'
        card = self.base / 'Micro SD'
        card.mkdir()
        moved = card / 'Urban Chaos'
        (data / 'xbe-runtime/save.fixture').write_bytes(b'progress')
        data.rename(moved)
        data.symlink_to(moved, target_is_directory=True)
        self.launch('--play', '--diagnostics')
        self.assertTrue(list((moved / 'logs').glob('game-*.log')))
        self.assertFalse((card / 'GameData').exists())
        self.launch('--prepare', '--game', data)
        self.launch('--prepare', '--game', managed)
        self.launch('--prepare', '--game', self.iso)
        data.unlink()
        managed.rmdir()
        moved.rename(card / 'GameData')
        managed.symlink_to(card, target_is_directory=True)
        self.launch('--play')
        self.launch('--prepare', '--game', managed)
        self.assertEqual((data / 'xbe-runtime/save.fixture').read_bytes(), b'progress')
        console = data / 'xbe-runtime/online/console.txt'
        original = card / 'external.txt'
        console.rename(original)
        console.symlink_to(original)
        self.launch('--play', expected=1)

    def test_standalone_linked_empty_target_and_retry(self):
        del self.env['RECOMPLAUNCHER']
        del self.env['RECOMPLAUNCHER_DATA']
        data = self.base / '.local/share/urban-chaos-burner-edition/GameData'
        data.parent.mkdir(parents=True)
        card = self.base / 'Card' / 'Stored files'
        card.mkdir(parents=True)
        data.symlink_to(card, target_is_directory=True)
        # Opening before setup can leave a lock file in the empty directory.
        self.launch('--play', expected=1)
        self.launch('--prepare', '--game', self.iso)
        self.launch('--play')
        self.assertTrue((card / 'installed/game_files/Default.xbe').is_file())
        self.assertTrue(data.is_symlink())
        card.chmod(0o777)
        self.launch('--play', expected=1)

    def test_bad_storage_links(self):
        self.data.parent.mkdir()
        self.data.symlink_to(self.app / 'tools', target_is_directory=True)
        self.launch('--prepare', '--game', self.iso, expected=1)
        self.assertFalse((self.app / 'tools/.burner.lock').exists())
        self.data.unlink()
        self.data.symlink_to(self.data.name)
        self.launch('--play', expected=1)
        link = self.base / 'missing'
        link.symlink_to(self.base / 'absent card')
        self.env['RECOMPLAUNCHER_DATA'] = str(link / 'library/recompdata')
        self.assertIn('Reconnect', self.launch('--prepare', '--game', self.iso, expected=1).stderr)
        self.assertFalse(link.exists())

    def test_links_duplicates_and_bad_data(self):
        folder = self.base / 'folder'
        folder.mkdir()
        link = folder / 'default.xbe'
        link.symlink_to(self.iso)
        self.launch('--prepare', '--game', folder, expected=1)
        link.unlink()
        for name in ('DEFAULT.XBE', 'default.xbe'):
            (folder / name).write_bytes(b'game')
        self.launch('--prepare', '--game', folder, expected=1)
        self.env['RECOMPLAUNCHER_DATA'] = str(self.app / 'unsafe')
        self.launch('--prepare', '--game', self.iso, expected=1)
        self.env['RECOMPLAUNCHER_DATA'] = ''
        self.launch('--prepare', '--game', self.iso, expected=1)

    def test_windows_executable_rejected(self):
        game = self.app / 'bin/urbanchaos'
        backup = self.base / 'prior'
        game.rename(backup)
        try:
            game.write_bytes(b'MZ' + bytes(200))
            game.chmod(0o755)
            self.launch('--prepare', '--game', self.iso, expected=1)
            self.assertFalse(self.data.exists())
        finally:
            backup.replace(game)


if __name__ == '__main__':
    unittest.main()
