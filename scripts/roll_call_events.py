"""Convert Roll Call mission descriptors into private, bounded runtime data.

The map's direct checkpoint links remain available separately from event_data.
Neither representation imports a campaign save or grants mission completion.
"""
import math
import re
import struct

from roll_call_entities import parse_level
from roll_call_dialogue import cue_id


def checkpoint_boxes(raw_ent):
    """Return (ordered start index, world XYZ min/max in centimetres) pairs."""
    level = parse_level(raw_ent)
    points = level['checkpoints']
    if len(points) < 2 or len({p['number'] for p in points}) != len(points):
        return ()
    entities = level['entities']
    triggers = level['triggers']
    indices = {p['entity']: i for i, p in enumerate(points)}
    controls = {}
    for owner, obj in enumerate(entities + triggers):
        for script in obj['scripts']:
            if script['commands'] is None:
                # An opaque script could disable an otherwise valid volume.
                return ()
            for op, arg in script['commands']:
                if op in (52, 53) and arg >= 0:
                    # A later checkpoint can disable an earlier one on
                    # operation. At that point the earlier start is obsolete.
                    source = indices.get(owner)
                    if (op != 53 or source is None or points[source]['on_operated'] is not script or
                            points[source]['on_restart'] is script or points[source]['on_post_restart'] is script):
                        source = 0
                    controls[arg] = min(source, controls.get(arg, source))

    result = []
    for i, t in enumerate(triggers):
        # native/mission_trigger_actor.c queries PLAYER for kind 37. Type 1
        # dispatches the enter group, distinct from startup and exit scripts.
        if (t['kind'] != 37 or t['shape'] != 3 or t['conditions'] or t['delay'] or
                t['require_all'] or len(t['boxes']) != 1):
            continue
        events = [(kind, group) for kind, group in t['events'] if kind != -1]
        if len(events) != 1 or events[0][0] != 1:
            continue
        choices = t['groups'][events[0][1]]['choices']
        if len(choices) != 1 or choices[0][0] < 0 or choices[0][1:] != (0, 99):
            continue
        commands = t['scripts'][choices[0][0]]['commands']
        targets = [(pos, indices[arg]) for pos, (op, arg) in enumerate(commands)
                   if op == 16 and arg in indices]
        if len(targets) != 1:
            continue
        pos, start = targets[0]
        if not start or controls.get(i, len(points)) <= start:
            continue
        if entities[points[start]['entity']]['deferred']:
            continue
        # May queues a fire-truck button before the checkpoint. Do not infer
        # operation after waits, branches, flag changes or actor interactions.
        if any(op != 22 or arg < 0 or entities[arg]['kind'] != 'GenericButton'
               for op, arg in commands[:pos]):
            continue
        box = t['boxes'][0]
        center = t['position']
        if (t['matrix'][:12] != (1,0,0,0, 0,1,0,0, 0,0,1,0) or
                t['matrix'][12:] != (*center, 1) or
                any(not -1e6 <= box[d] < box[d+3] <= 1e6 or
                    abs((box[d]+box[d+3])*.5-center[d]) > .01 for d in range(3))):
            continue
        result.append((start, box))
    return tuple(sorted(result))


def prop_hp(row):
    """Admit breakable props with a verified closed pose and damage threshold."""
    spec = {'ISEBreakable': (24, 8), 'BreakableProp': (48, 32)}.get(row['kind'])
    if not spec or len(row['payload']) != spec[0]:
        return 0
    name = row['asset'].replace('\\', '/').split('/')[-1].lower()
    debris = name == 'sim_debris_skin.amf'
    if not debris and name not in ('sim_gate_skin.amf', 'sis_gate_skin.amf',
                                   'sim_baricadeddoor_skin.amf', 'sis_breakdoor_skin.amf'):
        return 0
    enabled, group = struct.unpack_from('<ii', row['payload'], spec[1])
    if not enabled:
        # October 0-99: Collision Damage is independent of OnDestroy (0x233d18).
        if (row['kind'] != 'BreakableProp' or group != -1 or
                row['asset'] != r'Assets_Scene_items\02-01\SIM_Debris\SIM_Debris_skin.amf' or
                struct.unpack_from('<ii', row['payload'], 4) != (1, 0) or
                struct.unpack_from('<ii', row['payload'], 40) != (1, 0) or
                row['groups'] or row['deferred']):
            return 0
    elif enabled != 1 or not 0 <= group < len(row['groups']):
        raise ValueError('Invalid Roll Call breakable door')
    hp, = struct.unpack_from('<f', row['payload'])
    if not 4 <= hp <= 1020 or hp % 4:
        raise ValueError('Invalid Roll Call breakable door')
    return int(hp / 4)  # Same 400 -> 100 scale as the character damage tables.


