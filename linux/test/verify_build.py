"""Offline verification of the native candidate against the paired 0.5.3 translation."""
import hashlib
import json
from pathlib import Path
import sys

TRANSLATION = '12a45f9771ccab50f16729130a9966413543b48fbf982c81935b2db250827172'
RUNTIME = 'e23f93486cd606c5d91140e212d76df9ee49e90979c74d70fa0bc46718e1648e'
WINDOWS_BASE = 'c1f7d60c8728c6151bcfbb1d05e397eaf0618dc7'


def fingerprint(root, files):
    h = hashlib.sha256()
    for path in sorted(files, key=lambda path: path.relative_to(root).as_posix()):
        h.update(path.relative_to(root).as_posix().encode() + b"\0")
        h.update(hashlib.sha256(path.read_bytes().replace(b"\r\n", b"\n")).digest())
    return h.hexdigest()


def verify(title, sdk, binary):
    status = json.loads((title / 'integration-status.json').read_text())
    if status.get('upstream_revision') != WINDOWS_BASE:
        raise ValueError('Unexpected Windows translation baseline')
    gen = title / 'generated/game'
    guest = fingerprint(gen, [*gen.glob('*.cpp'), *gen.glob('*.h')])
    if guest != TRANSLATION:
        raise ValueError(f'Changed shared translation ({guest}). Check the paired build before repinning.')
    runtime = fingerprint(sdk, [p for p in sdk.rglob('*') if p.is_file()])
    if runtime != RUNTIME:
        raise ValueError(f'Unexpected native SDK runtime tree ({runtime})')
    with binary.open('rb') as file:
        head = file.read(20)
    if head[:7] != b'\x7fELF\x02\x01\x01' or head[18:] != b'\x3e\x00':
        raise ValueError('Expected a native Linux x86-64 executable')
    print('Translation', guest)
    print('Linux SDK', runtime)
    print('Unstripped executable', hashlib.sha256(binary.read_bytes()).hexdigest())


if __name__ == '__main__':
    verify(*map(Path, sys.argv[1:]))
