"""Convert local PS2 model draws and authored SKTP movement and action poses."""
import math
import re
import struct
from itertools import chain
from roll_call_entities import parse_level
from roll_call_events import prop_hp
from roll_call_weapons import clip_tracks, pose_tracks, mul, _skeleton, _weights
from roll_call_textures import _decode, _source, _word


def transform(p, m):
    x, y, z = p
    return tuple(x*m[i]+y*m[i+4]+z*m[i+8]+m[i+12] for i in range(3))


def _directory(resources, may):
    entries = {}
    for key, data in resources.items():
        if not key.lower().endswith('.skt') or not data.startswith(b'SKTP'):
            continue
        if (may and 'gca_character' not in key.lower()) or (not may and 'cca_' not in key.lower()):
            continue
        clips = [p.start() for p in re.finditer(b'KFNM', data)]
        if not clips:
            continue
        names = re.findall(rb'[\w]+\.amf', data[:clips[0]].lower())
        # May includes the reference skin path before the animation table.
        if may and names[:1] == [b'character_reference_skin.amf']:
            names = names[1:]
        if len(names) != len(clips):
            raise ValueError('Roll Call animation directory mismatch')
        for i, label in enumerate(names):
            match = re.fullmatch(rb'cca_(\w+)_anim_(\w+)\.amf', label)
            if match:
                entries.setdefault(match.groups(),(data,i,clips[i]))
            elif may and re.fullmatch(rb'lca_walljump[0-2]\.amf',label):
                entries[b'lca',label[4:-4]] = data,i,clips[i]
    return entries


def _role(name):
    skin = name.split('_')[1].rstrip('123').encode()
    return {b'civilian':b'woundedcivilian', b'hotelmanager':b'woundedcivilian',
            b'firechief':b'fireman', b'policechief':b'cop', b'sgtburlow':b'cop'}.get(skin,skin)


def _select(clips, role, moving):
    choices = []
    for (who, action), clip in clips.items():
        score = 0 if who == role else 2
        if moving:
            if not re.fullmatch(rb'(run|walk)(relaxed|axerelaxed|batready)?', action):
                continue
            if score and (role != b'burnerbanger' or who != b'burnerblazer'):
                continue
            score += int(action.startswith(b'walk'))
        elif not (action.startswith(b'standidle') or action in (b'standrelaxedidle', b'idle')):
            continue
        choices.append((score,len(choices),clip))
    if not choices:
        if moving:
            return None
        raise ValueError('Missing Roll Call character idle')
    return min(choices)[2]


def animation(resources, name, may, moving=False):
    clip = _select(_directory(resources,may),_role(name),moving)
    return clip[:2] if clip else None


def _behaviours(entry, entities):
    raw = entry['payload']
    if len(raw)<20 or len(raw)%4:
        raise ValueError('Invalid Roll Call character behaviour')
    p = struct.unpack_from('<4i',raw)
    refs = p[1+p[0]:3+p[0]]
    if p[0] not in (0,1) or any(not 0<=i<len(entities) for i in refs):
        raise ValueError('Invalid Roll Call character behaviour')
    return entities[refs[0]], entities[refs[1]]


def _actions(name, entry, entities, may):
    start, job = _behaviours(entry, entities)
    # October 0-99 uses the same Banger skin for a casualty and a Blazer.
    role = {'Civilian':b'woundedcivilian',
            'BurnersBlazerBehaviour':b'burnerblazer', 'BurnersBruteBehaviour':b'burnerbrute',
            'BangerHostageTaker':b'burnerbanger'}.get(job['kind'],_role(name))
    jump = None
    if may and start['kind']=='PlayAnimBehaviour' and role in (b'burnerbrute',b'burnerbanger'):
        if len(start['payload'])<4:
            raise ValueError('Invalid Roll Call wall jump')
        which, = struct.unpack_from('<i',start['payload'])
        jump = {0:b'walljump0',6:b'walljump1',7:b'walljump2'}.get(which)
    return role,jump


