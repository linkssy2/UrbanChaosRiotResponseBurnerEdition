"""Windowless RecompLauncher entry point; reuse the verified disc/setup worker."""
from pathlib import Path
import argparse
import json
import os
import sys
import uuid

import import_game as worker


def progress(message, percent=0):
    print('progress ' + str(max(0, min(100, percent)) / 100) + ' ' + str(message).replace('\n', ' '), flush=True)


def prepare(data, game=None):
    done = data / 'recomplauncher-ready.json'
    worker.unlinked_path(done, root=data)
    previous = worker.read_record(done, data) if done.exists() else {}
    picked = None
    if game is not None:
        game = Path(game).absolute()
        worker.unlinked_path(game, root=game)
        if not game.is_file():
            raise ValueError('Select your supported original Xbox ISO/XISO.')
        stat = game.stat()
        picked = {'path': str(game), 'size': stat.st_size, 'mtime_ns': stat.st_mtime_ns}
    # A killed import can leave the intact preceding installation in its backup.
    if not (data / 'installed').exists():
        backups = [p for p in data.glob('.previous-*') if (p / 'installed.json').is_file()]
        if len(backups) == 1:
            worker.unlinked_path(backups[0], root=data)
            backups[0].rename(data / 'installed')
    available = worker.ready(data)
    changed = picked is not None and previous.get('input') != picked
    done.unlink(missing_ok=True)
    if not available or changed:
        if game is None:
            raise ValueError('Game data needs repair. Select your Xbox ISO again in Easy Setup.')
        cancel = data / ('.cancel-recomp-' + uuid.uuid4().hex)
        worker.import_iso(game, data, cancel)  # Fully import; later updates need no ISO.
    worker.launch(data, prepare_only=True)
    record = {'version': 1, 'input': picked or previous.get('input'),
              'runtime_manifest': worker.sha(worker.ROOT / 'tools/runtime-manifest.json')}
    temporary = done.with_name('.ready-' + uuid.uuid4().hex)
    try:
        temporary.write_text(json.dumps(record), encoding='utf-8')
        os.replace(temporary, done)
    finally:
        temporary.unlink(missing_ok=True)
    progress('Already built' if available and not changed else 'Ready to play', 100)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=('prepare', 'play'))
    parser.add_argument('--game', type=Path)
    parser.add_argument('--skip-startup', action='store_true')
    parser.add_argument('--diagnostics', action='store_true')
    args = parser.parse_args(argv)
    try:
        if os.environ.get('RECOMPLAUNCHER') != '1':
            raise ValueError('Start this entry point through RecompLauncher, or use Play Burner Edition.')
        data = worker.selected_data()
        worker.progress = progress
        # OS-backed locks are released even if RecompLauncher cancels the process tree.
        with worker.setup_lock(worker.ROOT), worker.setup_lock(data):
            import managed_saves
            hdd = data / 'xbe-runtime/hdd'
            worker.unlinked_path(hdd, root=data)
            managed_saves.recover(hdd)
            if args.action == 'prepare':
                prepare(data, args.game)
            else:
                if not worker.ready(data):
                    raise ValueError('Run Easy Setup before playing.')
                worker.launch(data, skip_startup=args.skip_startup, support_logging=args.diagnostics)
        return 0
    except (OSError, ValueError, RuntimeError, KeyError, TypeError) as error:
        print(str(error), file=sys.stderr, flush=True)
        return 1


if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8')
    sys.stderr.reconfigure(encoding='utf-8')
    raise SystemExit(main())
