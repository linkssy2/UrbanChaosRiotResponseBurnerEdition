"""Synthetic SKTP, AMF and skin fixtures. The tests need no game files."""
from pathlib import Path
from struct import pack, pack_into, unpack_from
from unittest.mock import patch
import hashlib
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT/'scripts'), str(ROOT/'launcher/burner-xbe')]
import roll_call_weapons as gear
from roll_call_dlc import VERTEX
from test_roll_call_dlc import strip
from test_roll_call_textures import fixture


IDENTITY = tuple(float(i % 5 == 0) for i in range(16))
MODEL, BONES = 0x1200, 0x1400


def animation(flags=9):
    # Track 2 is a later parent of track ~(-2) = 1. Rotate 180 degrees
    # about Z and add a normalized translation to its rest offset.
    keys = pack('<8h6f', 0, 0, 32767, 0, 0, 0, 0, -1024, .5, 0, 0, 0, 0, 0)
    header = pack('<4sI3fIHIIiI', b'KFNM', 0, 1, .1, .1, 0, flags, 2, 1, -1, len(keys))
    return b'SKTP' + header + pack('<2i', 2, -2) + (b'\0' if flags & 8 else b'') + keys + bytes(4)


def clip(start, end, rate=2.5):
    keys = pack('<8h12f', 0, 0, 32767, 0, 0, 0, 0, -1024,
                .5+start, -2*start, 3*start, 0, 0, 0, .625, -.25, .375,
                .5+end, -2*end, 3*end)
    header = pack('<4sI3fIHIIiI', b'KFNM', 0, rate, .1, .1, 0, 9, 2, 3, -1, len(keys))
    return header + pack('<2i3B', 2, -2, 0, 3, 3) + keys + pack('<3f', 0, .25, 1)


def reload_animation(distance=.75, shotgun=False):
    idle = animation()[4:]
    lower, raise_gun = clip(0, distance), clip(distance, 0)
    return (b'SKTP' + idle*2 + lower + (idle if shotgun else raise_gun) +
            clip(0, 0, 4) + (idle*2+raise_gun if shotgun else b''))


