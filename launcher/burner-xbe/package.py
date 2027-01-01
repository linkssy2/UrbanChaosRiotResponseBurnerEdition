"""Assemble a tested release from an explicit runtime/restored-art allowlist."""
from pathlib import Path
import argparse
import hashlib
import importlib.util
import json
import re
import shutil
import struct
import sys

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
VERSION = '0.5.7'
SDK = REPO / 'build/upstream-review-xboxxbe-20261014'
RUNTIME_NAME = 'UrbanChaosXbeTrial.exe'
CRT_FILES = ('msvcp140.dll', 'msvcp140_atomic_wait.dll', 'vcruntime140.dll', 'vcruntime140_1.dll')
RUNTIME_FILES = (RUNTIME_NAME, 'zlib1.dll', 'libusb-1.0.dll', *CRT_FILES)
VS = Path('C:/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools')
CRT = VS / 'VC/Redist/MSVC/14.44.35112/x64/Microsoft.VC143.CRT'
PYTHON_FILES = ('python.exe', 'python312.dll', 'python3.dll', 'python312.zip',
                'vcruntime140.dll', 'vcruntime140_1.dll', '_hashlib.pyd', 'libcrypto-3.dll',
                '_ctypes.pyd', 'libffi-8.dll', '_ssl.pyd', 'libssl-3.dll', '_socket.pyd',
                'select.pyd', 'unicodedata.pyd', 'LICENSE.txt')
LAUNCHERS = {'Burner Edition Setup.exe', 'Play Burner Edition.exe'}
ARTWORK = REPO / 'artwork/hd-ui'
ARTWORK_LIMIT = 32 * 1024 * 1024
SHADER_SEED = REPO / 'packaging/shader-seed'
SPANISH = REPO / 'packaging/spanish'
SPANISH_FILES = {'spanish/text.json', 'spanish/credits.txt'}
VOICE_TOOLS = REPO / 'packaging/spanish-voice-tools.json'
FFMPEG = REPO / '.tools/ffmpeg-8.1.2'
# Resource-only derivative of the verified 40-01.ent. The archive itself is
# generated locally from the user's disc and is never included in a download.
COOP_ASSETS = {'version': 1, 'size': 1606745,
               'sha256': '7df81831efc154165a1c6a05d340f24978216e3e6ba12b408bee2215b174781f'}