_PISTOL = 'copa_handgun'
_AXE = 'fireman_axe'
_NOZZLE = 'fireman_nozzle'
_BOTTLE = 'burnerblazer_molotov'
_GEAR = {
    'BurnersBangerBehaviour': ('burnerbanger_shotgun',),
    'BurnersBlazerBehaviour': (_BOTTLE,),
    'BangerHostageTaker': (_PISTOL,),
    'SaintsProphetBehaviour': ('saintprophet_saw',),
    'SaintsAvengerBehaviour': (_PISTOL, _PISTOL),
    'CopForPlayersTeam': (_PISTOL,),
    'FiremanBehaviour': (_AXE, _NOZZLE),
    'FiremanForPlayersTeam': (_AXE, _NOZZLE),
    'Fireman': (_AXE, _NOZZLE),
    'MedicForPlayersTeam': ('medkit',),
    'Medic': ('medkit',),
}


def _loadout(job, may):
    # The Brute editor field is BaseballBat=0, FireAxe=1. May stores
    # it after the behaviour settings, October before the next order.
    role = job['kind']
    if role not in ('BurnersBruteBehaviour','Cop'):
        return _GEAR.get(role, ())
    raw = job['payload']
    if len(raw) != (52 if may else 8):
        raise ValueError('Invalid Roll Call weapon settings')
    option, = struct.unpack_from('<I',raw,48 if may else 0)
    if option > 1:
        raise ValueError('Invalid Roll Call weapon option')
    if role == 'Cop':
        return (_PISTOL,) if option else ()
    return (_AXE if option else 'burnerbrute_baseballbat',)


def _equipment(bank, lower, model, loadout):
    if not loadout:
        return ()
    rows,count = _skeleton(bank,model)
    gear = []
    for i,name in enumerate(loadout):
        # Avenger uses two pistols. The fireman's tools share one hand.
        left = i == 1 and name == _PISTOL
        joint,tag = (63,b'gundummy2\0') if left else (62,b'gundummy\0')
        if joint >= count or not lower.startswith(tag,rows+160*joint+134):
            raise ValueError('Missing Roll Call weapon socket')
        accessory = locate(bank,lower,'cha_'+name+'_skin.amf')
        # The October bat repeats its handle for an environment-map pass.
        mesh = [(mat,pts) for mat,pts in actor(bank,accessory,{}) if _word(bank,mat+28)]
        if not mesh:
            raise ValueError('Empty Roll Call weapon model')
        gear.append((joint,name,mesh))
    return gear


def _held(bank, model, tracks, gear, lane, sockets=None):
    if not gear:
        return
    world = pose_tracks(bank,model,tracks)
    if sockets is not None:
        sockets.append([world[joint] for joint,_,_ in gear])
    for joint,name,mesh in gear:
        # Collapse inactive triangles at the hand. The attack lane starts
        # on bottle release. The fireman's special lane operates the hose.
        hidden = (name == _BOTTLE and lane == 2 or
                  name == _NOZZLE and lane != 3 or name == _AXE and lane == 3 and len(gear)>1)
        for mat,points in mesh:
            attached = []
            for x,y,z,u,v,adc in points:
                # Undo the accessory's XZY scene root before applying the
                # socket. Its local +Y follows the gun's FirePos marker.
                xyz = transform((0,0,0) if hidden else (x,z,y),world[joint])
                if not all(abs(c)<=1000 for c in xyz):
                    raise ValueError('Invalid Roll Call weapon position')
                attached.append((*xyz,u,v,adc))
            yield mat,attached


def _mix(first, second, weight):
    """Shortest-arc quaternion interpolation and linear translation."""
    def lerp(a, b):
        return tuple(x+(y-x)*weight for x,y in zip(a,b))
    result = {}
    for bone, (a, t) in first.items():
        if not bone:  # mirrored root stays in the AMF basis
            result[bone] = first[bone]
            continue
        b, u = second[bone]
        if sum(x*y for x,y in zip(a,b)) < 0:
            b = tuple(-x for x in b)
        q = lerp(a,b)
        length = math.hypot(*q)
        result[bone] = tuple(x/length for x in q), lerp(t,u)
    return result


