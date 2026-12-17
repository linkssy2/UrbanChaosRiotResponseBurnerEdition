"""Data-only conversion and install tests using synthetic banks and disc identities."""
from contextlib import ExitStack
from pathlib import Path
import hashlib
import json
import os
import struct
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT/'scripts'), str(ROOT/'launcher/burner-xbe')]
import roll_call_dlc as dlc
from roll_call_textures import attenuation_texture, projected_lights
from test_roll_call_october import collision
from test_roll_call_entities import level as mission, entity


def strip(plain=False):
    payload = dlc.VIF + struct.pack('<QQII', 4 | (4 << 47), 0x512, 0x01000103, 0x68048001)
    payload += struct.pack('<12f', 0, 0, 0, 1, 0, 0, 0, 1, 0, 1, 1, 0)
    if plain:
        payload += struct.pack('<I4HI4B', 0x61048002, 0, 0, 0x8000, 0, 0x62048003, 1, 2, 3, 4)
    else:
        payload += struct.pack('<I', 0x69048002) + struct.pack('<hhH', -2048, 8192, 0)*4
        payload += struct.pack('<I', 0x6a048003) + bytes([20, 30, 40])*4
    return payload + struct.pack('<I16xI', 0x6c01800d, 0x17000000)


def geometry(packets=None):
    # One chain sharing one untextured draw material.
    data = bytearray(0x100)
    struct.pack_into('<I', data, 0x40, 0x80332211)
    struct.pack_into('<II12xI', data, 0x80, 0x40, 0x100, 0x7f7fffff)
    if packets is None:
        packets = strip() + strip(plain=True)
    body = packets[8:] + bytes(-(len(packets)-8) % 16)
    return data + struct.pack('<II', 0x10000000 | len(body)//16, 0) + packets[:8] + body + struct.pack('<I12x', 0x60000000)


class ConversionTests(unittest.TestCase):
    def test_projected_light_respects_coverage_and_excludes_fittings(self):
        packet = strip()
        packet = packet[:-40] + struct.pack('<I4B', 0x62048003, 120, 0, 60, 40) + packet[-24:]
        for may in (False, True):
            bank = geometry(packet)
            bank[0x100+23] |= 1
            bank[0x40:0x43] = bytes((255, 128, 0))
            header = len(bank) + (32 if may else 0)
            light = header + 48
            bank.extend(bytes(light+96-len(bank)))
            struct.pack_into('<II', bank, header+40, 1, light)
            struct.pack_into('<3f4xfI32s', bank, light+16, 1., .5, 0., .5, 0, b'Omni01')
            lights = projected_lights(bank, may)
            self.assertEqual(lights, {0x100: (.5, .25, 0.)})
            vertices, indices = dlc.mesh(bank, {0x100: (0, 0, 64, 64)}, lights)
            self.assertEqual(dlc.VERTEX.unpack_from(vertices)[3:9], (-.5, 2, 60, 30, 0, 131))
            self.assertEqual(dlc.VERTEX.unpack_from(vertices, 32)[5:9], (0, 0, 0, 131))
            self.assertEqual(len(indices), 24)
            bank[light+40:light+48] = b'LF01.lit'
            self.assertEqual(projected_lights(bank, may), {})
            for bad in (bank[:header], bank[:-1]):
                with self.assertRaises(ValueError):
                    projected_lights(bad, may)
            bank[0x48] = 1
            with self.assertRaises(ValueError):
                projected_lights(bank, may)

    def test_projected_light_falloff_and_october_border(self):
        for may in (False, True):
            w, h, pixels = attenuation_texture(may)
            self.assertEqual((w, h, len(pixels)), (64, 64, 64*64*4))
            row = pixels[32*256:33*256:4]
            self.assertEqual((row[0], row[16], row[32], row[63]), (0, 127, 255, 7 if may else 0))

    def test_signed_strip_uses_material_tint_and_draw_later_blend(self):
        bank = geometry()
        struct.pack_into('<I', bank, 0x40+16, 0x90)
        bank[0x100+22] |= 0x20  # GS PRIM.ABE on the first strip
        # May's door light and scorch mark use the same signed input as glass.
        for mode, alpha, signed, plain in [(0,128,128,128), (0,63,63,63),
                                           (1,128,129,129), (2,128,130,255)]:
            with self.subTest(mode=mode, alpha=alpha):
                bank[0x43] = alpha
                struct.pack_into('<I', bank, 0x40+28, mode)
                vertices, _ = dlc.mesh(bank, {0x100: (0, 0, 1, 1)})
                self.assertEqual(dlc.VERTEX.unpack_from(vertices)[5:9], (9, 17, 26, signed))
                self.assertEqual(dlc.VERTEX.unpack_from(vertices, 4*32)[5:9], (1, 1, 1, plain))

    def test_light_and_shadow_material_tags(self):
        bank = geometry()
        struct.pack_into('<I', bank, 0x40+16, 0x90)
        for mode, alpha, tag in [(0,63,63),(0,128,128),(1,128,129),(2,128,255),(3,128,255)]:
            bank[0x43] = alpha
            struct.pack_into('<I', bank, 0x40+28, mode)
            vertices, _ = dlc.mesh(bank, {0x100: (0, 0, 1, 1)})
            self.assertEqual(vertices[23::32], bytes([tag])*8)
        struct.pack_into('<I', bank, 0x40+28, 1)
        bank[0x43] = 64
        with self.assertRaisesRegex(ValueError, 'opacity'):
            dlc.mesh(bank, {0x100: (0, 0, 1, 1)})

    def test_signed_uv_adc_mono_and_strip_winding(self):
        rect = (7, 8, 16, 32)
        vertices, indices = dlc.mesh(geometry(), {0x100: rect})
        self.assertEqual(len(vertices), 8 * 32)
        self.assertEqual(dlc.VERTEX.unpack_from(vertices)[3:], (-.5, 2, 20, 30, 40, 255, *rect))
        self.assertEqual(dlc.VERTEX.unpack_from(vertices, 4*32)[3:], (0, 0, 1, 1, 1, 255, *rect))
        self.assertEqual(struct.unpack('<9I', indices), (0, 1, 2, 2, 1, 3, 6, 5, 7))

    def test_geometry_bounds(self):
        bank = geometry()
        for data in (b'', dlc.VIF, bank[:-1], bank[1:]):
            with self.assertRaises(ValueError):
                list(dlc.packets(data))
        for at, value in ((0x100, 0x1000ffff), (0x110, 2), (0x128, 0x7fc00000),
                          (0x158, 0xffffffff), (0x174, 1), (len(bank)-16, 0)):
            with self.subTest(offset=at), self.assertRaises(ValueError):
                bad = bytearray(bank)
                struct.pack_into('<I', bad, at, value)
                dlc.mesh(bad, {0x100: (0, 0, 1, 1)})

    def test_atlas_row_wrap_and_limits(self):
        row = (1024, 2, b'ABCD'*2048)
        w, h, rects, pixels = dlc.atlas([(1, 1, b'WXYZ'), row, row])
        self.assertEqual((w, h, rects[0]), (2048, 3, (0, 2, 1, 1)))
        self.assertEqual(pixels[:4], b'ABCD')
        self.assertEqual(pixels[8*w:8*w+4], b'WXYZ')
        for bad in ([], [(0, 1, b'')], [(2, 1, bytes(4))], [(1024, 1024, bytes(4194304))]*17):
            with self.assertRaises(ValueError):
                dlc.atlas(bad)


class InstallTests(unittest.TestCase):
    def setUp(self):
        stack = ExitStack()
        self.addCleanup(stack.close)
        self.root = Path(stack.enter_context(tempfile.TemporaryDirectory()))
        self.data = self.root/'GameData'
        self.folder = self.data/'xbe-runtime/roll-call'
        self.dest = self.folder/'may'
        self.backup = self.folder/'.previous-may'
        self.cancel = self.root/'cancel'
        self.iso = self.root/'sample.iso'
        self.iso.write_bytes(b'synthetic')
        signature = (9, hashlib.sha256(b'synthetic').hexdigest())
        stack.enter_context(patch.dict(dlc.DISCS, dict(may=signature, october=signature)))
        def asset(path, payload):
            path.write_bytes(payload)
            return hashlib.sha256(payload).hexdigest()
        stack.enter_context(patch.object(dlc, 'write_menu', side_effect=lambda iso, may, out: asset(out, b'menu')))
        stack.enter_context(patch.object(dlc, 'write_hud', side_effect=lambda iso, may, out: dlc._digest(out)))
        stack.enter_context(patch.object(dlc, 'may_messages', return_value={}))
        stack.enter_context(patch.object(dlc, 'dialogue_data', return_value=b'dialogue'))
        stack.enter_context(patch('roll_call_music.write_sounds', side_effect=lambda iso, ed, out, cancel: asset(out,b'sound')))
        stack.enter_context(patch.object(dlc, 'extract_music', side_effect=lambda iso, ed, out, cancel:
            None if ed == 'may' else dict(sha256=asset(out, b'music'))))
        def equipment(iso, may, out, cancel):
            from roll_call_weapons import weapon_files
            return {name: asset(out/name, Path(name).stem.encode()) for name in sorted(weapon_files(may))}
        self.weapon = stack.enter_context(patch('roll_call_weapons.write_weapons', side_effect=equipment))
        def read(iso, key, kind='geo', *, may):
            if kind == 'geo':
                return bytes(geometry()), b'', {key+'.geohk': collision(may)}
            self.assertEqual(kind, 'ent')
            revision = 9 if may else 11
            return b'actors', b'', {key+'.ent': mission(revision, [entity(revision, 1, 0)])}
        self.level = stack.enter_context(patch.object(dlc, 'read_level', side_effect=read))

    def install(self, edition='may', progress=lambda *_: None):
        return dlc.install(self.iso, self.data, edition, progress, self.cancel)

    def snapshot(self):
        return {p.relative_to(self.folder): p.read_bytes() if p.is_file() else None
                for p in self.folder.rglob('*')}

    def test_convert_and_repeat_both_editions(self):
        for edition, maps in [('may', ('2-01',)), ('october', dlc.MAPS)]:
            info = self.install(edition)
            self.assertEqual(tuple(info), maps)
            folder = self.folder/edition
            manifest = json.loads((folder/'manifest.json').read_bytes())
            self.assertEqual(manifest['version'], 15)
            self.assertEqual(manifest['maps'], info)
            self.assertTrue({'3.rcgun','4.rcgun'}.issubset(manifest['weapons']))
            self.assertEqual('5.rcgun' in manifest['weapons'], edition == 'october')
            for weapon in ('pistol','shield'):
                path = folder/(weapon+'.rcgun')
                self.assertEqual(path.read_bytes(), weapon.encode())
                self.assertEqual(manifest['weapons'][path.name], hashlib.sha256(path.read_bytes()).hexdigest())
            for key in maps:
                for ext, field, magic in (('.rcactors','actors_sha256',b'RCACT001'), ('.rcevt','events_sha256',b'RCEVENT1'),
                                          ('.rcdeath','deaths_sha256',b'RCDEAD01')):
                    raw = (folder/(key+ext)).read_bytes()
                    self.assertEqual(raw[:8], magic)
                    self.assertEqual(hashlib.sha256(raw).hexdigest(), info[key][field])
                self.assertEqual(info[key]['actors'], 0)
            blob = (folder/(maps[0]+'.rcmap')).read_bytes()
            self.assertEqual(hashlib.sha256(blob).hexdigest(), info[maps[0]]['sha256'])
            self.assertEqual(dlc.HEADER.unpack_from(blob), (b'ROLLMAP2', 8, 9, 2, 1, 2048, 1, 0))
            self.assertEqual(len(blob), 36 + 8*32 + 9*4 + 2*36 + 64 + 2048*4)
            self.assertEqual(blob[-8192:-8188], b'\x11\x22\x33\xff')
        before = self.snapshot()
        self.install()
        self.assertEqual(self.snapshot(), before)
        self.assertEqual(self.iso.read_bytes(), b'synthetic')

    def test_upgrade_old_layouts_both_editions(self):
        for edition in ('may','october'):
            self.install(edition)
            folder = self.folder/edition
            marker = folder/'manifest.json'
            before = self.snapshot()
            for version in range(1, 15):
                prior = json.loads(marker.read_bytes())
                prior['version'] = version
                for key, row in prior['maps'].items():
                    if version < 10:
                        del row['deaths_sha256']
                        (folder/(key+'.rcdeath')).unlink()
                    if version < 6:
                        del row['dialogue_sha256']
                        (folder/(key+'.rcdia')).unlink()
                    if version < 5:
                        for ext in row.pop('mission'):
                            (folder/(key+'.'+ext)).unlink()
                if version < 4:
                    del prior['sounds_sha256']
                    (folder/'sounds.rcpcm').unlink()
                if version == 3:
                    for filename in set(prior['weapons'])-{'pistol.rcgun','shield.rcgun'}:
                        del prior['weapons'][filename]
                        (folder/filename).unlink()
                elif version < 3:
                    for filename in prior.pop('weapons'):
                        (folder/filename).unlink()
                    for key, row in prior['maps'].items():
                        for field in ('actors', 'actors_sha256', 'events_sha256'):
                            del row[field]
                        for ext in ('.rcevt','.rcactors'):
                            (folder/(key+ext)).unlink()
                if version == 1:
                    for filename in prior.pop('frontend'):
                        (folder/filename).unlink()
                marker.write_text(json.dumps(prior))
                self.install(edition)
                self.assertEqual(self.snapshot(), before)

    def test_changed_or_missing_event_actor_and_weapon_data(self):
        self.install()
        for name in ('2-01.rcevt','2-01.rcactors','2-01.rcai','2-01.rccine','2-01.rcscene','2-01.rcdia',
                     '2-01.rcdeath','pistol.rcgun','shield.rcgun','3.rcgun'):
            path = self.dest/name
            original = path.read_bytes()
            path.write_bytes(b'edited')
            before = self.snapshot()
            with self.assertRaisesRegex(ValueError, 'changed'):
                self.install()
            self.assertEqual(self.snapshot(), before)
            path.unlink()
            # Removing the only May death file leaves exactly the v6-v9
            # layout. The current marker must still reject that incomplete set.
            reason='does not match' if name.endswith('.rcdeath') else 'Unexpected files'
            with self.assertRaisesRegex(ValueError, reason):
                self.install()
            path.write_bytes(original)

    def test_failed_weapon_and_actor_conversion_roll_back(self):
        self.install()
        before = self.snapshot()
        with patch.object(dlc, 'convert_actors', side_effect=ValueError('bad actor')), self.assertRaisesRegex(ValueError, 'bad actor'):
            self.install()
        self.weapon.side_effect = ValueError('bad weapon')
        with self.assertRaisesRegex(ValueError, 'bad weapon'):
            self.install()
        self.assertEqual(self.snapshot(), before)

    def test_changed_music_and_failed_menu_conversion(self):
        self.install('october')
        (self.folder/'october/menu.wav').write_bytes(b'modified')
        before = self.snapshot()
        with self.assertRaisesRegex(ValueError, 'menu files'):
            self.install('october')
        with patch.object(dlc, 'write_menu', side_effect=ValueError('bad artwork')), self.assertRaisesRegex(ValueError, 'artwork'):
            self.install()
        self.assertEqual(self.snapshot(), before)

    def test_unknown_revision_size_and_digest(self):
        with self.assertRaises(ValueError):
            self.install('other')
        for data in (b'short', b'corrupted'):
            self.iso.write_bytes(data)
            with self.assertRaises(ValueError):
                self.install()
        self.level.assert_not_called()
        self.assertFalse(self.data.exists())

    def test_cancel_and_conversion_failure_preserve_installation(self):
        self.install()
        before = self.snapshot()
        self.cancel.touch()
        with self.assertRaisesRegex(RuntimeError, 'cancel'):
            self.install()
        self.cancel.unlink()
        with self.assertRaisesRegex(RuntimeError, 'cancel'):
            self.install(progress=lambda _, n: self.cancel.touch() if n > 1 else None)
        self.cancel.unlink()
        convert = dlc.convert
        def cancel_after_conversion(*args):
            info = convert(*args)
            self.cancel.touch()
            return info
        with patch.object(dlc, 'convert', cancel_after_conversion), self.assertRaisesRegex(RuntimeError, 'cancel'):
            self.install()
        self.cancel.unlink()
        self.level.side_effect = ValueError('damaged bank')
        with self.assertRaisesRegex(ValueError, 'damaged bank'):
            self.install()
        self.assertEqual(self.snapshot(), before)

    def test_rollback_and_interrupted_reinstall(self):
        self.install()
        before = self.snapshot()
        rename = Path.rename
        def fail_stage(path, target):
            if path.name.startswith('.may-') and target == self.dest:
                raise OSError('rename failed')
            return rename(path, target)
        with patch.object(Path, 'rename', fail_stage), self.assertRaisesRegex(OSError, 'rename failed'):
            self.install()
        self.assertEqual(self.snapshot(), before)
        self.dest.rename(self.backup)
        self.level.side_effect = ValueError('damaged bank')
        with self.assertRaisesRegex(ValueError, 'damaged bank'):
            self.install()
        self.assertEqual(self.snapshot(), before)

    def test_conflicting_backup_unknown_files_and_linked_destinations(self):
        self.install()
        extra = self.dest/'save.dat'
        extra.write_bytes(b'keep')
        before = self.snapshot()
        with self.assertRaises(ValueError):
            self.install()
        self.assertEqual(self.snapshot(), before)
        extra.unlink()
        os.link(self.dest/'2-01.rcmap', self.root/'preserve')
        before = self.snapshot()
        with self.assertRaises(ValueError):
            self.install()
        self.assertEqual(self.snapshot(), before)

    def test_conflicting_valid_backup_and_modified_content(self):
        self.install()
        self.backup.mkdir()
        for path in self.dest.iterdir():
            (self.backup/path.name).write_bytes(path.read_bytes())
        before = self.snapshot()
        with self.assertRaisesRegex(ValueError, 'backup'):
            self.install()
        self.assertEqual(self.snapshot(), before)
        self.backup.rename(self.root/'recovered')
        (self.dest/'2-01.rcmap').write_bytes(b'my edits')
        before = self.snapshot()
        with self.assertRaises(ValueError):
            self.install()
        self.assertEqual(self.snapshot(), before)

    def test_refuse_unrelated_manifest_even_after_interruption(self):
        self.install()
        prior = json.loads((self.dest/'manifest.json').read_bytes())
        prior['maps']['2-01']['sha256'] = '0'*64
        for manifest in (b'invalid', b'{}', b'{"version":1,"edition":"october","maps":{}}',
                         json.dumps(prior).encode()):
            (self.dest/'manifest.json').write_bytes(manifest)
            for place in (self.dest, self.backup):
                if place == self.backup:
                    self.dest.rename(self.backup)
                before = self.snapshot()
                with self.subTest(manifest=manifest, place=place), self.assertRaises(ValueError):
                    self.install()
                self.assertEqual(self.snapshot(), before)
                if place == self.backup:
                    self.backup.rename(self.dest)


if __name__ == '__main__':
    unittest.main()