# Ordered like coop_assets.SKINS. Only source names, sizes and digests ship.
COOP_SKINS = [
    ['1-01.ent', 212438, 'fa9662997127d0a779109ef33b757c29251ad227e8b2e3298abde0f02d1efd58'],
    ['11-01.ent', 261619, 'b72b8fa093e19ed9428a536a78167961168e2843300d6fbe8909400b7f0ad2e9'],
    ['11-01.ent', 257353, 'c582b307839dd9902349fea86c2d889e3cb255f22f4702cc808b5e0d17912bd7'],
    ['1-01.ent', 231653, '11487f35838196b5314da88e889581da725cabfa35c99161dce2825a2eb4e2bd'],
    ['12-01.ent', 231613, '93f1fd664e95dfeced175d8afabfaf2ca997f0405a1049431d7600f97c8c1376'],
    ['21-01.ent', 259668, '0ae9b8533e314653844f51ba3ecd39cba1f14e90c821168881866b0a09799f01'],
    ['6-01.ent', 239572, 'df4e8fe8cc790ceb1a376bbd96ed4e16ff9a83583373f315420809347aaefd0d'],
    ['6-01.ent', 204013, '5c36eac00a91e475977778b3b412dfdd81700a908f8d658d40f7736ced13cb0f'],
    ['1-01.ent', 198656, '815ff10303638acb3a52539687e0f0418e801b37564560d0dc21ac665c07df82'],
    ['4-01.ent', 215375, '1df8d1576bc3f78beef5f15d781659cfc27b7e2c673392c754aae3a21907d99e'],
    ['5-01.ent', 233957, '675204e2c7ce4cb10a4af21da13e2a3fdce758f3623aca45b6a725b0b5ecbca9'],
    ['8-01.ent', 255112, '2b79dc3076395da9e839c59857959033e09ecd9648466eb1571b44ed90180c3d'],
    ['2-01.ent', 210780, '716982480bc781004721681801625abcdbf2e841b1ea67ef8961afe9ca3cea25'],
    ['9-01.ent', 168302, '753212256efef6f983a3bc0fbb944a0349554136ee59ace021ac635ba24cdbf0'],
    ['46-01.ent', 207035, '954d3ad1479db458197aa4f792333324f4665edad7d67668ac3cd45ff3a6c55f'],
    ['21-01.ent', 213116, 'cce5b826098b28f11a27db79e143cf6654f8c052ec7d74c388c55f3e827f7f8b'],
    ['11-01.ent', 217537, 'b5f3f9ac5c1259d2a6fbb25d71fb2d64f515a32daf17c218a4b0731ee62c5b99'],
    ['8-01.ent', 196983, 'd74a210e0c09379fdb83ee96f1d7a578d304a15b1bf421f6838405860af9a53d'],
    ['13-01.ent', 235809, '226c514a4b698ce32947b3898271a45cdcafeca1b3e3e63eed23911e17138fa9'],
    ['2-01.ent', 234287, 'bf4893a07af311d08d996d0aa5ec99b9bf698145aa98a71c200c3bf3ce8c1d6b'],
    ['11-01.ent', 220466, 'cdc2c81ca44bca83cb39a89360adfe8866a2467e6ef4f8dfeca0f0a8bcda48ab'],
    ['21-01.ent', 254116, '236aabce4d14c9b1c969f1a2ef49f9f27cc7b8560f6bf22f4f6a677d4caa2ade'],
    ['11-01.ent', 283244, '0ab12cd359a57571a838a77ad204cfa57533a2f0bbcc3b23786f8cbb3550eb55'],
    ['11-01.ent', 252136, '5d6ec8d813338fbde9dd657af3c145b50ce127fb7fb3dc62586b963b816751bc'],
    ['11-01.ent', 252679, 'c25f55e0e696e6c66dcdb42b851ff9198d64b8be5f4bfc3e259bd03c2d334629'],
    ['12-01.ent', 213018, '672c3c8b1682c9f42bcd7fd53662a673def0aaad2fc9a3faffc0b11820baf85c'],
    ['24-01.ent', 289095, '0e24fc8e1c2f784880306350990a77ddb53a34978a38d8af52989a54565ec50d'],
    ['24-01.ent', 237114, 'b0f0e01cb0ad677f2815f3cc620564a3ab9d0881212c7258ddeab06f0f1aab4d'],
    ['13-01.ent', 268145, 'ca82574e9a78abea8606f2513954a73ad53f94c13590e9626ed0ba3d8f678bc2'],
    ['1-01.ent', 221570, '6dcc5dd7ab0249221e8133f5fa1686a7458a423a390100415e8551aaf8b9ad6a'],
    ['3-01.ent', 222996, '80048503d48e0e7e52894b7a84c6b375a387d086064f3343dc4e6e1c60e50e14'],
    ['11-01.ent', 221797, 'db6e2893f3560b0ec9159429050ced30cac59af1446458f2eb4e5a814f1ac5de'],
    ['13-01.ent', 228563, '1abc7fcc29b3439627807d658327307ee3902ea1ce858786a82f6678eeae7c2d'],
    ['4-01.ent', 224461, '19039e355331e54d67b8f6cc2ae9c493dc7c6388e8e6873ae629cedb23fe2690'],
    ['1-01.ent', 251295, '946cd20a47eef3dcf4b6e596ee2c4be6143b5e1c9c48f094f982ed325c82765f'],
    ['1-01.ent', 213110, '58993447c49790947350038ff76d235bc2e44c3313fca3d91cacde5400e82a59'],
    ['1-01.ent', 264582, 'b6665c0de350ec104b67ed0da21b29581583a875f133f841f4a5a3fd13e6564a'],
]
COOP_TURRETS = {
    'coop_turrets03': {'version': 1, 'size': 69886,
                       'sha256': '6e7205c9422dbab63ee8b5b943f81123edbe958b62f4ef228f996942f7601e4c'},
    'coop_turrets08': {'version': 1, 'size': 69534,
                       'sha256': 'cc55adf4be706b55918a7558f4e6ed324a417d4d51743d588d384048ab9d2daa'},
}
COOP_INJECTION = {'version': 1, 'size': 5964,
                  'sha256': '3ce047ad2184eca1b61ba6150cac439bcbc5aa935d1b71df0e777e297fd63f8b'}
CORPSE_SHIELD = {'version': 1, 'size': 342235,
                'sha256': '9dae777c28c028510ed823268b46b5b6ce6174d67d175b1db8e7a955b352cbe6'}