def _keys(data, clip):
    """Decode the authored KFNM keys and normalized times in file order."""
    current = clip_tracks(data, clip)
    at = next(m.start() for i,m in enumerate(re.finditer(b'KFNM',data)) if i == clip)
    flags, count, frames, _, size = struct.unpack_from('<HIIiI',data,at+24)
    if not 2 <= frames <= 512:  # October CCA_Cop StandIdle has 449 keys.
        raise ValueError('Invalid Roll Call locomotion frame count')
    ids = struct.unpack_from(f'<{count}i',data,at+42)
    masks = at+42+4*count
    stride = (count+7)//8 if flags & 8 else 0
    start = masks+frames*stride
    end = start+size
    times = struct.unpack_from(f'<{frames}f',data,end)
    if times[0]!=0 or times[-1]!=1 or not all(a<b for a,b in zip(times,times[1:])):
        raise ValueError('Invalid Roll Call locomotion key times')

    # Key zero supplies all rotations and translations. Subsequent keys
    # omit masked rotations and negative-ID translations independently.
    cursor = start+count*20
    yield 0., current
    for frame in range(1,frames):
        mask = int.from_bytes(data[masks+frame*stride:masks+(frame+1)*stride], 'little')
        prev = current
        current = prev.copy()
        for j,key in enumerate(ids):
            if mask & (1<<j):
                continue
            if cursor+8>end:
                raise ValueError('Truncated Roll Call locomotion rotation')
            x,y,z,w = struct.unpack_from('<4h',data,cursor)
            cursor += 8
            bone = key if key>=0 else ~key
            q = (x/32767,y/32767,z/32767,w/1024)
            if bone and not .995 <= math.hypot(*q) <= 1.005:
                raise ValueError('Invalid Roll Call locomotion rotation')
            current[bone] = q, prev[bone][1]
        for bone in ids:
            if bone < 0:
                continue
            if cursor+12>end:
                raise ValueError('Truncated Roll Call locomotion translation')
            delta = struct.unpack_from('<3f',data,cursor)
            cursor += 12
            if not all(abs(v)<=10000 for v in delta):
                raise ValueError('Invalid Roll Call locomotion translation')
            current[bone] = current[bone][0], delta
        yield times[frame], current
    if cursor!=end:
        raise ValueError('Roll Call locomotion size mismatch')


def movement_frames(data, clip, *, one_shot=False):
    """Sample four KFNM poses. Include the endpoint for non-looping actions."""
    keys = _keys(data,clip)
    a,prev = next(keys)
    samples = [prev]
    intervals = 3 if one_shot else 4
    for b,current in keys:
        while len(samples)<4 and len(samples)/intervals<=b:
            samples.append(_mix(prev,current,(len(samples)/intervals-a)/(b-a)))
        a,prev = b,current
    return samples


def _reactions(resources, may):
    """Actor lanes 4..8 are regional hits. October adds three quick hits."""
    data = next((v for k,v in resources.items() if k.lower().endswith('gca_character_template.skt')), None)
    if data is None:
        return []
    offsets = [m.start() for m in re.finditer(b'KFNM',data)]
    if not data.startswith(b'SKTP') or not offsets or offsets[-1]+42>len(data):
        raise ValueError('Invalid Roll Call reaction directory')
    names = re.findall(rb'[\w]+\.amf', data[:offsets[0]].lower())
    if names[:1] != [b'character_reference_skin.amf'] or len(names)!=len(offsets)+1:
        raise ValueError('Invalid Roll Call reaction directory')
    actions = [b'hitchest', b'hitleftarm', b'hitleftleg', b'hitrightarm', b'hitrightleg']
    if not may:
        actions += [b'quickhit1', b'quickhit2', b'quickhit3']
    result = []
    for action in actions:
        label = b'gca_npc_anim_'+action+b'.amf'
        if names.count(label)!=1:
            raise ValueError('Missing or duplicate Roll Call reaction')
        index = names.index(label)-1
        rate, = struct.unpack_from('<f', data, offsets[index]+8)
        if not .1 <= rate <= 10:
            raise ValueError('Invalid Roll Call reaction rate')
        # The initial recoil peaks much earlier than the first third.
        # Preserve the authored timing of both interior samples in Sample().
        times = (.05, .375, 1.) if action.startswith(b'quick') else (.125, .5, 1.)
        keys = _keys(data,index)
        t0, prev = next(keys)
        samples = [prev]
        for t1, frame in keys:
            while len(samples)<4 and times[len(samples)-1]<=t1:
                samples.append(_mix(prev,frame,(times[len(samples)-1]-t0)/(t1-t0)))
            t0, prev = t1, frame
        result.append((rate,samples))
    return result