# RCEVENT1 carries only state changes that the portable runtime understands.
# Keep the original entity and trigger index spaces, including navigation slots.
def _actor(row, entities, messages=None):
    kind = row['kind']
    raw = row['payload']
    pose = row['matrix']
    role = ''
    item = prop_hp(row)
    bits = int(not row['deferred'])
    if kind == 'TestWeapon' and len(raw) == 4:
        item, = struct.unpack('<I', raw)
    if kind == 'Character':
        # Optional faction, initial behaviour, role, optional spawn, extra fields.
        if len(raw) < 20 or len(raw) % 4:
            raise ValueError('Invalid Roll Call character')
        fields = [v for v, in struct.iter_unpack('<i', raw)]
        faction = fields[0]
        if faction not in (0, 1):
            raise ValueError('Invalid Roll Call faction')
        actor, has_spawn = fields[faction+2:faction+4]
        if not 0 <= actor < len(entities) or has_spawn not in (0, 1):
            raise ValueError('Invalid Roll Call character role')
        role = entities[actor]['kind']
        if role in ('BurnersBruteBehaviour', 'BurnersBlazerBehaviour', 'BurnersBangerBehaviour',
                    'SaintsProphetBehaviour', 'SaintsAvengerBehaviour', 'BangerHostageTaker'):
            bits |= 2
        if has_spawn:
            if len(fields) < faction+5:
                raise ValueError('Missing Roll Call character spawn')
            target = fields[faction+4]
            if not 0 <= target < len(entities) or entities[target]['kind'] != 'CharacterSpawnPoint':
                raise ValueError('Invalid Roll Call character spawn')
            pose = entities[target]['matrix']

    def group(offset):
        enabled, index = struct.unpack_from('<ii', raw, offset*4)
        if not enabled:
            return -1
        if enabled != 1 or not 0 <= index < len(row['groups']):
            raise ValueError('Invalid Roll Call actor event')
        return index

    create = finish = begin = operate = destroy = restart = post = -1
    if kind == 'SimpleCutscene':
        if len(raw) not in (16, 20) or struct.unpack_from('<I', raw, 12)[0] != (len(raw) == 20):
            raise ValueError('Invalid Roll Call cutscene event')
        if len(raw) == 20:
            item = 1 + struct.unpack_from('<I', raw, 16)[0]
    elif kind == 'ScreenMessage' and messages is not None:
        # May 0x242410 calls InteractHudActivate(index). The card lives
        # eight seconds. Store its sprite ID above the duration byte.
        if len(raw) != 4 or row['links']:
            raise ValueError('Invalid May HUD card')
        index, = struct.unpack('<I', raw)
        icons = {0: 6, 1: 6, 2: 1, 7: 3, 8: 6, 9: 6, 10: 1}
        if index not in icons or not messages.get(index):
            raise ValueError('Unknown May HUD card')
        role, item = messages[index], 8 | (icons[index] << 8)
    elif kind == 'ScreenMessage':
        if len(raw) != 12 or len(row['links']) != 1 or not row['links'][0]:
            raise ValueError('Invalid October HUD card')
        icon, duration, reserved = struct.unpack('<IfI', raw)
        if icon not in (0, 2, 6, 7) or reserved:
            raise ValueError('Unknown October HUD card')
        if not 0 < duration <= 60 or not duration.is_integer():
            raise ValueError('Invalid Roll Call message duration')
        role, item = row['links'][0], int(duration) | (icon << 8)
    elif kind == 'AnimatingProp' and row['scripts']:
        create = group(0)
    elif kind == 'RestartPoint':
        restart, operate, post = group(1), group(3), group(5)
    elif kind in ('ScriptController', 'EnvScriptPlay') and len(raw) == 8:
        create = group(0)
        # 3-01's countdown ends with three waves of explosions, then a 2s delay
        # before mission failure. The HUD clock ends at the explosions.
        for script in row['scripts']:
            if script['name'] == 'Countdown To Oblivion':
                commands = script['commands'] or ()
                waits = [arg for op, arg in commands if op == 21]
                if commands[-1:] == ((19, None),) and waits == [30, 30, 60, 30, 25, 5, .5, .5, 2]:
                    item = int(sum(waits[:6]))
    elif kind in ('WaveController', 'FriendlyWaveController') and len(raw) == 16:
        create, finish = group(0), group(2)
    elif kind == 'GenericButton' and len(raw) == 60:
        operate, begin = group(2), group(4)
        # The May forecourt trigger operates the pumps by script only.
        # Their single event has a group but no player-use slot.
        if (row.get('name') == 'gas pumps' and operate == begin == -1 and
                len(row['groups']) == 1 and row['groups'][0]['choices'] == ((0, 0, 99),)):
            operate = 0
        # The May shutter has an explicit "begin operate" event. Other
        # GenericButtons include fire trucks operated exclusively by scripts.
        if begin >= 0 and operate >= 0:
            bits |= 4
    elif kind == 'GenericDoor' and len(raw) == 132 and row.get('name') == 'shutter opens and closes':
        operate = group(11)
    elif kind == 'ButtonProp' and len(raw) == 68:
        # October valve / fire escape buttons. Missing slots are not events.
        operate = group(6)
        if operate < 0:
            operate = group(2)
        if operate >= 0:
            bits |= 4 if struct.unpack_from('<I', raw, 52)[0] else 8
    elif kind == 'BreakableProp' and len(raw) == 48:
        destroy = group(8)
    elif kind == 'ISEBreakable' and len(raw) == 24:
        destroy = group(2)
    elif kind == 'GlassPane' and len(raw) == 44:
        destroy = group(7)
    if bits & 4 and kind in ('GenericButton', 'ButtonProp'):
        # May GenericButton::EnquireMethod reads OperateTime, field 11.
        # October ButtonProp stores Operate Time before its event slots.
        seconds, = struct.unpack_from('<f', raw, 44 if kind == 'GenericButton' else 0)
        if not 0 <= seconds <= 2.55:
            raise ValueError('Invalid Roll Call operation time')
        item = round(seconds*100)
    return (bits, item, *pose, create, finish, begin, operate, destroy, restart, post), role


