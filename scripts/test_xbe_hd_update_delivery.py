"""Replay published v0.3 updates and installed HD-art delivery without a game/account.

Only release discovery and HTTP transport are replaced during the update replay.
The installed-copy check uses synthetic disc records and skips title-derived
co-op/Spanish resource generation; runtime/artwork validation and copying are real.
Run on native Linux as well as Windows to check Unix modes. This is not a live
GitHub, launcher UI, independent updater-worker, or Proton gameplay test.
"""
from pathlib import Path, PureWindowsPath
import argparse
import hashlib
import importlib
import json
import os
import shutil
import stat
import subprocess
import sys
import tarfile
import tempfile
from unittest.mock import patch
import zipfile

ROOT = Path(__file__).resolve().parents[1]
BASELINE = ROOT / 'releases/0.3-final'
PUBLISHED = ROOT / 'publication/0.3'
VERSION = '0.3.1'  # Frozen v0.3 treats 0.3 as 0.30, so 0.4 would not update it.
RUNTIME_SHA256 = '5c2aa594f88f1e847d556a0c32e34063bb47d960a232645e7bfa9d435facfa14'
SOURCE_SHA256 = '169ee61266dd51e999dfdcc5b3613434db09bde02b166346d290b0a64198abe2'
SOURCE_COMMIT = '172024677a12d169ffd7fad7c2b24a0d13f785f4'
SUFFIX = {'windows': 'Windows-x64.zip', 'linux': 'Linux-Proton.tar.gz'}
BASELINE_SHA256 = {
    'windows': '3c0bd1b4858a39a82a386c234b7e380120c1907e2a0f0cda8b76c0077eb5f92b',
    'linux': '67cd03eee9f002b8f0fd685111708db0753a313e2cd7edcfc437b0207bc70001',
}
TITLE_FILES = {'Default.xbe': b'synthetic executable identity; never executed',
               'scene.ent': b'synthetic owned game file'}
sys.dont_write_bytecode = True


def sha(path):
    result = hashlib.sha256()
    with Path(path).open('rb') as source:
        for data in iter(lambda: source.read(1024 * 1024), b''):
            result.update(data)
    return result.hexdigest()


def read(path):
    return json.loads(Path(path).read_text(encoding='utf-8'))


def snapshot(root):
    return {p.relative_to(root).as_posix(): sha(p) for p in root.rglob('*')
            if p.is_file() and '.launcher-update' not in p.relative_to(root).parts}


def title_manifest():
    return {'version': 1, 'files': {name: {'size': len(data),
            'sha256': hashlib.sha256(data).hexdigest()} for name, data in TITLE_FILES.items()}}


def seed_installations(root, old_info):
    """Two synthetic existing installs exercise saved HD off and on independently."""
    preserved = {'installation.json': b'{"version":1,"data":"GameData"}',
                 'assets/owned-disc.iso': b'synthetic owned-disc sentinel, not a disc',
                 '.proton/pfx/state.fixture': b'keep existing Proton prefix',
                 'GameData/.diagnostic-logging': b'1\n',
                 'GameData/logs/support.fixture': b'keep optional local diagnostic log'}
    for directory, enabled in (('GameData', False), ('ExistingInstallHdOn', True)):
        prefix = directory + '/xbe-runtime/'
        preserved.update({
            prefix + 'settings.toml': ('[Graphics]\nhd_ui = ' + str(enabled).lower() +
                                       '\nworld_textures = true\nfov = 85\n').encode(),
            prefix + 'xboxrecomp.ini': b'user input bindings fixture',
            prefix + 'hdd/profile.fixture': b'user save/profile fixture; no credentials',
            prefix + 'shader-cache/learned.fixture': b'keep learned shader cache',
            prefix + 'world-textures/optional.fixture': b'keep separately installed HD world pack',
            prefix + 'translations/es-voices/optional.fixture': b'keep optional owned voice pack',
            directory + '/installed/installed.json': json.dumps(dict(version=1,
                disc_manifest=sha(root / 'tools/disc-manifest.json'), files=len(TITLE_FILES),
                source_mode='extracted')).encode(),
        })
        preserved.update({directory + '/installed/game_files/' + n: b for n, b in TITLE_FILES.items()})
        for name in {**old_info['files'], **old_info.get('artwork', {})}:
            destination = root / prefix / name
            destination.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(root / 'runtime' / name, destination)
    for name, data in preserved.items():
        destination = root / name
        destination.parent.mkdir(parents=True, exist_ok=True)
        destination.write_bytes(data)
    return preserved


