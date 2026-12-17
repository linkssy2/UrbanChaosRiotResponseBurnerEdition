"""Synthetic checkpoint links, independent of either disc or prepared map."""
from pathlib import Path
import struct
import sys
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parent))
from roll_call_events import _actor, checkpoint_boxes, event_data, particle_assets, prop_hp
import roll_call_dialogue as dialogue
from test_roll_call_entities import blob, entity, level, name, scripts, transform, words


BOX = (-5, -10, -10, 15, 10, 10)


def volume(code=words(16, 0, -1), *, kind=37, event=1, delay=0, box=BOX, center=5):
    return (words((3 << 7) | kind) + struct.pack('<4f', center, 0, 0, delay) +
            words(1, 0, 0) + transform(center) + words(1) + scripts(code) +
            blob(words(1, event, 0)) + words(0, 1) + struct.pack('<6f', *box) +
            (words(1, 0) if kind == 17 else b'') + b'[--]')


def points(version=11):
    # Entity 0 is the second checkpoint in gameplay order.
    return [entity(version, 30, 1), entity(version, 0, 0)]


class CheckpointTests(unittest.TestCase):
    def test_operate_time_is_only_for_player_buttons(self):
        for kind, size, offset in [('ButtonProp', 68, 0), ('GenericButton', 60, 44)]:
            data = bytearray(size)
            struct.pack_into('<4i', data, 8, 1, 0, 1, 0)
            struct.pack_into('<I', data, 52, 1)
            row = dict(kind=kind, payload=data, groups=[{}], deferred=False, matrix=())
            struct.pack_into('<f', data, offset, .2)
            self.assertEqual(_actor(row, [])[0][:2], (5, 20))
            for seconds in (float('nan'), -1., 3.):
                struct.pack_into('<f', data, offset, seconds)
                with self.assertRaisesRegex(ValueError, 'operation time'):
                    _actor(row, [])
            if kind == 'ButtonProp':
                struct.pack_into('<I', data, 52, 0)
                self.assertEqual(_actor(row, [])[0][:2], (9, 0))

    def test_particle_trailer_uses_final_atlas_coordinates(self):
        raw = level(11, points(), volume())
        base = event_data(raw)
        values = [0.] * 28
        values[3], values[24] = 1.25, 18.
        data = event_data(raw, [(-2, False, values, 1)], [(0, 0, 1, 1), (4, 8, 32, 16)])
        self.assertTrue(data.startswith(base))
        self.assertTrue(data.endswith(struct.pack('<8sIiI32fI', b'RCVFX001', 1, -2, 0, *values, 4, 8, 32, 16, 0)))
        tagged = event_data(raw, [(-2, False, values, 0)], [(4, 8, 32, 16)], surfaces=bytes([2, 5]))
        self.assertEqual(tagged, data + struct.pack('<8sI2B', b'RCMAT001', 2, 2, 5))

    def test_particle_rejects_missing_texture(self):
        raw = level(11, points(), volume())
        resources = {'AM-Exp-sml-smoke.simpleparticlesystem': b'0000Particle_Texture absent.tga\r\n'}
        with self.assertRaisesRegex(ValueError, 'Missing Roll Call particle texture'):
            particle_assets(raw, b'bank', resources, [])

    def test_gate_health_requires_an_enabled_script_and_supported_asset(self):
        for kind, size, offset in (('ISEBreakable', 24, 8), ('BreakableProp', 48, 32)):
            data = bytearray(size)
            row = dict(kind=kind, payload=data, groups=[{}], asset='models/SIS_GATE_SKIN.AMF')
            struct.pack_into('<f', data, 0, 100)
            self.assertEqual(prop_hp(row), 0)
            struct.pack_into('<ii', data, offset, 1, 0)
            self.assertEqual(prop_hp(row), 25)
            self.assertEqual(prop_hp(dict(row, asset='SIM_Debris_skin.amf')), 25)
            self.assertEqual(prop_hp(dict(row, asset='other.amf')), 0)
            with self.assertRaises(ValueError):
                prop_hp(dict(row, groups=[]))
            struct.pack_into('<f', data, 0, float('nan'))
            with self.assertRaises(ValueError):
                prop_hp(row)

    def test_range_debris_takes_collision_damage_without_destroy_script(self):
        data = bytearray(struct.pack('<f11i', 100, 1, 0, 0, 0, -1, 0, -1, 0, -1, 1, 0))
        row = dict(kind='BreakableProp', payload=data, groups=[], deferred=False,
                   asset=r'Assets_Scene_items\02-01\SIM_Debris\SIM_Debris_skin.amf')
        self.assertEqual(prop_hp(row), 25)
        self.assertEqual(prop_hp(dict(row, deferred=True)), 0)
        self.assertEqual(prop_hp(dict(row, asset='SIS_Gate_skin.amf')), 0)
        for offset in (4, 8, 40, 44):
            changed = data.copy()
            changed[offset] ^= 1
            self.assertEqual(prop_hp(dict(row, payload=changed)), 0)
        struct.pack_into('<f', data, 0, float('nan'))
        with self.assertRaises(ValueError):
            prop_hp(row)

    def test_player_enter_selects_in_restart_order(self):
        for revision in (9, 11):
            data = level(revision, points(revision), volume())
            self.assertEqual(checkpoint_boxes(data), ((1, BOX),))

    def test_ambiguous_or_inactive_trigger(self):
        for trigger in (volume(event=0), volume(event=2), volume(kind=17),
                        volume(delay=1), volume(center=0), volume(box=(5,)*6),
                        volume().replace(words(0, 99), words(0, 49)),
                        volume(words(16, 1, -1)), volume(words(16, 0, 16, 0, -1)),
                        volume(words(21, 0, 16, 0, -1)), volume(words(22, 1, 16, 0, -1)),
                        volume(words(16, 0, 999, -1))):
            self.assertEqual(checkpoint_boxes(level(11, points(), trigger)), ())

    def test_only_later_checkpoint_can_retire_previous_zone(self):
        for op in (52, 53):
            extra = entity(11, 50, 2).replace(words(22, 0, -1), words(op, 0, -1))
            # The control command runs on restart.
            self.assertEqual(checkpoint_boxes(level(11, points()+[extra], volume())), ())
            # Assign only to on_operated.
            extra = extra.replace(words(2, 1, 0, 0, -1, 0, -1, 0),
                                  words(2, 0, -1, 1, 0, 0, -1, 0))
            data = level(11, points()+[extra], volume())
            self.assertEqual(checkpoint_boxes(data), ((1, BOX),) if op == 53 else ())

    def test_unsafe_target_and_malformed_data(self):
        self.assertEqual(checkpoint_boxes(level(11, points()+[entity(11, 60, 1)], volume())), ())
        target, first = points()
        target = target.replace(transform(30)+words(0, 0), transform(30)+words(1, 0))
        self.assertEqual(checkpoint_boxes(level(11, [target, first], volume())), ())
        with self.assertRaises(ValueError):
            checkpoint_boxes(level(11, points(), volume())[:-1])


