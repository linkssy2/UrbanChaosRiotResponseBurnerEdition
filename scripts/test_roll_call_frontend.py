"""Synthetic tests for local Roll Call menu extraction and the native texture atlas."""
from pathlib import Path
import hashlib
import struct
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT/'scripts'), str(ROOT/'launcher/burner-xbe')]
import roll_call_frontend as menu
from test_roll_call_textures import fixture


def language(keys=(0x42b43977, 0x240b9c46), values=('Map', 'Mission'), tail=bytes(4)):
    body = b''
    for key, value in zip(keys, values):
        raw = (value + '\0').encode('utf-16le')
        body += struct.pack('<II', len(raw), key) + raw
    end = 12+len(body)+len(tail)-4
    return struct.pack('<III', end, end-4, len(keys)) + body + tail


def dictionary():
    bank = fixture(0, b'\x07\x21\x02\x80'*64)
    bank += struct.pack('<4I16sII', 0x1010, 1, 0x1020, 0, b'textures', 0x1028, 0x450)
    bank += b'FrontEnd\\FRT_Test.shader\0'
    return bank


class FrontendTests(unittest.TestCase):
    def test_texture_lookup_and_invalid_pointers(self):
        bank = dictionary()
        with patch.object(menu, '_COMMON', {'title': 'Test'}):
            self.assertEqual(menu._images(bank, True)['title'], (8, 8, b'\x07\x21\x02\xff'*64))
            for offset, value in ((0x1000, 0), (0x1004, 129), (0x1008, 16),
                                  (0x1020, 0xffffffff), (0x1024, 0xffffffff)):
                with self.subTest(offset=offset), self.assertRaises(ValueError):
                    bad = bytearray(bank)
                    struct.pack_into('<I', bad, offset, value)
                    menu._images(bad, True)
            with self.assertRaises(ValueError):
                menu._images(bank[:-1], True)
            with self.assertRaises(ValueError):
                menu._images(bank + b'textures' + bytes(8), True)

    def test_verified_labels_and_bounds(self):
        english = language()
        with patch.dict(menu._LABELS, {True: {'back': 0}}):
            self.assertEqual(menu._labels(b'Return\0', english, True),
                             dict(back='Return', select_map='Map', select_mission='Mission'))
            for bad in (english[:-1], english[:8], language((1, 2)), language((0x42b43977,)*2),
                        english[:12] + bytes(4) + english[16:]):
                with self.subTest(table=bad), self.assertRaises(ValueError):
                    menu._labels(b'Return\0', bad, True)
            with self.assertRaises(ValueError):
                menu._labels(b'unterminated', english, True)

    def test_global_hud_text_is_keyed_and_preserves_controller_prompt(self):
        keys = {0x7c3d07f7: 7, 0xb017b6e0: 2}
        values = ('PRESS CIRCLE TO USE', 'A civilian')
        tail = struct.pack('<III', 1, 42, 5) + b'clip\0'
        table = language(keys, values, tail)
        self.assertEqual(menu._strings(table, keys, global_table=True), {7: values[0], 2: values[1]})
        with self.assertRaises(ValueError):
            menu._strings(table, keys)
        for invalid in (bytes(4), tail[:-1], tail[:-1]+b'x', tail+b'\0',
                        struct.pack('<III', 0, 42, 5)+b'clip\0', struct.pack('<III', 1, 42, 0)):
            with self.subTest(tail=invalid), self.assertRaises(ValueError):
                menu._strings(language(keys, values, invalid), keys, global_table=True)
        for invalid in (('', 'Other'), ('x'*64, 'Other'), ('x\n', 'Other')):
            with self.subTest(values=invalid), self.assertRaises(ValueError):
                menu._strings(language(keys, invalid, tail), keys, global_table=True)

    def test_may_hud_rejects_damaged_global_archive_before_decoding(self):
        header = struct.pack('<I64sII', 1, b'GlobalLanguage.lst.wad', 3, 0)
        files = {'game.dir': (0, len(header)), 'game.wad': (2048, 2048)}
        with (tempfile.TemporaryDirectory() as folder,
              patch.object(menu.rc.Ps2Disc, '_iso_files', return_value=(files, b'boot')),
              patch.object(menu.rc, 'MAY_DIRECTORY', hashlib.sha256(header).hexdigest()),
              patch.object(menu.rc, 'resources') as decode):
            image = Path(folder)/'sample.iso'
            image.write_bytes(header.ljust(2048, b'\0') + b'bad')
            with self.assertRaisesRegex(ValueError, 'Damaged May HUD'):
                menu.may_messages(image)
            image.write_bytes(bytes(len(header)))
            with self.assertRaisesRegex(ValueError, 'Wrong May HUD'):
                menu.may_messages(image)
            decode.assert_not_called()

    def test_disc_identity_and_member_digests_precede_decoding(self):
        def digest(data):
            return hashlib.sha256(data).hexdigest()
        header = struct.pack('<I', 2)
        for i, name in enumerate((b'frontend.lst.ape', b'frontendlanguage.lst.wad')):
            header += struct.pack('<64sII', name, 3, i*2048)
        files = {'slps_000.00': (0, 3), 'game.dir': (3, len(header)), 'game.wad': (2048, 4096)}
        with (tempfile.TemporaryDirectory() as folder,
              patch.object(menu.rc.Ps2Disc, '_iso_files', return_value=(files, b'boot')),
              patch.object(menu.rc, 'MAY_ELF', digest(b'elf')),
              patch.object(menu.rc, 'MAY_DIRECTORY', digest(header)),
              patch.object(menu.rc, 'BOOT', digest(b'boot')),
              patch.dict(menu._HASHES, {True: (digest(b'ape'), digest(b'wad'))}),
              patch.object(menu.rc, 'decode_may_bank', return_value=(dictionary(), b'')) as decode,
              patch.object(menu.rc, 'resources', return_value={'ENGLISH\\frontend.txt': language()}),
              patch.object(menu, '_COMMON', {'title': 'Test'}),
              patch.dict(menu._LABELS, {True: {}})):
            image = Path(folder)/'sample.iso'
            data = (b'elf'+header).ljust(2048, b'\0') + b'ape'.ljust(2048, b'\0') + b'wad'
            image.write_bytes(data)
            self.assertEqual(menu.read_frontend(image, may=True)[1]['select_map'], 'Map')
            with self.assertRaises(ValueError):
                menu.read_frontend(image, may=False)
            for at in (0, 3, 2048, 4096):
                damaged = bytearray(data)
                damaged[at] ^= 1
                image.write_bytes(damaged)
                with self.subTest(offset=at), self.assertRaises(ValueError):
                    menu.read_frontend(image, may=True)
            decode.assert_called_once_with(b'ape')

    def test_atlas_rectangles_and_exclusive_creation(self):
        slots = [('title', 0, 0, 512, 512), ('globe', 512, 0, 512, 512),
                 ('select', 512, 0, 512, 512), ('logo', 0, 512, 512, 256),
                 ('start', 512, 512, 64, 64), ('glow', 576, 512, 64, 64),
                 ('select_text', 512, 576, 256, 32)]
        images = {name: (w, h, bytes([i])*4*w*h) for i, (name, _, _, w, h) in enumerate(slots, 1)}
        with tempfile.TemporaryDirectory() as folder, patch.object(menu, 'read_frontend', return_value=(images, {})):
            target = Path(folder)/'menu.atlas'
            for may in (True, False):
                digest = menu.write_menu(None, may, target)
                raw = target.read_bytes()
                self.assertEqual(len(raw), 1024*1024*4)
                self.assertEqual(hashlib.sha256(raw).hexdigest(), digest)
                for i, (key, x, y, w, h) in enumerate(slots, 1):
                    if key == ('select' if may else 'globe'):
                        continue
                    expected = bytes([0 if may and key == 'select_text' else i])*4
                    for at in (y*1024+x, (y+h-1)*1024+x+w-1):
                        self.assertEqual(raw[4*at:4*at+4], expected)
                with self.assertRaises(FileExistsError):
                    menu.write_menu(None, not may, target)
                self.assertEqual(target.read_bytes(), raw)
                target.unlink()
            images['title'] = (512, 512, b'')
            with self.assertRaises(ValueError):
                menu.write_menu(None, True, target)
            self.assertFalse(target.exists())


if __name__ == '__main__':
    unittest.main()
