"""Text-only Spanish reconstruction, corruption rejection, and source preservation."""
from pathlib import Path
import copy
import hashlib
import json
import shutil
import stat
import struct
import sys
import tempfile
import zlib
from types import SimpleNamespace
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parent))
import spanish_text as spanish
import custom_translations as custom
import import_game as worker


def digest(data):
    return hashlib.sha256(data).hexdigest()


def text_bank():
    key = bytearray(56)
    key[:5] = b'hello'
    key[49] = 2
    lookup = struct.pack('<6I', 0, 17, 23, 6, 29, 31)
    text = b'Hello\0Keep\0'
    audio = b'VOICE'
    bank = bytes(key) + lookup + text + audio
    return struct.pack('<HH5I', 4, 32, 56, 24, len(text), len(audio), 1) + bank * 4


def expected_bank():
    original = text_bank()
    translated = b'Hola, se\xf1or\x81\0Keep\0'
    width = len(translated)
    old_bank = original[24:]
    table = bytearray(old_bank[:80])
    struct.pack_into('<I', table, 68, translated.index(b'Keep'))
    english = original[24:24 + 56 + 24 + 11 + 5]
    return (struct.pack('<HH5I', 4, 32, 56, 24, width, 5, 1) +
            table + translated + b'VOICE' +
            (english[:-5] + bytes(width - 11) + b'VOICE') * 3)


def archive(name, bank=None):
    bank = text_bank() if bank is None else bank
    text = zlib.compress(bank)
    untouched = zlib.compress(b'unrelated texture bytes')
    names = [name.replace('.ent', '.exttxt').encode('ascii') + b'\0', b'unchanged.dds\0']
    end = 0xC8 + sum(2 + len(n) + 16 for n in names)
    result = bytearray(0xC8)
    struct.pack_into('<II', result, 0xC0, end - 0xC4, 2)
    cursor = None
    for n, offset, size, packed in (
            (names[0], end, len(bank), len(text)),
            (names[1], end + len(text), 23, len(untouched))):
        result.extend(struct.pack('<H', len(n)) + n)
        if cursor is None:
            cursor = len(result)
        result.extend(struct.pack('<4I', offset, size, packed, 0))
    result.extend(text + untouched)
    expected = bytearray(result)
    packed = zlib.compress(expected_bank(), 9)
    struct.pack_into('<III', expected, cursor, len(result), len(expected_bank()), len(packed))
    expected.extend(packed)
    return bytes(result), bytes(expected)


def fails(operation):
    try:
        operation()
    except (ValueError, OSError, UnicodeError):
        return
    raise AssertionError('Damaged input was accepted')


