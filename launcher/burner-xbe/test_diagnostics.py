"""Public opt-in path, retention and actual worker launch policy; no game launch."""
from pathlib import Path
from unittest.mock import patch
from types import SimpleNamespace
import io
import json
import os
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
import diagnostics
import import_game as worker
import test_source_setup as source


class GameWatchTests(unittest.TestCase):
    sample = b'[14.170 4] Presentation sample: 60.0 FPS\r\n'
    loading = b'[141.726 1] open D:\\LoadingScreen2.lst\n'
    level = b'[141.845 1] open D:\\12-01.ent\n'

    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.logs = self.root / 'GameData/logs'
        self.now = 0
        clock = patch.object(diagnostics, 'time', SimpleNamespace(monotonic=lambda: self.now))
        clock.start()
        self.addCleanup(clock.stop)
        self.proc = SimpleNamespace(poll=lambda: None)

    def start_watch(self, *, managed=False):
        if not managed:
            diagnostics.configure(self.root, 'on')
        self.session = diagnostics.Session(self.root, 'game', diagnostics.GAME_LIMIT,
                                           opt_in=True if managed else None)
        self.addCleanup(self.session.close)
        # Drive each poll directly to exercise real thresholds without sleeping.
        self.watch = diagnostics.watch_game(self.session, self.proc, '0.5.1', 'a'*64, 'extracted')
        self.addCleanup(lambda: self.watch.report and self.watch.report.close())

    def advance(self, seconds):
        for _ in range(seconds):
            self.now += 1
            self.watch.check()

    def events(self):
        paths = list(self.logs.glob('hang-*.log'))
        if not paths:
            return []
        self.assertEqual(len(paths), 1)
        return [json.loads(line) for line in paths[0].read_bytes().splitlines()]

    def test_disabled_and_monitor_start_failure(self):
        off = diagnostics.Session(self.root, 'game', diagnostics.GAME_LIMIT)
        self.addCleanup(off.close)
        with patch.object(diagnostics.threading, 'Thread') as thread:
            with diagnostics.watch_game(off, self.proc, 'test', 'a'*64, 'iso') as watch:
                self.assertIsNone(watch)
            thread.assert_not_called()
        self.assertFalse(self.logs.exists())
        self.start_watch()
        with patch.object(diagnostics.threading.Thread, 'start', side_effect=RuntimeError('unavailable')):
            with self.watch:
                self.watch.feed(self.sample)
        self.assertEqual(self.events(), [])

    def test_normal_loading_and_five_second_samples(self):
        self.start_watch()
        self.watch.feed(self.loading + self.loading + b'[141.774 1] open D:\\12-01.geo\n')
        self.advance(2)
        self.watch.feed(self.level)
        for _ in range(40):
            self.watch.feed(self.sample)
            self.advance(5)
        self.assertEqual(self.events(), [])

    def test_startup_is_separate_and_recovers_on_first_sample(self):
        self.start_watch()
        self.advance(119)
        self.assertEqual(self.events(), [])
        self.advance(4)
        event, = self.events()
        self.assertEqual((event['event'], event['reason']), ('suspected-hang', 'startup-no-presentation'))
        self.watch.feed(self.sample)
        self.watch.check(closing=True)
        self.assertEqual([e['event'] for e in self.events()], ['suspected-hang', 'resumed'])

    def test_stalled_loading_despite_frames_and_repeated_card(self):
        self.start_watch()
        for _ in range(8):
            self.watch.feed(self.sample + self.loading)
            self.advance(5)
        event, = self.events()
        self.assertEqual(event['reason'], 'loading-stalled')
        self.assertEqual(event['loading_seconds'], 30)
        self.assertEqual(event['last_asset'], 'loadingscreen2.lst')
        self.watch.feed(self.level)
        self.advance(1)
        self.assertEqual(self.events()[-1]['event'], 'resumed')
        self.assertEqual(self.events()[-1]['last_asset'], '12-01.ent')

    def test_split_samples_wait_and_private_lines(self):
        self.start_watch(managed=True)
        wait = b'Render wait: kind=2 target=42 done=41 stage=fence fence=40'
        for byte in self.sample + b'[15.000 4] ' + wait + b'\n':
            self.watch.feed(bytes([byte]))
        self.advance(29)
        self.assertEqual(self.events(), [])
        self.watch.feed(b'\xff' * 8192)
        self.assertLessEqual(len(self.watch.pending), 4096)
        self.watch.feed(b'\n[20.000 4] Presentation sample: 59.0 FPS private\n'
                        b'[20.100 1] open D:\\private\\12-01.ent\n'
                        b'[20.200 4] Render wait: kind=2 target=42 done=41 stage=private fence=40\n'
                        b'[20.300 4] token=private\n[20.400 4] Presentation sample: NaN FPS\n')
        self.advance(15)
        event, = self.events()
        self.assertEqual(event['reason'], 'presentation-stalled')
        self.assertEqual(event['seconds_since_frame_sample'], 30)
        self.assertEqual(event['last_fps'], 60)
        self.assertIsNone(event['last_asset'])
        self.assertEqual(event['render_wait'], wait.decode())
        self.assertEqual(event['game_log'], self.session.path.name)
        self.assertNotIn('private', json.dumps(event))
        self.assertFalse(diagnostics.enabled(self.root))
        self.watch.feed(self.sample)
        self.advance(1)
        _, resumed = self.events()
        self.assertEqual(resumed['event'], 'resumed')
        self.assertIsNone(resumed['render_wait'])
        self.advance(30)
        self.assertEqual([e['event'] for e in self.events()], ['suspected-hang', 'resumed', 'suspected-hang'])

    def test_suspend_and_exit_do_not_create_false_alarms(self):
        self.start_watch()
        self.watch.feed(self.sample + self.loading)
        self.advance(20)
        self.now += 600
        self.watch.check()
        self.advance(29)
        self.assertEqual(self.events(), [])
        self.now += 1
        self.watch.check(closing=True)
        self.assertEqual(self.events(), [])

    def test_game_log_cap_does_not_trigger_frozen_sample(self):
        self.start_watch()
        self.watch.feed(self.sample)
        self.session.remaining = 5
        self.session.append(b'123456')
        self.advance(150)
        self.assertEqual(self.events(), [])

    def test_loading_and_presentation_can_recover_separately(self):
        self.start_watch()
        self.watch.feed(self.sample + self.loading)
        self.advance(30)
        self.assertCountEqual([r['reason'] for r in self.events()], ['presentation-stalled', 'loading-stalled'])
        self.watch.feed(self.sample)
        self.advance(1)
        self.watch.feed(self.level)
        self.watch.check(closing=True)
        self.assertEqual([(r['event'], r['reason']) for r in self.events()[2:]],
                         [('resumed', 'presentation-stalled'), ('resumed', 'loading-stalled')])

    def test_repeated_stalls_respect_report_limit(self):
        self.start_watch()
        with patch.object(diagnostics, 'HANG_LIMIT', 550):
            for _ in range(5):
                self.watch.feed(self.sample)
                self.advance(31)
        report, = self.logs.glob('hang-*.log')
        self.assertLessEqual(report.stat().st_size, 550)
        self.assertIn(b'presentation-stalled', report.read_bytes())
        self.assertEqual(len(self.events()), 1)
        self.assertEqual(self.watch.report.remaining, 0)


