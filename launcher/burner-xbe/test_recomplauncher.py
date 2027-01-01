"""Synthetic disc/import, replay, launch and updater isolation checks; no live game."""
from pathlib import Path
import io,json,os,sys,tempfile,unittest
from unittest.mock import patch
sys.path.insert(0,str(Path(__file__).resolve().parent))
import import_game as worker
import recomplauncher as entry
import release_update as updater
from test_setup import make_iso,digest


class RecompLauncherTests(unittest.TestCase):
    def test_import_replay_cancel_recovery_and_direct_launch(self):
        with tempfile.TemporaryDirectory() as temp:
            root=Path(temp)/'package space';(root/'tools').mkdir(parents=True);(root/'runtime').mkdir()
            files={'Default.xbe':b'fixture-xbe','scene.ent':b'fixture-scene'}
            (root/'tools/disc-manifest.json').write_text(json.dumps({'files':{n:dict(size=len(v),sha256=digest(v)) for n,v in files.items()}}))
            for n in worker.RUNTIME_FILES:(root/'runtime'/n).write_bytes(('test-'+n).encode())
            info={'version':'test','files':{n:worker.sha(root/'runtime'/n) for n in worker.RUNTIME_FILES}}
            (root/'tools/runtime-manifest.json').write_text(json.dumps(info))
            data_root=Path(temp)/'recomp data';data=data_root/'GameData'
            iso=Path(temp)/'disc space.iso';make_iso(iso,files)
            with patch.dict(os.environ,{'RECOMPLAUNCHER':'1','RECOMPLAUNCHER_DATA':str(data_root)}),patch.object(worker,'ROOT',root),patch.object(worker,'progress'),patch.object(worker.subprocess,'Popen') as process:
                self.assertEqual(worker.selected_data(root/'wrong'),data)
                self.assertEqual(entry.main(['prepare','--game='+str(iso)]),0)
                process.assert_not_called()
                self.assertFalse((data/'xbe-runtime'/worker.RUNTIME_NAME).exists())
                state=data/'xbe-runtime';(state/'hdd').mkdir();(state/'hdd/profile').write_bytes(b'save')
                (state/'settings.toml').write_text('first_person_body = false\niron_sights = true\nunknown = 7\n')
                legacy = state / 'hdd/E/E/UDATA/534300f7/1/save.dat'
                legacy.parent.mkdir(parents=True)
                legacy.write_bytes(b'restored')
                (state/'hdd/E/Partition0.img').write_bytes(b'foreign')
                (state/'hdd/Partition0.img').write_bytes(b'private')
                iso.unlink() # updates must work without the disc
                self.assertEqual(entry.main(['prepare']),0)
                self.assertEqual((state/'hdd/profile').read_bytes(),b'save')
                self.assertEqual((state/'hdd/E/UDATA/534300f7/1/save.dat').read_bytes(),b'restored')
                self.assertEqual((state/'hdd/Partition0.img').read_bytes(),b'private')
                self.assertFalse((state/'hdd/E/Partition0.img').exists())
                self.assertIn('unknown = 7',(state/'settings.toml').read_text())
                self.assertIn('iron_sights = true',(state/'settings.toml').read_text())
                # Killed publication: preceding complete assets stay recoverable.
                (data/'installed').rename(data/'.previous-test')
                self.assertEqual(entry.main(['prepare']),0)
                process.return_value.stderr=io.BytesIO(b'');process.return_value.wait.return_value=0
                self.assertEqual(entry.main(['play']),0)
                args,kwargs=process.call_args
                self.assertEqual(args[0],[str(root/'runtime'/worker.RUNTIME_NAME)])
                self.assertEqual(kwargs['cwd'],state.resolve())
                self.assertEqual(kwargs['env']['RECOMPLAUNCHER_DATA'],str(data_root))
                self.assertEqual(Path(kwargs['env']['UCRR_GAME_ASSETS']).resolve(),(data/'installed/game_files').resolve())
                self.assertNotIn('UCRR_SKIP_STARTUP',kwargs['env'])
                self.assertNotIn('UCRR_SESSION_LOG',kwargs['env'])
                # This setting belongs to this managed launch, independent of standalone state.
                process.return_value.poll.return_value=None
                with patch.dict(os.environ,{'UCRR_SESSION_LOG':'1'}):
                    for options in (['--diagnostics'],['--skip-startup','--diagnostics'],[]):
                        process.return_value.stderr=io.BytesIO(b'[0.001 4] Presentation sample: 60.0 FPS\n')
                        self.assertEqual(entry.main(['play',*options]),0)
                        env=process.call_args.kwargs['env']
                        self.assertEqual(env.get('UCRR_SESSION_LOG'),'1' if '--diagnostics' in options else None)
                        self.assertEqual(env.get('UCRR_SKIP_STARTUP'),'1' if '--skip-startup' in options else None)
                logs=list((data/'logs').glob('game-*.log'))
                self.assertEqual(len(logs),2)
                self.assertTrue(all('Presentation sample: 60.0 FPS' in p.read_text() for p in logs))
                self.assertFalse(list((data/'logs').glob('hang-*.log')))
                self.assertFalse((data/'.diagnostic-logging').exists())
                self.assertFalse((root/'GameData/logs').exists())
                # A stale marker must not override an explicit managed Off choice.
                worker.diagnostics.configure(data_root,'on')
                self.assertEqual(entry.main(['play']),0)
                self.assertNotIn('UCRR_SESSION_LOG',process.call_args.kwargs['env'])
                self.assertCountEqual((data/'logs').glob('game-*.log'),logs)
                self.assertTrue(worker.diagnostics.enabled(data_root))
                worker.diagnostics.configure(data_root,'off')
                # RecompLauncher remembers the command-line choice independently of local markers.
                worker.startup_settings('on')
                self.assertEqual((data/'.skip-startup').read_bytes(),b'1\n')
                self.assertFalse((root/'GameData/.skip-startup').exists())
                with patch.dict(os.environ,{'UCRR_SKIP_STARTUP':'1'}):
                    for args, expected in [(['--skip-startup'],'1'),([],None)]:
                        self.assertEqual(entry.main(['play',*args]),0)
                        self.assertEqual(process.call_args.kwargs['env'].get('UCRR_SKIP_STARTUP'),expected)
                self.assertEqual((data/'.skip-startup').read_bytes(),b'1\n')
                worker.startup_settings('off')
                # Failed preparation removes readiness, retains saves and returns failure.
                with patch.object(worker,'launch',side_effect=ValueError('fixture resource failure')):
                    self.assertEqual(entry.main(['prepare']),1)
                self.assertFalse((data/'recomplauncher-ready.json').exists())
                self.assertEqual((state/'hdd/profile').read_bytes(),b'save')
                self.assertEqual(entry.main(['prepare']),0)
                (data/'installed/game_files/scene.ent').unlink()
                self.assertEqual(entry.main(['prepare']),1)

    def test_managed_update_paths_reject_before_io(self):
        with patch.dict(os.environ,{'RECOMPLAUNCHER':'1'}):
            for call in (lambda:updater.check('missing'),lambda:updater.prepare('missing','0','windows'),
                         lambda:updater.apply('missing'),lambda:updater.recover('missing'),
                         lambda:updater.launch_worker('missing','missing'),lambda:updater.main(['--check','missing']),
                         lambda:updater.native_update('missing',download=True)):
                with self.assertRaisesRegex(ValueError,'RecompLauncher manages updates'):call()
            with patch.object(updater,'pending',return_value=False):self.assertFalse(updater.bootstrap('missing'))
            with patch.object(updater,'pending',return_value=True):
                with self.assertRaisesRegex(ValueError,'interrupted'):updater.bootstrap('missing')

    def test_data_path_and_manifest(self):
        import package
        bundled = package.sources(Path('runtime.exe'))
        self.assertEqual(bundled['recomplauncher.json'], package.REPO / 'recomplauncher.json')
        self.assertIn('tools/recomplauncher.py', bundled)
        self.assertIn('tools/managed_saves.py', bundled)
        with patch.dict(os.environ,{'RECOMPLAUNCHER':'1','RECOMPLAUNCHER_DATA':'relative'}):
            with self.assertRaises(ValueError):worker.selected_data()
        root=Path(__file__).resolve().parents[2]
        manifest=json.loads((root/'recomplauncher.json').read_text())
        self.assertNotIn('repo',manifest)
        self.assertEqual(manifest['saves'][0],'{data}/GameData/xbe-runtime/hdd/E')
        self.assertEqual(manifest['start']['opens'],'game')
        self.assertEqual(manifest['start']['args'][-1],'play')
        self.assertEqual(manifest['start']['program'],manifest['prepare']['program'])
        self.assertNotIn('{input:game}',' '.join(manifest['start']['args']))
        for p in manifest['saves']:self.assertTrue(p.startswith('{data}/GameData/xbe-runtime/'))
        sights, = [s for s in manifest['settings'] if s['id']=='iron_sights']
        self.assertEqual(sights['defaults'],{'iron_sights':'false'})
        self.assertEqual({c['label']:c['set'] for c in sights['choices']},
                         {'On':{'iron_sights':'true'},'Off':{'iron_sights':'false'}})
        for key,flag in [('skip_startup','--skip-startup'),('diagnostics','--diagnostics')]:
            option, = [s for s in manifest['settings'] if s['id']==key]
            self.assertEqual(option['in'],'args')
            self.assertEqual(option['choices'],[{'label':'Off','args':[]},{'label':'On','args':[flag]}])
        for setting in manifest['settings']:
            if setting.get('in')=='args':continue
            for choice in setting['choices']:
                import tomllib
                parsed=tomllib.loads('\n'.join(k+' = '+v for k,v in choice['set'].items()))
                self.assertTrue(parsed)

if __name__=='__main__':unittest.main()
