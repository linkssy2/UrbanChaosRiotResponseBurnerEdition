"""Synthetic prototype disc, geometry and spawn tests."""
from pathlib import Path
import hashlib
import struct
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT/'scripts'), str(ROOT/'launcher/burner-xbe')]
import roll_call_october as rc


def bank():
    header = bytearray(0x198)
    struct.pack_into('<4sIII', header, 0, b'BIGB', 0x188, 0x6b, 1)
    struct.pack_into('<4I', header, 0x88, 3, 2, 4, 3)
    return bytes(header) + b'\x02abc\x01de'


def collision(may=False, index=2, x=1):
    # One empty part, one indexed square made of two triangles.
    payload = struct.pack('<II', 1, 2) + bytes(16)
    payload += struct.pack('<II12fI', 1, 4, 0, 0, 0, x, 0, 0, 0, 1, 0, x, 1, 0, 6)
    payload += struct.pack('<6I' if may else '<6H', 0, 1, index, 1, 3, 2)
    payload += struct.pack('<IIIHH', 1, 100, 2, 0, 0) + bytes(12)
    return payload + struct.pack('<II', 1, 0xf00d5a33)


def start(kind, may=False, x=1):
    label = kind.encode('ascii') + b'\0'
    asset = b'asset\0' if may else b''
    marker = b'[--]' + struct.pack('<II', 9 if may else 11, len(label)) + label
    return (marker + struct.pack('<I', len(asset)) + asset +
            struct.pack('<II16f', 0, 1, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, x, 2, 3, 1))


class PrototypeTests(unittest.TestCase):
    def test_iso_member_pins(self):
        def digest(data):
            return hashlib.sha256(data).hexdigest()

        header = struct.pack('<I', 2)
        ape, wad = bank(), bytes(4) + b'WAD>'
        for i, (ext, data) in enumerate(((b'ape', ape), (b'wad', wad))):
            header += struct.pack('<64sII', b'2-01.geo.'+ext, len(data), i*2048)
        files = {'slps_000.00': (0, 3), 'game.dir': (3, len(header)), 'game.wad': (2048, 4096)}
        with (tempfile.TemporaryDirectory() as folder,
              patch.object(rc.Ps2Disc, '_iso_files', return_value=(files, b'boot')),
              patch.object(rc, 'OCTOBER_ELF', digest(b'elf')),
              patch.object(rc, 'OCTOBER_DIR', digest(header)),
              patch.object(rc, 'BOOT', digest(b'boot')),
              patch.dict(rc.PAIRS, {'2-01.geo': digest(ape + wad)})):
            image = Path(folder)/'test.iso'
            raw = (b'elf' + header).ljust(2048, b'\0') + ape.ljust(2048, b'\0') + wad.ljust(2048, b'\0')
            image.write_bytes(raw)
            self.assertEqual(rc.read_level(image, '2-01'), (b'abc', b'de', {}))
            with self.assertRaises(ValueError):
                rc.read_level(image, '2-01', may=True)
            for at in (0, 3, 2048, 4096):
                damaged = bytearray(raw)
                damaged[at] ^= 1
                image.write_bytes(damaged)
                with self.subTest(at=at), self.assertRaises(ValueError):
                    rc.read_resources(image, '2-01', 'geo')

    def test_reject_bad_bank_and_unknown_maps(self):
        for bad in (bank()[:-1], bytes(0x198), bank().replace(b'BIGB', b'BAD!')):
            with self.assertRaises(ValueError):
                rc.decode_bank(bad)
        for level, kind in (('5-01', 'geo'), ('../2-01', 'geo'), ('2-01', 'amf')):
            with self.assertRaises(ValueError):
                rc.read_level('unopened.iso', level, kind)

    def test_coordinate_conversion_and_winding(self):
        for may in (True, False):
            first, second = rc.collision_triangles(collision(may), may=may)
            self.assertEqual(first, ((0, 0, 0), (0, 0, 100), (100, 0, 0)))
            self.assertEqual(second, ((100, 0, 0), (0, 0, 100), (100, 0, 100)))
            with self.assertRaises(ValueError):
                rc.collision_triangles(collision(may), may=not may)

    def test_reject_invalid_mesh(self):
        raw = collision()
        for bad in (collision(index=4), collision(x=float('inf')), bytes(4), raw[:-1], raw[:-16] + bytes(16)):
            with self.assertRaises(ValueError):
                rc.collision_triangles(bad)
        for i in range(len(raw)):
            with self.subTest(size=i), self.assertRaises(ValueError):
                rc.collision_triangles(raw[:i])

    def test_impact_materials_follow_the_face_order(self):
        for may in (True, False):
            raw = collision(may)
            def mesh(index, material):
                return raw[:-36] + struct.pack('<4I2H', 2, (5 << 12) | 100, material, 2, index, 0) + raw[-20:]
            surfaces = bytearray()
            rc.collision_triangles(mesh(1, 2 << 12), may=may, surfaces=surfaces)
            self.assertEqual(surfaces, bytes([2, 5]))
            for invalid in (mesh(2, 2 << 12), mesh(1, 256 << 12)):
                with self.assertRaisesRegex(ValueError, 'triangle material'):
                    rc.collision_triangles(invalid, may=may)

    def test_authored_starts(self):
        for may in (True, False):
            header = struct.pack('<III', 16, 1, 8 if may else 11)
            for kind in ('Mainplayer', 'PlayerSpawnPoint', 'RestartPoint'):
                row = start(kind, may)
                self.assertEqual(rc.spawn_matrices(header + row)[0][12:15], (1, 2, 3))
            rows = start('Mainplayer', may, 8) + start('RestartPoint', may, 5) + start('RestartPoint', may, 4)
            self.assertEqual([m[12] for m in rc.spawn_matrices(header + rows)], [5, 4])
            for bad in (b'', rows[:-1], start('Mainplayer', may, float('nan'))):
                with self.assertRaises(ValueError):
                    rc.spawn_matrices(header + bad)


if __name__ == '__main__':
    unittest.main()
