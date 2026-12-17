from pathlib import Path
from struct import pack_into
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
from roll_call_textures import decode_textures, material_colors


def transfer(bank, address, pixels):
    qwords = len(pixels) // 16
    pack_into('<3I', bank, address+12, 0x50000001 + qwords, 0x8000 + qwords, 0x08000000)
    bank[address+32:address+32+len(pixels)] = pixels


def fixture(psm, pixels, slot=0, mip=False):
    bank = bytearray(0x1000)
    pack_into('<I', bank, 40, 48)
    transfer(bank, 48, b''.join(bytes([i, 40, 50, 128]) for i in range(256)))
    tex = 0x450
    pack_into('<I', bank, tex+12, psm << 16 | slot << 8)
    pack_into('<I', bank, tex+24, 0x168 if mip else 0x60)
    if mip:
        pack_into('<I', bank, tex+60, tex+64)
    level = tex + (64 if mip else 40)
    pack_into('<5I', bank, level, psm << 24, psm << 24, 8, 8, 0x500)
    transfer(bank, 0x500, pixels)
    for i in range(3):
        mat, dma = 0x800+i*48, 0xa00+i*64
        pack_into('<I12xI', bank, mat, 0x40123456, tex if i != 2 else 0)
        pack_into('<II12xI', bank, 0x900+i*24, mat, dma, 0x7f7fffff)
        pack_into('<4I16xI', bank, dma, 0x10000001, 0, 0x01000404, 0x6c018000, 0x60000000)
    return bank


class TextureTests(unittest.TestCase):
    def test_indexed_4bit_slot_nibble_order_and_shared_materials(self):
        bank = fixture(20, b'\x80\x1f'*16, slot=1)
        mapping, images = decode_textures(bank)
        self.assertEqual(mapping, {0xa00: 0, 0xa40: 0})
        self.assertEqual(len(images), 1)
        w, h, rgba = images[0]
        self.assertEqual((w, h, len(rgba)), (8, 8, 256))
        self.assertEqual(rgba[:16:4], bytes([8, 24, 31, 9]))
        self.assertEqual(material_colors(bank)[0xa80], bytes([0x56, 0x34, 0x12, 128]))

    def test_indexed_8bit_csm1_and_mips(self):
        mapping, images = decode_textures(fixture(19, bytes(range(64)), mip=True))
        rgba = images[mapping[0xa00]][2]
        for index, source in ((0, 0), (8, 16), (16, 8), (24, 24), (40, 48)):
            self.assertEqual(rgba[4*index:4*index+4], bytes([source, 40, 50, 255]))

    def test_layer_animation_first_frame_and_direct_rgba(self):
        bank = fixture(0, b'\x01\x02\x03\x80'*64)
        pack_into('<I', bank, 0x810, 0x700)
        pack_into('<II', bank, 0x704, 1, 0x720)
        pack_into('<I', bank, 0x720, 0x640)
        pack_into('<II', bank, 0x644, 0x680, 0x650)
        pack_into('<I8xII', bank, 0x680, 2, 0x690, 0x450)
        mapping, images = decode_textures(bank)
        self.assertEqual(mapping[0xa00], mapping[0xa40])
        self.assertEqual(images, [(8, 8, b'\x01\x02\x03\xff'*64)])

    def test_corrupt_records(self):
        for offset, value in ((0x900, 0xffff), (0x810, 0x1000), (0x480, 7),
                              (0x488, 0xff0), (0x50c, 0), (0xa20, 0),
                              (0x464, 0xffff), (0x45c, 0x141000)):
            with self.subTest(offset=offset), self.assertRaises(ValueError):
                bank = fixture(20, bytes(32))
                pack_into('<I', bank, offset, value)
                decode_textures(bank)


if __name__ == '__main__':
    unittest.main()