def sync_installed(root):
    """Fresh process imports the updated package's real worker and dependencies."""
    assert root.name == 'package' and root.parent.name.startswith('hd-update-'), 'Isolated fixtures only'
    sys.path.insert(0, str(root / 'tools'))
    worker = importlib.import_module('import_game')
    assert Path(worker.__file__).resolve().parent == (root / 'tools').resolve()
    info = worker.runtime_files()
    assert info['version'] == VERSION and len(info['artwork']) == 102
    assert info['files'][worker.RUNTIME_NAME] == RUNTIME_SHA256
    results = []
    for directory, enabled in (('GameData', False), ('ExistingInstallHdOn', True)):
        data = root / directory
        installed = data / 'xbe-runtime'
        before = snapshot(data)
        with patch.object(worker, 'manifest', side_effect=title_manifest), \
             patch.object(worker, 'ensure_coop_assets'), patch.object(worker, 'ensure_spanish'), \
             patch.object(worker.subprocess, 'Popen', side_effect=AssertionError('Game launch forbidden')):
            assert worker.ready(data), 'Synthetic installation must pass real readiness checks'
            worker.launch(data, prepare_only=True)
        managed = {**info['files'], **info['artwork'],
                   **{'shader-seed/' + n: h for n, h in info.get('shader_seed', {}).items()}}
        for name, digest in managed.items():
            assert sha(installed / name) == digest, name
        expected = dict(before, **{'xbe-runtime/' + n: h for n, h in managed.items()})
        assert snapshot(data) == expected, 'Installed-copy changed protected player data'
        import tomllib
        settings = tomllib.loads((installed / 'settings.toml').read_text())
        assert settings['Graphics']['hd_ui'] is enabled
        # A second preparation must not alter any file or rewrite matching assets.
        times = {n: (installed / n).stat().st_mtime_ns for n in managed}
        with patch.object(worker, 'manifest', side_effect=title_manifest), \
             patch.object(worker, 'ensure_coop_assets'), patch.object(worker, 'ensure_spanish'), \
             patch.object(worker.subprocess, 'Popen', side_effect=AssertionError('Game launch forbidden')):
            worker.launch(data, prepare_only=True)
        assert snapshot(data) == expected
        assert times == {n: (installed / n).stat().st_mtime_ns for n in managed}
        results.append(dict(saved_hd_ui=enabled, artwork_files_verified=len(info['artwork']),
                            runtime_files_verified=len(info['files']), protected_files_unchanged=True,
                            repeat_prepare_unchanged=True, all_artwork_sha256=info['artwork']))
    print(json.dumps(dict(installed_copy=results, package_worker_sha256=sha(root / 'tools/import_game.py'),
                         title_fixture_substitutions=['disc manifest lookup',
                             'co-op local resource derivation', 'Spanish local resource derivation'],
                         game_launched=False)))


def published_modules():
    published = read(PUBLISHED / 'published.json')
    assert published['tag'] == 'v0.3' and published['commit'] == SOURCE_COMMIT
    source_archive = BASELINE / 'UrbanChaos-BurnerEdition-0.3-Source.zip'
    assert sha(source_archive) == SOURCE_SHA256
    source = PUBLISHED / 'repository/launcher/burner-xbe'
    names = ('release_check', 'release_download', 'release_update')
    with zipfile.ZipFile(source_archive) as archive:
        for name in names:
            assert (source / (name + '.py')).read_bytes() == archive.read('launcher/burner-xbe/' + name + '.py')
    sys.path.insert(0, str(source))
    for name in names:
        sys.modules.pop(name, None)
    modules = [importlib.import_module(name) for name in names]
    assert all(Path(m.__file__).resolve().parent == source.resolve() for m in modules)
    return published, modules


