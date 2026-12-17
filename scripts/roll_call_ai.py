"""Extract local Roll Call walk links and supported character orders.

The graph's two adjacency arrays use dense indices. October movement and
attack destinations instead use resource type 15 and a sparse node key.
Only normal walk links are exported. Special transitions need their own
locomotion and cannot safely be treated as a flat walk.
"""
import struct

from roll_call_entities import parse_level
from roll_call_events import _actor, _rescues


RUN, WALK, FLAG, ENTITY, HOLD, GUARD, POST, BARREL, PAUSE = range(1, 10)
HOSE, TEAM, CREW_ACTION, CHOP = range(10, 14)
VAULT = 26
VOICE = 27
TREAT = 28
FACE_NODE, FACE_ACTOR, TIMED_BARREL, WALL_JUMP = range(29, 33)
SAW, CAPTOR, WAKE, DIE, CANISTER, HEAL, COVER, MARKER, VEHICLE, RANGE, ON_FLAG, ON_HIT = range(14, 26)


def _fields(row):
    raw = row['payload']
    if len(raw) % 4 or len(raw) > 1024:
        raise ValueError('Invalid Roll Call AI record')
    return tuple(i for i, in struct.iter_unpack('<i', raw))


def _orders(level, owner, keys, interactions=()):
    actors = level['entities']
    character = _fields(actors[owner])
    start = character[character[0]+1]

    def destination(value):
        if value >> 16 != 15 or value & 65535 not in keys:
            raise ValueError('Missing Roll Call destination')
        return keys[value & 65535]

    def entity(i):
        if not 0 <= i < len(actors):
            raise ValueError('Invalid Roll Call behaviour reference')
        return actors[i]

    def flag(i):
        if not 0 <= i < level['flag_count']:
            raise ValueError('Invalid Roll Call behaviour flag')
        return i

    def facing(target, rate, node):
        if node:
            if not 0 <= target < len(level['nodes']):
                raise ValueError('Missing Roll Call facing point')
        else:
            entity(target)
        if not 0 < rate <= 360 or int(rate) != rate:
            raise ValueError('Invalid Roll Call facing rate')
        return (FACE_NODE if node else FACE_ACTOR), target | (int(rate) << 16)

    def barrel(row, target):
        # The two roofs use different throw delay ranges. Pack in
        # centiseconds with the existing 12-bit entity index.
        low, high = struct.unpack_from('<ff', row['payload'], 4)
        if low == high == 0:
            return BARREL, target
        if not 0.01 <= low <= high <= 10 or not 0 <= target < 4096:
            raise ValueError('Invalid Roll Call barrel interval')
        return TIMED_BARREL, target | (round(low*100) << 12) | (round(high*100) << 22)

    def faction_marker():
        # The car attackers in 1-01 and fire-room thrower in 12-01 have
        # no TargetEntityBehaviour. Their faction names one enemy faction
        # consisting solely of dummy targets until the scene flag changes.
        if character[0] != 1:
            return None
        team = entity(character[1])
        if team['kind'] != 'FactionDefinition':
            return None
        relation = _fields(team)
        if len(relation) != 3 or relation[:2] != (0, 1):
            return None
        enemy = entity(relation[2])
        if enemy['kind'] != 'FactionDefinition' or _fields(enemy) != (0, 0):
            return None
        markers = [i for i, actor in enumerate(actors)
                   if actor['kind'] == 'DummyTarget' and _fields(actor) == (1, relation[2])]
        return markers[owner % len(markers)] if markers else None

    def may_script(row, group):
        # The May actors select a group, not necessarily script zero. In
        # particular, the first fireman waits at node 27 for the chief.
        if not 0 <= group < len(row['groups']):
            raise ValueError('Missing May action group')
        selected = row['groups'][group]
        scripts = [selected]
        for condition in row['conditions']:
            if (condition['priority'] > selected['priority'] and
                    len(condition['tests']) == 1 and condition['tests'][0][1]):
                scripts.append(condition)
        for script in scripts:
            choices = script['choices']
            if len(choices) != 1 or choices[0][1:] != (0, 99):
                raise ValueError('Unsupported May action choice')
            index = choices[0][0]
            if not 0 <= index < len(row['scripts']):
                raise ValueError('Missing May action script')
            commands = row['scripts'][index]['commands'] or ()
            if script is not selected:
                # The chiefs leave their idle loop on a flag via a brief
                # wait-only override before the following PlayAnimBehaviour.
                if crew and len(commands) == 1 and commands[0][0] == 6:
                    seconds = commands[0][1]
                    if not .001 <= seconds <= 60:
                        raise ValueError('Invalid May conditional wait')
                    yield FLAG, flag(script['tests'][0][0])
                    yield PAUSE, round(seconds * 1000)
                    continue
                if not any(op in (2, 3) for op, _ in commands):
                    continue
                yield FLAG, flag(script['tests'][0][0])
            # Jake's two messages and intervening wait are one event group.
            # Let Events dispatch it once and resume movement after its wait.
            if (crew and script is selected and tuple(op for op, _ in commands) == (22, 21, 22, 3)
                    and all(entity(commands[i][1])['kind'] == 'ScreenMessage' for i in (0, 2))):
                seconds = commands[1][1]
                if not .001 <= seconds <= 60:
                    raise ValueError('Invalid May message wait')
                yield CREW_ACTION, start | (group << 12)
                yield PAUSE, round(seconds * 1000)
                commands = commands[3:]
            for op, arg in commands:
                if op in (2, 3):
                    if not 0 <= arg < len(level['nodes']):
                        raise ValueError('Missing May destination')
                    yield (RUN if op == 3 else WALK), arg
                elif op == 30:
                    if entity(arg[0])['kind'] not in ('Mainplayer', 'MainPlayerLeader'):
                        yield ENTITY, arg[0]
                elif op in (14, 15) and arg[1:] == (1, 0):
                    yield facing(arg[0], 140, op == 14)
                elif crew and op == 22 and entity(arg)['kind'] == 'FXFire':
                    yield CREW_ACTION, start | (group << 12)
                elif crew and op == 26 and arg[3] == owner:
                    # Jake's "Quickly" precedes the walk in script 44.
                    yield CREW_ACTION, start | (group << 12)
                elif op not in (14, 42):  # face and debug print
                    break

    role = entity(character[character[0]+2])
    crew = role['kind'] in ('Fireman', 'FiremanForPlayersTeam', 'FiremanBehaviour')
    team_medic = role['kind'] == 'MedicForPlayersTeam'
    team_cop = level['revision'] == 11 and role['kind'] == 'CopForPlayersTeam'
    rooftop_medic = (level['revision'] == 11 and role['kind'] == 'Medic' and
                     entity(start)['kind'] == 'MoveRunBehaviour')
    # May's opening enemies start on the far side of walls, facing a
    # landing in the walk graph. Restrict this to their entrance clips.
    if (level['revision'] == 9 and entity(start)['kind'] == 'PlayAnimBehaviour' and
            _fields(actors[start])[0] in (0, 6, 7) and character[0] == 0 and character[3] and
            entity(character[2])['kind'] in ('BurnersBruteBehaviour', 'BurnersBangerBehaviour')):
        m = entity(character[4])['matrix']
        landings = []
        for index, node in enumerate(level['nodes']):
            x, y, z = (a-b for a, b in zip(node['position'], m[12:15]))
            forward = x*m[8]+z*m[10]
            lateral = abs(x*m[10]-z*m[8])
            if 180 <= forward <= 700 and lateral <= 400 and abs(y) < 250 and node['first']:
                landings.append((forward+lateral*2, index))
        if landings:
            clip = (0, 6, 7).index(_fields(actors[start])[0])
            yield WALL_JUMP, min(landings)[1] | (clip << 16)
    seen = set()
    throw_target = None
    while True:
        if start in seen or len(seen) >= 32:
            raise ValueError('Cyclic Roll Call orders')
        seen.add(start)
        row = entity(start)
        kind = row['kind']
        v = _fields(row)
        # Interactive rescue speech waits for Use. Other linked clips
        # play once on entering the corresponding behaviour, after gates.
        if (level['revision'] == 11 and start not in interactions and
                kind in ('PlayAnimBehaviour', 'PlayLoopedAnimBehaviour', 'InteractiveScriptedBehaviour') and
                any('LCA_' in path for path in row.get('links', ()))):
            yield VOICE, start
        if kind in ('MoveRunBehaviour', 'MoveWalkBehaviour'):
            if len(v) < 2 or v[0] != len(v)-2:
                raise ValueError('Invalid Roll Call movement')
            for ref in v[1:-1]:
                yield (RUN if kind == 'MoveRunBehaviour' else WALK), destination(ref)
        elif kind == 'PlayLoopedAnimBehaviour':
            if len(v) < 4 or v[3] not in (0, 1):
                raise ValueError('Invalid Roll Call loop')
            interrupt = (entity(v[-1]) if level['revision'] == 11 and len(v) == 5+v[3]
                         and v[-1] >= 0 else None)
            if v[3]:
                if len(v) < 5:
                    raise ValueError('Missing Roll Call loop flag')
                # These loops have two paths to the same attack: the scene
                # flag and a separate early reaction when this actor is hit.
                wake = interrupt and interrupt['kind'] == 'IfCharacterIsShotRunBehaviour'
                yield (WAKE if wake else FLAG), flag(v[4])
            elif interrupt and interrupt['kind'] == 'WhenPlayerInRangeRunBehaviour':
                if len(interrupt['payload']) != 8:
                    raise ValueError('Invalid Roll Call approach condition')
                dist, following = struct.unpack('<fi', interrupt['payload'])
                if not 0 < dist <= 10000:
                    raise ValueError('Invalid Roll Call approach distance')
                yield RANGE, max(1, round(dist))
                start = following
                continue
            elif v[1] == -1082130432:  # -1.0 seconds, indefinite
                yield HOLD, 0
                return
            else:
                seconds, = struct.unpack_from('<f', row['payload'], 4)
                if not 0 <= seconds <= 60:
                    raise ValueError('Invalid Roll Call loop duration')
                if seconds >= .001:
                    yield PAUSE, round(seconds * 1000)
            start = v[2]
            continue
        elif kind == 'TravelOnVehicle' and len(v) == 6 and v[3] == 1:
            yield FLAG, flag(v[4])
        elif kind == 'ChainsawDoor' and len(v) == 3 and v[0] == 1:
            if entity(v[1])['kind'] != 'BreakableProp':
                raise ValueError('Missing Roll Call chainsaw door')
            yield SAW, v[1]
        elif kind == 'TargetEntityBehaviour':
            if len(v) < 2 or v[0] != len(v)-2:
                raise ValueError('Invalid Roll Call target list')
            targets = [entity(i) for i in v[1:-1]]
            if targets:
                # The two-target window shooter can cover either marker.
                target = v[1 + owner % len(targets)]
                target_kind = actors[target]['kind']
                if target_kind == 'DummyTarget':
                    if entity(v[-1])['kind'] == 'ThrowBarrel':
                        throw_target = target
                    else:
                        yield MARKER, target
                elif target_kind not in ('Mainplayer', 'MainPlayerLeader'):
                    yield ENTITY, target
        elif kind == 'HostageTakerBehaviour' and len(v) == 11 and v[0] == 1:
            if v[1] == owner or entity(v[1])['kind'] != 'Character':
                raise ValueError('Invalid Roll Call captive')
            if v[4]:
                yield FLAG, flag(v[5])
            yield CAPTOR, v[1]
            # October 3-01 continues with a run to a firing position.
            start = v[6]
            continue
        elif kind == 'ForcedDeathBehaviour':
            yield DIE, 0
            return
        elif kind == 'CopAttackBehaviour':
            # The hotel hostage taker also uses this firearm behaviour on
            # release. Only a friendly cop should acquire an enemy target.
            if entity(character[character[0]+2])['kind'] == 'Cop':
                yield COVER, 0
            return
        elif kind == 'InteractiveScriptedBehaviour' and len(v) == 17 and entity(v[-3])['kind'] == 'MedicHealPlayer':
            start = v[-3]
            continue
        elif kind == 'MedicHealPlayer' and len(v) == 6:
            yield HEAL, 0
            if any('LCA_' in path for path in row.get('links', ())):
                yield VOICE, start
        elif kind == 'BangerAttackOnVehicleBehaviour' and len(v) == 3 and v[1] == 1:
            if entity(v[2])['kind'] != 'AnimatingProp':
                raise ValueError('Missing Roll Call attack vehicle')
            yield VEHICLE, v[2]
            return
        elif kind == 'RandomBehaviour' and len(v) == 10:
            # October 3-01 uses three or fewer equal-weight routes. Choose
            # a stable branch per actor so checkpoint replays are repeatable.
            branches = [i for weight, i in zip(v[::2], v[1::2]) if weight == 0x42c80000]
            if not branches or any(w not in (0, 0x42c80000) for w in v[::2]):
                raise ValueError('Unsupported Roll Call route weights')
            start = branches[owner % len(branches)]
            continue
        elif kind == 'FireChief_2_01' and level['revision'] == 9 and len(v) == 6 and v[1] and v[3]:
            yield from may_script(row, v[4])
            yield FLAG, flag(v[2])
            yield VOICE, start  # GetOverHere, after the first ambush
            yield VOICE, owner  # WhoAreYou, on approaching the chief
        elif kind == 'ExtinguishBehaviour' and len(v) == 5 and v[0] and v[2]:
            if entity(v[1])['kind'] != 'FXFire':
                raise ValueError('Missing Roll Call fire')
            yield HOSE, v[1] | (flag(v[3]) << 12)
        elif crew and kind == 'FiremanFirescape_2_01' and len(v) == 8 and v[0] and v[2]:
            yield from may_script(row, v[1])
            yield CREW_ACTION, start | (v[1] << 12)
            yield VOICE, start  # YouThere, on approaching the interior fireman
            yield CREW_ACTION, start | (v[3] << 12)
            duty = _fields(role)
            if len(duty) != 5 or not duty[2]:
                raise ValueError('Missing May interior fireman orders')
            yield TEAM, flag(duty[3])
            start = duty[4]
            continue
        elif crew and kind == 'FiremanSmash_12_01' and len(v) == 5 and v[0] and v[2]:
            if entity(v[1])['kind'] != 'BreakableProp':
                raise ValueError('Missing fireman door')
            yield CHOP, v[1] | (flag(v[3]) << 12)
        elif team_medic and kind == 'HostageBehaviour' and len(v) == 5:
            start = v[0]
            continue
        elif team_medic and kind == 'InteractiveScriptedBehaviour' and len(v) == 17:
            start = v[14]
            continue
        elif kind == 'InjuredBehaviour' and len(v) == 5 and v[0] and v[2]:
            treatment = entity(v[1])
            action = _fields(treatment)
            if (treatment['kind'] != 'ScriptedBehaviour' or len(action) != 3 or
                    not action[0] or not 0 <= action[1] < len(treatment['groups'])):
                raise ValueError('Invalid Roll Call casualty action')
            yield TREAT, v[1] | (action[1] << 12)
            return
        elif team_cop and kind == 'JoinPlayersTeam' and len(v) == 5 and v[0] == 0:
            # 3-01: all three cops break formation on a separate scene
            # condition, face the door and regroup only after it breaks.
            change = entity(v[2])
            branch = _fields(change)
            if change['kind'] != 'WhenFlagSetRunBehaviour' or len(branch) != 3 or branch[0] != 1:
                raise ValueError('Invalid Roll Call police team condition')
            yield TEAM, flag(branch[1])
            start = branch[2]
            continue
        elif (crew or team_medic or team_cop) and kind == 'JoinPlayersTeam' and v[0] in (1, 2) and len(v) == v[0]+5:
            yield TEAM, flag(v[1]) | (((flag(v[2])+1) << 12) if v[0] == 2 else 0)
            start = v[v[0]+1]
            continue
        elif crew and kind == 'Idle' and len(v) in (2, 3):
            if v[0]:
                yield FLAG, flag(v[1])
        elif (crew or rooftop_medic or team_cop) and kind == 'InteractiveScriptedBehaviour' and len(v) in (12, 17, 18):
            if level['revision'] == 9 and len(v) == 12:
                # The rescue interaction owns this group. Once released,
                # the firefighter follows until his assignment changes.
                duty = _fields(role)
                if len(duty) == 5 and duty[0] and duty[2] and duty[4] not in seen:
                    yield FLAG, flag(duty[1])
                    yield TEAM, flag(duty[3])
                    start = duty[4]
                    continue
                if v[9] and v[10] == 4:
                    yield VOICE, start  # NiceWork at the debris interaction
            following = 11 if len(v)==12 else 14+v[8]
            if following >= len(v):
                raise ValueError('Missing Roll Call crew destination')
            for j in range(0, 6 if len(v)==12 else 8, 2):
                if v[j]:
                    if not 0 <= v[j+1] < len(row['groups']):
                        raise ValueError('Missing crew interaction')
                    yield CREW_ACTION, start | (v[j+1] << 12)
            start = v[following]
            continue
        elif kind == 'ScriptedBehaviour' and len(v) == 3:
            if level['revision'] == 9 and v[0]:
                yield from may_script(row, v[1])
            elif rooftop_medic and v[0] and 0 <= v[1] < len(row['groups']):
                yield CREW_ACTION, start | (v[1] << 12)
        elif kind == 'FaceEntityBehaviour' and len(v) == 5 and v[0] and not v[2]:
            rate, = struct.unpack_from('<f', row['payload'], 12)
            node = v[1] >> 16 == 15
            yield facing(destination(v[1]) if node else v[1], rate, node)
        elif kind == 'PlayAnimBehaviour' and v:
            if level['revision'] == 9 and v[0] in (2, 9, 15) and actors[owner].get('links'):
                # KeepBackPig, WoundedFireMen or OkSon. The second chief
                # has no speech bank even though he plays the same pose.
                if actors[owner]['links'][0].lower().startswith('banks\\dialogue\\'):
                    yield VOICE, start
        elif kind in ('BurnersBangerAttackBehaviour', 'BurnersBlazerAttackBehaviour',
                      'SaintsAvengerAttackBehaviour', 'BurnersBruteAttackBehaviour',
                      'SaintsProphetAttackBehaviour'):
            if level['revision'] == 11 and v and v[0] >= 0:
                cond = entity(v[0])
                if cond['kind'] == 'WhenFlagSetRunBehaviour':
                    branch = _fields(cond)
                    if len(branch) != 3 or branch[0] != 1:
                        raise ValueError('Invalid Roll Call flag branch')
                    marker = faction_marker()
                    if marker is not None:
                        yield MARKER, marker
                    yield ON_FLAG, flag(branch[1])
                    start = branch[2]
                    continue
                if cond['kind'] == 'IfCharacterIsShotRunBehaviour':
                    branch = _fields(cond)
                    if len(branch) != 1:
                        raise ValueError('Invalid Roll Call damage branch')
                    yield ON_HIT, 0
                    start = branch[0]
                    continue
            if len(v) == 5 and v[1] == 1:
                if v[2] >> 16 == 15:
                    yield GUARD, destination(v[2])
                elif entity(v[2])['kind'] == 'CharacterSpawnPoint':
                    yield POST, v[2]
                else:
                    raise ValueError('Invalid Roll Call guard post')
            return
        elif kind == 'BruteGasCanisterAttackBehaviour':
            if len(v) < 4 or v[1] != len(v)-3:
                raise ValueError('Invalid Roll Call canister list')
            for point in v[2:-1]:
                entry = entity(point)
                ref = _fields(entry)
                if (entry['kind'] != 'GasCanisterPoint' or len(ref) != 4 or ref[2] != 1 or
                        entity(ref[3])['kind'] != 'GasCanister'):
                    raise ValueError('Missing Roll Call canister')
                # Walk to the authored pickup point. Some meshes are on the
                # far side of a balcony railing and cannot be walked to.
                yield CANISTER, point << 16 | ref[3]
        elif kind == 'ThrowBarrel':
            if throw_target is not None:
                # October 2-01 has two independent roofs. The second
                # thrower relocates when his assigned scene flag is set.
                if len(v) not in (8, 9) or v[6] != len(v)-8:
                    raise ValueError('Invalid Roll Call throw sequence')
                yield barrel(row, throw_target)
                throw_target = None
                if not v[6]:
                    return
                yield FLAG, flag(v[7])
                start = v[-1]
                continue
            # The helicopter encounter has a cluster of four target markers
            # inside its AreaOnFire. Never select an unrelated dummy elsewhere.
            area = next((x for x in actors if x['kind'] == 'AreaOnFire'), None)
            if area and len(v) == 8:
                center = area['matrix'][12:15]
                size = struct.unpack_from('<3f', area['payload'])
                targets = [i for i, target in enumerate(actors)
                           if target['kind'] == 'DummyTarget' and
                           all(abs(a-b) <= r for a,b,r in zip(target['matrix'][12:15],center,size))]
                if targets:
                    yield barrel(row, targets[owner % len(targets)])
                    return
            yield HOLD, 0
            return
        else:
            # Hostage takers, scripted deaths, barrel throwers and vehicle
            # attacks must never fall through into a chase of the player.
            yield HOLD, 0
            return
        start = v[-1]


