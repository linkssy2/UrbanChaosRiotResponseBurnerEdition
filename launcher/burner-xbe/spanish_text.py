"""Build Spanish level text from the user's ISO; the bundle contains no archives."""
from pathlib import Path
import hashlib
import json
import re
import struct
import zlib
from shader_seed import unlinked

FILES = tuple(sorted(f'{n}-01.ent' for n in
                     (1, 2, 3, 4, 5, 6, 8, 9, 11, 12, 13, 21, 22, 23, 24, 25,
                      26, 40, 41, 42, 43, 44, 45, 46, 47, 48, 99)))
ARCHIVE_LIMIT = 64 * 1024 * 1024
TEXT_LIMIT = 16 * 1024 * 1024


def _unique(items):
    result = {}
    for key, value in items:
        if key in result:
            raise ValueError('Duplicate Spanish bundle field.')
        result[key] = value
    return result


def load_bundle(path, *, root=None, custom=False):
    path = Path(path).absolute()
    unlinked(path, root=root)
    if not path.is_file() or not 0 < path.stat().st_size <= 8 * 1024 * 1024:
        raise ValueError('The included Spanish text bundle is missing or damaged.')
    bundle = json.loads(path.read_text(encoding='utf-8-sig' if custom else 'utf-8'), object_pairs_hook=_unique)
    if (not isinstance(bundle, dict) or set(bundle) != {'format', 'files'} or
            type(bundle['format']) is not int or bundle['format'] != 1 or
            not isinstance(bundle['files'], list) or len(bundle['files']) != len(FILES)):
        raise ValueError('Unsupported Spanish text bundle.')
    names = []
    required = {'file', 'source_size', 'source_sha256', 'changes'}
    complete = required | {'size', 'sha256'}
    for item in bundle['files']:
        if not isinstance(item, dict) or (set(item) != complete and not (custom and set(item) == required)):
            raise ValueError('Invalid Spanish file record.')
        if item['file'] not in FILES:
            raise ValueError('Invalid Spanish archive name.')
        names.append(item['file'])
        for key in ('source_size', 'size'):
            if key not in item:
                continue
            if type(item[key]) is not int or not 0xC8 < item[key] <= ARCHIVE_LIMIT:
                raise ValueError('Invalid Spanish archive size.')
        for key in ('source_sha256', 'sha256'):
            if key not in item:
                continue
            if not isinstance(item[key], str) or not re.fullmatch('[0-9a-f]{64}', item[key]):
                raise ValueError('Invalid Spanish archive identity.')
        if not isinstance(item['changes'], list) or len(item['changes']) > 20000:
            raise ValueError('Invalid Spanish string list.')
        previous = -1
        for change in item['changes']:
            if (not isinstance(change, list) or len(change) != 2 or
                    type(change[0]) is not int or not previous < change[0] < TEXT_LIMIT or
                    not isinstance(change[1], str) or '\0' in change[1] or
                    len(change[1]) > 65535):
                raise ValueError('Invalid Spanish string replacement.')
            # Latin-1 preserves the game's bytecode values in the 0x80-0x9f range.
            change[1].encode('latin1')
            previous = change[0]
    if tuple(names) != FILES:
        raise ValueError('The Spanish bundle must contain each level exactly once.')
    return bundle


def _entry(data, name):
    if len(data) < 0xC8:
        raise ValueError('Invalid original level archive.')
    directory_size, count = struct.unpack_from('<II', data, 0xC0)
    end = 0xC4 + directory_size
    if not 0xC8 <= end <= len(data) or not 0 < count <= 100000:
        raise ValueError('Invalid level directory bounds.')
    cursor = 0xC8
    found = None
    for _ in range(count):
        if cursor + 2 > end:
            raise ValueError('Truncated level directory.')
        length = struct.unpack_from('<H', data, cursor)[0]
        cursor += 2
        if not length or cursor + length + 16 > end:
            raise ValueError('Invalid level entry bounds.')
        entry_name = data[cursor:cursor + length].rstrip(b'\0').decode('latin1')
        cursor += length
        offset, size, packed = struct.unpack_from('<III', data, cursor)
        if packed and (offset < end or offset + packed > len(data)):
            raise ValueError('Level entry extends outside archive.')
        if entry_name == name:
            if found is not None or not 0 < size <= TEXT_LIMIT or not packed:
                raise ValueError('Invalid original text entry.')
            decoder = zlib.decompressobj()
            text = decoder.decompress(data[offset:offset + packed], size + 1)
            if (len(text) != size or not decoder.eof or decoder.unused_data or
                    decoder.unconsumed_tail):
                raise ValueError('Invalid original text stream.')
            found = (cursor, text)
        cursor += 16
    if cursor != end or found is None:
        raise ValueError('Missing original level text.')
    return found