def shader_seed_validator():
    # This packager is also loaded by path by the source/artwork build tools.
    spec = importlib.util.spec_from_file_location('burner_shader_seed', HERE / 'shader_seed.py')
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def shader_seed_sources(directory):
    validator = shader_seed_validator()
    manifest = directory / 'manifest.json'
    validator.unlinked(manifest.absolute())
    if not manifest.is_file() or manifest.stat().st_size > 256 * 1024:
        raise ValueError('Invalid bundled shader seed manifest.')
    data = json.loads(manifest.read_text())
    if (not isinstance(data, dict) or set(data) != {'version', 'files'} or
            type(data['version']) is not int or data['version'] != 1):
        raise ValueError('Invalid bundled shader seed schema.')
    files = validator.validate(directory, data['files'])
    if {path.name for path in directory.iterdir()} != {'manifest.json', *files}:
        raise ValueError('Unlisted files in the shader seed directory.')
    return {'runtime/shader-seed/' + name: directory / name for name in files}, files


def spanish_text_validator():
    spec = importlib.util.spec_from_file_location('burner_spanish_text', HERE / 'spanish_text.py')
    module = importlib.util.module_from_spec(spec)
    old_path = sys.path[:]
    try:
        sys.path.insert(0, str(HERE))
        spec.loader.exec_module(module)
    finally:
        sys.path[:] = old_path
    return module


def spanish_sources(directory):
    """Ship translated strings; rebuild the game archives from the user's ISO."""
    for name in ('text.json', 'credits.txt'):
        shader_seed_validator().unlinked((directory / name).absolute())
    if {path.name for path in directory.iterdir()} != {'text.json', 'credits.txt'}:
        raise ValueError('Unexpected files in the bundled Spanish directory.')
    spanish_text_validator().load_bundle(directory / 'text.json')
    credits = directory / 'credits.txt'
    if not credits.is_file() or not 0 < credits.stat().st_size <= 16 * 1024:
        raise ValueError('Invalid bundled Spanish credits.')
    credits.read_text(encoding='utf-8')
    plan = {'runtime/spanish/' + name: directory / name for name in ('text.json', 'credits.txt')}
    return plan, {name[8:]: sha(path) for name, path in plan.items()}


def valid_hash(value):
    return isinstance(value, str) and re.fullmatch(r'[0-9a-f]{64}', value)


def artwork_name(value):
    if (not isinstance(value, str) or not 0 < len(value) < 128 or '..' in value or
            not re.fullmatch(r'[A-Za-z0-9_.-]+\.png', value)):
        raise ValueError('Invalid approved artwork filename')
    if value.split('.')[0].upper() in {'CON', 'PRN', 'AUX', 'NUL',
                                     *[f'COM{i}' for i in range(10)], *[f'LPT{i}' for i in range(10)]}:
        raise ValueError('Reserved approved artwork filename')
    return value


