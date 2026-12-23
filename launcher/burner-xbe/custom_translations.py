"""Local language packs. Only generated data belongs to the launcher."""
from pathlib import Path
import json
import os
import re
import stat
import tempfile
import uuid
import zlib

from disc import sha
from shader_seed import unlinked
import spanish_text as text


def language_id(name):
    # Same stable positive Int32 as the game's selector, outside the retail IDs.
    value = 2166136261
    for byte in name.lower().encode('ascii'):
        value = ((value ^ byte) * 16777619) & 0xffffffff
    return 0x40000000 | (value & 0x3fffffff)


def directory(data, create=False):
    path = data / 'xbe-runtime/translations'
    unlinked(path, root=data)
    if create:
        path.mkdir(parents=True, exist_ok=True)
    return path


def _regular(path, root, limit):
    unlinked(path, root=root)
    info = path.lstat()
    if not stat.S_ISREG(info.st_mode) or info.st_nlink != 1 or not 0 < info.st_size <= limit:
        raise ValueError('Invalid file ' + path.name)
    return info.st_size


def _archives(folder, data, verify=False):
    manifest = folder / 'manifest.txt'
    _regular(manifest, data, 8192)
    names = set()
    rows = manifest.read_bytes().removeprefix(b'\xef\xbb\xbf').decode('ascii').replace('\r\n', '\n')
    if '\r' in rows:
        raise ValueError('Use LF or CRLF line endings in manifest.txt')
    for row in rows.rstrip(' \t\n').split('\n'):
        fields = row.split()
        if (len(fields) != 2 or any(ord(c) < 32 and c != '\t' for c in row) or
                fields[0] not in text.FILES or fields[0] in names or
                not re.fullmatch('[0-9]{1,8}', fields[1], re.ASCII)):
            raise ValueError('Invalid manifest.txt entry')
        name, size = fields
        path = folder / name
        if int(size) <= 200 or _regular(path, data, text.ARCHIVE_LIMIT) != int(size):
            raise ValueError('Check the file size for ' + name)
        if verify:
            # Reject malformed archives and broken text banks before guest loading.
            _, bank = text._entry(path.read_bytes(), path.stem + '.exttxt')
            text._translate(bank, [])
        names.add(name)
    if len(names) != len(text.FILES):
        raise ValueError('manifest.txt must list all 27 level archives')


def _build(folder, data):
    source = folder / 'text.json'
    dest = folder / '.generated'
    receipt = dest / '.translation.json'
    unlinked(receipt, root=data)
    digest = sha(source)
    if dest.exists():
        # Never adopt an unrelated folder or replace user-supplied archives.
        if not receipt.is_file():
            raise ValueError('Move the existing .generated folder and retry')
        _regular(receipt, data, 8192)
        cached = json.loads(receipt.read_bytes())
        if not isinstance(cached, dict) or cached.get('format') != 1:
            raise ValueError('Invalid .generated receipt')
        if cached.get('source') == digest:
            try:
                _archives(dest, data)
                if cached.get('files') == {name: sha(dest / name) for name in text.FILES}:
                    return
            except (OSError, ValueError):
                pass
    with tempfile.TemporaryDirectory(prefix='.build-', dir=folder) as tmp:
        stage = Path(tmp) / 'pack'
        rows = text.build(data / 'installed/game_files', source, stage, source_root=data,
                          bundle_root=data, output_root=data, custom=True)
        if sha(source) != digest:
            raise ValueError('text.json changed while building')
        state = {'format': 1, 'source': digest, 'files': {r['file']: r['sha256'] for r in rows}}
        (stage / receipt.name).write_text(json.dumps(state), encoding='ascii')
        if not dest.exists():
            stage.rename(dest)
        else:
            # Commit the receipt last. An interrupted refresh is retried on launch.
            for name in (*text.FILES, 'manifest.txt', receipt.name):
                unlinked(dest / name, root=data)
                os.replace(stage / name, dest / name)