# The special number is also checked by the runtime before binding a pose.
_ACTIONS = {
    b'fireman': (b'chopaxe',1,b'hosecycle'),
    b'woundedcivilian': (None,2,b'injuredonground'),
    b'cop': (b'targetfrontfire',3,b'targetfront'),
    b'burnerbanger': (b'targetfrontfire',3,b'targetfront'),
    b'saintavenger': (b'targetfrontfire',3,b'targetfront'),
    b'paramedic': (b'healplayer',4,b'healloop'),
    b'burnerblazer': (b'throwmiddle',5,b'molotovidle'),
    b'burnerbrute': (b'swingdown',0,None),
    b'saintprophet': (b'sawjab',0,None),
}


def _poses(clips, role, jump, base):
    idle = _select(clips, role, False)
    attack, kind, special = _ACTIONS.get(role,(None,0,None))
    other = clips.get((role,special))
    if jump:
        other = clips.get((b'lca',jump))
        if other is None:
            raise ValueError('Missing Roll Call wall jump')
        kind = 6
    rates, poses = [], []
    for lane, clip in enumerate((idle,clips.get((role,attack)),other)):
        if clip is None:
            rates.append(0.)
            poses.append(None)
            continue
        data, index, at = clip
        if at+12>len(data):
            raise ValueError('Truncated Roll Call pose rate')
        rate, = struct.unpack_from('<f',data,at+8)
        if not 0 < rate <= 32:
            raise ValueError('Invalid Roll Call pose rate')
        rates.append(rate)
        frames = movement_frames(data,index,one_shot=lane==1 or (lane==2 and jump is not None))
        # Firing clips can omit the lower body and weapon tracks.
        frames = [base | frame for frame in frames]
        if lane==2 and jump is not None:
            if 1 not in base:
                raise ValueError('Missing Roll Call wall jump pelvis')
            for frame in frames:
                # The AI already applies the wall jump's world travel.
                frame[1] = frame[1][0], base[1][1]
        poses.append(frames)
    return (kind if other else 0,*rates),poses


def locate(bank, lower, name):
    for match in re.finditer(re.escape(name.encode('ascii')+b'\0'), lower):
        key = bank.rfind(b'\0', 0, match.start())+1
        for ref in re.finditer(re.escape(struct.pack('<I', key)), bank):
            pos = ref.start()
            if pos%4 or pos+8>len(bank):
                continue
            model = _word(bank, pos+4)
            if not model or model%16 or model+148>len(bank):
                continue
            first,end = struct.unpack_from('<II', bank, model+80)
            count = _word(bank, model+144)
            if 0<count<=256 and first==model+148 and first<end<=first+count*24==_word(bank,model+92)<=len(bank):
                return model
    raise ValueError('Missing Roll Call actor model '+name)