def artwork_sources(directory):
    """Only the canonical approved manifest can add art to the release allowlist."""
    if directory.is_symlink() or directory.is_junction():
        raise ValueError('Artwork source directory cannot be a link')
    manifest = directory / 'manifest.json'
    if manifest.is_symlink() or manifest.stat().st_size > 1024 * 1024:
        raise ValueError('Invalid approved artwork manifest')
    data = json.loads(manifest.read_text())
    if (not isinstance(data, dict) or set(data) != {'version', 'assets'} or type(data['version']) is not int or
            data['version'] != 1 or not isinstance(data['assets'], list) or len(data['assets']) > 512):
        raise ValueError('Invalid approved artwork schema')
    fields = {'name', 'width', 'height', 'format', 'source_bytes', 'source_sha256',
              'png', 'png_sha256', 'crop', 'alpha'}
    plan, identities, seen = {}, {}, {}
    for row in data['assets']:
        if not isinstance(row, dict) or not fields <= set(row) or set(row) - fields - {'placement', 'color'}:
            raise ValueError('Invalid approved artwork record')
        name = row['name']
        if (not isinstance(name, str) or not name or len(name) > 512 or name != name.lower() or
                not name.startswith(('hud\\', 'frontend\\', 'font\\', 'fonts\\')) or
                any(ord(c) < 32 or ord(c) > 126 or c == '/' for c in name) or
                any(part in ('', '.', '..') for part in name.split('\\'))):
            raise ValueError('Invalid original UI identity name')
        if (any(type(row[k]) is not int for k in ('width', 'height', 'format', 'source_bytes')) or
                not 0 < row['width'] <= 1024 or not 0 < row['height'] <= 1024 or row['format'] not in (12, 15) or
                not 0 < row['source_bytes'] <= 2 * 1024 * 1024 or not valid_hash(row['source_sha256']) or
                not valid_hash(row['png_sha256']) or row['alpha'] not in ('png', 'source')):
            raise ValueError('Invalid original UI identity or artwork hash')
        png = artwork_name(row['png'])
        placement = row.get('placement', 'canvas')
        bound_sprite = name.startswith('hud\\') or name in {
            'frontend\\frt_content\\' + leaf for leaf in ('lc_medal01.tga', 'lc_medal02.tga',
                'lc_medal03.tga', 'lc_medal04.tga', 'lc_medal01smg.tga', 'reward_star.tga')} or name in {
            'frontend\\frt_content\\icons\\' + leaf for leaf in ('friend.tga', 'friend_request.tga',
                'friend_requested.tga', 'invitation_sent.tga', 'invitation_received.tga', 'speaker_off.tga',
                'speaker_on.tga', 'speaker_speaking.tga', 'voice_attachment.tga', 'gun_icon.tga')}
        if (placement not in ('canvas', 'source_bounds') or
                (placement == 'source_bounds' and (row['alpha'] != 'png' or not bound_sprite))):
            raise ValueError('Invalid approved artwork placement')
        color = row.get('color', 'png')
        if color not in ('png', 'source_chroma') or (color == 'source_chroma' and not (
                row['alpha'] == 'source' and row['width'] == row['height'] == 32 and
                name.startswith(('frontend\\frt_content\\level_image_', 'frontend\\frt_content\\reward_image_')) and
                name.endswith('smg.tga'))):
            raise ValueError('Invalid approved artwork color policy')
        if png.lower() in seen and seen[png.lower()] != (png, row['png_sha256']):
            raise ValueError('Conflicting approved artwork filename')
        crop = row['crop']
        if not isinstance(crop, list) or len(crop) != 4 or any(type(v) is not int or v < 0 for v in crop):
            raise ValueError('Invalid approved artwork crop')
        identity = tuple(row[k] for k in ('width', 'height', 'format', 'source_bytes', 'source_sha256'))
        replacement = (png, row['png_sha256'], tuple(crop), row['alpha'], placement, color)
        if identity in identities and identities[identity] != replacement:
            raise ValueError('Conflicting artwork for an identical original texture')
        path = directory / png
        if path.is_symlink() or not path.is_file() or not 0 < path.stat().st_size <= ARTWORK_LIMIT or sha(path) != row['png_sha256']:
            raise ValueError('Missing or modified approved artwork: ' + png)
        with path.open('rb') as file:
            header = file.read(24)
        if len(header) != 24 or header[:16] != b'\x89PNG\r\n\x1a\n\x00\x00\x00\rIHDR':
            raise ValueError('Approved artwork is not a PNG: ' + png)
        width, height = struct.unpack('>II', header[16:24])
        if not 0 < width <= 8192 or not 0 < height <= 8192 or width * height * 4 > 64 * 1024 * 1024:
            raise ValueError('Approved artwork dimensions exceed the loader bounds')
        x, y, w, h = (0, 0, width, height) if crop == [0, 0, 0, 0] else crop
        if (not w or not h or x + w > width or y + h > height or
                w < row['width'] * 2 or h < row['height'] * 2 or
                (placement != 'source_bounds' and w * row['height'] != h * row['width'])):
            raise ValueError('Approved artwork crop does not preserve the source aspect')
        seen[png.lower()] = (png, row['png_sha256'])
        identities[identity] = replacement
        plan['runtime/hd-ui/' + png] = path
    return plan, {'hd-ui/' + png: digest for png, digest in seen.values()}


def sha(path):
    with path.open('rb') as file:
        return hashlib.file_digest(file, 'sha256').hexdigest()