class DiagnosticsTests(source.SourceSetupTests):
    def tearDown(self):
        diagnostics.finish()

    def test_default_off_and_toggle_without_import(self):
        diagnostics.start(self.package, 'status')
        diagnostics.record('not retained')
        self.assertFalse((self.package / 'GameData').exists())
        code, rows = self.command('diagnostics', '--logging', 'on')
        self.assertEqual(code, 0)
        self.assertTrue(rows[-1]['diagnostic_logging'])
        logs = self.package / 'GameData/logs'
        self.assertTrue(list(logs.glob('launcher-*.log')))
        before = set(logs.iterdir())
        self.assertEqual(self.command('diagnostics', '--logging', 'off')[0], 0)
        self.assertFalse(diagnostics.enabled(self.package))
        self.assertTrue(before <= set(logs.iterdir()))
        snapshot = set(logs.iterdir())
        self.command('status')
        self.assertEqual(set(logs.iterdir()), snapshot)

    def test_failure_logging_and_invalid_choice(self):
        self.command('diagnostics', '--logging', 'on')
        self.assertEqual(self.command('textures')[0], 1)
        text = ''.join(p.read_text() for p in (self.data / 'logs').glob('launcher-*.log'))
        self.assertIn('Select the HD texture ZIP', text)
        self.assertEqual(self.command('diagnostics', '--logging', 'maybe')[0], 1)
        self.assertTrue(diagnostics.enabled(self.package))

    def test_retention_cap_and_preserved_other_files(self):
        diagnostics.configure(self.package, 'on')
        for i in range(35):
            session = diagnostics.Session(self.package, 'game', 128)
            session.append(b'x' * 256)
            session.append('ignored')
            session.close()
        logs = self.data / 'logs'
        files = list(logs.glob('game-*.log'))
        self.assertEqual(len(files), 30)
        self.assertTrue(all(p.stat().st_size == 128 for p in files))
        self.assertTrue(all(b'limit reached' in p.read_bytes() for p in files))
        other = logs / 'my-notes.txt'; other.write_text('keep')
        diagnostics.Session(self.package, 'game', 128).close()
        self.assertEqual(other.read_text(), 'keep')

    def test_linked_marker_and_log_path_fail_closed(self):
        self.data.mkdir()
        external = self.root / 'private'; external.write_bytes(b'1\n')
        marker = self.data / '.diagnostic-logging'
        os.link(external, marker)
        self.assertFalse(diagnostics.enabled(self.package))
        with self.assertRaises(ValueError):diagnostics.configure(self.package, 'on')
        marker.unlink()
        diagnostics.configure(self.package, 'on')
        (self.data / 'logs').write_bytes(b'not a directory')
        session = diagnostics.Session(self.package, 'game', 128)
        session.append('does not break setup');session.close()
        self.assertEqual(external.read_bytes(), b'1\n')

    def test_runtime_policy_on_off_selected_install_and_failure(self):
        self.setup()
        saved = self.preserve_state()
        (self.data / 'xbe-runtime/settings.toml').write_text('language = 0\n')
        saved = source.file_snapshot(self.data / 'xbe-runtime')
        # A linked external installation still logs in the current launcher's folder.
        data = self.root / 'existing'; self.data.rename(data)
        for active in (False, True, False):
            diagnostics.configure(self.package, 'on' if active else 'off')
            calls = []
            def popen(command, **kwargs):
                calls.append(kwargs)
                return SimpleNamespace(stderr=io.BytesIO(b'runtime detail\nNetwork diagnostics: nat_registration_tx=11 registered=0 registration_timeout=1\n'), wait=lambda: 0)
            with patch.dict(os.environ, {'UCRR_SESSION_LOG':'1','XBE_CAPTURE_DIR':'bad','BURNER_AIM_LOG':'bad'}), patch.object(worker.subprocess, 'Popen', popen):
                worker.launch(data)
            env = calls[-1]['env']
            self.assertEqual(env.get('UCRR_SESSION_LOG'), '1' if active else None)
            self.assertNotIn('XBE_CAPTURE_DIR',env)
            self.assertNotIn('BURNER_AIM_LOG',env)
            self.assertTrue(all((data/'xbe-runtime'/n).read_bytes()==v for n,v in saved.items()))
        files = list((self.data/'logs').glob('game-*.log'))
        self.assertEqual(len(files),1)
        self.assertIn('runtime detail',files[0].read_text())
        self.assertIn('Network diagnostics: nat_registration_tx=11 registered=0 registration_timeout=1',files[0].read_text())
        self.assertIn('Runtime SHA256',files[0].read_text())
        with patch.object(worker.subprocess,'Popen',return_value=SimpleNamespace(stderr=io.BytesIO(b'failure'),wait=lambda:2)):
            with self.assertRaises(RuntimeError):worker.launch(data)
        self.assertIn(b'failure',(data/'last-error.txt').read_bytes())
        self.assertEqual(len(list((self.data/'logs').glob('game-*.log'))),1)

    def test_graphics_failure_with_logging_off(self):
        self.setup()
        proc = SimpleNamespace(stderr=io.BytesIO(b'd3d12: DXGI factory failed\n'), wait=lambda: 0x55434701)
        with patch.dict(os.environ, STEAM_COMPAT_DATA_PATH=''), patch.object(worker.subprocess, 'Popen', return_value=proc):
            with self.assertRaisesRegex(RuntimeError, 'Graphics initialization failed. Check your graphics driver'):
                worker.launch(self.data)
        report = (self.data / 'last-error.txt').read_bytes()
        self.assertIn(b'0x55434701', report)
        self.assertIn(b'DXGI factory failed', report)
        self.assertFalse((self.data / 'logs').exists())

    def test_proton_factory_failure_keeps_driver_settings(self):
        self.setup()
        diagnostics.configure(self.package, 'on')
        env = {'STEAM_COMPAT_DATA_PATH': 'prefix', 'WINEDLLOVERRIDES': 'dxgi=n;d3d12=n',
               'VK_DRIVER_FILES': 'chosen.json', 'DXVK_LOG_LEVEL': 'warn'}
        for failure in (b'DXGI factory', b'command queue'):
            proc = SimpleNamespace(stderr=io.BytesIO(b'd3d12: ' + failure + b' failed (0x80004005)\n'),
                                   wait=lambda: 0x55434701)
            with patch.dict(os.environ, env), patch.object(worker.subprocess, 'Popen', return_value=proc) as run:
                with self.assertRaises(RuntimeError) as caught:
                    worker.launch(self.data)
            run.assert_called_once()
            for name, value in env.items():
                self.assertEqual(run.call_args.kwargs['env'][name], value)
            details = (self.data / 'last-error.txt').read_bytes()
            self.assertEqual('Vulkan driver' in str(caught.exception), failure == b'DXGI factory')
            self.assertEqual(b'Vulkan driver' in details, failure == b'DXGI factory')
            self.assertNotIn(b'maintenance5', details)
        self.assertFalse(list((self.data / 'logs').glob('hang-*.log')))


if __name__ == '__main__':unittest.main()
