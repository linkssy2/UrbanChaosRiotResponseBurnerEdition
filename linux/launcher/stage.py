"""Stage the offline Linux launcher from the same verified disc recipes as Windows."""
import argparse
import hashlib
import json
from pathlib import Path, PosixPath
import shutil
import sys

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
SHARED = ROOT / 'launcher/burner-xbe'
sys.path.insert(0, str(SHARED))
import package as shared

# Keep the unversioned stem stable for local RecompLauncher upgrades.
IMAGE = f'UrbanChaos-BurnerEdition-{shared.VERSION}-Linux-x64.AppImage'


class LinuxSource(PosixPath):
    # pathlib gained is_junction() in 3.12. Windows junctions do not exist on Linux.
    def is_junction(self):
        return False


def stage_artwork(directory):
    saved = shared.sha
    try:
        # The validator bounds each PNG to 32 MiB before hashing.
        shared.sha = lambda path: hashlib.sha256(path.read_bytes()).hexdigest()
        files, hashes = shared.artwork_sources(LinuxSource(shared.ARTWORK))
    finally:
        shared.sha = saved
    (directory / 'hd-ui').mkdir()
    for name, digest in hashes.items():
        target = directory / name
        shutil.copyfile(files['runtime/' + name], target)
        if hashlib.sha256(target.read_bytes()).hexdigest() != digest:
            raise ValueError(f'Artwork changed while staging {name}')
    return hashes


def manifest():
    config = json.loads((ROOT / 'recomplauncher.json').read_text())
    game, = config['inputs']
    game['label'] = 'Xbox ISO/XISO, extracted folder or previous Proton installation'
    game['help'] = ('Select an old launcher folder or GameData to import verified game files, local profiles '
                    'and controls into a fresh native installation. Direct-ISO installs need their disc image.')
    game['formats'].append({'type': 'folder'})
    # The XDVDFS test applies only to images. Both inputs get the same full hash check.
    game.pop('check', None)
    dlc = ('may', 'october')
    for edition in dlc:
        config['inputs'].append(dict(id='roll_call_' + edition, role='dlc', optional=True,
                                     label='Roll Call ' + edition.title() + ' 2004 · Early preview',
                                     help='Choose the matching prototype ISO or a converted edition folder.',
                                     formats=[dict(type='file', extensions=['iso']), dict(type='folder')]))
    config['inputs'].append(dict(id='world_textures', role='other', optional=True,
                                 label='HD game textures',
                                 help='Select a local Burner Edition HD game texture ZIP. Enable it in Graphics.',
                                 formats=[dict(type='file', extensions=['zip'])]))
    programs = [IMAGE, 'AppRun']
    config['start'] = dict(program=programs, args=['--play'])
    args = ['--prepare', '--game={input:game}'] + [
        f'--roll-call-{edition}={{input:roll_call_{edition}}}' for edition in dlc]
    args.append('--world-textures={input:world_textures}')
    # These survive Windows/Proton -> native upgrades. A direct ISO setup
    # contains the XBE but not the level archive, so still needs a full import.
    config['prepare'].update(program=programs, args=args,
                             done=['{data}/GameData/installed/installed.json',
                                   '{data}/GameData/installed/game_files/Default.xbe',
                                   '{data}/GameData/installed/game_files/1-01.ent'])
    config['config'][0]['new'] = {key: value for option in config['settings']
                                  for key, value in option.get('defaults', {}).items()}
    # Keep the console account disk (hdd/Partition0.img) outside cloud save backups.
    config['saves'] = [path + '/E' if path.endswith('/hdd') else path for path in config['saves']]
    return config


