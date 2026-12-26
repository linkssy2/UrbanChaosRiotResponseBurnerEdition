"""Local, opt-in, bounded support logs shared by Windows and Proton setup."""
from pathlib import Path
from contextlib import nullcontext
import datetime
import json
import os
import re
import stat
import sys
import threading
import time
import uuid

import shader_seed

ACTION_LIMIT = 8 * 1024 * 1024
GAME_LIMIT = 64 * 1024 * 1024
HANG_LIMIT = 64 * 1024
HANG_SECONDS = 30
POLL_SECONDS = 1
KEEP = 30
_action = None


def checked(root, relative, *, data_name='GameData'):
    path = Path(root) / data_name / relative
    shader_seed.unlinked(path, root=root)
    if path.exists():
        info = path.stat()
        if not stat.S_ISDIR(info.st_mode) and (not stat.S_ISREG(info.st_mode) or info.st_nlink != 1):
            raise ValueError('Diagnostic paths must not be linked or special files.')
    return path


def enabled(root):
    try:
        path = checked(root, '.diagnostic-logging')
        return path.is_file() and path.stat().st_size == 2 and path.read_bytes() == b'1\n'
    except (OSError, ValueError):
        return False


def status(root):
    return {'diagnostic_logging': enabled(root), 'diagnostics_dir': str(Path(root) / 'GameData/logs')}


def configure(root, value):
    if value not in ('on', 'off'):
        raise ValueError('Choose diagnostic logging on or off.')
    path = checked(root, '.diagnostic-logging')
    if value == 'off':
        path.unlink(missing_ok=True)
    else:
        path.parent.mkdir(parents=True, exist_ok=True)
        temporary = checked(root, '.diagnostic-' + uuid.uuid4().hex)
        try:
            with temporary.open('xb') as stream:
                stream.write(b'1\n')
            os.replace(temporary, path)
        finally:
            temporary.unlink(missing_ok=True)
    return dict(status(root), message='Diagnostic logging ' + value + '. Applies to the next game session; logs stay local.')


class Session:
    def __init__(self, root, kind, limit, *, opt_in=None, data_name='GameData'):
        self.root = root
        self.data_name = data_name
        self.opt_in = opt_in
        self.stream = None
        self.remaining = limit
        self.path = None
        if not (enabled(root) if opt_in is None else opt_in):
            return
        try:
            folder = checked(root, 'logs', data_name=data_name)
            folder.mkdir(parents=True, exist_ok=True)
            # Only retire our own regular session files, never arbitrary player files.
            prior = sorted(folder.glob(kind + '-*.log'))
            for path in prior[:max(0, len(prior) - KEEP + 1)]:
                checked(root, 'logs/' + path.name, data_name=data_name).unlink()
            stamp = datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%dT%H%M%S.%fZ')
            self.path = checked(root, 'logs/' + kind + '-' + stamp + '-' + uuid.uuid4().hex[:8] + '.log',
                                data_name=data_name)
            self.stream = self.path.open('xb', buffering=0)
        except (OSError, ValueError):
            self.stream = None

    def append(self, payload):
        if self.stream is None or self.remaining <= 0:
            return
        if isinstance(payload, str):
            payload = payload.encode('utf-8', 'replace')
        marker = b'\n[Diagnostic log size limit reached]\n'
        if len(payload) > self.remaining:
            payload = payload[:max(0, self.remaining - len(marker))] + marker[:self.remaining]
        try:
            written = self.stream.write(payload)
            self.remaining -= written
        except OSError:
            self.close()  # A full/read-only disk must not prevent playing or setup.

    def close(self):
        if self.stream is not None:
            try:
                self.stream.close()
            except OSError:
                pass
            self.stream = None


# Runtime output can contain personal paths, settings and online identifiers.
# Keep only explicit progress records in a hang report, never a raw stderr tail.
_PREFIX = re.compile(rb'^\[\d+\.\d+ \d+\] ')
_FPS = re.compile(rb'Presentation sample: (\d{1,5}\.\d) FPS')
_OPEN = re.compile(rb'open [dD]:[\\/](LoadingScreen\d{1,4}\.lst|coopcharacters\.lst|\d{1,3}-\d{1,3}\.(?:geo|ent))', re.I)
_WAIT = re.compile(rb'Render wait: kind=[0-5] target=\d{1,20} done=\d{1,20} stage=(?:render|present|fence) fence=\d{1,20}')


