"""Synthetic checks for the prototype title and weapon audio. No disc required."""
from pathlib import Path
import hashlib
import io
import struct
import sys
import tempfile
import unittest
from unittest.mock import patch
import wave

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT/'scripts'), str(ROOT/'launcher/burner-xbe')]
import roll_call_music as music


class MusicTests(unittest.TestCase):
    def test_weapon_bank_order_trimming_verification_and_cancel(self):
        with tempfile.TemporaryDirectory() as tmp:
            iso = Path(tmp)/'fixture.iso'
            target = Path(tmp)/'sounds.rcpcm'
            cancel = Path(tmp)/'cancel'
            iso.write_bytes(b'\x0c\x01'+b'\x11'*14+b'\x0c\x01'+b'\xff'*14)
            clips = ((1, 16, 16, 31500, 27), (4, 0, 16, 39000, 24))
            expected = (b'RCPCM001'+struct.pack('<III', 1, 31500, 27)+b'\xff\xff'*27+
                        struct.pack('<III', 4, 39000, 24)+b'\x01\x00'*24)
            digest = hashlib.sha256(expected).hexdigest()
            for edition in ('unknown', 'may', 'october'):
                with self.assertRaises(ValueError):
                    music.write_sounds(iso, edition, target)
            with patch.dict(music.SOUNDS, may=clips):
                with self.assertRaisesRegex(ValueError, 'verification'):
                    music.write_sounds(iso, 'may', target)
                cancel.touch()
                with self.assertRaises(RuntimeError):
                    music.write_sounds(iso, 'may', target, cancel)
                self.assertFalse(target.exists())
                with patch.dict(music.SOUND_SHA256, may=digest):
                    self.assertEqual(music.write_sounds(iso, 'may', target), digest)
                    with self.assertRaises(FileExistsError):
                        music.write_sounds(iso, 'may', target)
                    self.assertEqual(target.read_bytes(), expected)

    def test_stereo_sector_order_and_fact_trimming(self):
        def block(nibble):
            return (b'\x0c\x02' + bytes([nibble * 17]) * 14) * 64
        pcm = music._wav(block(1) + block(15) + block(2) + block(14), 1793, None)
        with wave.open(io.BytesIO(pcm)) as wav:
            self.assertEqual(wav.getparams()[:4], (2, 2, 36000, 1793))
            self.assertEqual(wav.readframes(1792), struct.pack('<hh', 1, -1) * 1792)
            self.assertEqual(wav.readframes(1), struct.pack('<hh', 2, -2))

    def test_size_frame_and_codec_bounds(self):
        for data, frames in ((b'', 0), (bytes(2047), 1), (bytes(2048), 0),
                             (bytes(2048), 1793), (bytes(0x86800), 1), (b'\xff'+bytes(2047), 1)):
            with self.subTest(size=len(data), frames=frames), self.assertRaises(ValueError):
                music._wav(data, frames, None)

    def test_absent_track_wrong_bank_and_existing_target(self):
        with tempfile.TemporaryDirectory() as tmp:
            iso = Path(tmp)/'fixture.iso'
            target = Path(tmp)/'menu.wav'
            cancel = Path(tmp)/'cancel'
            data = b'fixture'
            iso.write_bytes(data)
            spec = (0, len(data), hashlib.sha256(data).hexdigest())
            for edition in ('may', 'october', 'unknown'):
                with self.assertRaises(ValueError):
                    music.extract(iso, edition, target)
            with patch.dict(music.FRONTEND, may=spec, october=spec):
                self.assertIsNone(music.extract(iso, 'may', target))
                self.assertFalse(target.exists())
                cancel.touch()
                with self.assertRaises(RuntimeError):
                    music.extract(iso, 'october', target, cancel)
                target.write_bytes(b'keep')
                with patch.object(music, '_wav', return_value=data):
                    with self.assertRaisesRegex(ValueError, 'verification'):
                        music.extract(iso, 'october', target)
                    with patch.object(music, 'WAV_SHA256', spec[2]), self.assertRaises(FileExistsError):
                        music.extract(iso, 'october', target)
                self.assertEqual(target.read_bytes(), b'keep')
                iso.write_bytes(b'changed')
                with self.assertRaisesRegex(ValueError, 'frontend bank'):
                    music.extract(iso, 'may', target)


if __name__ == '__main__':
    unittest.main()
