"""Bounded reader for the locally supplied Roll Call v16 mission descriptors.

The May and October disc readers have already validated the exact WAD pair.
Read script records as data only. An unsupported command leaves the whole
script opaque. Never run a guessed prefix or treat a create request as a spawn.
"""
import math
import struct


class _Reader:
    def __init__(self, data):
        self.data = data
        self.pos = 0

    def take(self, n):
        start = self.pos
        self.pos += n
        if self.pos > len(self.data):
            raise ValueError('Truncated Roll Call mission record')
        return self.data[start:self.pos]

    def unpack(self, fmt):
        return struct.unpack(fmt, self.take(struct.calcsize(fmt)))

    def count(self, limit=1024):
        n, = self.unpack('<I')
        if n > limit:
            raise ValueError('Excessive Roll Call record count')
        return n

    def blob(self):
        return self.take(self.count(16384))

    def text(self):
        data = self.take(self.count())
        if data and (data[-1] or b'\0' in data[:-1]):
            raise ValueError('Invalid Roll Call string')
        return data[:-1].decode('latin1')

    def floats(self, n):
        values = self.unpack('<' + str(n) + 'f')
        if not all(math.isfinite(x) for x in values):
            raise ValueError('Invalid Roll Call coordinate')
        return values

    def rows(self, fmt):
        return tuple(struct.iter_unpack(fmt, self.take(self.count()*struct.calcsize(fmt))))

    def end(self):
        if self.pos != len(self.data):
            raise ValueError('Unconsumed Roll Call data')

    def separator(self):
        if self.take(4) != b'[--]':
            raise ValueError('Invalid Roll Call record separator')


def _commands(code, entity_count, flag_count, trigger_count, script_count):
    # Fixed argument layouts from native/mission_command.c plus prototype
    # layouts checked through each script's own terminator. Preserve raw IDs
    # (including navigation/behaviour references) without guessing semantics.
    if not code or len(code) % 4 or not code.endswith(b'\xff'*4):
        raise ValueError('Invalid Roll Call script')
    r = _Reader(code)
    def padded_string():
        return r.take(r.count()).split(b'\0', 1)[0].decode('latin1')

    commands = []
    while True:
        op, = r.unpack('<i')
        if op == -1:
            r.end()
            return tuple(commands)
        if op in (42, 57):
            arg = padded_string()
        elif op in (25, 26, 46):
            # Sound bank, optional mix preset, optional source actor.
            arg = (r.count(1), padded_string())
            if op != 46:
                arg += (padded_string(),)
            if op == 26:
                actor, = r.unpack('<i')
                if not -1 <= actor < entity_count:
                    raise ValueError('Invalid Roll Call sound source')
                arg += (actor,)
        elif op in (6, 21):
            arg, = r.floats(1)
        elif op in (18, 19, 20):
            arg = None
        elif op in (2, 3):
            arg, = r.unpack('<i')
        elif op in (14, 15):
            arg = r.unpack('<iii')
        elif op == 30:
            arg = r.unpack('<ii')
        elif op in (5, 10, 11, 16, 17, 22, 23, 43, 52, 53, 61):
            arg, = r.unpack('<i')
            bound = (script_count if op == 5 else flag_count if op in (10, 11) else
                     trigger_count if op in (52, 53) else entity_count)
            if not -1 <= arg < bound:
                raise ValueError('Invalid Roll Call script reference')
        else:
            return None
        commands.append((op, arg))


def _scripts(r, limits):
    scripts = []
    count = r.count(64)
    for _ in range(count):
        name, code = r.text(), r.blob()
        scripts.append(dict(name=name, code=code, commands=_commands(code, *limits, count)))
    conditions = []
    for _ in range(r.count(64)):
        tests = r.rows('<ii')
        mode, = r.unpack('<I')
        choices = r.rows('<iii')
        priority, = r.unpack('<i')
        conditions.append(dict(tests=tests, mode=mode, choices=choices, priority=priority))
    groups = []
    for _ in range(r.count(64)):
        choices = r.rows('<iii')
        priority, = r.unpack('<i')
        groups.append(dict(choices=choices, priority=priority))
    for group in groups + conditions:
        if any(not -1 <= i < count for i, _, _ in group['choices']):
            raise ValueError('Invalid Roll Call script group')
    return dict(scripts=scripts, conditions=conditions, groups=groups)


def _entity(r, revision, limits):
    if r.count() != revision:
        raise ValueError('Unsupported Roll Call entity version')
    kind, asset, field = r.text(), r.text(), r.text()
    flags, = r.unpack('<I')
    matrix = r.floats(16)
    deferred = r.count(1)
    field40, = r.unpack('<I')
    scripts = _scripts(r, limits)
    name = r.text()
    links = tuple(r.text() for _ in range(r.count(64)))
    extra_size = r.count() if revision == 11 else 0
    if extra_size:
        header = r.take(28)
        if extra_size != 32 + struct.unpack_from('<H', header, 2)[0]*12:
            raise ValueError('Invalid Roll Call extra descriptor')
        r.take(extra_size-32)
    payload = r.blob()
    r.separator()
    return dict(kind=kind, name=name, asset=asset, field=field, field40=field40,
                flags=flags, deferred=bool(deferred), matrix=matrix, links=links,
                payload=payload, **scripts)