def frontend_labels(original_path, translated_path, *, root):
    """Reuse unambiguous original menu translations for matching PC labels."""
    def labels(path):
        path = Path(path).absolute()
        unlinked(path, root=root)
        if not path.is_file() or not 0 < path.stat().st_size <= ARCHIVE_LIMIT:
            return {}
        _, data = _entry(path.read_bytes(), '99-01.exttxt')
        languages, version, keys, lookups, texts, audio, count = struct.unpack_from('<HH5I', data)
        width = keys + lookups + texts + audio
        if (not 0 < languages <= 16 or version != 32 or not 0 < count <= 4096 or
                keys != 56 * count or lookups % 12 or len(data) != 24 + languages * width):
            return {}
        bank = data[24:24 + width]
        result = {}
        for pos in range(0, keys, 56):
            key = bank[pos:pos + 40].split(b'\0', 1)[0]
            if not key.startswith(b'newfrontend-'):
                continue
            start = struct.unpack_from('<I', bank, pos + 52)[0]
            if key in result or bank[pos + 49] != 1 or start % 12 or start + 12 > lookups:
                result[key] = None
                continue
            offset = struct.unpack_from('<I', bank, keys + start)[0]
            begin = keys + lookups + offset
            end = bank.find(b'\0', begin, min(begin + 257, keys + lookups + texts))
            if end <= begin:
                continue
            label = bank[begin:end].decode('latin1')
            if label.isprintable() and label.strip() and not any(c in label for c in '%{}#'):
                result[key] = label
        return result

    try:
        original, translated = labels(original_path), labels(translated_path)
    except (OSError, ValueError, struct.error, zlib.error):
        return {}
    matches = {}
    for key, source in original.items():
        target = translated.get(key)
        if not source or not target or source.casefold() == target.casefold():
            continue
        # The PC menus use several capitalizations of the same Xbox label.
        aliases = {source.title(): target.title(), source.capitalize(): target.capitalize(),
                   source.upper(): target.upper(), source: target}
        for name, value in aliases.items():
            if matches.setdefault(name, value) != value:
                matches[name] = None
    return {name: value for name, value in matches.items() if value}


def _translate(original, changes):
    if len(original) < 24:
        raise ValueError('Truncated original text bank.')
    header = list(struct.unpack_from('<HH5I', original))
    languages, version, keys, lookups, texts, audio, count = header
    width = keys + lookups + texts + audio
    if (not 0 < languages <= 16 or version != 32 or not count or
            keys != count * 56 or lookups % 12 or not width or
            len(original) != 24 + languages * width):
        raise ValueError('Unsupported original text bank.')
    bank = original[24:24 + width]
    table = bytearray(bank[:keys + lookups])
    replacements = {at: value.encode('latin1') for at, value in changes}
    used, names = set(), set()
    text = bytearray()
    for index in range(count):
        record = bank[index * 56:(index + 1) * 56]
        key = record[:40].split(b'\0')[0]
        variants = record[49]
        start = struct.unpack_from('<I', record, 52)[0]
        if not key or key in names or start % 12 or start + variants * 12 > lookups:
            raise ValueError('Invalid original text key or variant range.')
        names.add(key)
        for variant in range(variants):
            at = keys + start + variant * 12
            offset = struct.unpack_from('<I', bank, at)[0]
            if offset >= texts:
                raise ValueError('Original text offset outside bank.')
            begin = keys + lookups + offset
            end = bank.find(b'\0', begin, keys + lookups + texts)
            if end < 0:
                raise ValueError('Unterminated original text.')
            value = replacements.get(at, bank[begin:end])
            if at in replacements:
                used.add(at)
            struct.pack_into('<I', table, at, len(text))
            text.extend(value + b'\0')
            if len(text) > TEXT_LIMIT:
                raise ValueError('Spanish text exceeds the bank limit.')
    if used != replacements.keys():
        raise ValueError('Spanish replacement does not match an original text slot.')
    new_width = max(texts, len(text))
    if 24 + languages * (width - texts + new_width) > TEXT_LIMIT:
        raise ValueError('Translated text bank exceeds the size limit.')
    header[4] = new_width
    result = bytearray(struct.pack('<HH5I', *header))
    result.extend(table + text + bytes(new_width - len(text)) + bank[keys + lookups + texts:])
    # Every audio block and non-English language is retained from the user's ISO.
    for index in range(1, languages):
        bank = original[24 + index * width:24 + (index + 1) * width]
        result.extend(bank[:keys + lookups + texts] + bytes(new_width - texts) +
                      bank[keys + lookups + texts:])
    return bytes(result)


def build(original_game_directory, bundle_path, output_directory, cancel=None, *,
          source_root=None, bundle_root=None, output_root=None, custom=False):
    """Create a fresh staging folder; the caller owns atomic installation/rollback."""
    bundle = load_bundle(bundle_path, root=bundle_root, custom=custom)
    original_game_directory = Path(original_game_directory).absolute()
    output_directory = Path(output_directory).absolute()
    unlinked(original_game_directory, root=source_root)
    unlinked(output_directory, root=output_root)
    output_directory.mkdir(parents=True, exist_ok=False)
    result = []
    for item in bundle['files']:
        if cancel:
            cancel()
        path = original_game_directory / item['file']
        unlinked(path, root=source_root)
        if not path.is_file() or path.stat().st_size != item['source_size']:
            raise ValueError('Spanish requires the supported, unmodified Xbox ISO files.')
        original = path.read_bytes()
        if hashlib.sha256(original).hexdigest() != item['source_sha256']:
            raise ValueError('Spanish requires the supported, unmodified Xbox ISO files.')
        cursor, bank = _entry(original, Path(item['file']).stem + '.exttxt')
        translated = _translate(bank, item['changes'])
        packed = zlib.compress(translated, 9)
        archive = bytearray(original)
        struct.pack_into('<III', archive, cursor, len(original), len(translated), len(packed))
        archive.extend(packed)
        identity = {'file': item['file'], 'size': len(archive), 'sha256': hashlib.sha256(archive).hexdigest()}
        if len(archive) > ARCHIVE_LIMIT:
            raise ValueError('Translated archive exceeds the size limit.')
        if not custom and (len(archive) != item['size'] or identity['sha256'] != item['sha256']):
            raise ValueError('Spanish text verification failed; no installed files were replaced.')
        if cancel:
            cancel()
        (output_directory / item['file']).write_bytes(archive)
        result.append(identity)
    (output_directory / 'manifest.txt').write_text(
        ''.join(f"{item['file']} {item['size']}\n" for item in result), encoding='ascii')
    return result
