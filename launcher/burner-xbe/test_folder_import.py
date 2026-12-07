"""Extracted-folder import uses the same transactional install as disc import."""
import hashlib
import json
from pathlib import Path
import shutil
import stat
import tempfile
import unittest
from unittest.mock import patch
import sys
sys.path.insert(0, str(Path(__file__).resolve().parent))
import import_game as game


class FolderImportTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        self.source = self.root/'original'; self.source.mkdir()
        self.data = self.root/'GameData'
        self.cancel = self.root/'cancel'
        self.files = {'Default.xbe': b'executable fixture', 'Levels/Map.bin': b'map fixture'}
        required = {}
        for name, value in self.files.items():
            path = self.source/name.lower(); path.parent.mkdir(exist_ok=True)
            path.write_bytes(value)
            required[name] = dict(size=len(value), sha256=hashlib.sha256(value).hexdigest())
        (self.root/'tools').mkdir()
        (self.root/'tools/disc-manifest.json').write_text(json.dumps(dict(files=required)))
        self.addCleanup(patch.stopall)
        patch.object(game, 'ROOT', self.root).start()
        patch.object(game, '_ensure_coop_assets').start()
        patch.object(game, 'stage_legacy_state', return_value=None).start()
        patch.object(game, 'progress').start()
        runtime = self.data/'xbe-runtime'; runtime.mkdir(parents=True)
        (runtime/'save.fixture').write_bytes(b'keep')

    def install(self):
        game.import_iso(self.source,self.data,self.cancel,extracted=True)

    def test_import_survives_source_removal_and_preserves_state(self):
        (self.source/'unrelated.txt').write_bytes(b'not game data')
        self.install()
        shutil.rmtree(self.source)
        record = game.check_installation(self.data,full=True)
        self.assertEqual(record['source_mode'],'extracted')
        self.assertNotIn('iso_path',record)
        self.assertFalse((self.data/'installed/game_files/unrelated.txt').exists())
        self.assertEqual((self.data/'xbe-runtime/save.fixture').read_bytes(),b'keep')

    def test_failed_repair_keeps_prior_install(self):
        self.install()
        prior = (self.data/'installed/installed.json').read_bytes()
        (self.source/'default.xbe').write_bytes(b'x'*len(self.files['Default.xbe']))
        with self.assertRaisesRegex(ValueError,'verification failed'):self.install()
        self.assertEqual((self.data/'installed/installed.json').read_bytes(),prior)
        game.check_installation(self.data,full=True)
        self.assertEqual(list(self.data.glob('.import-*')),[])

    def test_missing_file_and_cancel_leave_no_install(self):
        (self.source/'levels/map.bin').unlink()
        with self.assertRaisesRegex(ValueError,'Missing original'):self.install()
        self.cancel.touch()
        with self.assertRaisesRegex(RuntimeError,'cancelled'):self.install()
        self.assertFalse((self.data/'installed').exists())

    def test_linked_source_file_rejected(self):
        original = Path.lstat
        target = self.source/'default.xbe'
        def linked(path):
            if path == target:
                class Link:
                    st_mode = stat.S_IFLNK
                    st_file_attributes = stat.FILE_ATTRIBUTE_REPARSE_POINT
                return Link()
            return original(path)
        with patch.object(Path,'lstat',linked), self.assertRaises(ValueError):self.install()
        self.assertFalse((self.data/'installed').exists())


if __name__ == '__main__':unittest.main()