def _write_index(path, data, content):
    unlinked(path, root=data)
    if path.exists():
        if not path.is_file() or path.stat().st_nlink != 1:
            raise ValueError('Invalid translation index')
        if path.stat().st_size == len(content) and path.read_bytes() == content:
            return
    elif not content:
        return
    temporary = path.parent / ('.languages-' + uuid.uuid4().hex)
    try:
        with temporary.open('xb') as stream:
            stream.write(content)
        os.replace(temporary, path)
    finally:
        temporary.unlink(missing_ok=True)


def _pc_overrides(folder, data):
    path = folder / 'pc.json'
    unlinked(path, root=data)
    if not path.exists():
        return {}
    _regular(path, data, 512 * 1024)
    labels = json.loads(path.read_text(encoding='utf-8-sig'), object_pairs_hook=text._unique)
    if (not isinstance(labels, dict) or len(labels) > 1024 or
            any(not isinstance(s, str) or not s.strip() or not s.isprintable() or
                len(s.encode('utf-8')) > 1024 for pair in labels.items() for s in pair)):
        raise ValueError('Use a JSON object of single-line label pairs in pc.json')
    if labels.get('Also used by %s.', '%s').count('%s') != 1:
        raise ValueError('Keep the %s placeholder in pc.json')
    return labels


def discover(data, *, prepare=False):
    parent = directory(data)
    if not parent.exists():
        return {}, []
    groups = {}
    for folder in parent.iterdir():
        name = folder.name
        if (not re.fullmatch(r'[A-Za-z][A-Za-z0-9_-]{1,31}', name) or
                name.lower() in ('es-zarf', 'es-voices') or
                re.fullmatch(r'con|prn|aux|nul|com[1-9]|lpt[1-9]', name, re.I)):
            continue
        groups.setdefault(language_id(name), []).append(folder)
    entries, errors = [], []
    for key, paths in sorted(groups.items(), key=lambda pair: pair[1][0].name.lower()):
        folder = paths[0]
        try:
            unlinked(folder, root=data)
            if not folder.is_dir():
                continue
            if len(paths) != 1:
                raise ValueError('Conflicting language folders, rename one')
            if len(entries) >= 64:
                raise ValueError('At most 64 custom languages are supported')
            if (folder / 'manifest.txt').exists():
                _archives(folder, data, verify=prepare)
                kind = 'raw'
            else:
                source = folder / 'text.json'
                _regular(source, data, 8 * 1024 * 1024)
                if prepare:
                    _build(folder, data)
                else:
                    text.load_bundle(source, root=data, custom=True)
                kind = 'built'
            overrides = _pc_overrides(folder, data)
            if prepare:
                levels = folder if kind == 'raw' else folder / '.generated'
                labels = text.frontend_labels(data / 'installed/game_files/99-01.ent',
                                              levels / '99-01.ent', root=data)
                labels.update(overrides)
                content = ''.join(f'{k}\t{v}\n' for k, v in sorted(labels.items())).encode('utf-8')
                if len(labels) > 2048 or len(content) > 512 * 1024:
                    raise ValueError('Too many PC labels, reduce pc.json')
                _write_index(parent / f'.custom-ui-{key}.txt', data, content)
            entries.append((key, folder.name, kind))
        except (OSError, ValueError, zlib.error, RecursionError) as error:
            if isinstance(error, FileNotFoundError) and error.filename:
                reason = 'Missing ' + Path(error.filename).name
            elif isinstance(error, UnicodeEncodeError):
                reason = 'Use Latin-1 characters in text.json'
            else:
                reason = str(error).replace('Spanish', 'translation')
            errors.append(folder.name + ' - ' + reason)
    if prepare:
        content = ''.join(f'{key} {name} {kind}\n' for key, name, kind in entries).encode('ascii')
        _write_index(parent / '.custom-languages.txt', data, content)
    return {name: key for key, name, _ in entries}, errors