def model():
    bank = fixture(0, bytes([20, 30, 40, 3])*64) + bytearray(0x1000)
    name = rb'Assets_PlayerWeaponsAndEquipment\\EQP_HandGun\\EQP_HandGun_Skin.AMF'
    bank[0x1000:0x1000+len(name)] = name
    pack_into('<II', bank, 0x1100, 0x1000, MODEL)
    bank[0x1120:0x1125] = b'a.skt'
    pack_into('<4I', bank, MODEL+0x50, 0x1294, 0x12ac, 0x12ac, 0x12ac)
    pack_into('<III', bank, MODEL+0x6c, 0x1120, 0, 0x1140)
    pack_into('<II4I', bank, 0x1140, 0, BONES, 0, 0x1180, 0, 0)
    pack_into('<3f', bank, 0x1180, 1, 1, 4)
    pack_into('<I', bank, MODEL+0x80, 3)
    pack_into('<I', bank, MODEL+0x90, 1)
    for i, parent in enumerate((0, 2, 0)):
        pack_into('<32fH', bank, BONES+i*160, *IDENTITY, *IDENTITY, parent)
    pack_into('<3f', bank, BONES+160+48, 1, 0, 0)
    pack_into('<3f', bank, BONES+320+48, 4, 0, -60)
    packet = strip()
    body = packet[8:] + bytes(-(len(packet)-8) % 16)
    dma = pack('<II', 0x10000000 | (len(body)//16), 0) + packet[:8] + body + pack('<I12x', 0x60000000)
    bank[0x1800:0x1800+len(dma)] = dma
    pack_into('<IIIIHHI', bank, 0x1294, 0x800, 0x1800, 0, 0, 24, 1, 0x7f7fffff)
    pack_into('<I', bank, 0x800+28, 3)
    return bank


class EquipmentTests(unittest.TestCase):
    def test_signed_tracks_masks_parent_order_and_scaled_pose(self):
        bank = model()
        for flags in (0, 9):
            skt = animation(flags)
            self.assertEqual(set(gear.clip_tracks(skt, 0)), {1, 2})
            world = gear.pose(bank, MODEL, skt, 0)
            self.assertEqual(world[2][12:15], (6, 0, -60))
            self.assertEqual(world[1][12:15], (5, 0, -60))

    def test_decoded_tracks_apply_later_keys_without_mutating_rest_pose(self):
        bank = model()
        tracks = gear.clip_tracks(animation(), 0)
        tracks[2] = tracks[2][0], (1, .25, 0)
        self.assertEqual(gear.pose_tracks(bank, MODEL, tracks)[1][12:15], (7, 1, -60))
        self.assertEqual(gear.pose_tracks(bank, MODEL, {})[1][12:15], (5, 0, -60))
        for invalid in (-1, 3):
            with self.assertRaises(ValueError):
                gear.pose_tracks(bank, MODEL, {invalid: tracks[2]})

    def test_invalid_clip_and_hierarchy(self):
        skt = animation()
        for raw in (skt[:-1], b'SKTP', skt[:54]+b'\x01'+skt[55:],
                    skt[:55]+bytes(8)+skt[63:], skt[:50]+pack('<i', 2)+skt[54:]):
            with self.assertRaises(ValueError):
                gear.clip_tracks(raw, 0)
        for offset, value in ((BONES+320+128, 1), (BONES+160+128, 4), (0x1188, 0x7fc00000)):
            bank = model()
            pack_into('<I', bank, offset, value)
            with self.assertRaises(ValueError):
                gear.pose(bank, MODEL, skt, 0)

    def test_prefetched_palette_wrap_and_weight_normalization(self):
        bank = model()
        pack_into('<I', bank, MODEL+0x70, 0x1a00)
        pack_into('<2I', bank, 0x1a00, 1, 0x1a10)
        pack_into('<4I', bank, 0x1a10, 2, 0x1a20, 0x1b00, 2)
        pack_into('<2H', bank, 0x1a20, 0, 1)
        pack_into('<3fI6x5H', bank, 0x1b00, 1, 2, 3, 4, 4, 4096, 0, 0, 0)
        pack_into('<3fI6x5H', bank, 0x1b20, 4, 5, 6, 0, 4, 1365, 1365, 1365, 0)
        bones = (IDENTITY, (*IDENTITY[:12], 9, 0, 0, 1))
        a, b = gear._weights(bank, MODEL, bones)
        self.assertEqual(a, (pack('<3f', 1, 2, 3), IDENTITY))
        self.assertEqual(b[1][12], 6)
        for offset, value in ((0x1b0c, 8), (0x1b18, 0), (0x1a22, 2)):
            bad = bytearray(bank)
            pack_into('<H', bad, offset, value)
            with self.assertRaises(ValueError):
                list(gear._weights(bad, MODEL, bones))

    @patch.object(gear, '_flare_bone', lambda may, name: 1)
    def test_camera_mesh_signed_uv_winding_and_exclusive_output(self):
        bank = model()
        with tempfile.TemporaryDirectory() as folder, patch.object(
                gear, 'read_level', return_value=(bank, b'', {'a.skt': reload_animation()})):
            target = Path(folder)/'pistol.rcgun'
            digest = gear.write_weapon(None, True, target)
            data = target.read_bytes()
            self.assertEqual(hashlib.sha256(data).hexdigest(), digest)
            self.assertEqual(gear.HEADER.unpack_from(data), (b'ROLLGUN1', 4, 6, 2048, 8))
            self.assertEqual(VERTEX.unpack_from(data, 24)[:5], (-5, -160, 60, -.5, 2))
            self.assertEqual(unpack_from('<6I', data, 24+4*32), (0, 1, 2, 2, 1, 3))
            self.assertEqual(data[24+4*32+24:24+4*32+28], bytes([20, 30, 40, 255]))
            poses = data[24+4*32+24+2048*8*4:]
            self.assertEqual(unpack_from('<8sI', poses), (b'RCGUNAN1', 3))
            offset = 12
            for duration, steps in ((.25, (0, 1, 0)), (.4, (0, 1, 6)), (.4, (6, 1, 0))):
                n, start, middle, end = unpack_from('<I3f', poses, offset)
                self.assertEqual((n, start), (3, 0))
                self.assertAlmostEqual(middle, duration/4)
                self.assertAlmostEqual(end, duration)
                offset += 16
                if duration == .25:
                    self.assertEqual(unpack_from('<9f', poses, offset),
                                     (-5, -160, 60, -5.5, -161, 58.5, -5, -160, 60))
                    offset += 36
                for step in steps:
                    self.assertEqual(unpack_from('<4h', poses, offset),
                                     (-80-8*step, -2560-16*step, 960-24*step, 0))
                    offset += 4*8
            self.assertEqual(len(poses), offset)
            with self.assertRaises(FileExistsError):
                gear.write_weapon(None, True, target)
            self.assertEqual(target.read_bytes(), data)

    def test_shotgun_pump_clip_and_invalid_reload_data(self):
        bank = model()
        skt = reload_animation(shotgun=True)
        args = bank, [MODEL], skt, True, 'ShotGun', 0, (0, 0, 0), 4, None
        with self.assertRaisesRegex(ValueError, 'muzzle socket'):
            gear._firearm(*args)
        with patch.object(gear, '_flare_bone', return_value=1), tempfile.TemporaryDirectory() as folder:
            self.assertEqual(len(gear._firearm(*args)), 12+36+3*(16+3*4*8))
            target = Path(folder)/'pistol.rcgun'
            for bad in (animation(), reload_animation(100), reload_animation()[:-1]):
                with self.assertRaises(ValueError):
                    gear._write(bank, {'a.skt': bad}, True, target, gear._MAY['pistol'])
                self.assertFalse(target.exists())

    @patch.object(gear, '_flare_bone', lambda may, name: 1)
    def test_october_gun_and_sleeves_share_frames_and_cancel(self):
        idle = animation()[4:]
        for name, base, fire, load in (('HandGun', 4, 0, 1), ('ShotGun', 9, 5, 6),
                                       ('AssaultRifle', 14, 10, 11), ('MachinePistol', 19, 15, 16),
                                       ('Taser', 31, 24, 26)):
            clips = [idle]*base
            clips[fire], clips[load] = clip(0, 0), clip(0, .5)
            args = model(), [MODEL, MODEL], b'SKTP'+b''.join(clips), False, name, base, (0, 0, 0), 8
            data = gear._firearm(*args, None)
            self.assertEqual(unpack_from('<8sI', data), (b'RCGUNAN1', 2))
            self.assertEqual(len(data), 12+36+2*(16+3*8*8))
            self.assertEqual(data[64:96], data[96:128])
            with patch.object(gear, 'check_cancel', side_effect=RuntimeError('cancelled')):
                with self.assertRaisesRegex(RuntimeError, 'cancelled'):
                    gear._firearm(*args, 'cancel')

    def test_taser_displays(self):
        lcd = bytes((x+y*32)%251 for y in range(32) for x in range(32) for _ in range(4))
        w, h, cells = gear._lcd_numbers(lcd)
        self.assertEqual((w, h, len(cells)), (32, 192, 6*len(lcd)))
        rows = [cells[i*4096:(i+1)*4096] for i in range(6)]
        self.assertEqual(rows[-1], lcd)
        self.assertEqual(len(set(map(bytes, rows))), 6)
        for row in rows:
            for y in range(32):
                self.assertEqual(row[128*y:128*y+60], lcd[128*y:128*y+60])
        bank = bytearray(1024)
        pack_into('<4I26s', bank, 32, 0, 96, 48, 0, b'EQP_Taser2_LCD_Charge.ifl')
        pack_into('<IfII20I', bank, 96, 20, 20., 0, 112, *(256+32*i for i in range(20)))
        images = [(64, 16, bytes(4096)), (32, 32, lcd)]
        with patch.object(gear, '_decode', side_effect=lambda bank, ref: (64, 16, bytes([(ref-256)//32])*4096)):
            gear._taser_displays(bank, {256: 0}, images)
            self.assertEqual(images[0][:2], (64, 320))
            self.assertEqual(images[0][2][::4096], bytes(range(20)))
            self.assertEqual(images[1][2], cells)
        for invalid in (bank[:80], bank[:110], bank[:191], bytes(200)):
            with self.assertRaises(ValueError):
                gear._taser_displays(invalid, {}, [])

    def test_rejects_bad_draws_before_creating_target(self):
        with tempfile.TemporaryDirectory() as folder:
            target = Path(folder)/'pistol.rcgun'
            for offset, value in ((0x1298, 0x10000), (0x12a6, 20), (0x12a8, 0),
                                  (0x1800, 0x1000ffff), (0x1828, 0x7fc00000)):
                bank = model()
                pack_into('<I', bank, offset, value)
                with patch.object(gear, 'read_level', return_value=(bank, b'', {'a.skt': reload_animation()})):
                    with self.assertRaises(ValueError):
                        gear.write_weapon(None, True, target)
                self.assertFalse(target.exists())

    def test_shield_only_omits_the_translucent_pane(self):
        bank = model()
        # Use two identical draws with an opaque frame and blend mode 2 pane.
        pack_into('<4I', bank, MODEL+0x50, 0x1294, 0x12ac, 0x12ac, 0x12c4)
        pack_into('<I', bank, MODEL+0x90, 2)
        bank[0x12ac:0x12c4] = bank[0x1294:0x12ac]
        pack_into('<I', bank, 0x12ac, 0x1c00)
        bank[0x1c00:0x1c30] = bank[0x800:0x830]
        pack_into('<I', bank, 0x1c00+28, 2)
        args = bank, MODEL, gear.pose(bank, MODEL, animation(), 0)
        self.assertEqual(len(list(gear._vertices(*args))), 8)
        self.assertEqual(len(list(gear._vertices(*args, shield=True))), 4)

    def test_batch_ids_single_bank_and_cancellation(self):
        may = {'pistol', 'shield', '3', '4'}
        october = may | {'2', '5', '7', '8', '10', '11', '12', '13'}
        for early, names in ((True, may), (False, october)):
            expected = {name+'.rcgun' for name in names}
            self.assertEqual(gear.weapon_files(early), expected)
            with patch.object(gear, 'read_level', return_value=(b'', b'', {})) as read, \
                    patch.object(gear, '_write', return_value='digest'):
                result = gear.write_weapons(None, early, Path('.'))
                self.assertEqual(result, dict.fromkeys(expected, 'digest'))
                read.assert_called_once_with(None, '2-01', 'ent', may=early)
        with patch.object(gear, 'read_level', return_value=(b'', b'', {})), \
                patch.object(gear, '_write') as export, \
                patch.object(gear, 'check_cancel', side_effect=[None, None, RuntimeError('cancelled')]):
            with self.assertRaisesRegex(RuntimeError, 'cancelled'):
                gear.write_weapons(None, False, Path('.'), 'cancel')
            self.assertEqual(export.call_count, 1)


if __name__ == '__main__':
    unittest.main()
