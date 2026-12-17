"""Synthetic, data-only tests for Roll Call v9/v11 descriptor decoding."""
from pathlib import Path
import struct
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
from roll_call_entities import ordered_starts, parse_level


def words(*args):
    return struct.pack('<' + 'i'*len(args), *args)


def blob(value):
    return words(len(value)) + value


def name(value):
    return blob(value.encode('ascii') + b'\0')


def transform(x):
    return struct.pack('<16f', 1,0,0,0, 0,1,0,0, 0,0,1,0, x,0,0,1)


def scripts(code):
    return (words(1) + name('scene') + blob(code) +
            words(0, 1, 1, 0, 0, 99, 0))


def entity(revision, x, number=None):
    kind = 'PlayerSpawnPoint' if number is None else 'RestartPoint'
    header = (words(revision) + name(kind) + words(0, 0, 1) +
              transform(x) + words(0, 0))
    body = (words(0, 0, 0) if number is None else scripts(words(22, 0, -1)))
    body += name('start') + words(0)
    if revision == 11:
        body += words(32) + bytes(28)
    payload = b'' if number is None else words(number, 1, 0, 0, -1, 0, -1, 0)
    return header + body + blob(payload) + b'[--]'


def level(revision, items, trigger=b''):
    n = 8 if revision == 9 else 11
    return (words(16, 10, n) + bytes(n*8) + words(1, len(items), 0, int(bool(trigger)), 0) +
            b''.join(items) + trigger)


def volume(code, kind=37):
    packed = (3 << 7) | kind
    return (words(packed) + bytes(16) + words(1, 0, 0) + transform(0) +
            words(1) + scripts(code) + blob(words(1, 1, 0)) + words(0, 1) +
            struct.pack('<6f', 0,0,0, 10,10,10) + (words(1, 0) if kind == 17 else b'') +
            b'[--]')


class MissionTests(unittest.TestCase):
    def test_checkpoint_order_and_start(self):
        for version in (9, 11):
            data = level(version, [entity(version, 50, 2), entity(version, 30, 0)])
            parsed = parse_level(data)
            self.assertEqual([s[12] for s in ordered_starts(data)], [30, 50])
            first, second = parsed['checkpoints']
            self.assertEqual((first['number'], first['entity'], second['number']), (0, 1, 2))
            self.assertEqual(first['on_restart']['commands'], ((22, 0),))
            self.assertIsNone(first['on_operated'])
            self.assertIsNone(first['on_post_restart'])

    def test_arena_source_order(self):
        data = level(11, [entity(11, 30), entity(11, -100)])
        self.assertEqual([s[12] for s in ordered_starts(data)], [30, -100])

    def test_trigger_subject_and_group(self):
        code = words(21) + struct.pack('<f', 2.5) + words(18, -1)
        for kind in (17, 37):
            data = level(11, [entity(11, 4)], volume(code, kind))
            row, = parse_level(data)['triggers']
            self.assertEqual(row['boxes'], ((0,0,0,10,10,10),))
            self.assertTrue(row['once'])
            self.assertEqual(row['subjects'], (0,) if kind == 17 else ())
            self.assertEqual(row['events'], ((1, 0),))
            self.assertEqual(row['scripts'][0]['commands'], ((21, 2.5), (18, None)))

    def test_unknown_opcode_never_exposes_partial_commands(self):
        code = words(22, 0, 999, 0, -1)
        data = level(11, [entity(11, 4)], volume(code))
        script, = parse_level(data)['triggers'][0]['scripts']
        self.assertEqual(script['code'], code)
        self.assertIsNone(script['commands'])

    def test_reject_truncation(self):
        data = level(9, [entity(9, 30, 0)], volume(words(10, 0, -1)))
        for n in range(len(data)):
            with self.subTest(n=n), self.assertRaises(ValueError):
                parse_level(data[:n])

    def test_reject_bad_fields(self):
        raw = level(11, [entity(11, 0)])
        for data in (raw + b'\0', raw[:-4] + b'bad!', words(16, 10, 999999),
                     level(11, [entity(9, 0)]), level(11, [entity(11, float('nan'))])):
            with self.assertRaises(ValueError):
                parse_level(data)
        for code in (words(10, 10, -1), words(22, 1, -1), words(53, 1, -1),
                     words(42, 800, -1), words(22, 0), words(-1, -1)):
            with self.assertRaises(ValueError):
                parse_level(level(11, [entity(11, 4)], volume(code)))


if __name__ == '__main__':
    unittest.main()