def actor(bank, model, tracks, *, limit=1000, cab=False, hit_poses=None):
    from roll_call_dlc import packets
    def word(p):
        return _word(bank,p)
    rows,n = _skeleton(bank,model)
    world = pose_tracks(bank,model,tracks)
    bones = [mul(struct.unpack_from('<16f',bank,rows+160*i+64),mat)
             for i,mat in enumerate(world)]
    if hit_poses is not None:
        hit_poses.append(bones)
    weights = _weights(bank,model,bones)
    draws = list(struct.iter_unpack('<IIIIHHI',bank[word(model+80):word(model+92)]))
    for mat, h, _, _, mode, bone, endtag in sorted(draws,key=lambda row:row[1]):
        if endtag!=0x7f7fffff or mat+48>len(bank) or (bone!=65535 and bone>=n):
            raise ValueError('Invalid actor draw')
        if cab and bone!=1:
            # The other draw is Box01, a map-sized reference, not the cab.
            if bone!=4:
                raise ValueError('Unexpected Roll Call truck geometry')
            continue
        end = h+32+(word(h)&65535)*16
        chunk = bank[h:end]
        for _, num, xyz, uv, plain, normal, mono in packets(chunk):
            data=[]
            for i in range(num):
                p=struct.unpack_from('<3f',chunk,xyz+12*i)
                if cab:
                    # All eight rigid cab draws use local XZY. Each instance
                    # gets its world transform from the corresponding KFNM.
                    v=p[0],p[2],p[1]
                elif bone==65535:
                    record,matrix=next(weights,(None,None))
                    if record!=chunk[xyz+12*i:xyz+12*i+12]:
                        raise ValueError('Actor weights disagree with vertex order')
                    v=transform(p,matrix)
                else:
                    # Rigid limbs still use bind coordinates. Accessory joints
                    # have identity inverse bind matrices and are already local.
                    v=transform(p,bones[bone])
                u,t,flags = (0,0,struct.unpack_from('<H',chunk,uv+2*i)[0]) if plain else struct.unpack_from('<hhH',chunk,uv+6*i)
                if not all(abs(x)<=limit for x in v):
                    raise ValueError('Invalid actor coordinates')
                data.append((*v,u/4096,t/4096,flags))
            if not chunk[xyz-17]&1:
                yield mat, data
    if next(weights,None) is not None:
        raise ValueError('Actor skin vertex count mismatch')


TRUCK = r'assets_scene_items\02-01\sil_truckswaves\sil_truckswaves_skin.amf'


def truck_keys(bank, resources, slots):
    """October 2-01 Cab and enemypos bones, relative to their AnimatingProp."""
    name = TRUCK.rsplit('\\',1)[1]
    model = locate(bank,bank.lower(),name)
    data = next((v for k,v in resources.items() if k.lower()==TRUCK.replace('_skin.amf','_template.skt')),None)
    if not data or _skeleton(bank,model)[1]!=5:
        raise ValueError('Missing Roll Call truck rig')
    clips = [m.start() for m in re.finditer(b'KFNM',data)]
    if len(clips)!=9:
        raise ValueError('Invalid Roll Call truck clips')
    result = {}
    for slot in sorted(slots):
        # The template starts with the below-ground idle, then clips 00..07.
        rate, = struct.unpack_from('<f',data,clips[slot+1]+8)
        if not .19999<rate<.20001:
            raise ValueError('Invalid Roll Call truck duration')
        keys = []
        for time,tracks in _keys(data,slot+1):
            world = pose_tracks(bank,model,tracks)
            cab, rider = world[1],world[3]
            if (not all(abs(v)<10000 for v in cab[12:15]) or abs(cab[9]-1)>.001
                    or not 150<math.dist(cab[12:15],rider[12:15])<185):
                raise ValueError('Invalid Roll Call truck position')
            keys.append((5*time,*cab[12:15],math.atan2(-cab[2],cab[0]),*rider[12:15]))
        result[slot] = keys
    return result


def _elevator_frames(resources):
    # October 4-01, 00.amf. At mid-trip both scissor grilles are shut.
    # Hold the cabin (2) and direction indicator (68) at their initial pose:
    # world travel is applied separately by the platform controller.
    for key, data in resources.items():
        if key.replace('\\','/').split('/')[-1].lower() != 'sis_elevator_template.skt':
            continue
        opened, _, closed, _ = movement_frames(data, 1)
        for bone in (2, 68):
            if bone not in opened:
                raise ValueError('Incomplete Roll Call elevator animation')
            closed[bone] = opened[bone]
        return opened, closed, closed, opened
    raise ValueError('Missing Roll Call elevator animation')