def _fields(row):
    return tuple(n for n, in struct.iter_unpack('<i', row['payload']))


def _rescues(entities):
    # Resolve actual character -> initial behaviour -> action references.
    # Only traverse the known links. Do not guess by actor name or proximity.
    starts, guards = {}, {}
    for i, row in enumerate(entities):
        if row['kind'] != 'Character':
            continue
        p = _fields(row)
        start, role = p[1+p[0]:3+p[0]]
        if not 0 <= start < len(entities):
            continue
        if entities[start]['kind'] == 'HostageTakerBehaviour':
            spec = _fields(entities[start])
            if len(spec) == 11 and spec[0] == 1:
                guards[spec[1]] = i
        else:
            starts[i] = start, entities[role]['kind']
    for i, (start, role) in starts.items():
        mode = 1 if role == 'CivilianBehaviour' else 0
        gate = action = -1
        groups = []
        for _ in range(12):
            if not 0 <= start < len(entities):
                break
            node = entities[start]
            kind = node['kind']
            if kind not in ('ReadyToBeCarried', 'JoinPlayersTeam', 'HostageBehaviour',
                            'InteractiveScriptedBehaviour', 'PlayLoopedAnimBehaviour',
                            'CivilianInDanger', 'WhenPlayerInRangeRunBehaviour',
                            'FaceEntityBehaviour', 'MoveRunBehaviour', 'Idle',
                            'ScriptedBehaviour', 'PlayAnimBehaviour'):
                break
            v = _fields(node)
            if kind == 'ReadyToBeCarried':
                mode = 1
                break
            if kind == 'JoinPlayersTeam':
                mode = 2
                break
            if kind == 'HostageBehaviour':
                mode = 2
                start = v[0]
            elif kind == 'PlayLoopedAnimBehaviour' and len(v) >= 4:
                if len(v) >= 5 and v[3] == 1:
                    gate = v[4]
                nearby = (len(v) >= 5 and 0 <= v[-1] < len(entities) and
                          entities[v[-1]]['kind'] == 'WhenPlayerInRangeRunBehaviour')
                start = v[-1] if nearby else v[2]
            elif kind == 'CivilianInDanger' and len(v) in (10, 11):
                if v[-8] == 1:
                    gate = v[-7]  # Debris destruction frees this civilian.
                start = v[-6]
            elif kind == 'InteractiveScriptedBehaviour' and len(v) in (12, 17, 18):
                if action >= 0:
                    break
                action = start
                groups = [v[j+1] for j in range(0, 6 if len(v) == 12 else 8, 2) if v[j]]
                if len(v) == 12:
                    mode = 2
                    break
                start = v[-3]
            elif kind == 'ScriptedBehaviour' and mode == 2 and action < 0 and len(v) == 3 and v[0]:
                action, groups = start, [v[1]]
                break
            elif kind in ('MoveRunBehaviour', 'FaceEntityBehaviour', 'WhenPlayerInRangeRunBehaviour',
                          'PlayAnimBehaviour', 'Idle') and v:
                start = v[-1]
            else:
                break
        if mode:
            if len(groups) > 2 or any(not 0 <= g < len(entities[action]['groups']) for g in groups):
                raise ValueError('Invalid Roll Call rescue group')
            yield i, mode, gate, guards.get(i, -1), action, *(groups+[-1, -1])[:2]