def actor(kind, x, payload=b'', *, revision=11, links=()):
    return (words(revision) + name(kind) + words(0, 0, 1) + transform(x) +
            words(0, 0, 0, 0, 0) + name('test') + words(len(links)) +
            b''.join(name(link) for link in links) + (words(0) if revision == 11 else b'') +
            blob(payload) + b'[--]')


class EventDataTests(unittest.TestCase):
    def test_screen_messages_keep_disc_text_and_pack_icon_above_duration(self):
        may = {0: 6, 1: 6, 2: 1, 7: 3, 8: 6, 9: 6, 10: 1}
        labels = {i: 'HUD card %d' % i for i in may}
        labels[7] = 'PRESS CIRCLE TO USE'
        for selector, icon in may.items():
            with self.subTest(may=selector):
                row = actor('ScreenMessage', 0, words(selector), revision=9)
                data = event_data(level(9, [row]), messages=labels)
                self.assertEqual(struct.unpack_from('<II', data, 36), (1, icon << 8 | 8))
                self.assertIn(blob(labels[selector].encode('ascii')), data)
        for icon, seconds in ((0, 8), (2, 1), (6, 8), (7, 60)):
            with self.subTest(october=icon):
                payload = struct.pack('<IfI', icon, seconds, 0)
                row = actor('ScreenMessage', 0, payload, links=('Call for help!',))
                data = event_data(level(11, [row]))
                self.assertEqual(struct.unpack_from('<II', data, 36), (1, icon << 8 | seconds))
                self.assertIn(blob(b'Call for help!'), data)

    def test_reject_invalid_or_mixed_edition_screen_messages(self):
        labels = {7: 'Goggles', 15: 'Unknown'}
        october = struct.pack('<IfI', 2, 8, 0)
        for payload, links, messages in ((words(7), (), None), (words(7), (), {}),
                                         (words(7), (), {7: ''}), (words(15), (), labels),
                                         (words(7), ('Override',), labels), (words(7, 0), (), labels),
                                         (october, ('Other',), labels)):
            row = actor('ScreenMessage', 0, payload, revision=9, links=links)
            with self.subTest(may=payload, links=links, messages=messages), self.assertRaises(ValueError):
                event_data(level(9, [row]), messages=messages)
        for links in ((), ('',), ('Two', 'links')):
            row = actor('ScreenMessage', 0, october, links=links)
            with self.subTest(links=links), self.assertRaises(ValueError):
                event_data(level(11, [row]))
        for payload in (october[:-1], words(7), struct.pack('<IfI', 2, 8, 1),
                        struct.pack('<IfI', 3, 8, 0),
                        *(struct.pack('<IfI', 2, n, 0) for n in (0, .25, 61, float('nan')))):
            row = actor('ScreenMessage', 0, payload, links=('Message',))
            with self.subTest(october=payload), self.assertRaises(ValueError):
                event_data(level(11, [row]))
        row = actor('ScreenMessage', 0, words(7), links=())
        with self.assertRaises(ValueError):
            event_data(level(11, [row]), messages=labels)

    def test_lamp_states_controller_and_smoke(self):
        raw = level(11, [
            actor('LightFittingOmniLight', 0, struct.pack('<4fI2fII', 1, .5, 0, .7, 1, 50, 200, 1, 1)),
            actor('LightFitting', 4, struct.pack('<IifII2f', 1, 0, 100, 1, 4, .125, .2)),
            actor('LightFittingController', 0, struct.pack('<3f5I', 30, 20, 10, 1, 0, 0, 1, 9)),
            actor('SmokeRoom', 4, struct.pack('<5fI', 120, 240, 300, .75, 3, 1)),
        ])
        data = event_data(raw, [(-2, False, [0.]*28, 0)], [(0, 0, 1, 1)])
        expected = (words(4) + struct.pack('<I6f', 0, 1, .5, 0, .7, 50, 200)
                    + struct.pack('<I6f', 1, 0, 4, .125, 1, 1, .2)
                    + struct.pack('<I6f', 2, 30, 20, 10, 1, 0, 10)
                    + struct.pack('<I6f', 3, 120, 240, 300, .75, 2, 1))
        self.assertTrue(data.endswith(expected))

    def test_reject_bad_lamp_flags(self):
        for flags in ((1, 10, 0, 0), (2, 1, 2, 0, 0), (0, 0, 1), (0, 0, 0, 1)):
            record = struct.pack('<3f', 1, 1, 1) + words(*flags)
            raw = level(11, [actor('LightFittingController', 0, record)])
            with self.assertRaisesRegex(ValueError, 'lamp controller'):
                event_data(raw, [(-2, False, [0.]*28, 0)], [(0, 0, 1, 1)])

    def test_blocking_dialogue_waits_for_the_last_finite_layer(self):
        path = 'NPC.amp#Call'
        key = dialogue.cue_id(25, (1, path))
        durations = {}
        layers = [(b'a', 0, 0), (b'b', 1000, 0), (b'a', 250, 0)]
        cues = [(key, 1, layers), (2, 2, []), (3, 3, [(b'a', 0, 1)])]
        with patch.object(dialogue, '_catalog', return_value=({b'a': 1, b'b': 2}, {})), \
                patch.object(dialogue, '_cues', return_value=cues), \
                patch.object(dialogue, '_wave', side_effect=[words(8000, 8000, 1), words(16000, 12000, 1)]) as wave:
            dialogue._mission(None, b'', level(11, points()), None, durations)
        self.assertEqual(wave.call_count, 2)
        self.assertEqual(durations, {key: 1.75})
        for op in (25, 26, 46):
            for blocking in (0, 1):
                command = words(op, blocking) + blob(path.encode('ascii'))
                if op != 46:
                    command += name('Default')
                if op == 26:
                    command += words(0)
                raw = level(11, points(), volume(command + words(10, 1, -1)))
                data = event_data(raw, cue_durations=durations)
                wait = struct.pack('<If', 21, 1.75) if blocking and op != 46 else b''
                self.assertIn(words(op, key) + wait + words(10, 1), data)

    def test_character_resolves_role_and_spawn_transform(self):
        data = event_data(level(11, [
            actor('Character', 10, words(0, 1, 1, 1, 2, 0, 0, 1)),
            actor('BurnersBruteBehaviour', 0),
            actor('CharacterSpawnPoint', 90),
            actor('Mainplayer', 0, struct.pack('<I3f', 0, .8, .8, 170)),
        ]))
        magic, revision, flags, actors, boxes, points, speed, _ = struct.unpack_from('<8s5I2f', data)
        self.assertEqual((magic, revision, flags, actors, boxes, points), (b'RCEVENT1', 11, 10, 4, 0, 0))
        self.assertAlmostEqual(speed, .8)
        self.assertEqual(struct.unpack_from('<I', data, 36), (3,))
        self.assertEqual(data[44:108], transform(90))

    def test_fail_closed_on_blocking_commands(self):
        def encoded(*commands):
            return event_data(level(11, points(), volume(words(*commands, -1))))
        for op in (18, 19):
            self.assertEqual(encoded(10, 1, op, 10, 2), encoded(10, 1, op))
            self.assertNotEqual(encoded(10, 1, op), encoded(10, 1))
        self.assertEqual(encoded(10, 1, 20, 10, 2), encoded(10, 1))
        self.assertEqual(encoded(10, 1, 999), encoded())
        self.assertNotEqual(encoded(21, 0, 10, 1), encoded(10, 1))
        self.assertNotIn(b'scene', encoded(10, 1))

    def test_reject_bad_payloads(self):
        for item in (actor('Character', 0, words(0, 0, 1, 0, 0)),
                     actor('Character', 0, words(0, 0, 0, 1, 0)),
                     actor('SimpleCutscene', 0, words(0, 1, 0, 1, 10)),
                     actor('Mainplayer', 0, struct.pack('<I3f', 0, 0, 1, 170)),
                     actor('ScriptController', 0, words(1, 0))):
            with self.assertRaises(ValueError):
                event_data(level(11, [item]))


if __name__ == '__main__':
    unittest.main()
