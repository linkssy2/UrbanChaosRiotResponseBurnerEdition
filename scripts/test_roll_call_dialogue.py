"""Synthetic mission audio checks. No original game files are embedded."""
from hashlib import sha256
import io
from pathlib import Path
import struct
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT/'scripts'), str(ROOT/'launcher/burner-xbe')]
import roll_call_dialogue as dialogue


def block(nibble, final=True):
    return bytes((12, 1 if final else 2)) + bytes([nibble * 17])*14


class DialogueTests(unittest.TestCase):
    def test_may_chief_animation_uses_speaker_bank_and_trigger_phase(self):
        entities = [dict(kind='Other', links=(), scripts=[]) for _ in range(290)]
        actor = entities[281]
        actor.update(kind='Character', links=('Banks/Dialogue/BobChambers.amp#Now',))
        scene = dict(revision=9, entities=entities, triggers=[])
        with patch.object(dialogue, '_events', return_value=[]), \
                patch.object(dialogue, '_tracks', side_effect=lambda bank, event: [(event, 0, 0)]):
            rows = list(dialogue._cues(scene, {'bobchambers': b'chief'}))
            self.assertEqual([(i-0x40000000, layers) for i, _, layers in rows], [
                (289, [('heyyou', 0, 0), ('whatthe', 1833, 0)]),
                (281, [('abouttime', 0, 0)]), (283, [('okson', 500, 0)])])
            self.assertEqual(len({lane for _, lane, _ in rows}), 1)
            actor['links'] = ('Banks/Default.amp',)
            self.assertEqual(list(dialogue._cues(scene, {'bobchambers': b'chief'})), [])

    def test_missing_cue_is_empty_without_reading_another_level(self):
        for may, level in ((False, '30-01'), (True, '12-01'), (False, '0-99'), (False, '42-01')):
            data = dialogue.dialogue_data(None, may, level)
            self.assertEqual(struct.unpack('<8sII', data), (b'RCDIA001', 48000, 0))

    def test_samples_trim_and_linearly_interpolate(self):
        # Nibble sequence 0, 4, -4 at 24 kHz. Interpolate the last sample to zero.
        stream = bytes((12, 1, 0x40, 0x0c)) + bytes(12)
        samples = dialogue._samples(stream, (0, 16, 24000, 3))
        self.assertEqual(list(samples), [0, 2, 4, 0, -4, -2])
        with self.assertRaisesRegex(ValueError, 'Truncated'):
            dialogue._samples(stream, (0, 16, 24000, 29))

    def test_dispatch_and_stereo_sectors(self):
        def sector(nibble):
            return block(nibble, False)*63 + block(nibble)
        source = block(5) + sector(5) + sector(11) + sector(10) + sector(5)
        with patch.object(dialogue, 'DISPATCH', (0, 16, 48000, 2)), \
                patch.object(dialogue, 'SIREN', (16, 4096, 48000, 1793)):
            data = dialogue._opening(io.BytesIO(source), True)
            self.assertEqual(struct.unpack_from('<8sII', data), (b'RCDIA001', 48000, 1793))
            self.assertEqual(struct.unpack_from('<6h', data, 16), (8, 0, 8, 0, 4, -4))
            self.assertEqual(struct.unpack_from('<2h', data, len(data)-4), (-5, 4))
            for at in (-15, -1039):
                damaged = bytearray(source)
                damaged[at] = 2
                with self.assertRaisesRegex(ValueError, 'damaged'):
                    dialogue._opening(io.BytesIO(damaged), True)

    def test_delayed_rumble_and_integrity(self):
        with tempfile.TemporaryDirectory() as tmp, patch.object(dialogue, 'RUMBLE', (0, 16, 48000, 3)):
            path = Path(tmp)/'sample.iso'
            path.write_bytes(block(1))
            expected = struct.pack('<8sII', b'RCDIA001', 48000, 7*48000+3) + bytes(7*48000*4) + b'\x01\x00'*6
            pinned = {(False, '12-01'): sha256(expected).hexdigest()}
            with patch.dict(dialogue.DIALOGUE_SHA256, pinned), patch.dict(dialogue.BANK_SHA256, pinned), \
                    patch.object(dialogue, '_mission', return_value=b''):
                self.assertEqual(dialogue.dialogue_data(path, False, '12-01', b'', b''), expected)
                path.write_bytes(block(2))
                with self.assertRaisesRegex(ValueError, 'verification'):
                    dialogue.dialogue_data(path, False, '12-01')
                path.write_bytes(b'')
                with self.assertRaisesRegex(ValueError, 'damaged'):
                    dialogue.dialogue_data(path, False, '12-01')

    def test_stable_command_keys_and_opening_exclusion(self):
        key = dialogue.cue_id(25, (0, 'Banks\\Dialogue\\Speaker.amp#Call'))
        self.assertGreater(key, 0)
        self.assertLess(key, 1 << 31)
        self.assertEqual(key, dialogue.cue_id(26, (0, 'banks/dialogue/speaker.amp#CALL', 'Default', 3)))
        self.assertEqual(dialogue.cue_id(57, 'PlayGround'), dialogue.cue_id(57, 'playground'))
        self.assertEqual(dialogue.cue_id(46, (0, 'Banks/Dialogue/JaneEscher.amp#BeAdvised')), 0)
        self.assertEqual(dialogue.cue_id(57, ''), 0)

    def test_may_mission_report_is_bound_to_the_end_camera(self):
        level = dict(revision=9, triggers=[], entities=[
            dict(kind='EndOfLevelCamera', links=(), scripts=[])])
        with patch.object(dialogue, '_events', return_value=[]), \
                patch.object(dialogue, '_tracks', side_effect=lambda b,e: [e]):
            banks = {'newsreader': b'report'}
            rows = list(dialogue._cues(level, banks))
            self.assertEqual([(k, v) for k,_,v in rows],[(0x66b9a721, ['dramaticsurge'])])
            level['revision'] = 11
            self.assertEqual(list(dialogue._cues(level, banks)), [])

    def test_animation_keys_are_unique_and_explicit_commands_win(self):
        def linked(name, kind='PlayAnimBehaviour'):
            path = 'Assets_CharacterAnimation\\LevelSpecific\\01-01\\LCA_'+name+'.KFA'
            return dict(kind=kind, links=(path,), scripts=[])
        level = dict(entities=[linked('saved', 'Character'), linked('Saved'),
                               linked('saved', 'InteractiveScriptedBehaviour'), linked('same'),
                               linked('disabled'), linked('missing'), linked('help')],
                     triggers=[dict(kind='Trigger', scripts=[dict(commands=[
                         (26, (0, 'Banks/NPC/Test.amp#Help', 'Default', 2))])])])
        banks = {'test': [('saved', 0), ('same', 1), ('help', 2), ('disabled', 65535)],
                 'other': [('same', 0)]}
        with patch.object(dialogue, '_events', side_effect=iter), \
                patch.object(dialogue, '_tracks', side_effect=lambda bank, event: [event]):
            rows = list(dialogue._cues(level, banks))
        self.assertEqual([(key, layers) for key, _, layers in rows], [
            (dialogue.cue_id(25, (0, 'banks/npc/test.amp#help')), ['help']),
            (0x40000001, ['saved']), (0x40000002, ['saved'])])
        self.assertEqual(len({lane for _, lane, _ in rows}), 1)

    def test_prefetch_is_skipped_and_stereo_is_planar(self):
        part = bytearray(100)
        part[8:12] = b'WAVS'
        part[16:20] = b'fmt '
        struct.pack_into('<HHI', part, 24, 0x600, 2, 32000)
        struct.pack_into('<I', part, 52, 1800)
        part[56:60] = b'strz'
        struct.pack_into('<4sIII', part, 72, b'strm', 8, 1, 4096)
        data = b'xx'+b''.join(block(n)*64 for n in (1, 2, 3, 4))
        result = dialogue._wave(io.BytesIO(data), part, (0, 1))
        self.assertEqual(result, struct.pack('<III', 32000, 1800, 2)+
                         block(1)*64+block(3)+block(2)*64+block(4))
        with self.assertRaisesRegex(ValueError, 'Truncated'):
            dialogue._wave(io.BytesIO(data[:-1]), part, (0, 1))
        with self.assertRaisesRegex(ValueError, 'Invalid'):
            dialogue._wave(io.BytesIO(b'xx\xff'+data[3:]), part, (0, 1))

    def test_weighted_groups_validate_every_interval(self):
        def group(split=16000, end=32767):
            return (b'ampw'+struct.pack('<II', 28, 2)+struct.pack('<H6xHH', 3, 0, 16000)+
                    struct.pack('<H6xHH', 1, split, end))
        header = b'ampw'+group()
        self.assertEqual(dialogue._choices(header+group(), 1), [(3, 16000), (1, 32767)])
        for extra in (b'', group()[:-1], group(15999), group(16001), group(end=32766)):
            with self.assertRaisesRegex(ValueError, 'variant'):
                dialogue._choices(header+extra, 1)

    def test_action_aliases_loop_stop_and_explosion_links(self):
        level = dict(revision=9, triggers=[], entities=[
            dict(kind='Explosion', links=('Banks/Default.amp',), scripts=[]),
            dict(kind='Explosion', links=('Banks/Explosions/Truck.amp#Boom',), scripts=[]),
        ])
        banks = dict(player=['pistolcock'],
                     npcweapons=['shotgunblastenemy', 'gunfloorrattle', 'batdrop'],
                     fire=['smallfire'], truck=['boom'])
        with patch.object(dialogue, '_events', return_value=[]), \
                patch.object(dialogue, '_tracks', side_effect=lambda b, e: [e] if e in b else None):
            rows = list(dialogue._cues(level, banks))
        self.assertEqual(rows, [
            (0x50000008, 0x50000008, ['shotgunblastenemy']),
            (0x50000011, 0x50000011, ['smallfire']),
            (0x50000012, 0x50000011, []),
            (0x50000014, 0x50000014, ['gunfloorrattle']),
            (0x50000015, 0x50000015, ['batdrop']),
            (0x50000016, 0x50000016, ['pistolcock']),
            (0x60000001, 0x60000001, ['boom']),
        ])

    def test_only_accept_full_sample_fire_loops(self):
        part = bytearray(100)
        part[8:12] = b'WAVE'
        part[16:20] = b'fmt '
        struct.pack_into('<HHI', part, 24, 0x600, 1, 24000)
        struct.pack_into('<I', part, 52, 28)
        struct.pack_into('<4s10I', part, 56, b'wsmp', 36, 20, 0, 0, 0, 1, 16, 0, 0, 0)
        part.extend(struct.pack('<4sIII', b'strm', 8, 0, 16))
        self.assertEqual(dialogue._wave(io.BytesIO(block(4)), part, (0, 1)),
                         struct.pack('<III', 24000, 28, 1)+block(4))
        part[96] = 16
        with self.assertRaisesRegex(ValueError, 'loop'):
            dialogue._wave(io.BytesIO(block(4)), part, (0, 1))


if __name__ == '__main__':
    unittest.main()
