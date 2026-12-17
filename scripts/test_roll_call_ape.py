from pathlib import Path
import sys, unittest, struct
sys.path.insert(0, str(Path(__file__).resolve().parent))
from roll_call_ape import decompress, decode_bank, static_packet


class DecoderTests(unittest.TestCase):
    def test_static_packet(self):
        count = 8
        body = struct.pack('<QQI', count | (4 << 47), 0x512, 0x01000103)
        for cmd, fmt, values in (
            (0x68, '<3f', [(i, 0, i % 2) for i in range(count)]),
            (0x69, '<3H', [(0, 0, 0x8000 if i in (5, 6) else 0) for i in range(count)]),
            (0x6a, '<3B', [(255, 128, 64)]*count)):
            body += struct.pack('<I', cmd << 24 | count << 16 | (0x8001+cmd-0x68))
            body += b''.join(struct.pack(fmt, *v) for v in values)
            body += bytes((-len(body)) % 4)
        body += struct.pack('<I', 0x6c018019)+bytes(16)+struct.pack('<I', 0x17000000)
        packet = struct.pack('<4I', 0x10000000 | len(body)//16, 0, 0x01000404, 0x6c018000)+body+struct.pack('<4I', 0x60000000, 0, 0, 0)
        mesh = static_packet(packet, 0)
        self.assertEqual(mesh['triangles'], [(0, 1, 2), (2, 1, 3), (2, 3, 4), (6, 5, 7)])
        for cut in (0, 15, 50, len(packet)-1):
            with self.assertRaises(ValueError): static_packet(packet[:cut], 0)
        broken = bytearray(packet); broken[36] = 0
        with self.assertRaises(ValueError): static_packet(broken, 0)

    def test_literals_repeats_overlap(self):
        self.assertEqual(decompress(b'\x00A', 1), b'A')
        self.assertEqual(decompress(b'\x3f'+b'a'*64, 64), b'a'*64)
        self.assertEqual(decompress(b'\x40a\x7fb', 67), b'aa'+b'b'*65)
        self.assertEqual(decompress(b'\x01ab\xff\xf3', 7), b'abababa')

    def test_invalid(self):
        for data, size in ((b'\x01a', 2), (b'\x40', 2), (b'\xff', 2), (b'\xff\xf0', 2),
                           (b'\x40a', 1), (b'\x00a', 2), (b'', 0xffffffff)):
            with self.subTest(data=data), self.assertRaises(ValueError):
                decompress(data, size)
        with self.assertRaises(ValueError):
            decode_bank(bytes(0x198))


if __name__ == '__main__':
    unittest.main()