with tempfile.TemporaryDirectory(prefix='spanish-text-test-') as directory:
    root = Path(directory)
    def menu_file(name, rows):
        keys, lookups, strings = bytearray(), bytearray(), bytearray()
        for key, label in rows:
            keys.extend(struct.pack('<40s9xB2xI', key, 1, len(lookups)))
            lookups.extend(struct.pack('<III', len(strings), 0, 0))
            strings.extend(label + b'\0')
        header = struct.pack('<HH5I', 1, 32, len(keys), len(lookups), len(strings), 0, len(rows))
        path = root / name
        path.write_bytes(archive('99-01.ent', header + keys + lookups + strings)[0])
        return path

    original_menu = menu_file('original.ent', [
        (b'newfrontend-createprofile-1', b'Create Profile'), (b'newfrontend-pause', b'Pause'),
        (b'newfrontend-a', b'Back'), (b'newfrontend-b', b'Back'), (b'newfrontend-c', b'Continue'),
        (b'newfrontend-d', b'Start'), (b'newfrontend-e', b'Quit'), (b'hud-mode', b'Mode')])
    translated_menu = menu_file('custom.ent', [
        (b'newfrontend-e', b'Quit'), (b'newfrontend-d', b'Iniciar %s'),
        (b'newfrontend-c', b'\x80Continuar'), (b'newfrontend-b', b'Retornar'),
        (b'newfrontend-a', b'Voltar'), (b'hud-mode', b'Modo'),
        (b'newfrontend-createprofile-1', b'Criar Usu\xe1rio')])
    assert spanish.frontend_labels(original_menu, translated_menu, root=root) == {
        'CREATE PROFILE': 'CRIAR USUÁRIO', 'Create Profile': 'Criar Usuário',
        'Create profile': 'Criar usuário'}
    assert not spanish.frontend_labels(original_menu, root / 'missing.ent', root=root)
    translated_menu.write_bytes(b'damaged')
    assert not spanish.frontend_labels(original_menu, translated_menu, root=root)

    source = root / 'original'
    source.mkdir()
    records, targets, originals = [], {}, {}
    for name in spanish.FILES:
        data, target = archive(name)
        (source / name).write_bytes(data)
        originals[name] = data
        targets[name] = target
        records.append({'file': name, 'source_size': len(data), 'source_sha256': digest(data),
                        'size': len(target), 'sha256': digest(target),
                        'changes': [[56, 'Hola, se\u00f1or\u0081']]})
    bundle = {'format': 1, 'files': records}
    path = root / 'text.json'
    def write(value):
        path.write_text(json.dumps(value), encoding='utf-8')
    write(bundle)
    output = root / 'translated'
    generated = spanish.build(source, path, output)
    assert len(generated) == 27
    for item in generated:
        assert (output / item['file']).read_bytes() == targets[item['file']]
        assert (source / item['file']).read_bytes() == originals[item['file']]
    assert (output / 'manifest.txt').read_text() == ''.join(
        f"{r['file']} {r['size']}\n" for r in records)
    fails(lambda: spanish.build(source, path, output))
    assert (output / records[0]['file']).read_bytes() == targets[records[0]['file']]

    original_stat = Path.lstat
    def mapped_ancestor(value, *args, **kwargs):
        if value == root.parent:
            return SimpleNamespace(st_mode=stat.S_IFDIR,
                                   st_file_attributes=stat.FILE_ATTRIBUTE_REPARSE_POINT)
        return original_stat(value, *args, **kwargs)
    with patch.object(Path, 'lstat', mapped_ancestor):
        # Developer tools keep their strict default; runtime scopes trust explicitly.
        fails(lambda: spanish.load_bundle(path))
        mapped_output = root / 'mapped-translated'
        spanish.build(source, path, mapped_output, source_root=root,
                      bundle_root=root, output_root=root)
        assert all((mapped_output / name).read_bytes() == target for name, target in targets.items())

    mutations = [
        lambda b: b.update(format=True),
        lambda b: b['files'].pop(),
        lambda b: b['files'][0].update(file='../outside.ent'),
        lambda b: b['files'][0].update(file=b['files'][1]['file']),
        lambda b: b['files'][0].update(source_size=spanish.ARCHIVE_LIMIT + 1),
        lambda b: b['files'][0].update(sha256='invalid'),
        lambda b: b['files'][0].update(changes=[[56, 'broken\0text']]),
        lambda b: b['files'][0].update(changes=[[56, '\u1000']]),
        lambda b: b['files'][0].update(changes=[[True, 'invalid']]),
        lambda b: b['files'][0].update(changes=[[56, 'a'], [56, 'b']]),
        lambda b: b['files'][0].update(changes=[[spanish.TEXT_LIMIT, 'a']]),
    ]
    for mutate in mutations:
        value = copy.deepcopy(bundle)
        mutate(value)
        write(value)
        fails(lambda: spanish.load_bundle(path))
    path.write_text('{"format":1,"format":1,"files":[]}', encoding='utf-8')
    fails(lambda: spanish.load_bundle(path))

    for index, field in enumerate(('source_sha256', 'sha256')):
        value = copy.deepcopy(bundle)
        value['files'][0][field] = '0' * 64
        write(value)
        fails(lambda: spanish.build(source, path, root / f'bad-hash-{index}'))
    value = copy.deepcopy(bundle)
    value['files'][0]['changes'] = [[57, 'wrong lookup']]
    write(value)
    fails(lambda: spanish.build(source, path, root / 'bad-slot'))
    write(bundle)
    def cancel():
        raise ValueError('Cancelled')
    fails(lambda: spanish.build(source, path, root / 'cancelled', cancel))
    assert not list((root / 'cancelled').iterdir())
    for name, data in originals.items():
        assert (source / name).read_bytes() == data
    fails(lambda: spanish._entry(b'bad', 'x.exttxt'))
    damaged = bytearray(text_bank())
    struct.pack_into('<I', damaged, 24 + 52, 0xFFFFFFFC)
    fails(lambda: spanish._translate(bytes(damaged), []))

    # Issue 44. Existing 27-archive packs and editable text-only packs coexist.
    data = root / 'GameData'
    translations = custom.directory(data, create=True)
    shutil.copytree(source, data / 'installed/game_files')
    pt = translations / 'pt-br'
    shutil.copytree(output, pt)
    raw = pt / 'manifest.txt'
    raw.write_bytes(b'\xef\xbb\xbf' + raw.read_text().replace('\n', '\r\n').encode('ascii'))
    original_manifest = raw.read_bytes()
    index = translations / '.custom-languages.txt'
    config = translations.parent / 'settings.toml'
    config.write_text('fps_cap = 120\n')
    for reserved in ('es-zarf', 'es-voices', '.previous-es-zarf-old'):
        (translations / reserved).mkdir()
    with patch.object(worker, 'spanish_bundle', return_value=None):
        pt_id = 1133320416
        assert worker.language_settings(data)['custom_languages'] == {'pt-br': pt_id}
        assert not index.exists()
        assert worker.language_settings(data, 'PT-BR')['language'] == pt_id
        assert index.read_bytes() == b'1133320416 pt-br raw\n'
        pc = pt / 'pc.json'
        ui = translations / '.custom-ui-1133320416.txt'
        for bad in ('{"key":null}', '{"key":"x\\ny"}', '{"k":"a","k":"b"}', '{"Also used by %s.":"broken"}'):
            pc.write_text(bad)
            fails(lambda: worker.language_settings(data, pt_id))
            assert pc.read_text() == bad
        pc.write_text('{"PROFILE NAME":"NOME DO PERFIL"}', encoding='utf-8')
        worker.language_settings(data, pt_id)
        assert ui.read_bytes() == b'PROFILE NAME\tNOME DO PERFIL\n'
        pc.unlink()
        worker.language_settings(data, pt_id)
        assert not ui.read_bytes()
        saved = config.read_bytes()
        assert b'fps_cap = 120' in saved
        other = translations / 'fr-ca'
        other.mkdir()
        local = other / 'text.json'
        editable = copy.deepcopy(bundle)
        for record in editable['files']:
            del record['size'], record['sha256']
            record['changes'] = [[56, 'Miss\u00e3o conclu\u00edda']]
        local.write_text(json.dumps(editable), encoding='utf-8')
        assert worker.language_settings(data)['language'] == pt_id
        assert not (other / '.generated').exists()
        state = worker.language_settings(data, 1171357212)
        assert state['custom_languages'] == {'fr-ca': 1171357212, 'pt-br': pt_id}
        generated = other / '.generated/1-01.ent'
        assert b'Miss\xe3o conclu\xedda' in spanish._entry(generated.read_bytes(), '1-01.exttxt')[1]
        with patch.object(spanish, 'build', side_effect=AssertionError('unexpected rebuild')):
            assert not custom.discover(data, prepare=True)[1]
        generated.write_bytes(b'corrupt')
        assert not custom.discover(data, prepare=True)[1]
        assert b'Miss\xe3o conclu\xedda' in spanish._entry(generated.read_bytes(), '1-01.exttxt')[1]
        local.write_text(json.dumps(bundle), encoding='utf-8')
        assert not custom.discover(data, prepare=True)[1]
        assert generated.read_bytes() == targets['1-01.ent']
        assert worker.language_settings(data, 'pt-br')['language'] == pt_id
        assert config.read_bytes() == saved
        for bad in (b'../outside.ent 250\n', original_manifest + b'1-01.ent 250\n',
                    original_manifest.replace(b'\r\n', b'\r\n\r\n', 1),
                    original_manifest.replace(b'1-01.ent ', b'1-01.ent 9', 1), b'x' * 8193):
            raw.write_bytes(bad)
            fails(lambda: worker.language_settings(data, pt_id))
            assert worker.language_settings(data)['language'] == 0
            assert config.read_bytes() == saved and b'pt-br' not in index.read_bytes()
        raw.write_bytes(original_manifest)
        (pt / '1-01.ent').write_bytes(bytes(len(targets['1-01.ent'])))
        fails(lambda: worker.language_settings(data, pt_id))
        (pt / '1-01.ent').write_bytes(targets['1-01.ent'])
        with patch.object(custom, 'language_id', return_value=pt_id):
            assert not custom.discover(data)[0]
        assert worker.language_settings(data)['language'] == pt_id
        local.write_text('{}', encoding='ascii')
        assert worker.language_settings(data, 0)['translation_errors']
        assert local.read_bytes() == b'{}' and generated.read_bytes() == targets['1-01.ent']
        assert raw.read_bytes() == original_manifest
        assert all((pt / n).read_bytes() == contents for n, contents in targets.items())
        assert all((data / 'installed/game_files' / n).read_bytes() == v for n, v in originals.items())
    print('PASS custom raw and JSON packs, stable IDs, validation, cache repair, fallback and preservation')

print('Spanish bundle: 27 reconstructed archives, untouched voices/languages/resources, '
      'source preservation, existing output protection, cancellation and corruption checks passed')