def replay(platform, candidate, receipt, artwork, published, modules, evidence):
    check, download, update = modules
    old = BASELINE / ('UrbanChaos-BurnerEdition-0.3-' + SUFFIX[platform])
    new = candidate / ('UrbanChaos-BurnerEdition-' + VERSION + '-' + SUFFIX[platform])
    old_record = next(r for r in published['assets'] if r['name'] == old.name)
    new_record = next(r for r in receipt['packages'] if PureWindowsPath(r['path']).name == new.name)
    assert sha(old) == old_record['sha256'] == BASELINE_SHA256[platform]
    assert old.stat().st_size == old_record['size']
    assert sha(new) == new_record['sha256'] and new.stat().st_size == new_record['bytes']
    # Native Linux fixtures live on /tmp, never on WSL's Windows mount.
    with tempfile.TemporaryDirectory(prefix='hd-update-' + platform + '-',
                                     dir=evidence if os.name == 'nt' else None) as temporary:
        root = Path(temporary) / 'package'
        root.mkdir()
        state = download.extract(old, root, '0.3', platform, lambda *a, **k: None, lambda: None)
        download.verify(state, '0.3', platform)
        for module in modules:
            assert (root / 'tools' / Path(module.__file__).name).read_bytes() == Path(module.__file__).read_bytes()
        old_info = read(root / 'tools/runtime-manifest.json')
        old_manifest = read(root / update.MANIFEST)
        old_package_files = update.package_files(root, platform)
        preserved = seed_installations(root, old_info)
        before = snapshot(root)
        url = check.REPOSITORY + '/releases/download/v' + VERSION + '/' + new.name
        release = dict(tag_name='v' + VERSION, draft=False, prerelease=False,
            published_at='2026-12-06T00:00:00Z', html_url=check.REPOSITORY + '/releases/tag/v' + VERSION,
            assets=[dict(name=new.name, state='uploaded', size=new_record['bytes'],
                         browser_download_url=url, digest='sha256:' + new_record['sha256'])])
        assert check.select_release([release], '0.3', platform)['asset_name'] == new.name
        assert check.select_release([release], VERSION, platform)['status'] == 'current'

        class Response:
            status = 200
            headers = {'Content-Length': str(new_record['bytes'])}
            def __enter__(self):
                self.stream = new.open('rb')
                return self
            def __exit__(self, *args):
                self.stream.close()
            def geturl(self):
                return url
            def read(self, size):
                return self.stream.read(size)

        class Opener:
            def open(self, request, timeout):
                assert request.full_url == url and timeout == 30
                return Response()

        def lookup(version, selected):
            assert version == '0.3' and selected == platform
            return check.select_release([release], version, selected)

        with patch.object(check, 'check', side_effect=lookup), \
             patch.object(download.urllib.request, 'build_opener', return_value=Opener()):
            transaction = update.prepare(root, '0.3', platform)
        assert snapshot(root) == before, 'Preparation modified installed files'
        assert not set(transaction['files']) & set(preserved)
        incoming = root / update.STAGE / 'new'
        expected = update.package_files(incoming, platform)
        new_info = read(incoming / 'tools/runtime-manifest.json')
        assert new_info['version'] == VERSION and new_info['artwork'] == artwork
        assert new_info['files']['UrbanChaosXbeTrial.exe'] == RUNTIME_SHA256
        for name, digest in artwork.items():
            assert expected['runtime/' + name] == digest
        interpreter = {n: h for n, h in old_manifest['files'].items() if n.startswith('tools/python/')}
        assert interpreter == {n: h for n, h in read(incoming / update.MANIFEST)['files'].items()
                               if n.startswith('tools/python/')}
        assert update.apply(root) == VERSION
        assert update.transaction(root)['phase'] == 'committed' and not update.pending(root)
        assert all(sha(root / n) == h for n, h in expected.items())
        assert all((root / n).read_bytes() == b for n, b in preserved.items())
        user_before = {n: h for n, h in before.items() if n not in old_package_files}
        assert snapshot(root) == dict(expected, **user_before)
        native_mode = False
        if platform == 'linux':
            with tarfile.open(new, 'r:gz') as archive:
                assert archive.getmember('UrbanChaos-BurnerEdition-' + VERSION + '-Linux-Proton/burner.sh').mode == 0o755
            if os.name != 'nt':
                assert stat.S_IMODE((root / 'burner.sh').stat().st_mode) == 0o755
                native_mode = True
        update.cleanup(root)
        assert not (root / update.STAGE).exists()
        child = subprocess.run([sys.executable, '-B', str(Path(__file__).resolve()),
                                '--sync-root', str(root)], capture_output=True, text=True)
        with (evidence / (platform + '-installed-copy.log')).open('x', encoding='utf-8') as log:
            log.write(child.stdout + child.stderr)
        assert child.returncode == 0, child.stdout + child.stderr
        result = json.loads(child.stdout)
        assert all((root / n).read_bytes() == b for n, b in preserved.items())
        result.update(platform=platform, host=os.name, baseline_archive_sha256=sha(old),
            candidate_archive_sha256=new_record['sha256'], actual_published_updater=True,
            downloaded_hash_and_manifest_verified=True, prepare_apply_cleanup_verified=True,
            managed_files_verified=len(expected), unchanged_interpreter_files=len(interpreter),
            new_artwork_files=sorted(set(artwork) - set(old_info.get('artwork', {}))),
            changed_artwork_files=sorted(n for n in set(artwork) & set(old_info.get('artwork', {}))
                                        if artwork[n] != old_info['artwork'][n]),
            shell_archive_mode_checked=platform == 'linux', native_shell_mode_checked=native_mode,
            launcher_ui_tested=False, independent_worker_tested=False,
            live_github_update_tested=False, live_proton_tested=False)
        return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--candidate-dir', type=Path)
    parser.add_argument('--evidence-dir', type=Path)
    parser.add_argument('--platform', choices=tuple(SUFFIX), action='append')
    parser.add_argument('--sync-root', type=Path, help=argparse.SUPPRESS)
    args = parser.parse_args()
    if args.sync_root:
        sync_installed(args.sync_root.resolve())
        return
    if not args.candidate_dir or not args.evidence_dir:
        parser.error('--candidate-dir and --evidence-dir are required')
    if os.environ.get('RECOMPLAUNCHER') == '1':
        parser.error('Run outside RecompLauncher; this verifies the standalone updater')
    candidate, evidence = args.candidate_dir.resolve(), args.evidence_dir.resolve()
    assert evidence.is_relative_to(ROOT / 'build'), 'Keep evidence inside this workspace build directory'
    host = 'windows' if os.name == 'nt' else 'linux'
    output = evidence / ('hd-update-delivery-' + host + '.json')
    assert not output.exists(), 'Preserve previous evidence; choose a new evidence directory'
    evidence.mkdir(parents=True, exist_ok=True)
    receipt = read(candidate / 'package-verification.json')
    assert receipt['version'] == VERSION and receipt['runtime_sha256'] == RUNTIME_SHA256
    assert all(row.get('exit', row.get('exit_code')) == 0 for row in receipt.get('checks', []))
    manifest = read(ROOT / 'artwork/hd-ui/manifest.json')
    assert len(manifest['assets']) == 184
    artwork = {'hd-ui/' + row['png']: row['png_sha256'] for row in manifest['assets']}
    assert len(artwork) == 102
    published, modules = published_modules()
    results = []
    for platform in args.platform or SUFFIX:
        print('Replaying published v0.3 updater and installed HD delivery:', platform, flush=True)
        results.append(replay(platform, candidate, receipt, artwork, published, modules, evidence))
    record = dict(version=VERSION, baseline_tag='v0.3', baseline_commit=SOURCE_COMMIT,
        baseline_source_sha256=SOURCE_SHA256, script_sha256=sha(__file__),
        runtime_sha256=RUNTIME_SHA256, artwork_manifest_sha256=sha(ROOT / 'artwork/hd-ui/manifest.json'),
        artwork_records=184, artwork_files=102, host=host, results=results,
        limitation='Offline published-updater replay and real installed-copy path with synthetic title inputs. '
                   'No launcher UI, independent helper handoff, live download, account, game, or Proton gameplay.')
    with output.open('x', encoding='utf-8') as stream:
        json.dump(record, stream, indent=2)
        stream.write('\n')
    print('PASS:', output, flush=True)


if __name__ == '__main__':
    main()