class GameWatch:
    """Observe the child independently of the blocking stderr reader. Never stop it."""
    def __init__(self, session, proc, version, runtime_sha256, source_mode):
        self.session = session
        self.proc = proc
        self.metadata = dict(version=version, runtime_sha256=runtime_sha256,
                             source_mode=source_mode, game_log=session.path.name if session.path else None)
        self.started = self.checked_at = time.monotonic()
        self.frame = self.loading = self.fps = self.asset = self.wait = None
        self.active = set()
        self.pending = b''
        self.report = None
        self.lock = threading.Lock()
        self.stop = threading.Event()
        self.thread = None

    def feed(self, chunk):
        if not self.session.stream or self.session.remaining <= 0:
            return
        lines = (self.pending + chunk).split(b'\n')
        self.pending = lines.pop()[:4096]
        with self.lock:
            for line in lines:
                prefix = _PREFIX.match(line)
                if not prefix:
                    continue
                msg = line[prefix.end():].rstrip(b'\r')
                frame = _FPS.fullmatch(msg)
                opened = _OPEN.fullmatch(msg)
                wait = _WAIT.fullmatch(msg)
                if frame:
                    self.frame = time.monotonic()
                    self.fps = float(frame[1])
                    self.wait = None
                elif opened:
                    self.asset = opened[1].decode('ascii').lower()
                    if self.asset.startswith('loadingscreen') and self.loading is None:
                        self.loading = time.monotonic()
                    elif self.asset.endswith('.ent'):
                        self.loading = None
                elif wait:
                    self.wait = msg.decode('ascii')

    def check(self, *, closing=False):
        if not self.session.stream or self.session.remaining <= 0:
            return
        with self.lock:
            now = time.monotonic()
            # A suspended laptop or Deck can wake with both clocks far ahead.
            if now - self.checked_at >= HANG_SECONDS:
                if 'startup-no-presentation' not in self.active:
                    self.started = now
                if self.frame is not None and 'presentation-stalled' not in self.active:
                    self.frame = now
                if self.loading is not None and 'loading-stalled' not in self.active:
                    self.loading = now
            self.checked_at = now
            current = set()
            if self.frame is not None and now - self.frame >= HANG_SECONDS:
                current.add('presentation-stalled')
            elif self.frame is None and now - self.started >= 120:
                current.add('startup-no-presentation')
            if self.loading is not None and now - self.loading >= HANG_SECONDS:
                current.add('loading-stalled')
            changes = current ^ self.active
            if closing:
                changes &= self.active
            if not changes:
                return
            details = dict(self.metadata, utc=datetime.datetime.now(datetime.timezone.utc).isoformat(),
                           last_fps=self.fps, last_asset=self.asset, render_wait=self.wait,
                           seconds_since_frame_sample=round(now-self.frame, 1) if self.frame is not None else None,
                           loading_seconds=round(now-self.loading, 1) if self.loading is not None else None)
            resumed = self.active - current
            self.active = current
        # Only this monitor writes the report. Do disk I/O outside the reader lock.
        if self.report is None:
            self.report = Session(self.session.root, 'hang', HANG_LIMIT, opt_in=self.session.opt_in,
                                  data_name=self.session.data_name)
        for reason in sorted(changes):
            event = 'resumed' if reason in resumed else 'suspected-hang'
            line = (json.dumps(dict(details, event=event, reason=reason)) + '\n').encode('ascii')
            if len(line) > self.report.remaining:
                # Leave a usable sequence of complete records at the size limit.
                self.report.remaining = 0
                break
            self.report.append(line)

    def run(self):
        try:
            while not self.stop.wait(POLL_SECONDS):
                if self.proc.poll() is not None:
                    break
                self.check()
            self.check(closing=True)
        finally:
            if self.report:
                self.report.close()

    def __enter__(self):
        if self.session.stream:
            self.thread = threading.Thread(target=self.run, name='Game progress', daemon=True)
            try:
                self.thread.start()
            except (RuntimeError, OSError):
                self.thread = None  # Running the game takes priority.
        return self

    def __exit__(self, *exc):
        if self.thread:
            self.stop.set()
            self.thread.join(timeout=2)


def watch_game(session, proc, version, runtime_sha256, source_mode):
    if session.stream is None:
        return nullcontext(None)
    return GameWatch(session, proc, version, runtime_sha256, source_mode)


def start(root, action):
    global _action
    finish()
    _action = Session(root, 'launcher', ACTION_LIMIT)
    record('Action=' + action + ' Python=' + sys.version + ' platform=' + sys.platform)


def record(message):
    if _action is not None:
        _action.append(datetime.datetime.now(datetime.timezone.utc).isoformat() + ' ' + str(message) + '\n')


def finish():
    global _action
    if _action is not None:
        _action.close()
        _action = None