def ai_data(raw_ent, actor_bank=None, resources=None):
    """Return a bounded RCAI sidecar. Actor IDs match the event sidecar."""
    level = parse_level(raw_ent)
    actors, nodes = level['entities'], level['nodes']
    keys = {n['key']: i for i, n in enumerate(nodes)}
    if len(keys) != len(nodes) or len(nodes) > 1024:
        raise ValueError('Invalid Roll Call node keys')
    out = bytearray(struct.pack('<8sIII', b'ROLLCAI1', len(actors), len(nodes), level['flag_count']))
    for i, n in enumerate(nodes):
        links = n['first']
        if (len(links) > 16 or len(set(links)) != len(links) or i in links or
                not all(abs(x) <= 1e6 for x in n['position']) or
                any(not 0 <= j < len(nodes) or i not in nodes[j]['first'] for j in links)):
            raise ValueError('Invalid Roll Call walk links')
        out.extend(struct.pack('<3fI', *n['position'], len(links)))
        out.extend(struct.pack(f'<{len(links)}I', *links))
    interactions = {link[4] for link in _rescues(actors)} if level['revision'] == 11 else set()
    trucks = []
    for i, row in enumerate(actors):
        actions = []
        if row['kind'] == 'Character':
            hostile = _actor(row, actors)[0][0] & 2
            actions = list(_orders(level, i, keys, interactions))
            # Civilians, medics and team members may run to authored posts
            # but must never inherit a hostile attack or guard destination.
            if not hostile:
                actions = [a for a in actions if a[0] not in (GUARD, POST)]
                if not any(k in (RUN, WALK, DIE, COVER, HEAL, VOICE, TREAT, FACE_NODE, FACE_ACTOR)
                           or HOSE <= k <= CHOP for k, _ in actions):
                    actions = []
        if len(actions) > 32:
            raise ValueError('Excessive Roll Call AI orders')
        out.extend(struct.pack('<I', len(actions)))
        for command, arg in actions:
            out.extend(struct.pack('<II', command, arg))
            if command == VEHICLE and level['revision'] == 11 and actor_bank is not None:
                from roll_call_actors import TRUCK, truck_keys
                if actors[arg]['asset'].lower() != TRUCK:
                    continue
                # Each enabled clip slot stores its start flag after the enable bit.
                v = _fields(actors[arg])
                slot = next((s for s in range(8) if len(v)>5+s and v[4+s]), -1)
                if slot < 0 or v[4+slot] != 1 or not 0 <= v[5+slot] < level['flag_count']:
                    raise ValueError('Invalid Roll Call truck signal')
                trucks.append((i, arg, v[5+slot], slot))
    if trucks:
        keys = truck_keys(actor_bank, resources, {t[3] for t in trucks})
        out.extend(struct.pack('<8sI', b'RCTRUCK1', len(trucks)))
        for driver, cab, signal, slot in trucks:
            out.extend(struct.pack('<4I', driver, cab, signal, len(keys[slot])))
            for key in keys[slot]:
                out.extend(struct.pack('<8f', *key))
    return bytes(out)