def portable_importer(tools):
    # Include only the shared validation, extraction and conversion functions.
    # Keep the host-specific updater, D3D setup and launcher out of the AppImage.
    source = (SHARED / 'import_game.py').read_text()

    def section(start, stop):
        first = source.index(start)
        return source[first:source.index(stop, first)]

    body = (section('from pathlib import', 'import tomllib') +
            section('import shader_seed', 'import custom_translations') +
            section('from disc import', 'RUNTIME_NAME =') +
            section('SOURCE_FILES =', 'def state_root(') +
            section('@contextmanager\ndef setup_lock(', 'def copy_state(') +
            section('def publish_import(', 'def asset_images(') +
            section('def spanish_bundle(', 'def language_settings('))
    # Native installs keep their own data directory. Never import AppData.
    body = body.replace('staged_runtime = stage_legacy_state(data, stage, cancel)', 'staged_runtime = None')
    compile(body, 'import_game.py', 'exec')
    (tools / 'import_game.py').write_text(body)
    # hashlib.file_digest was added after Ubuntu 22.04's Python 3.10.
    disc = (SHARED / 'disc.py').read_text()
    start = disc.index('def sha(path):')
    end = disc.index('def supported_hash(', start)
    (tools / 'disc.py').write_text(disc[:start] + '''def sha(path):
    digest = hashlib.sha256()
    with open(path, 'rb') as stream:
        for block in iter(lambda: stream.read(BLOCK), b''):
            digest.update(block)
    return digest.hexdigest()
''' + disc[end:])


def stage(directory):
    directory.mkdir(parents=True, exist_ok=False)
    tools = directory / 'tools'
    tools.mkdir()
    portable_importer(tools)
    checks = (SHARED / 'shader_seed.py').read_text()
    (tools / 'shader_seed.py').write_text('from pathlib import Path\nimport stat\n\n' +
                                          checks[checks.index('def unlinked('):checks.index('def validate(')])
    textures = (SHARED / 'world_textures.py').read_text()
    (tools / 'world_textures.py').write_text(textures[:textures.index('# Pin the compatible official pack')] +
                                             textures[textures.index('def records('):])
    for name in ('spanish_text.py', 'custom_translations.py', 'diagnostics.py',
                 'ps2_audio.py', 'online_setup.py'):
        shutil.copyfile(SHARED / name, tools / name)
    for module in ('dlc', 'frontend', 'music', 'entities', 'events', 'actors', 'ai', 'cinematics',
                   'dialogue', 'deaths', 'hud', 'weapons', 'ape', 'october', 'textures'):
        name = 'roll_call_' + module + '.py'
        shutil.copyfile(ROOT / 'scripts' / name, tools / name)
    for name in ('analyze_frontend.py', 'coop_assets.py', 'coop_turret_assets.py'):
        shutil.copyfile(ROOT / 'scripts' / name, tools / name)
    # Older Python sums matrices naively. Preserve the 3.12 reference pose bytes
    # rather than accepting different digests for the locally generated archive.
    for name, terms in [('coop_injection_assets.py', ('v * v', 'x * y', 'a[row][k]', 'm[index]')),
                        ('corpse_shield_assets.py', ('m[3][k]', 'p[r]*m', 'v*v'))]:
        source = (ROOT / 'scripts' / name).read_text()
        for term in terms:
            if source.count('sum(' + term) != 1:
                raise ValueError(f'Recheck matrix summation in {name}')
            source = source.replace('sum(' + term, 'math.fsum(' + term)
        (tools / name).write_text(source)
    shutil.copyfile(ROOT / 'launcher/burner/disc-manifest.json', tools / 'disc-manifest.json')
    shutil.copyfile(HERE / 'native_setup.py', tools / 'native_setup.py')
    (directory / 'AppRun').write_bytes((HERE / 'AppRun').read_bytes().replace(b'\r\n', b'\n'))
    (directory / 'AppRun').chmod(0o755)
    (directory / 'recomplauncher.json').write_text(json.dumps(manifest(), indent=2) + '\n')
    (directory / 'bin').mkdir()
    spanish = directory / 'runtime/spanish'
    spanish.mkdir(parents=True)
    translations = {}
    for name in ('text.json', 'credits.txt'):
        file = shared.SPANISH / name
        shared.shader_seed_validator().unlinked(file)
        shutil.copyfile(file, spanish / name)
        translations['spanish/' + name] = hashlib.sha256(file.read_bytes()).hexdigest()
    shared.spanish_text_validator().load_bundle(spanish / 'text.json')
    info = dict(version=shared.VERSION, artwork=stage_artwork(directory),
                spanish=translations, coop_assets=shared.COOP_ASSETS,
                coop_skins=shared.COOP_SKINS, **shared.COOP_TURRETS,
                coop_injection=shared.COOP_INJECTION, corpse_shield=shared.CORPSE_SHIELD)
    (tools / 'runtime-manifest.json').write_text(json.dumps(info, indent=2) + '\n')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('appdir', type=Path)
    stage(parser.parse_args().appdir.absolute())