def sources(runtime):
    result = {
        'recomplauncher.json': REPO / 'recomplauncher.json',
        'tools/recomplauncher.py': HERE / 'recomplauncher.py',
        'tools/import_game.py': HERE / 'import_game.py',
        'tools/online_setup.py': HERE / 'online_setup.py',
        'tools/setup_feedback.py': HERE / 'setup_feedback.py',
        'tools/diagnostics.py': HERE / 'diagnostics.py',
        'tools/release_check.py': HERE / 'release_check.py',
        'tools/managed_saves.py': HERE / 'managed_saves.py',
        'tools/release_download.py': HERE / 'release_download.py',
        'tools/release_update.py': HERE / 'release_update.py',
        'tools/disc.py': HERE / 'disc.py',
        'tools/world_textures.py': HERE / 'world_textures.py',
        'tools/shader_seed.py': HERE / 'shader_seed.py',
        'tools/spanish_text.py': HERE / 'spanish_text.py',
        'tools/custom_translations.py': HERE / 'custom_translations.py',
        'tools/spanish_voice_iso.py': HERE / 'spanish_voice_iso.py',
        'tools/spanish_voice_setup.py': HERE / 'spanish_voice_setup.py',
        'tools/ps2_audio.py': HERE / 'ps2_audio.py',
        'tools/spanish_voices.py': HERE / 'spanish_voices.py',
        'tools/spanish_movies.py': HERE / 'spanish_movies.py',
        'tools/xbox_adpcm.py': HERE / 'xbox_adpcm.py',
        'tools/voice-tools.json': VOICE_TOOLS,
        'tools/roll_call_dlc.py': REPO / 'scripts/roll_call_dlc.py',
        'tools/roll_call_frontend.py': REPO / 'scripts/roll_call_frontend.py',
        'tools/roll_call_music.py': REPO / 'scripts/roll_call_music.py',
        'tools/roll_call_entities.py': REPO / 'scripts/roll_call_entities.py',
        'tools/roll_call_events.py': REPO / 'scripts/roll_call_events.py',
        'tools/roll_call_actors.py': REPO / 'scripts/roll_call_actors.py',
        'tools/roll_call_ai.py': REPO / 'scripts/roll_call_ai.py',
        'tools/roll_call_cinematics.py': REPO / 'scripts/roll_call_cinematics.py',
        'tools/roll_call_dialogue.py': REPO / 'scripts/roll_call_dialogue.py',
        'tools/roll_call_deaths.py': REPO / 'scripts/roll_call_deaths.py',
        'tools/roll_call_hud.py': REPO / 'scripts/roll_call_hud.py',
        'tools/roll_call_weapons.py': REPO / 'scripts/roll_call_weapons.py',
        'tools/roll_call_ape.py': REPO / 'scripts/roll_call_ape.py',
        'tools/roll_call_october.py': REPO / 'scripts/roll_call_october.py',
        'tools/roll_call_textures.py': REPO / 'scripts/roll_call_textures.py',
        'tools/coop_assets.py': REPO / 'scripts/coop_assets.py',
        'tools/coop_turret_assets.py': REPO / 'scripts/coop_turret_assets.py',
        'tools/coop_injection_assets.py': REPO / 'scripts/coop_injection_assets.py',
        'tools/corpse_shield_assets.py': REPO / 'scripts/corpse_shield_assets.py',
        'tools/analyze_frontend.py': REPO / 'scripts/analyze_frontend.py',
        'tools/disc-manifest.json': HERE.parent / 'burner/disc-manifest.json',
        'runtime/' + RUNTIME_NAME: runtime,
        'runtime/zlib1.dll': runtime.parent / 'zlib1.dll',
        'runtime/libusb-1.0.dll': runtime.parent / 'libusb-1.0.dll',
        'licenses/libusb-COPYING.txt': REPO / '.tools/libusb-1.0.29/COPYING',
        'licenses/libusb-1.0.29.tar.bz2': REPO / '.tools/libusb-1.0.29/libusb-1.0.29.tar.bz2',
        'cover.png': HERE.parent / 'burner/cover.png',
        'README.txt': HERE / 'README-release.txt',
        'assets/README.txt': HERE / 'README-assets.txt',
        'tools/README.md': HERE / 'README-release.md',
        'tools/README-assets.md': HERE / 'README-assets.md',
        'tools/README-linux.md': HERE.parent / 'burner-linux/README-linux.md',
        'licenses/XboxXBERecomp.txt': SDK / 'LICENSE',
        'licenses/XboxXBERecomp-third-party.txt': SDK / 'THIRD_PARTY.txt',
        'licenses/zlib.txt': HERE / 'zlib-license.txt',
        'licenses/nlohmann-json.md': REPO / 'docs/NLOHMANN-JSON-LICENSE.md',
        'licenses/RexLiveless-Guide.md': REPO / 'scripts/rexliveless/README.md',
        'licenses/Selawik-OFL.txt': REPO / 'scripts/rexliveless/OFL.txt',
        'licenses/Microsoft-Visual-Cpp-Runtime-license.rtf': HERE / 'Microsoft-Visual-Cpp-Runtime-license.rtf',
        'licenses/Microsoft-Visual-Studio-Redist.txt': VS / 'Licenses/1033/Redist.txt',
        'licenses/Microsoft-Visual-Cpp-Redistribution.txt': HERE / 'Microsoft-Visual-Cpp-Redistribution.txt',
    }
    for name in CRT_FILES:
        result['runtime/' + name] = CRT / name
    for name in PYTHON_FILES:
        result['tools/python/' + name] = REPO / '.tools/python' / name
    tool_files = json.loads(VOICE_TOOLS.read_text(encoding='utf-8'))['files']
    for name in tool_files:
        if not re.fullmatch(r'ffmpeg/[A-Za-z0-9_.-]+', name):
            raise ValueError('Invalid voice conversion dependency path')
        result['tools/' + name] = FFMPEG / name[7:]
    return result