def _trigger(r, limits):
    packed, = r.unpack('<I')
    kind, shape = packed & 63, (packed >> 7) & 7
    position = r.floats(3)
    delay, = r.floats(1)
    once = r.count(1)
    r.take(8)
    matrix = r.floats(16)
    custom = r.count(1)
    boxes, subjects, events, dimensions = (), (), (), ()
    scripts = dict(scripts=[], groups=[], conditions=[])
    if custom:
        scripts = _scripts(r, limits)
        if scripts['groups']:
            props = _Reader(r.blob())
            events = props.rows('<ii')
            if any(not 0 <= group < len(scripts['groups']) for _, group in events):
                raise ValueError('Invalid Roll Call trigger group')
            props.end()
    if shape == 3 and kind in (0, 17, 37):
        r.take(4)
        boxes = tuple(r.floats(6) for _ in range(r.count(64)))
        if kind == 17:
            subjects = tuple(i for i, in r.rows('<i') if i >= 0)
            if any(i >= limits[0] for i in subjects):
                raise ValueError('Invalid Roll Call trigger subject')
    elif shape == 4 and not kind and not custom:
        dimensions = r.floats(3)
    else:
        raise ValueError('Unsupported Roll Call trigger')
    r.separator()
    return dict(kind=kind, shape=shape, once=bool(once), require_all=bool(packed & 64),
                position=position, delay=delay, matrix=matrix, boxes=boxes, dimensions=dimensions,
                subjects=subjects, events=events, **scripts)


def _checkpoint(index, entity):
    if len(entity['payload']) != 32:
        raise ValueError('Invalid Roll Call checkpoint')
    number, *fields = struct.unpack('<8i', entity['payload'])

    def event(offset):
        active, group = fields[offset:offset+2]
        if active == 0 and group == -1:
            return None
        if active != 1 or not 0 <= group < len(entity['groups']):
            raise ValueError('Invalid Roll Call checkpoint group')
        choices = entity['groups'][group]['choices']
        if len(choices) != 1 or choices[0][0] < 0:
            raise ValueError('Ambiguous Roll Call checkpoint action')
        return entity['scripts'][choices[0][0]]

    return dict(entity=index, number=number, matrix=entity['matrix'], on_restart=event(0),
                on_operated=event(2), on_post_restart=event(4), auto_fade=fields[-1])


def parse_level(data):
    """Return source-ordered entities and triggers, and checkpoints in restart order."""
    if not 0 < len(data) <= 1024*1024:
        raise ValueError('Invalid Roll Call level size')
    r = _Reader(data)
    version = r.count()
    flag_count = r.count()
    remap = r.rows('<II')
    if version != 16 or len(remap) not in (8, 11):
        raise ValueError('Unsupported Roll Call level version')
    revision = 9 if len(remap) == 8 else 11
    blocks = r.rows('<4I')
    if len(blocks) != 1 or max(blocks[0]) > 4096:
        raise ValueError('Unsupported Roll Call level sections')
    count, groups, triggers, nodes = blocks[0]
    limits = count, flag_count, triggers
    entities = [_entity(r, revision, limits) for _ in range(count)]
    for _ in range(groups):
        r.take(4)
        r.rows('<iii')
    volumes = [_trigger(r, limits) for _ in range(triggers)]
    paths = []
    for _ in range(nodes):
        key, = r.unpack('<I')
        position = r.floats(3)
        field, = r.unpack('<I')
        first = tuple(i for i, in r.rows('<I'))
        second = tuple(i for i, in r.rows('<I'))
        paths.append(dict(key=key, position=position, field=field, first=first, second=second))
    r.end()
    checkpoints = [_checkpoint(i, e) for i, e in enumerate(entities) if e['kind'] == 'RestartPoint']
    checkpoints.sort(key=lambda row: row['number'])
    return dict(entities=entities, triggers=volumes, nodes=paths, checkpoints=checkpoints,
                flag_count=flag_count, remap=remap, revision=revision)


def ordered_starts(data):
    """Match the game's lowest-number checkpoint rule, then the arena/test-map starts."""
    level = parse_level(data)
    starts = [row['matrix'] for row in level['checkpoints']]
    for kind in ('PlayerSpawnPoint', 'Mainplayer'):
        if not starts:
            starts = [e['matrix'] for e in level['entities'] if e['kind'] == kind]
    if not starts or any(m[3::4] != (0, 0, 0, 1) for m in starts):
        raise ValueError('Invalid Roll Call start transforms')
    return tuple(starts)
