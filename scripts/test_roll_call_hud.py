"""Synthetic tests for the shared Roll Call menu and gameplay HUD atlas."""
from pathlib import Path
import hashlib
import struct
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT/'scripts'), str(ROOT/'launcher/burner-xbe')]
import roll_call_hud as hud
from test_roll_call_textures import fixture
from test_roll_call_dlc import geometry, strip


def dictionary(labels):
    bank = fixture(0, b'\x07\x21\x02\x80'*64)
    bank += struct.pack('<4I16s', 0x1010, len(labels), 0x1020, 0, b'textures')
    bank += bytes(8*len(labels))
    for i, label in enumerate(labels):
        struct.pack_into('<II', bank, 0x1020+8*i, len(bank), 0x450)
        bank += b'Hud\\\\HUD_' + label.encode('ascii') + b'.shader\0'
    return bank


class HudTests(unittest.TestCase):
    def test_visor_projection_alpha_and_strip_restart(self):
        chunk = geometry(strip())[0x100:]
        # Upper-right quarter, black fade between x=4 and x=8 in camera space.
        for i, (x, z) in enumerate(((4, 0), (8, 0), (4, 5), (8, 5))):
            struct.pack_into('<3f', chunk, 40+12*i, x, 20, z)
            struct.pack_into('<hhH', chunk, 92+6*i, 4096*(i%2), 2048, 0)
        mask = bytearray(128*128*4)
        hud._mask_strip(mask, chunk, bytes(range(256)))
        self.assertFalse(any(mask[:63*128*4]))
        row = mask[-509::4]
        self.assertEqual((row[0], row[37], row[77], row[127]), (0, 0, 0, 0))
        self.assertLess(0, row[40])
        self.assertLess(row[40], row[75])
        struct.pack_into('<H', chunk, 92+6*3+4, 0x8000)
        restarted = bytearray(len(mask))
        hud._mask_strip(restarted, chunk, bytes(range(256)))
        self.assertGreater(mask[(70*128+75)*4+3], 0)
        self.assertEqual(restarted[(70*128+75)*4+3], 0)
        for offset, value in ((40, float('nan')), (44, 0.), (48, float('inf'))):
            bad = chunk.copy()
            struct.pack_into('<f', bad, offset, value)
            with self.subTest(offset=offset), self.assertRaisesRegex(ValueError, 'visor vertex'):
                hud._mask_strip(mask, bad, bytes(range(256)))

    def test_dictionary_paths_and_validation(self):
        bank = dictionary(['Test'])
        self.assertEqual(hud._textures(bank), {r'hud\hud_test.shader': 0x450})
        for bad in (bank[:0x1027], bank[:-1], bank+b'textures'+bytes(8), dictionary(['Test', 'test'])):
            with self.assertRaises(ValueError):
                hud._textures(bad)
        for offset in (0x1000, 0x1004, 0x1008, 0x1020):
            bad = bytearray(bank)
            struct.pack_into('<I', bad, offset, 0xffffffff)
            with self.subTest(offset=offset), self.assertRaises(ValueError):
                hud._textures(bad)

    def test_disjoint_sprites_and_preserved_menu_both_editions(self):
        for may in (True, False):
            layout = hud._COMMON | (hud._MAY if may else hud._OCTOBER)
            menu = bytearray(1024*1024*4)
            # Nonempty art in roll_call_frontend.write_menu must survive in full.
            for x, y, w, h in [(0,0,1024,512),(0,512,512,256),(512,512,128,64),
                               (512,576,256,0 if may else 32)]:
                for row in range(y,y+h):
                    pos = 4*(row*1024+x)
                    menu[pos:pos+4*w] = b'\xa7'*(4*w)
            bank = dictionary(layout)
            images = []
            for i, (x, y, w, h) in enumerate(layout.values(), 1):
                self.assertTrue(0 <= x < x+w <= 1024 and 512 <= y < y+h <= 1024)
                images.append((w, h, bytes([i])*4*w*h))
            with (self.subTest(may=may), tempfile.TemporaryDirectory() as folder,
                  patch.object(hud, 'read_level', return_value=[bank]) as read,
                  patch.object(hud, '_thermal_mask', return_value=b'\x9a'*(128*128*4)) as visor,
                  patch.object(hud, '_decode', side_effect=images)):
                path = Path(folder)/'menu.rcui'
                path.write_bytes(menu)
                digest = hud.write_hud('disc', may, path)
                read.assert_called_once_with('disc', '2-01', 'ent', may=may)
                result = path.read_bytes()
                self.assertEqual(len(result), 1024*1024*4)
                self.assertEqual(hashlib.sha256(result).hexdigest(), digest)
                self.assertEqual(result[-16:], b'RCHUD002RCHUD001')
                for i, (x, y, w, h) in enumerate(layout.values(), 1):
                    for row in range(y, y+h):
                        offset = 4*(row*1024+x)
                        self.assertFalse(any(menu[offset:offset+4*w]))
                        menu[offset:offset+4*w] = bytes([i])*4*w
                if may:
                    visor.assert_not_called()
                else:
                    visor.assert_called_once_with(bank)
                    for row in range(512, 640):
                        offset = 4*(row*1024+896)
                        self.assertFalse(any(menu[offset:offset+512]))
                        menu[offset:offset+512] = b'\x9a'*512
                self.assertEqual(result[:-16], menu[:-16])
                with self.assertRaisesRegex(ValueError, 'occupied'):
                    hud.write_hud('disc', may, path)
                self.assertEqual(path.read_bytes(), result)

    def test_reject_occupied_menu_row_before_writing_any_sprites(self):
        for may in (True, False):
            layout = hud._COMMON | (hud._MAY if may else hud._OCTOBER)
            menu = bytearray(1024*1024*4)
            menu[4*(647*1024+800)] = 1  # Within the shared fireman portrait.
            with (self.subTest(may=may), tempfile.TemporaryDirectory() as folder,
                  patch.object(hud, 'read_level', return_value=[dictionary(layout)]),
                  patch.object(hud, '_decode', side_effect=[(w,h,bytes(4*w*h)) for _,_,w,h in layout.values()])):
                path = Path(folder)/'menu.rcui'
                path.write_bytes(menu)
                with self.assertRaisesRegex(ValueError, 'Occupied'):
                    hud.write_hud('disc', may, path)
                self.assertEqual(path.read_bytes(), menu)

    def test_reject_missing_or_wrong_texture_without_writing(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder)/'menu.rcui'
            original = bytes(1024*1024*4)
            path.write_bytes(original)
            for name, reason in [('Other', 'Missing'), ('Health_Bkg', 'size')]:
                with (patch.object(hud, 'read_level', return_value=[dictionary([name])]),
                      self.assertRaisesRegex(ValueError, reason)):
                    hud.write_hud('disc', True, path)
                self.assertEqual(path.read_bytes(), original)


if __name__ == '__main__':
    unittest.main()