def audit(package, allowlist, require_launchers=True):
    """Exact file allowlist plus full disc-payload hashes; writes nothing in package."""
    expected = set(allowlist)
    if require_launchers:
        expected |= LAUNCHERS | {'package-manifest.json'}
    paths = list(package.rglob('*'))
    if any(path.is_symlink() or path.is_junction() for path in paths):
        raise ValueError('Package contains a linked file or directory')
    actual = {p.relative_to(package).as_posix() for p in paths if p.is_file()}
    if actual != expected:
        raise ValueError('Unexpected/missing package files: ' + repr(sorted(actual ^ expected)))
    if 'tools/voice-tools.json' in actual:
        # The embedded build interpreter does not put script directories on sys.path.
        saved_path = sys.path[:]
        try:
            sys.path.insert(0, str(HERE))
            spec = importlib.util.spec_from_file_location('burner_spanish_voice_iso', HERE / 'spanish_voice_iso.py')
            converter = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(converter)
            converter.validate_tools(package)
        finally:
            sys.path[:] = saved_path
        if (package / 'tools/voice-tools.json').read_bytes() != VOICE_TOOLS.read_bytes():
            raise ValueError('Voice conversion dependency identities changed')
    manifest = json.loads((package / 'tools/disc-manifest.json').read_text())
    forbidden_hashes = {row['sha256'] for row in manifest['files'].values()}
    forbidden_hashes.add('c6f0c99ad57eafa2fc9caedb5ab2a7b192ff5fdde7e5faddc5e62a1730f044d1')
    files = {}
    forbidden = {'.iso', '.xbe', '.ent', '.geo', '.saf', '.lst', '.xmv', '.wmv', '.wav',
                 '.ucmat', '.pdb', '.log', '.dmp', '.pyc', '.csv'}
    for name in sorted(actual):
        path = package / name
        if path.suffix.lower() in forbidden or path.is_symlink():
            raise ValueError('Forbidden release payload: ' + name)
        digest = sha(path)
        if digest in forbidden_hashes:
            raise ValueError('Original disc file in release: ' + name)
        files[name] = digest
    info = json.loads((package / 'tools/runtime-manifest.json').read_text())
    if not isinstance(info, dict) or not isinstance(info.get('files'), dict) or set(info['files']) != set(RUNTIME_FILES):
        raise ValueError('Runtime package file list changed')
    for name, digest in info['files'].items():
        if files['runtime/' + name] != digest:
            raise ValueError('Runtime package identity changed')
    art = info.get('artwork', {})
    if not isinstance(art, dict) or len(art) > 512:
        raise ValueError('Invalid runtime artwork map')
    seen = set()
    for name, digest in art.items():
        if not isinstance(name, str) or not name.startswith('hd-ui/'):
            raise ValueError('Invalid runtime artwork path')
        artwork_name(name[6:])
        if (name.lower() in seen or not valid_hash(digest) or files.get('runtime/' + name) != digest or
                not 0 < (package / 'runtime' / name).stat().st_size <= ARTWORK_LIMIT):
            raise ValueError('Runtime artwork identity changed')
        seen.add(name.lower())
    if {name for name in actual if name.startswith('runtime/hd-ui/')} != {'runtime/' + name for name in art}:
        raise ValueError('Unlisted restored artwork in package')
    seed = shader_seed_validator().validate(package / 'runtime/shader-seed', info.get('shader_seed', {}))
    if {name for name in actual if name.startswith('runtime/shader-seed/')} != {
            'runtime/shader-seed/' + name for name in seed}:
        raise ValueError('Unlisted shader seed in package')
    spanish = info.get('spanish', {})
    if not isinstance(spanish, dict) or (spanish and set(spanish) != SPANISH_FILES):
        raise ValueError('Invalid bundled Spanish file map')
    if {name for name in actual if name.startswith('runtime/spanish/')} != {
            'runtime/' + name for name in spanish}:
        raise ValueError('Unlisted Spanish payload in package')
    if spanish:
        _, expected_spanish = spanish_sources(package / 'runtime/spanish')
        if (any(not valid_hash(value) for value in spanish.values()) or
                spanish != expected_spanish):
            raise ValueError('Bundled Spanish identity changed')
    if 'coop_skins' in info and ('coop_assets' not in info or info['coop_skins'] != COOP_SKINS):
        raise ValueError('Co-op skin recipe identity changed')
    if 'coop_assets' in info and (not isinstance(info['coop_assets'], dict) or
            type(info['coop_assets'].get('version')) is not int or
            type(info['coop_assets'].get('size')) is not int or info['coop_assets'] != COOP_ASSETS):
        raise ValueError('Co-op character resource recipe identity changed')
    if 'coop_assets' in info and not {'tools/coop_assets.py', 'tools/analyze_frontend.py'} <= actual:
        raise ValueError('Missing co-op character resource setup helpers')
    for key, recipe in COOP_TURRETS.items():
        if key not in info:
            continue
        if (not isinstance(info[key], dict) or type(info[key].get('version')) is not int or
                type(info[key].get('size')) is not int or info[key] != recipe):
            raise ValueError('Co-op turret resource recipe identity changed')
        if not {'tools/coop_turret_assets.py', 'tools/analyze_frontend.py'} <= actual:
            raise ValueError('Missing co-op turret resource setup helpers')
    if 'coop_injection' in info and (not isinstance(info['coop_injection'], dict) or
            type(info['coop_injection'].get('version')) is not int or
            type(info['coop_injection'].get('size')) is not int or info['coop_injection'] != COOP_INJECTION):
        raise ValueError('Partner healing animation recipe identity changed')
    if 'coop_injection' in info and not {'tools/coop_injection_assets.py', 'tools/analyze_frontend.py'} <= actual:
        raise ValueError('Missing partner healing animation setup helpers')
    if 'corpse_shield' in info and (not isinstance(info['corpse_shield'], dict) or
            type(info['corpse_shield'].get('version')) is not int or
            type(info['corpse_shield'].get('size')) is not int or info['corpse_shield'] != CORPSE_SHIELD):
        raise ValueError('Corpse shield resource recipe identity changed')
    if 'corpse_shield' in info and not {'tools/corpse_shield_assets.py',
            'tools/coop_injection_assets.py', 'tools/analyze_frontend.py'} <= actual:
        raise ValueError('Missing corpse shield resource setup helpers')
    if require_launchers:
        receipt = json.loads((package / 'package-manifest.json').read_text())
        shared = {name: digest for name, digest in files.items() if name not in
                  ('package-manifest.json', 'burner.sh', 'README-linux.txt')}
        if (receipt.get('files') != shared or receipt.get('version') != VERSION or
                receipt.get('runtime_sha256') != files['runtime/' + RUNTIME_NAME] or
                receipt.get('release_profile') != {'name': 'burner-release', 'diagnostics': False} or
                receipt.get('complete') is not True):
            raise ValueError('Online update manifest does not match the package')
    return {'version': VERSION, 'strict_allowlist': True, 'files': files,
            'disc_payload_hashes_checked': len(forbidden_hashes),
            'original_payload_files_in_package': 0,
            'restored_artwork_files': len(art),
            'shader_seed_files': len(seed),
            'spanish_text_files': len(spanish),
            'note': 'Generated runtime code, custom edition artwork, approved restored PNGs, translated Spanish strings and the validated portable shader seed are permitted. No original disc payloads, imported assets, saves, settings, driver-specific pipeline caches, logs or diagnostic executables are packaged. Live appearance is a separate check.'}


