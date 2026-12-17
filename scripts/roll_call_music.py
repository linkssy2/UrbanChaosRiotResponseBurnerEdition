"""Extract Roll Call title music and weapon sounds from verified local discs."""
from pathlib import Path
import hashlib
import struct

from disc import check_cancel
from ps2_audio import decode_adpcm
from shader_seed import unlinked

# FrontEnd.LST.ape extents from GAME.DIR within each supported ISO. The parent
# installer verifies the whole disc. Pin the exact bank again before decoding.
FRONTEND = {
    'may': (0x2931000, 0xb8000, 'f8ae3b4db4d6b7b21874e1334cbae51c164ea856d4c73e8a99e1e273c6e2a5e3'),
    'october': (0x1ad35800, 0x198000, 'fb92d8ebe87873e5564c392a1f9ba34be6514c51483f92afa94c335882c4471e'),
}
WAV_SHA256 = '5df5213db5e6762ee111e43274e68161290ca4422d07cdc0f6e04ca4d8fc79c1'
RATE = 36000
FRAMES = 479985

# Weapon ID, absolute ISO byte offset, ADPCM size, mono sample rate, WAVS fact.
# player.amc ampv -> ampt -> amrf GUIDs in May 2-01 and October 0-99.
# Bat and CS/pipe/riot throws share ampt 33 -> ampw 6 (first swish, GUID 34).
# Taser discharge is taserchargestop -> firetazer.WAV. The Molotov throw is
# unassigned, and May has no player rifle or machine pistol event.
SOUNDS = {
    'may': (
        (1, 0x680b80, 0x2900, 36749, 18346),
        (4, 0x66da00, 0x6820, 39000, 46637),
    ),
    'october': (
        (1, 0x16b2fc40, 0xa480, 31500, 73691),
        (4, 0x16b194b0, 0x98f0, 21000, 68510),
        (3, 0x16b3c6f0, 0xcc00, 32999, 91373),
        (5, 0x16acec20, 0x42c0, 39750, 29881),
        (8, 0x16b5df80, 0x2530, 24000, 16640),
        (7, 0x16b604b0, 0x0f30, 18750, 6792),
        (2, 0x16b63280, 0x4a70, 24000, 33344),
    ),
}
SOUND_SHA256 = {
    'may': 'a0e6a3a1e70562c5b0ebe6ce5612f8be5dc84309fc01304cb0bfc46927b260cd',
    'october': '422948587139133cf0eca8c01e5d78589c14c06c10d4d167be33de75a986771c',
}


def write_sounds(iso, edition, target, cancel=None):
    """Write the edition's authenticated mono PCM16LE bank to fresh staging."""
    if edition not in SOUNDS:
        raise ValueError('Unknown Roll Call edition.')
    check = (lambda: check_cancel(cancel)) if cancel is not None else None
    iso = Path(iso).absolute()
    unlinked(iso, root=iso)
    if not iso.is_file():
        raise ValueError('Select the Roll Call prototype ISO.')
    bank = bytearray(b'RCPCM001')
    with iso.open('rb') as source:
        for weapon, offset, size, rate, frames in SOUNDS[edition]:
            if check:
                check()
            source.seek(offset)
            clip = source.read(size)
            if len(clip) != size or clip[-15] != 1:
                raise ValueError('Wrong or damaged Roll Call weapon bank.')
            bank.extend(struct.pack('<III', weapon, rate, frames))
            bank.extend(decode_adpcm(clip, check)[:frames*2])
    digest = hashlib.sha256(bank).hexdigest()
    if digest != SOUND_SHA256[edition]:
        raise ValueError('Roll Call weapon sound verification failed.')
    target = Path(target).absolute()
    unlinked(target, root=target.parent)
    if check:
        check()
    with target.open('xb') as output:
        output.write(bank)
    return digest


def _wav(stream, frames, check):
    # Each 2048-byte sector holds one 1024-byte ADPCM block per channel.
    # Decode continuous channel histories, then trim padding to the WAVS fact.
    if (not stream or len(stream) > 0x86000 or len(stream) % 2048 or
            not 0 < frames <= len(stream) // 32 * 28):
        raise ValueError('Invalid Roll Call title music extent.')
    pcm = bytearray(frames * 4)
    for side in (0, 1):
        blocks = b''.join(stream[i:i+1024] for i in range(side*1024, len(stream), 2048))
        channel = decode_adpcm(blocks, check)[:frames*2]
        pcm[side*2::4] = channel[::2]
        pcm[side*2+1::4] = channel[1::2]
    header = struct.pack('<4sI8sIHHIIHH4sI', b'RIFF', 36+len(pcm), b'WAVEfmt ', 16,
                         1, 2, RATE, RATE*4, 4, 16, b'data', len(pcm))
    return header + pcm


def extract(iso, edition, target, cancel=None):
    """Write a PCM WAV in a fresh staging folder, or return None for May."""
    if edition not in FRONTEND:
        raise ValueError('Unknown Roll Call edition.')
    check = (lambda: check_cancel(cancel)) if cancel is not None else None
    if check:
        check()
    iso = Path(iso).absolute()
    unlinked(iso, root=iso)
    if not iso.is_file():
        raise ValueError('Select the Roll Call prototype ISO.')
    offset, size, expected = FRONTEND[edition]
    with iso.open('rb') as source:
        source.seek(offset)
        bank = source.read(size)
    if len(bank) != size or hashlib.sha256(bank).hexdigest() != expected:
        raise ValueError('Wrong or damaged Roll Call frontend bank.')
    # May's XML mentions an intro loop, but its built bank contains only
    # four button sounds and no title-music entry or streaming payload.
    if edition == 'may':
        return None
    # October AMPC titlemusic -> slot 4 -> armoury.WAV (matching amrf GUID).
    # Its single WAVS strm is at offset 0 of the bank's streamed-audio tail.
    wav = _wav(bank[0x10e800:0x194800], FRAMES, check)
    if hashlib.sha256(wav).hexdigest() != WAV_SHA256:
        raise ValueError('Roll Call title music verification failed.')
    target = Path(target).absolute()
    unlinked(target, root=target.parent)
    if check:
        check()
    with target.open('xb') as output:
        output.write(wav)
    return dict(sha256=WAV_SHA256, rate=RATE, channels=2, frames=FRAMES)
