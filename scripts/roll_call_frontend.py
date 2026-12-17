"""Read the prototype title, level-selection artwork and English menu strings locally."""
from pathlib import Path
import hashlib
import struct

import roll_call_october as rc
from roll_call_textures import _decode, _source
from shader_seed import unlinked


# Paired frontend.lst.ape and frontendlanguage.lst.wad on each verified disc.
_HASHES = {
    True: ('f8ae3b4db4d6b7b21874e1334cbae51c164ea856d4c73e8a99e1e273c6e2a5e3',
           '9b5ff798c332b49d84d221413d9343fb04d2b927beaed6876bfab1931d07e060'),
    False: ('fb92d8ebe87873e5564c392a1f9ba34be6514c51483f92afa94c335882c4471e',
            '2611b0b3248dd5909b23ad188c937f15285d39e8787920da2242c3f480e6dcfc'),
}
_COMMON = {
    'title': 'SCREEN_Title', 'globe': 'BackDrop_Globe', 'load': 'BackDrop_Load',
    'logo': 'RollCall_Logo', 'argonaut': 'Argonaut_Logo',
    'start': 'Dialogue_StartButton', 'glow': 'Dialogue_StartButtonGlow',
    'thumb_off': 'Dialogue_LevelSel_ExLevels_OFF_Thumb',
    'thumb_on': 'Dialogue_LevelSel_ExLevels_ON_Thumb',
    'text_off': 'Dialogue_LevelSel_ExLevels_OFF_Text',
    'text_on': 'Dialogue_LevelSel_ExLevels_ON_Text', 'ok': 'Dialogue_OK_Text',
}
_OCTOBER = {
    'select': 'BackDrop_LevelSelect', 'select_text': 'Dialogue_LevelSelect_Text',
    'dh_title': 'Screen_DHTitle', 'dh_load': 'BackDrop_DHLoad',
}
# File offsets of menu strings in the pinned ELF, not PS2 memory addresses.
_LABELS = {
    True: dict(all=0x4604a0, game=0x4604c0, network=0x4604e0, select=0x45ed80, back=0x45ed88),
    False: dict(all=0x4766e0, game=0x4766f8, network=0x476710, internet=0x476728,
                select=0x474758, back=0x474760),
}


def _string(data, offset, limit=128):
    end = data.find(b'\0', offset, offset + limit)
    if end <= offset or not data[offset:end].isascii():
        raise ValueError('Invalid prototype menu string')
    return data[offset:end].decode('ascii')


def _images(bank, may):
    # The named dictionary follows the models and multimodels dictionaries.
    marker = b'textures' + bytes(8)
    pos = bank.find(marker)
    if pos < 16 or pos % 16 or bank.find(marker, pos+1) >= 0:
        raise ValueError('Missing or ambiguous menu texture dictionary')
    key, count, table = struct.unpack_from('<3I', bank, pos-16)
    if key != pos or table != pos+16 or not 0 < count <= 128 or table+8*count > len(bank):
        raise ValueError('Invalid menu texture dictionary')
    entries = {}
    for i in range(count):
        name, tex = struct.unpack_from('<II', bank, table + i*8)
        label = _string(bank, name).rsplit('\\', 1)[-1]
        if label.startswith('FRT_') and label.endswith('.shader'):
            if label in entries:
                raise ValueError('Duplicate menu texture')
            entries[label] = tex
    names = _COMMON if may else {**_COMMON, **_OCTOBER}
    result = {}
    for slot, suffix in names.items():
        key = 'FRT_' + suffix + '.shader'
        if key not in entries:
            raise ValueError('Missing prototype menu texture ' + slot)
        result[slot] = _decode(bank, _source(bank, entries[key]))
    return result


def _labels(elf, text, may):
    result = {slot: _string(elf, offset, 64) for slot, offset in _LABELS[may].items()}
    result.update(_strings(text, {0x42b43977: 'select_map', 0x240b9c46: 'select_mission'}))
    return result


def _strings(text, names, *, global_table=False):
    result = {}
    if not 16 <= len(text) <= 1024*1024:
        raise ValueError('Invalid menu language table')
    end, length, count = struct.unpack_from('<III', text)
    if end != len(text)-4 or length != end-4 or not 0 < count <= 4096:
        raise ValueError('Invalid menu language header')
    pos = 12
    for _ in range(count):
        if pos+8 > end:
            raise ValueError('Truncated menu language table')
        size, key = struct.unpack_from('<II', text, pos)
        pos += 8
        if not 2 <= size <= 4096 or size % 2 or pos+size > end or text[pos+size-2:pos+size] != b'\0\0':
            raise ValueError('Invalid menu language entry')
        if key in names:
            value = text[pos:pos+size-2].decode('utf-16le')
            if not value.isprintable() or not 0 < len(value) < 64 or names[key] in result:
                raise ValueError('Invalid menu label')
            result[names[key]] = value
        pos += size
    if global_table:
        # GlobalLanguage has an additional localized audio lookup after the text.
        if pos+12 > len(text):
            raise ValueError('Truncated Roll Call audio lookup')
        clips, _, size = struct.unpack_from('<III', text, pos)
        if clips != 1 or pos+12+size != len(text) or not size or text[-1]:
            raise ValueError('Invalid Roll Call audio lookup')
    elif pos != end:
        raise ValueError('Invalid menu language boundary')
    if not all(name in result for name in names.values()):
        raise ValueError('Incomplete prototype menu labels')
    return result