def assemble(runtime, expected_sha256, output, shader_seed=None):
    if sha(runtime) != expected_sha256:
        raise ValueError('Runtime does not match the explicitly selected release candidate')
    if output.exists():
        raise ValueError('Choose a fresh package directory; existing packages are never overwritten.')
    plan = sources(runtime)
    restored, artwork = artwork_sources(ARTWORK)
    plan.update(restored)
    spanish_plan, spanish = spanish_sources(SPANISH)
    plan.update(spanish_plan)
    seed = {}
    if shader_seed is None and SHADER_SEED.exists():
        shader_seed = SHADER_SEED
    if shader_seed is not None:
        seed_plan, seed = shader_seed_sources(shader_seed)
        plan.update(seed_plan)
    for name, source in plan.items():
        if not source.is_file():
            raise ValueError('Missing package dependency: ' + str(source))
    output.mkdir(parents=True)
    for name, source in plan.items():
        dest = output / name
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(source, dest)
    (output / 'tools/python/python312._pth').write_text('python312.zip\n.\n..\n')
    info = {'version': VERSION, 'files': {
        name: sha(plan['runtime/' + name]) for name in RUNTIME_FILES}, 'artwork': artwork,
        'shader_seed': seed, 'spanish': spanish, 'coop_assets': COOP_ASSETS, 'coop_skins': COOP_SKINS, **COOP_TURRETS,
        'coop_injection': COOP_INJECTION, 'corpse_shield': CORPSE_SHIELD}
    (output / 'tools/runtime-manifest.json').write_text(json.dumps(info, indent=2) + '\n')
    (output / 'licenses/DEPENDENCIES.txt').write_text(
        'XboxXBERecomp by TGP482: https://github.com/TGP482/XboxXBERecomp (MIT).\n'
        'Audio DSP processors: XboxXBERecomp revision e0de3e44d10443c1c9aad512f36baf133cdd4a60, with maintained Urban Chaos routing and validation; covered by XboxXBERecomp.txt.\n'
        'Urban Chaos input profiles, UI and disc-import adapters are maintained with this port.\n'
        'SDL3, Dear ImGui and toml++ notices: XboxXBERecomp-third-party.txt.\n'
        'libusb 1.0.29 (LGPL-2.1-or-later): unmodified upstream Windows DLL; license and corresponding source archive included. https://github.com/libusb/libusb/releases/tag/v1.0.29\n'
        'Python3.12 and included OpenSSL: tools/python/LICENSE.txt. zlib: zlib.txt.\n'
        'Microsoft Visual C++2015-2022 runtime: app-local DLLs from the official VS2022 Redist folder; Microsoft-Visual-Cpp-Redistribution.txt and accompanying Microsoft notices.\n'
        'Direct3D12, XAudio2 and other Windows components are supplied by Windows.\n'
        'The launcher cover/icon is custom Burner Edition artwork. Approved restored HD UI PNGs are included under runtime/hd-ui; original disc files are still supplied by the user.\n'
        'Co-op character, turret, partner healing animation and corpse shield resources are derived locally from the user-provided Xbox ISO; no original models or animation archives are distributed.\n'
        'Spanish game-text translations by ZARF with supplemental Burner Edition translations are bundled as strings under runtime/spanish; see runtime/spanish/credits.txt. The launcher rebuilds translated archives from the user-provided Xbox ISO. Optional Spanish voices are extracted locally from the user-provided European PS2 ISO; no original audio or converted audio pack is distributed.\n'
        'FFmpeg 8.1.2 full shared build by www.gyan.dev (GPLv3): tools/ffmpeg/LICENSE.txt and README.txt contain the license, build configuration and source information. Used as a separate program only during local PS2 movie-audio conversion.\n')
    allowlist = set(plan) | {'tools/python/python312._pth', 'tools/runtime-manifest.json',
                            'licenses/DEPENDENCIES.txt'}
    result = audit(output, allowlist, require_launchers=False)
    evidence = output.parent / (output.name + '-allowlist.json')
    evidence.write_text(json.dumps({'files': sorted(allowlist)}, indent=2) + '\n')
    (output.parent / (output.name + '-asset-audit.json')).write_text(json.dumps(result, indent=2) + '\n')
    print(output)


