"""Read verified October Roll Call archives and convert the prototypes' collision and spawn records."""
from pathlib import Path, PureWindowsPath
import hashlib
import math
import os
import struct
import zlib

from ps2_audio import Ps2Disc
from roll_call_ape import decode_bank as decode_may_bank, decompress
from shader_seed import unlinked

OCTOBER_ELF = '6d937f163af716e52529a2e9b7c69eba27d13d9c2cee4c0f610cd0220a37b1d4'
OCTOBER_DIR = 'b5106463f22f563de6c38acaccbbc43091d55233d100115c9ef78bcd67c04f4b'
BOOT = '0be8565aff5ad03f4f523e1363b747d0d5eeb18756cdeba4459e0b61dd113ee7'
# SHA-256 of each APE followed by its WAD. The pinned directory fixes the split.
PAIRS = {
    '0-99.geo': 'f9997502c13310926dda7b6f3e831be8f3afb0416fbb6ec220e91f00ab40bda8',
    '0-99.ent': '0e165aa4b7e25fb101d8934f844d5978b881c664e5254f8d6eaa7bc023790f83',
    '1-01.geo': 'c07af46897b6874a186bc2960745525534a53428d397a0ec009ba0bc5c5f172c',
    '1-01.ent': '4501414900762d913608dc67c2d49d2cec506ebc1f7bd05f4b423f7758e3d87d',
    '2-01.geo': '0c2f5bbb69f9f19f76f017c8567db591fec6db321b9f46193f087277c39631e5',
    '2-01.ent': 'c3dc68d7fa4abe645559121cdb50081d81b6a57b1186de47dc999da6abca8799',
    '3-01.geo': '4cd0bd8d0f0f8a2a50afa41af4b1bf83050f798d261b004962aa913885151266',
    '3-01.ent': '7cdb5be4f45fd6d2ec0628e22df850b47559a8bb016168b70d77b1d88b64e194',
    '4-01.geo': '64881ec9381b092f279f09154d2c7de9563adb3efa65e3f3f2ffcaa0c2269f66',
    '4-01.ent': 'c189d8f2aa50da29f642709edc6d5b78379f742f1c84a2e7896d90c909f2d9e2',
    '12-01.geo': '55f971099e939d3a640777f3a05e68a9c7a63d0da864025983403e20b6558a22',
    '12-01.ent': 'beb2129cbb386250ac1953ba3dcd31ddfb79f7c509a228f780dccc32deb36d6d',
    '30-01.geo': '77c77a314050b52d07320bd21fda6cd8f8da82febf40fe1f86c9829f47f53786',
    '30-01.ent': 'cbde8b85f9ff7556800302fb53179fd4d8712d47c0a029aed39d45cfa404c45b',
    '31-01.geo': 'faf367e2a71e26be84edaa0495d7ec9a2c80a6c0c38ee991fd99c19b110be1d4',
    '31-01.ent': '49aa2c979f6e7598133e79e12db2a3b753d4b5a1b10931253b4cf583abdc3192',
    '41-01.geo': '4b417bbd84215e5717b3c79ee980c491f6cebfd8b73c3c9a4e6ae87855859054',
    '41-01.ent': '1f74b1ec752c6ed0cbc9f55fe80fff9b68d51553cb2f084bcd0bfe879857ce50',
    '42-01.geo': '20660e762e88ae2dd384103d623df99da5963f9467eb8157ddcde994409a51e7',
    '42-01.ent': '35b820a0858e8a5c1c6f01e357fcd2d223dafebe1563c824242bb300a8c92e45',
}
MAPS = tuple(key[:-4] for key in PAIRS if key.endswith('.geo'))

MAY_DIRECTORY = '186ed998f25a393625197743da87eccf319b3810def023b693df7ccf33ac381c'
MAY_PAIRS = {
    '2-01.geo': '1db34536d4ea09ff133175c8b83377ae883e1455d0bd46d094610301264b6b34',
    '2-01.ent': '48a1069560c8b37a522c1e74cefac50a227fde429a08480b606f6b695d7bc033',
}
MAY_ELF = '08406db0b6e7b8b7ab3a359c282c9815186542e5a5b0758dcc6ae429a51573a4'
LIMIT = 64 * 1024 * 1024


def name(raw):
    value = raw.decode('ascii')
    path = PureWindowsPath(value)
    if not value or path.root or path.drive or any(p in ('', '.', '..') for p in value.replace('\\', '/').split('/')) or any(ord(c) < 32 for c in value) or ':' in value:
        raise ValueError('Unsafe resource name')
    return value