# Durations in 30 Hz ticks from the pinned October SKTP files. KFNM +8
# stores reciprocal seconds. Ignore the idle clip before numbered clips.
_ANIMATIONS = {
    'sil_police_helicopter_skin.amf': (135, 245, 245, 135, 155, 95, 195),
    'sil_truckndoor_skin.amf': (55,), 'sis_couriervan_skin.amf': (195,),
    'sil_firetruck_skin.amf': (90,), 'sil_trucknwall_skin.amf': (100,),
    'sis_fire_escape_skin.amf': (60,), 'sis_collapsing_rubble_skin.amf': (5,),
    'sih_fire_ladder_skin.amf': (59,),
}


def _animations(entities):
    for i, row in enumerate(entities):
        if row['kind'] != 'AnimatingProp' or not row['scripts']:
            continue
        name = row['asset'].replace('\\', '/').split('/')[-1].lower()
        durations = _ANIMATIONS.get(name)
        if not durations:
            continue
        v = _fields(row)
        pos = 4
        clips = []
        for slot, ticks in enumerate(durations):
            n = v[pos]
            if n not in (1, 2):
                raise ValueError('Invalid Roll Call animation trigger')
            flags = v[pos+1:pos+1+n]
            pos += n+1
            begin, end = (v[j+1] if v[j] else -1 for j in (len(v)-38+2*slot, len(v)-20+2*slot))
            clips.append((ticks/30, flags[0], flags[1] if n == 2 else -1, begin, end))
        yield i, clips