# October templates put the deployment after the idle, except for the
# standalone SIH button which has just its press animation.
_ESCAPES = {
    '2-01': {'sis_fire_escape_skin.amf': 'AnimatingProp',
             'sis_fire_escape_button_skin.amf': 'ButtonProp',
             'sih_fire_ladder_skin.amf': 'AnimatingProp',
             'sih_fire_button_skin.amf': 'ButtonProp'},
    '4-01': {'sis_fire_escape_skin.amf': 'AnimatingProp',
             'sis_fire_ladder_skin.amf': 'AnimatingProp',
             'sis_ladder_button_skin.amf': 'ButtonProp'},
}


def _escape_frames(resources, name):
    template = name.removesuffix('_skin.amf') + '_template.skt'
    for key, data in resources.items():
        if key.replace('\\','/').split('/')[-1].lower() == template:
            return movement_frames(data, 0 if name == 'sih_fire_button_skin.amf' else 1, one_shot=True)
    raise ValueError('Missing Roll Call fire escape animation ' + template)


def _drop_records(gear, sockets, start, end, reactions=0):
    # Keep the exact attachment pivots. A grip can be well away from the
    # centre of a gun or the head of an axe. Poses match RCWALK01/RCPOSE01.
    count_keys = 17 + reactions*4
    if reactions not in (0,5,8) or len(sockets)!=count_keys or any(len(row)!=len(gear) for row in sockets):
        raise ValueError('Incomplete Roll Call weapon tracks')
    kinds = {'burnerbanger_shotgun':1, 'burnerbrute_baseballbat':2,
             _AXE:3, 'saintprophet_saw':4, _BOTTLE:5}
    # October 20A4C8 keeps types 4 (shotgun) and 5 (Avenger pair).
    # The same handgun skin in a single grip is type 1 and retires immediately.
    if len(gear)==2 and all(item==_PISTOL for _,item,_ in gear):
        kinds[_PISTOL]=1
    for i,(_,name,mesh) in enumerate(gear):
        count = sum(3 for _,points in mesh for p in points[2:] if not p[-1]&0x8000)
        if not count or start+count>end:
            raise ValueError('Invalid Roll Call held mesh span')
        if name in kinds:
            values = [x for row in sockets for j,x in enumerate(row[i]) if j%4!=3]
            if len(values)!=count_keys*12 or not all(abs(x)<1000 for x in values):
                raise ValueError('Invalid Roll Call drop socket')
            yield struct.pack(f'<3I{count_keys*12}f',start,count,kinds[name],*values)
        start+=count
    if start!=end:
        raise ValueError('Roll Call held mesh count mismatch')


def _hit_record(resources, name, may, start, poses):
    # MDLHK endpoints share the skin's bind coordinates, in metres. The
    # inverse bind/pose matrices already apply the conversion to Y-up.
    key = name.removesuffix('.amf')+'.mdlhk'
    matches = [data for path,data in resources.items()
               if path.replace('\\','/').rsplit('/',1)[-1].lower()==key]
    if len(matches)!=1 or len(poses) not in (17,37 if may else 49):
        raise ValueError('Incomplete Roll Call hit tracks')
    data = matches[0]
    if (len(data)!=604 or struct.unpack_from('<6I',data)!=(1,1,0,0,1,11)
            or data[-8:]!=bytes(8)):
        raise ValueError('Invalid Roll Call capsule list')
    records = list(struct.iter_unpack('<fI8fIHHI',data[24:-8]))
    if sorted(row[11] for row in records)!=[0,9,14,14,15,15,16,16,17,17,18]:
        raise ValueError('Invalid Roll Call body regions')
    # October Banger's upper left arm points at the forearm, its forearm
    # at Scene Root, and both thigh segments at the calves. Correct only
    # this layout, keeping the authored endpoints, radii and spine joint.
    # The October Brute's forearms and right calf follow the hands and
    # foot, drifting off the limb when the wrist or ankle flexes.
    links = [row[12] for row in records]
    if not may and name=='cha_burnerbanger_skin.amf' and links==[8,12,34,33,4,52,52,57,57,0,0]:
        links = [8,11,34,33,4,51,52,56,57,0,12]
    elif not may and name=='cha_burnerbrute_skin.amf' and links==[8,13,11,35,33,3,52,51,58,56,0]:
        links = [8,12,11,34,33,3,52,51,57,56,0]
    result = bytearray(struct.pack('<II',start,10))
    for row,bone in zip(records,links,strict=True):
        radius,region = row[0],row[11]
        if not (0<radius<.5 and radius==row[5]==row[9] and row[1]==row[13]
                and row[1]>>12==region and bool(region)==bool(bone)):
            raise ValueError('Invalid Roll Call hit capsule')
        if not region:  # The movement capsule is not an extra bullet target.
            continue
        ends = [tuple(100*x for x in row[i:i+3]) for i in (2,6)]
        if not .01<math.dist(*ends)<100:
            raise ValueError('Invalid Roll Call capsule span')
        result.extend(struct.pack('<If',region,100*radius))
        for pose in poses:
            if bone>=len(pose):
                raise ValueError('Invalid Roll Call capsule bone')
            points = transform(ends[0],pose[bone])+transform(ends[1],pose[bone])
            if not all(abs(x)<1000 for x in points):
                raise ValueError('Invalid Roll Call capsule pose')
            result.extend(struct.pack('<6f',*points))
    return bytes(result)