def directory(data, total):
    if len(data) < 4:
        raise ValueError('Truncated directory')
    count, = struct.unpack_from('<I', data)
    if not 0 < count <= 4096 or len(data) != 4 + count * 72:
        raise ValueError('Unsupported prototype directory')
    result, end = {}, 0
    for i in range(count):
        raw, size, offset = struct.unpack_from('<64sII', data, 4+i*72)
        if b'\0' not in raw:
            raise ValueError('Unterminated name')
        key = name(raw.split(b'\0')[0]).lower()
        if key in result or not 0 < size <= LIMIT or offset != (end+2047)//2048*2048 or offset+size > total:
            raise ValueError('Invalid member extent')
        result[key] = (offset, size)
        end = offset+size
    if (end+2047)//2048*2048 != total:
        raise ValueError('Unexpected WAD length')
    return result


def resources(data):
    if len(data) < 8 or len(data) > LIMIT:
        raise ValueError('Invalid resource archive size')
    count, = struct.unpack_from('<I', data)
    if count > 20000:
        raise ValueError('Excessive resource count')
    rows, seen, cursor = [], set(), 4
    for _ in range(count):
        if cursor+2 > len(data):
            raise ValueError('Truncated resource directory')
        length, = struct.unpack_from('<H', data, cursor)
        cursor += 2
        if not 0 < length <= 1024 or cursor+length+4 > len(data):
            raise ValueError('Invalid resource name extent')
        # Original virtual keys include developer drive paths; never use as output paths.
        key = data[cursor:cursor+length].decode('ascii'); cursor += length
        if any(ord(c) < 32 for c in key):
            raise ValueError('Invalid virtual resource key')
        offset, = struct.unpack_from('<I', data, cursor); cursor += 4
        if key.lower() in seen:
            raise ValueError('Duplicate resource')
        seen.add(key.lower()); rows.append((key, offset))
    if data[cursor:cursor+4] != b'WAD>' or (rows and rows[0][1] != cursor+4):
        raise ValueError('Invalid resource payload start')
    if not rows and len(data) != cursor+4:
        raise ValueError('Unexpected empty archive payload')
    result, total = {}, 0
    for i, (key, start) in enumerate(rows):
        end = rows[i+1][1] if i+1 < len(rows) else len(data)
        if not cursor+4 <= start < end <= len(data) or end-start < 4:
            raise ValueError('Invalid resource range')
        size, = struct.unpack_from('<I', data, start)
        total += size
        if size > LIMIT or total > LIMIT:
            raise ValueError('Excessive expanded resource size')
        decoder = zlib.decompressobj()
        payload = decoder.decompress(data[start+4:end], size+1)
        if len(payload) != size or not decoder.eof or decoder.unused_data or decoder.unconsumed_tail:
            raise ValueError('Invalid compressed resource')
        result[key] = payload
    return result


def _pair(iso, level, kind, may):
    if level not in (('2-01',) if may else MAPS) or kind not in ('geo', 'ent'):
        raise ValueError('Unknown prototype map or bank')
    key = level + '.' + kind
    iso = Path(iso).absolute()
    unlinked(iso, root=iso.parent)
    if not iso.is_file():
        raise ValueError('Choose a Roll Call prototype ISO')
    with iso.open('rb') as handle:
        disc = Ps2Disc.__new__(Ps2Disc)
        disc._iso_size = os.fstat(handle.fileno()).st_size
        try:
            files, boot = disc._iso_files(handle, root_files=True)
            if (hashlib.sha256(boot).hexdigest() != BOOT or
                    hashlib.sha256(disc._slice(handle, *files['slps_000.00'])).hexdigest() != (MAY_ELF if may else OCTOBER_ELF)):
                raise ValueError('Wrong Roll Call prototype revision')
            index = disc._slice(handle, *files['game.dir'])
            if hashlib.sha256(index).hexdigest() != (MAY_DIRECTORY if may else OCTOBER_DIR):
                raise ValueError('Unsupported or damaged prototype directory')
            base, size = files['game.wad']
            entries = directory(index, size)

            def member(name):
                start, length = entries[name]
                return disc._slice(handle, base + start, length)

            bank, archive = member(key + '.ape'), member(key + '.wad')
        except KeyError as error:
            raise ValueError('Incomplete prototype ISO') from error
    digest = hashlib.sha256(bank)
    digest.update(archive)
    if digest.hexdigest() != (MAY_PAIRS if may else PAIRS)[key]:
        raise ValueError('Damaged prototype bank ' + key)
    return bank, resources(archive)


def read_resources(iso, level, kind='ent', *, may=False):
    """Return virtual resources without decoding the companion render bank."""
    return _pair(iso, level, kind, may)[1]