def particle_assets(raw_ent, bank, resources, images):
    """Resolve the level's SimpleParticleSystem links and resident impact presets."""
    from roll_call_textures import _word, _source, _decode

    def base(name):
        return name.replace('/', '\\').rsplit('\\', 1)[-1].lower()

    systems = {base(k): v for k, v in resources.items() if k.lower().endswith('.simpleparticlesystem')}
    if not systems:
        return []
    names = [(i, base((e['links'] or [e['asset']])[0]))
             for i, e in enumerate(parse_level(raw_ent)['entities']) if e['kind'] == 'ParticleSystem']
    # Negative keys group resident, dynamically spawned effects. Keep the
    # order in sync with Events::Preset. Placed systems use entity IDs.
    for n, name in enumerate(('am-exp-sml-fireball', 'am-exp-sml-smoke', 'am-exp-sml-sparks',
                              'molotovburstflame1', 'brick-dust', 'molotovburstflame2', 'molotovburstflame3',
                              'water-spray', 'fireman-water-spray', 'csgasbody', 'csgasemit',
                              'pipefireball', 'pipering', 'pipesmoke', 'pipesparks', 'pipesparks2',
                              'riotballs', 'riotfireball', 'riotpuff', 'riotsmoke', 'riotsparks',
                              'blood', 'bloodsplat', 'molotovtrail1', 'molotovtrail2', 'pistol1', 'pistol2',
                              'debris-concrete', 'debris-wood', 'grey-dust', 'sparks', 'sml-flame',
                              'pistol3', 'shotgun1', 'shotgun2', 'shotgun3',
                              'tazerdischarge1', 'tazerdischarge2', 'tazerdischarge3'), 1):
        key = name+'.simpleparticlesystem'
        if key in systems:
            names.append((-n, key))
    textures, effects = {}, []
    lower = bank.lower()
    for i, name in names:
        data = systems.get(name, b'')
        if not 4 < len(data) <= 8192:
            raise ValueError('Missing or invalid Roll Call particle system')
        fields = {p[0].lower(): p[1:] for line in data[4:].rstrip(b'\0').decode('latin1').splitlines()
                  if (p := line.split()) and not p[0].startswith('#')}
        # Fireman spray uses an earlier spelling and an actual missing 'P'.
        for old, new in (('emitter_minforce', 'emitter_forcemin'), ('emitter_maxforce', 'emitter_forcemax'),
                         ('article_endalpha', 'particle_endalpha')):
            if old in fields:
                fields.setdefault(new, fields[old])

        def field(k):
            if len(fields.get(k, ())) != 1:
                raise ValueError('Invalid Roll Call particle field '+k)
            return fields[k][0]

        def values(*keys):
            result = []
            for k in keys:
                count = 3 if k in ('emitter_size', 'particle_gravity', 'particle_startcolour', 'particle_endcolour') else 1
                if len(fields.get(k, ())) != count:
                    raise ValueError('Invalid Roll Call particle values '+k)
                result.extend(map(float, fields[k]))
            return result

        path = field('particle_texture').lower().encode('ascii')+b'\0'
        if path not in textures:
            offset = lower.find(path)
            if offset < 0:
                raise ValueError('Missing Roll Call particle texture')
            ref = next((m.start() for m in re.finditer(re.escape(struct.pack('<I', offset)), bank)
                        if m.start() % 4 == 0), None)
            if ref is None:
                raise ValueError('Missing Roll Call texture reference')
            textures[path] = len(images)
            images.append(_decode(bank, _source(bank, _word(bank, ref+4))))
        if (field('emitter_type') not in ('Constant', 'Burst') or field('emitter_shape') not in ('Sphere', 'Cube')
                or field('particle_blend') not in ('Alpha', 'AlphaAdd', 'Add')):
            raise ValueError('Unsupported Roll Call emitter')
        burst = field('emitter_type') == 'Burst'
        rate = -float(field('emitter_burst_num')) if burst else float(field('emitter_constant_rate'))
        if burst and rate == 0 and i == -33:
            continue  # Pistol3 is explicitly disabled in both builds.
        mode = field('particle_type')
        spin = 'particle_rotation_speed' if 'particle_rotation_speedmin' in fields else 'particle_rotatingsprite_rotationspeed'
        params = [*values('emitter_size', 'particle_lifetime'),
                  *values('emitter_forcemin', 'emitter_forcemax', 'emitter_anglemin', 'emitter_anglemax'),
                  *values('particle_gravity', 'particle_drag'),
                  *(v/255 for v in values('particle_startcolour', 'particle_startalpha',
                                           'particle_endcolour', 'particle_endalpha')),
                  *values('particle_startsize', 'particle_endsize'),
                  *(values(spin+'min', spin+'max') if mode == 'RotatingSprite' else (0, 0)),
                  rate, 0 if burst else float(field('emitter_constant_lifetime')),
                  int(field('emitter_shape') == 'Sphere'),
                  float(field('particle_motionblurredsprite_blurduration')) if mode == 'MotionBlurredSprite' else 0]
        if (len(params) != 28 or not all(math.isfinite(v) and abs(v) <= 1e5 for v in params)
                or not 0 < params[3] <= 60 or not 0 < abs(rate) <= 4096 or params[11] < 0):
            raise ValueError('Invalid Roll Call particle parameters')
        effects.append((i, ('Alpha', 'AlphaAdd', 'Add').index(field('particle_blend')), params, textures[path]))
    return effects