def may_messages(iso):
    """May 0x1088b0 creates HUD cards from GlobalLanguage text keys."""
    path = Path(iso).absolute()
    unlinked(path, root=path.parent)
    disc = rc.Ps2Disc.__new__(rc.Ps2Disc)
    disc._iso_size = path.stat().st_size
    with path.open('rb') as handle:
        files, _ = disc._iso_files(handle, root_files=True)
        try:
            index = disc._slice(handle, *files['game.dir'])
            if hashlib.sha256(index).hexdigest() != rc.MAY_DIRECTORY:
                raise ValueError('Wrong May HUD disc revision')
            base, size = files['game.wad']
            off, length = rc.directory(index, size)['globallanguage.lst.wad']
            data = disc._slice(handle, base+off, length)
            if hashlib.sha256(data).hexdigest() != 'c45040c72773f9f418511f866063670d7edb416f47bfd5087272d9a15ad1b389':
                raise ValueError('Damaged May HUD language resource')
            text = rc.resources(data)['ENGLISH\\global.txt']
        except KeyError as error:
            raise ValueError('Missing May HUD language resource') from error
    return _strings(text, {0xed3a8ca5: 0, 0x6801d392: 1, 0xb017b6e0: 2, 0x7c3d07f7: 7,
                           0x82c860f9: 8, 0x267efd77: 9, 0x82903cf1: 10}, global_table=True)


def read_frontend(iso, *, may=False):
    """Return named (width, height, RGBA8) images and display strings for one edition."""
    path = Path(iso).absolute()
    unlinked(path, root=path.parent)
    if not path.is_file():
        raise ValueError('Choose a Roll Call prototype ISO')
    disc = rc.Ps2Disc.__new__(rc.Ps2Disc)
    disc._iso_size = path.stat().st_size
    with path.open('rb') as handle:
        files, boot = disc._iso_files(handle, root_files=True)
        try:
            elf = disc._slice(handle, *files['slps_000.00'])
            index = disc._slice(handle, *files['game.dir'])
            if (hashlib.sha256(boot).hexdigest() != rc.BOOT or
                    hashlib.sha256(elf).hexdigest() != (rc.MAY_ELF if may else rc.OCTOBER_ELF) or
                    hashlib.sha256(index).hexdigest() != (rc.MAY_DIRECTORY if may else rc.OCTOBER_DIR)):
                raise ValueError('Wrong Roll Call menu disc revision')
            base, size = files['game.wad']
            entries = rc.directory(index, size)
            def member(name, digest):
                offset, length = entries[name]
                data = disc._slice(handle, base + offset, length)
                if hashlib.sha256(data).hexdigest() != digest:
                    raise ValueError('Damaged prototype menu resource ' + name)
                return data
            ape = member('frontend.lst.ape', _HASHES[may][0])
            language = member('frontendlanguage.lst.wad', _HASHES[may][1])
            english = rc.resources(language)['ENGLISH\\frontend.txt']
        except KeyError as error:
            raise ValueError('Missing prototype menu resources') from error
    bank, _ = rc.decode_may_bank(ape) if may else rc.decode_bank(ape)
    return _images(bank, may), _labels(elf, english, may)


def write_menu(iso, may, target):
    """Write the original title and level-select artwork into the native RGBA8 atlas."""
    images, _ = read_frontend(iso, may=may)
    layout = [
        ('title', 0, 0, 512, 512),
        ('globe' if may else 'select', 512, 0, 512, 512),
        ('logo', 0, 512, 512, 256),
        ('start', 512, 512, 64, 64),
        ('glow', 576, 512, 64, 64),
    ]
    if not may:
        layout.append(('select_text', 512, 576, 256, 32))
    atlas = bytearray(1024 * 1024 * 4)
    for slot, x, y, w, h in layout:
        width, height, rgba = images[slot]
        if (width, height) != (w, h) or len(rgba) != w*h*4:
            raise ValueError('Invalid prototype menu texture size')
        for row in range(h):
            start = ((y+row)*1024 + x)*4
            atlas[start:start+w*4] = rgba[row*w*4:(row+1)*w*4]
    with Path(target).open('xb') as stream:
        stream.write(atlas)
    return hashlib.sha256(atlas).hexdigest()