def decode_bank(bank):
    if len(bank) < 0x198 or struct.unpack_from('<4sIII', bank) != (b'BIGB', 0x188, 0x6b, 1):
        raise ValueError('Unsupported October BIGB header')
    size, reloc, compressed, fixups = struct.unpack_from('<4I', bank, 0x88)
    split = 0x198 + compressed
    if not 0 < size <= 8*1024*1024 or not 0 < reloc <= 65536 or split+fixups > len(bank):
        raise ValueError('Invalid October BIGB stream sizes')
    # Some banks contain additional streaming assets after the relocation stream.
    return decompress(bank[0x198:split], size), decompress(bank[split:split+fixups], reloc)


def read_level(iso, level, kind='geo', *, may=False):
    """Return the expanded bank, relocation stream and virtual resources."""
    bank, items = _pair(iso, level, kind, may)
    data, relocation = decode_may_bank(bank) if may else decode_bank(bank)
    return data, relocation, items


def spawn_matrices(entities):
    """Return authored checkpoint or arena starts, falling back to the test map's player."""
    if not 12 <= len(entities) <= 1024*1024:
        raise ValueError('Invalid prototype entity stream')
    version, _, layout = struct.unpack_from('<3I', entities)
    if version != 16 or layout not in (8, 11):
        raise ValueError('Unsupported prototype entity version')
    # All supported starting records follow a complete entity separator. May
    # uses record revision 9 and an asset path in its first optional string.
    for kind in (b'RestartPoint', b'PlayerSpawnPoint', b'Mainplayer'):
        marker = b'[--]' + struct.pack('<II', 9 if layout == 8 else 11, len(kind)+1) + kind + b'\0'
        matrices = []
        start = 0
        while (at := entities.find(marker, start)) >= 0:
            start = at + len(marker)
            for _ in range(2):
                if start+4 > len(entities):
                    raise ValueError('Truncated spawn record')
                length, = struct.unpack_from('<I', entities, start)
                start += 4 + length
                if length > 1024 or start > len(entities) or (length and entities[start-1]):
                    raise ValueError('Invalid spawn string')
            if start+68 > len(entities) or len(matrices) >= 64:
                raise ValueError('Invalid spawn records')
            enabled, *matrix = struct.unpack_from('<I16f', entities, start)
            if enabled != 1 or matrix[3::4] != [0, 0, 0, 1] or not all(math.isfinite(v) for v in matrix):
                raise ValueError('Invalid spawn matrix')
            matrices.append(tuple(matrix))
            start += 68
        if matrices:
            return tuple(matrices)
    raise ValueError('No supported prototype spawn')


def collision_triangles(data, *, may=False, surfaces=None):
    """Convert .geohk indexed triangles from Havok metres XZY to render cm XYZ."""
    if len(data) > 2*1024*1024:
        raise ValueError('Excessive prototype collision size')
    cursor = 0

    def take(size):
        nonlocal cursor
        cursor += size
        if cursor > len(data):
            raise ValueError('Truncated prototype collision data')
        return data[cursor-size:cursor]

    def count(limit):
        value, = struct.unpack('<I', take(4))
        if value > limit:
            raise ValueError('Invalid prototype collision count')
        return value

    fmt = '<III' if may else '<HHH'
    result = []
    for _ in range(count(128)):
        for _ in range(count(256)):
            if count(1):
                points = []
                for x, z, y in struct.iter_unpack('<3f', take(count(65535)*12)):
                    if not all(math.isfinite(v) for v in (x, y, z)):
                        raise ValueError('Invalid collision position')
                    points.append((x*100, y*100, z*100))
                indices = count(65535)
                if not indices or indices % 3 or len(result)+indices//3 > 32768:
                    raise ValueError('Invalid prototype triangle count')
                for a, b, c in struct.iter_unpack(fmt, take(indices//3 * struct.calcsize(fmt))):
                    if max(a, b, c) >= len(points):
                        raise ValueError('Invalid prototype vertex index')
                    # Swapping Y and Z changes handedness.
                    result.append((points[a], points[c], points[b]))
                materials = count(256)
                # Both versions pack the game surface above the Havok flags.
                # Keep one ID per face in the exact order used for ray tests.
                kinds = [word >> 12 for word, in struct.iter_unpack('<I', take(materials * 4))]
                if count(65535) != indices//3:
                    raise ValueError('Invalid prototype triangle materials')
                for i, in struct.iter_unpack('<H', take(indices//3*2)):
                    if i >= materials or kinds[i] > 255:
                        raise ValueError('Invalid prototype triangle material')
                    if surfaces is not None:
                        surfaces.append(kinds[i])
            if take(12) != bytes(12):
                raise ValueError('Unsupported prototype collision part')
    # The remaining stream contains the original PS2 acceleration structures.
    if not result or take(8) != struct.pack('<II', 1, 0xf00d5a33):
        raise ValueError('Invalid prototype collision boundary')
    return result