def write_update_manifest(output):
    allow = json.loads((output.parent / (output.name + '-allowlist.json')).read_text())['files']
    files = {name: sha(output / name) for name in sorted(set(allow) | LAUNCHERS)
             if name not in ('package-manifest.json', 'burner.sh', 'README-linux.txt')}
    record = {'version': VERSION, 'complete': True,
              'release_profile': {'name': 'burner-release', 'diagnostics': False},
              'runtime_sha256': files['runtime/' + RUNTIME_NAME], 'files': files}
    (output / 'package-manifest.json').write_text(json.dumps(record, indent=2) + '\n', encoding='utf-8')


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--runtime', type=Path)
    parser.add_argument('--expected-runtime-sha256')
    parser.add_argument('--shader-seed', type=Path, help='Validated seed directory; defaults to packaging/shader-seed when present')
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--audit', action='store_true')
    parser.add_argument('--update-manifest', action='store_true')
    args = parser.parse_args()
    if args.update_manifest:
        write_update_manifest(args.output)
    elif args.audit:
        allowlist = json.loads((args.output.parent / (args.output.name + '-allowlist.json')).read_text())['files']
        result = audit(args.output, allowlist)
        (args.output.parent / (args.output.name + '-asset-audit.json')).write_text(json.dumps(result, indent=2) + '\n')
        print('PASS: exact package allowlist and original disc payload scan')
    else:
        if args.runtime is None or not args.expected_runtime_sha256:
            parser.error('--runtime and --expected-runtime-sha256 are required for assembly')
        assemble(args.runtime.resolve(), args.expected_runtime_sha256, args.output.resolve(), args.shader_seed)


if __name__ == '__main__':
    main()