def convert_actors(bank, resources, level, may, target, body_ranges=None, drops=None, hitboxes=None):
    from roll_call_dlc import atlas, VERTEX
    entities=parse_level(resources[level+'.ent'])['entities']
    lower=bank.lower()
    meshes, materials, images, rows={}, {}, [], []
    vertices, indices=[], []
    clips = _directory(resources,may) if any(e['kind']=='Character' for e in entities) else {}
    reactions = _reactions(resources,may) if clips else []
    movements = [[bytearray() for _ in range(4)] for _ in range(4+len(reactions))]
    metadata = []
    characters = 0

    def append_mesh(mesh, basis=None):
        for material, data in mesh:
            tex=_word(bank,material+16)
            if tex not in materials:
                materials[tex]=len(images)
                images.append(_decode(bank,_source(bank,tex)) if tex else (1,1,bank[material:material+3]+b'\xff'))
            for i,(*v,adc) in enumerate(data):
                if basis is not None:
                    xyz = transform(v[:3], basis)
                    if not all(abs(x)<=1000 for x in xyz):
                        raise ValueError('Invalid Roll Call prop coordinates')
                    v[:3] = xyz
                last=len(vertices)
                if i>=2 and not adc&0x8000:
                    indices.extend((last-2+(i&1),last-1-(i&1),last))
                vertices.append((v,materials[tex]))

    for index, entry in enumerate(entities):
        character = entry['kind'] == 'Character'
        name=entry['asset'].replace('\\','/').split('/')[-1].lower()
        elevator = (not may and level == '4-01' and entry['kind'] == 'AnimatingProp'
                    and name == 'sis_elevator_skin.amf')
        truck = (not may and level == '2-01' and entry['kind']=='AnimatingProp'
                 and entry['asset'].lower()==TRUCK)
        escape = not may and _ESCAPES.get(level, {}).get(name) == entry['kind']
        if not character and not elevator and not truck and not escape and not prop_hp(entry):
            continue
        rubble = not may and level == '0-99' and name == 'sim_debris_skin.amf'
        characters += int(character)
        # Props use their authored basis. The runtime adds world translation.
        basis = None if character else entry['matrix'][:12]+(0,0,0,1)
        role, jump = _actions(name,entry,entities,may) if character else (None,None)
        loadout = _loadout(_behaviours(entry,entities)[1],may) if character else ()
        key = name, basis, role, jump, loadout
        if key not in meshes:
            start=len(indices)
            model=locate(bank,lower,name)
            frames = (_escape_frames(resources,name) if escape else
                      _elevator_frames(resources) if elevator else None)
            idle = frames[0] if frames else {}
            info, poses = (0,0,0,0), [None]*3
            if rubble or (may and name == 'sim_debris_skin.amf'):
                template = next((data for key, data in resources.items()
                                 if key.lower().endswith('sim_debris_template.skt')), None)
                if not template:
                    raise ValueError('Missing Roll Call debris animation')
                if rubble:
                    idle = clip_tracks(template, 0)
                    frames = movement_frames(template, 2, one_shot=True)  # destroyed
                    poses[1] = movement_frames(template, 1, one_shot=True)  # jiggle
                else:
                    # May's reference pose is above the ceiling. Clip 1 is the collapsed idle.
                    idle = clip_tracks(template, 1)
            if character:
                idle = clip_tracks(*_select(clips,role,False)[:2])
                clip = _select(clips,role,True)
                if clip is not None:
                    frames = movement_frames(*clip[:2])
                info, poses = _poses(clips,role,jump,idle)
            first=len(vertices)
            hit_poses = [] if character and hitboxes is not None else None
            capture = {'hit_poses':hit_poses} if hit_poses is not None else {}
            mesh = actor(bank,model,idle,cab=True) if truck else actor(bank,model,idle,**capture)
            append_mesh(mesh,basis)
            body = (first,len(vertices)-first,start,len(indices)-start)
            gear = _equipment(bank,lower,model,loadout)
            sockets = [] if gear and drops is not None else None
            append_mesh(_held(bank,model,idle,gear,0,sockets))
            for _,keys in reactions:
                poses.append([idle | track for track in keys] if character else None)
            for lane,(movement,samples) in enumerate(zip(movements,[frames,*poses],strict=True)):
                if samples is None:
                    if sockets is not None:
                        sockets.extend([sockets[0]]*4)
                    if hit_poses is not None:
                        hit_poses.extend([hit_poses[0]]*4)
                    for dst in movement:
                        dst.extend(bytes((len(vertices)-first)*6))
                    continue
                # The long ladder extends to x=-1023 cm and travels up to
                # 1175 cm. RCWALK01 remains int16, with motion=4 on these props.
                units = 16 if escape or (rubble and lane == 0) else 64
                for dst,tracks in zip(movement,samples,strict=True):
                    mesh = actor(bank,model,tracks,limit=1100) if escape else actor(bank,model,tracks,**capture)
                    points=(p for _,data in chain(mesh,_held(bank,model,tracks,gear,lane,sockets)) for p in data)
                    for (v,_),p in zip(vertices[first:],points,strict=True):
                        if basis is not None:
                            p = transform(p[:3], basis)
                        delta=tuple(round(units*(p[j]-v[j])) for j in range(3))
                        if not all(-32768<=x<=32767 for x in delta):
                            raise ValueError('Roll Call motion outside actor bounds')
                        dst.extend(struct.pack('<3h',*delta))
            if sockets is not None:
                drops.extend(_drop_records(gear,sockets,start+body[3],len(indices),len(reactions)))
            if hit_poses is not None:
                hitboxes.append(_hit_record(resources,name,may,start,hit_poses))
            meshes[key]=(start,len(indices)-start,info,body)
        first,count,info,body = meshes[key]
        if character and body_ranges is not None:
            body_ranges[index] = body
        rows.append((index,first,count))
        metadata.append(info)
    if len(vertices)>300000 or len(rows)>1024:
        raise ValueError('Excessive actor geometry')
    width,height,rects,pixels=atlas(images) if images else (0,0,[],b'')
    with target.open('xb') as out:
        out.write(struct.pack('<8s5I',b'RCACT001',len(vertices),len(indices),width,height,len(rows)))
        for row in rows:
            out.write(struct.pack('<III',*row))
        for v,slot in vertices:
            out.write(VERTEX.pack(*v,115,115,115,255,*rects[slot]))
        for i in indices:
            out.write(struct.pack('<I',i))
        out.write(pixels)
        if vertices:
            out.write(b'RCWALK01')
            for frame in movements[0]:
                out.write(frame)
        if characters:
            out.write(struct.pack('<8sI',b'RCPOSE01',len(rows)))
            for info in metadata:
                out.write(struct.pack('<I3f',*info))
            for i,lane in enumerate(movements[1:],1):
                if i==4:
                    out.write(struct.pack(f'<8sI{len(reactions)}f',b'RCHIT001',len(reactions),
                                          *(rate for rate,_ in reactions)))
                for frame in lane:
                    out.write(frame)
    return characters