def _fitting_controller(data, flag_count):
    # October's four controllers use at most one flag for each action.
    # Reserve zero for no action so that flag zero is representable.
    if len(data) < 24:
        raise ValueError('Missing Roll Call lamp controller data')
    params = list(struct.unpack_from('<3f', data))
    pos = 12
    for _ in range(3):
        if pos + 4 > len(data):
            raise ValueError('Truncated Roll Call lamp controller')
        count, = struct.unpack_from('<I', data, pos)
        pos += 4
        if count > 1 or pos + count*4 > len(data):
            raise ValueError('Unsupported Roll Call lamp controller flags')
        if count:
            flag, = struct.unpack_from('<I', data, pos)
            pos += 4
            if flag >= flag_count:
                raise ValueError('Invalid Roll Call lamp controller flag')
            params.append(flag+1)
        else:
            params.append(0)
    if pos != len(data) or min(params[:3]) <= 0:
        raise ValueError('Invalid Roll Call lamp controller')
    return params


def event_data(raw_ent, effects=(), rectangles=(), cue_durations=None, messages=None, surfaces=None):
    """Encode a bounded sidecar. Do not copy scripts, executable code or debug text."""
    level = parse_level(raw_ent)
    entities, triggers = level['entities'], level['triggers']
    checkpoints = level['checkpoints']
    out = bytearray(b'RCEVENT1')

    def add(fmt, *args):
        out.extend(struct.pack('<'+fmt, *args))

    def text(value):
        data = value.encode('utf-8')
        if len(data) > 256 or any(c < 32 for c in data):
            raise ValueError('Invalid Roll Call actor label')
        add('I', len(data))
        out.extend(data)

    def group(row):
        add('iI', row['priority'], len(row['choices']))
        for choice in row['choices']:
            add('iii', *choice)

    def programs(row):
        if row['kind'] == 'DoorProp' and row['groups'] and not row['conditions']:
            # Warehouse doors call a wave group on their opening signal.
            v = _fields(row)
            if len(v) in (17,18) and v[0] == len(v)-16 and v[-8]:
                if v[-8] != 1 or not 0 <= v[-7] < len(row['groups']):
                    raise ValueError('Invalid Roll Call door group')
                g = row['groups'][v[-7]]
                row = dict(row, conditions=[dict(g, mode=0, tests=[(f, 1)]) for f in v[1:1+v[0]]])
        # These SoundRegions have no spatial box or script. Their positive
        # flags select one-shot dialogue, countdown and music cues.
        if (row['kind'] == 'SoundRegion' and len(row['links']) == 1 and
                len(row['payload']) in (24, 28) and not any(row[k] for k in ('scripts', 'groups', 'conditions'))):
            v = _fields(row)
            if v[:2] == (0, 0) and v[2] == len(v)-5 and v[-2:] == (0, 0):
                link = row['links'][0]
                event = (57, link.split('#')[-1]) if link.lower().startswith('music') else (25, (0, link))
                row = dict(row, scripts=[dict(commands=[event])], conditions=[
                    dict(mode=0, tests=[(f, 1) for f in v[3:-2]], priority=1, choices=[(0, 0, 99)])])
        add('III', len(row['scripts']), len(row['groups']), len(row['conditions']))
        for script in row['scripts']:
            start = len(out)
            add('I', 0)
            for op, arg in script['commands'] or ():
                if row['kind'] == 'FiremanFirescape_2_01' and op in (3, 14):
                    # The crew action starts after the matching move order.
                    continue
                if op in (25, 26, 46, 57):
                    key = cue_id(op, arg)
                    if key:
                        add('Ii', op, key)
                        # May 0x1A6408/0x1A6924 and October 0x1BF5D8/0x1BFB20
                        # suspend this script until a flagged sound finishes.
                        # Use the imported clip span even without an audio device.
                        if op in (25, 26) and arg[0] and cue_durations and key in cue_durations:
                            add('If', 21, cue_durations[key])
                    continue
                if op == 42:
                    continue
                if op in (18, 19):
                    add('Ii', 57, cue_id(57, 'success' if op == 18 else 'fail'))
                    add('Ii', op, -1)
                    break
                if op in (6, 21):
                    add('If', op, arg)
                elif op in (5, 10, 11, 16, 17, 22, 52, 53):
                    add('Ii', op, arg)
                else:
                    # Never interpret interactions after an unknown blocker.
                    break
            struct.pack_into('<I', out, start, (len(out)-start-4)//8)
        for g in row['groups']:
            group(g)
        for condition in row['conditions']:
            add('II', condition['mode'], len(condition['tests']))
            for flag, value in condition['tests']:
                if not 0 <= flag < level['flag_count'] or value not in (0, 1):
                    raise ValueError('Invalid Roll Call flag condition')
                add('II', flag, value)
            group(condition)

    speeds = (4.0, 4.55)
    for row in entities:
        if row['kind'] in ('Mainplayer', 'MainPlayerLeader') and len(row['payload']) >= 16:
            speeds = struct.unpack_from('<2f', row['payload'], 4)
            if not all(0 < speed <= 20 for speed in speeds):
                raise ValueError('Invalid Roll Call movement speed')
            break
    add('5I2f', level['revision'], level['flag_count'], len(entities), len(triggers),
        len(checkpoints), *speeds)
    for pt in checkpoints:
        add('I', pt['entity'])
    for row in entities:
        if row['kind'] == 'ScreenMessage' and (level['revision'] == 9) != (messages is not None):
            raise ValueError('Mismatched Roll Call HUD edition')
        data, role = _actor(row, entities, messages)
        if row['kind'] == 'SimpleCutscene' and data[1] > level['flag_count']:
            raise ValueError('Invalid Roll Call cutscene flag')
        add('II16f7i', *data)
        for value in (row['kind'], row['name'], row['asset'], role):
            text(value)
        programs(row)
    for t in triggers:
        if not t['boxes'] or t['kind'] not in (17, 37):
            add('I', 0)
            continue
        add('6I', t['kind'], t['once'], t['require_all'], len(t['boxes']),
            len(t['subjects']), len(t['events']))
        for bounds in t['boxes']:
            add('6f', *bounds)
        for index in t['subjects']:
            add('I', index)
        for event in t['events']:
            add('ii', *event)
        programs(t)
    links = list(_rescues(entities))
    motions = list(_animations(entities))
    areas = [(i, e) for i, e in enumerate(entities) if e['kind'] == 'AreaOnFire']
    fires = [(i, e) for i, e in enumerate(entities) if e['kind'] == 'FXFire']
    if links or motions or areas or fires or effects:
        out.extend(b'RCOPS001')
        add('III', len(links), len(motions), len(areas))
        for link in links:
            add('7i', *link)
        for i, clips in motions:
            add('II', i, len(clips))
            for clip in clips:
                add('f4i', *clip)
        for i, row in areas:
            x, y, z, first, hot, second, clear = struct.unpack('<3f4i', row['payload'])
            if first != 1 or second != 1:
                raise ValueError('Invalid Roll Call fire zone')
            add('I3fii', i, x, y, z, hot, clear)
        if fires or effects:
            out.extend(b'RCFIRE01')
            add('I', len(fires))
            for i, row in fires:
                if len(row['payload']) not in (48, 52):
                    raise ValueError('Invalid Roll Call fire record')
                size = struct.unpack_from('<3f', row['payload'])
                if not all(0 < f <= 2000 for f in size):
                    raise ValueError('Invalid Roll Call fire size')
                add('I3f', i, *size)
        if effects:
            out.extend(b'RCVFX001')
            add('I', len(effects))
            for i, additive, params, slot in effects:
                add('iI32f', i, additive, *params, *rectangles[slot])
            volumes = []
            for i, row in enumerate(entities):
                data = row['payload']
                kind = row['kind']
                if kind == 'FogController' and struct.unpack_from('<I', data)[0]:
                    params = struct.unpack_from('<6f', data, 4)
                elif kind == 'SmokeRoom':
                    if level['revision'] == 9:
                        params = (*struct.unpack('<4f', data), 1., 0)
                    else:
                        # October 0x224324: Colour Density, Make Player Cough.
                        *size_density, colour, cough = struct.unpack('<5fI', data)
                        if not math.isfinite(colour) or cough > 1:
                            raise ValueError('Invalid Roll Call smoke room')
                        params = (*size_density, min(2., max(0., colour)), cough)
                elif kind == 'FireJet' and struct.unpack_from('<I', data, 8)[0]:
                    params = struct.unpack_from('<2f', data)
                elif kind == 'Explosion' and row['deferred']:
                    params = struct.unpack_from('<f', data, 4)
                elif kind == 'LightFittingOmniLight':
                    red, green, blue, intensity, _, near, far, _, _ = struct.unpack('<4fI2fII', data)
                    params = red, green, blue, intensity, near, far
                elif kind == 'LightFitting':
                    linked, source, _, state, style, interval, spark = struct.unpack('<IifII2f', data)
                    if not linked or not 0 <= source < len(entities) or entities[source]['kind'] != 'LightFittingOmniLight':
                        continue
                    if state > 2 or style > 4 or not 0 < interval <= 10:
                        raise ValueError('Invalid Roll Call lamp fitting')
                    # RCVFX001 previously used SparkThreshold as brightness.
                    # Keep its old slot neutral and fill the two reserved slots.
                    params = source, style, interval, 1., state, spark
                elif kind == 'LightFittingController':
                    params = _fitting_controller(data, level['flag_count'])
                elif kind in ('CameraVibrate', 'CameraPush'):
                    strength, seconds, _, _, near, far = struct.unpack_from('<6f', data)
                    # Negative duration follows the lifetime of the owning jet.
                    x, y = struct.unpack_from('<2f', data, 24) if kind == 'CameraVibrate' else (0., 1.)
                    params = strength, max(0., seconds), near, far, x, y
                else:
                    continue
                if not all(math.isfinite(v) and 0 <= v <= 1e5 for v in params):
                    raise ValueError('Invalid Roll Call effect volume')
                volumes.append((i, *params, *([0.]*(6-len(params)))))
            add('I', len(volumes))
            for volume in volumes:
                add('I6f', *volume)
            if surfaces:
                if len(surfaces) > 65536:
                    raise ValueError('Too many Roll Call impact surfaces')
                out.extend(b'RCMAT001')
                add('I', len(surfaces))
                out.extend(surfaces)
    if len(out) > 1024*1024:
        raise ValueError('Roll Call events exceed limit')
    return bytes(out)
