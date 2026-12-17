"""Convert disc-owned Havok body definitions and SKTP death clips for Roll Call."""
from hashlib import sha256
import math
from pathlib import Path
import re
import struct

from ps2_audio import Ps2Disc
import roll_call_actors as actors
from roll_call_october import MAY_ELF, OCTOBER_ELF
from roll_call_weapons import _skeleton, _weights, _word, clip_tracks, pose_tracks


HEADER = struct.Struct('<8s3I')
JOINT = struct.Struct('<i3fIf')
SKIN = struct.Struct('<4B3f')
SAMPLE = struct.Struct('<3h')
FRAMES = 8


def _read_rig(iso, may):
    # These executables contain the original HK world in a single XML string.
    # Only parse the known images. No ELF code is loaded by the port.
    with Path(iso).open('rb') as stream:
        disc = Ps2Disc.__new__(Ps2Disc)
        disc._iso_size = stream.seek(0, 2)
        stream.seek(0)
        files, _ = disc._iso_files(stream, root_files=True)
        if 'slps_000.00' not in files:
            raise ValueError('Missing Roll Call executable')
        data = disc._slice(stream, *files['slps_000.00'])
    if sha256(data).hexdigest() != (MAY_ELF if may else OCTOBER_ELF):
        raise ValueError('Wrong Roll Call prototype revision')
    # PT_LOAD starts at file 0x1000, VA 0x100000 on both discs.
    offset = (0x57eef8 if may else 0x59a418) - 0xff000
    xml = data[offset:data.index(b'\0', offset)].decode('ascii')
    return _rig(xml, may)


def _shape(shape):
    # Approximate the May box or October convex hull with two extents in cm.
    if 'halfExtents' in shape:
        extents = list(map(float, shape['halfExtents'].strip('()').split()))[:3]
    else:
        points = [list(map(float, row.split())) for row in re.findall(r'\(([^)]+)\)', shape['vertices'])]
        extents = [(max(axis)-min(axis))/2 for axis in zip(*points, strict=True)][:3]
    if len(extents) != 3 or not all(0 < x < 1 for x in extents):
        raise ValueError('Invalid Roll Call collision shape')
    _, radial, length = sorted(extents)
    return 100*radial, 100*length


def _limit(fields):
    if 'maxAngle' in fields:
        return 2, float(fields['maxAngle'])
    # The Havok export stores cosine of cone angle and sine of plane angles.
    # The host solver uses one limiting angle for the resulting ball joint.
    return 1, max(math.acos(float(fields['coneMinAngle'])),
                  abs(math.asin(float(fields['planeMinAngle']))),
                  abs(math.asin(float(fields['planeMaxAngle']))))


def _rig(xml, may):
    # The launcher Python omits pyexpat. Only inspect the flat hkobject and
    # hkparam records in the two hash-verified strings with fixed tag order.
    order = ['Pelvis','Spine'] + (['Spine1','Spine2'] if may else []) + [
        'Spine3','Head','L_UpperArm','L_Forearm','R_UpperArm','R_Forearm',
        'L_Thigh','L_Calf','R_Thigh','R_Calf']
    names = ['Bip01_'+part for part in order]
    bodies, shapes, links = {}, {}, {}
    for name, kind, raw in re.findall(r'<hkobject name="([^"]+)" type="([^"]+)"[^>]*>(.*?)</hkobject>', xml):
        fields = dict(re.findall(r'<hkparam name="([^"]+)"[^>]*>([^<]*)</hkparam>', raw))
        if kind == 'hkRigidBody':
            bodies[name] = fields
        elif kind in ('hkBoxShape','hkTransformShape','hkConvexVerticesShape'):
            shapes[name] = fields
        elif kind in ('hkLimitedHingeConstraint','hkRagdollConstraint'):
            parent, child = sorted((names.index(fields['bodyA']), names.index(fields['bodyB'])))
            constraint, angle = _limit(fields)
            if parent == child or child in links or not 0 < angle <= math.pi:
                raise ValueError('Invalid Roll Call ragdoll link')
            links[child] = parent, constraint, angle
    if set(bodies) != set(names) or len(links) != len(names)-1:
        raise ValueError('Incomplete Roll Call ragdoll')
    rig = []
    for i, name in enumerate(names):
        fields = bodies[name]
        shape = shapes[fields['shape']]
        if 'childShape' in shape:
            shape = shapes[shape['childShape']]
        mass = float(fields['mass'])
        if not 0 < mass < 100:
            raise ValueError('Invalid Roll Call ragdoll mass')
        parent, kind, angle = links[i] if i else (-1, 0, 0.)
        rig.append((parent, mass, *_shape(shape), kind, angle))
    return [name.replace('_',' ') for name in names], rig


def _clips(resources):
    data = next((v for k,v in resources.items() if k.lower().endswith('gca_character_template.skt')), b'')
    offsets = [m.start() for m in re.finditer(b'KFNM', data)]
    labels = re.findall(rb'[\w]+\.amf', data[:data.find(b'KFNM')].lower())
    if not offsets or labels[:1] != [b'character_reference_skin.amf'] or len(labels) != len(offsets)+1:
        raise ValueError('Missing Roll Call death clip directory')
    result = []
    for n in (1, 2, 3):
        label = b'gca_npc_anim_die%d.amf' % n
        if labels.count(label) != 1:
            raise ValueError('Missing or duplicate Roll Call death clip')
        index = labels.index(label)-1
        keys = actors._keys(data,index)
        t0, prev = next(keys)
        rate, = struct.unpack_from('<f', data, offsets[index]+8)
        if not .1 <= rate <= 10:
            raise ValueError('Invalid Roll Call death rate')
        samples = [prev]
        for t1, frame in keys:
            while len(samples)<FRAMES and len(samples)/(FRAMES-1)<=t1:
                time = len(samples)/(FRAMES-1)
                samples.append(actors._mix(prev,frame,(time-t0)/(t1-t0)))
            t0, prev = t1, frame
        result.append((1/rate, samples))
    return result


def _joints(bank, model, idle, names, rig):
    rows, n = _skeleton(bank, model)
    world = pose_tracks(bank, model, idle)
    offsets = [rows+160*i for i in range(n)]
    labels = [bank[p+134:p+160].split(b'\0',1)[0].decode('ascii') for p in offsets]
    indices = [labels.index(name) for name in names]
    joints = [world[i][12:15] for i in indices]
    head = names.index('Bip01 Head')
    axis = world[indices[head]][:3]
    ends = [tuple(x + 2*rig[head][3]*d for x,d in zip(joints[head],axis))]
    ends.extend(world[labels.index('Bip01 '+k)][12:15] for k in ('L Hand','R Hand','L Foot','R Foot'))
    for i, point in enumerate(joints):
        if i and not .01 < math.dist(point, joints[rig[i][0]]) < 150:
            raise ValueError('Invalid Roll Call joint placement')
    # Fold fingers, eyes, neck and other nonphysical nodes into their closest
    # physical ancestor. pose_tracks has already validated the parent tree.
    mapping = {bone:i for i,bone in enumerate(indices)}
    mapping[0] = 0
    for bone in range(n):
        parent = bone
        while parent not in mapping:
            parent, = struct.unpack_from('<H', bank, offsets[parent]+128)
        mapping[bone] = mapping[parent]
    return joints+ends, [mapping[i] for i in range(n)]


def _skin(bank, model, mapping):
    from roll_call_dlc import packets
    # Blend unit vectors with the same VU palettes as the original skin.
    # This sums influences folded into the same physical link.
    palette = [tuple(j == i for j in range(16)) for i in mapping]
    weights = _weights(bank, model, palette)
    draws = struct.iter_unpack('<IIIIHHI',bank[_word(bank,model+80):_word(bank,model+92)])
    for _,h,_,_,_,bone,_ in sorted(draws,key=lambda row:row[1]):
        chunk = bank[h:h+32+(_word(bank,h)&65535)*16]
        for _,count,xyz,*_ in packets(chunk):
            for at in range(xyz,xyz+count*12,12):
                if bone == 65535:
                    record, vector = next(weights,(None,None))
                    if record != chunk[at:at+12]:
                        raise ValueError('Death skin vertex order mismatch')
                else:
                    vector = palette[bone]
                if not chunk[xyz-17]&1:
                    pairs = [(i,w) for i,w in enumerate(vector) if w]
                    if not 1 <= len(pairs) <= 3:
                        raise ValueError('Invalid death skin influences')
                    ids, values = zip(*(pairs + [(0,0)]*(3-len(pairs))))
                    yield SKIN.pack(*ids, 0, *values)
    if next(weights,None) is not None:
        raise ValueError('Excess Roll Call death weights')


def _mesh(bank,model,idle,names,rig,clips,nv):
    joints, mapping = _joints(bank,model,idle,names,rig)
    result = bytearray()
    for point in joints:
        result.extend(struct.pack('<3f',*point))
    skin = b''.join(_skin(bank,model,mapping))
    if len(skin) != nv*SKIN.size:
        raise ValueError('Death skin does not match actor')
    result.extend(skin)
    for duration, frames in clips:
        result.extend(struct.pack('<f',duration))
        for frame in frames:
            start = len(result)
            for _,data in actors.actor(bank,model,idle | frame):
                for x,y,z,*_ in data:
                    if max(abs(x),abs(y),abs(z)) >= 511:
                        raise ValueError('Roll Call death animation outside bounds')
                    result.extend(SAMPLE.pack(round(x*64),round(y*64),round(z*64)))
            if len(result)-start != nv*SAMPLE.size:
                raise ValueError('Roll Call death animation count mismatch')
    return result


def write_deaths(iso, may, level, bank, resources, target, body_ranges):
    entities = actors.parse_level(resources[level+'.ent'])['entities']
    meshes, bindings = {}, []
    for i,e in enumerate(entities):
        if e['kind'] != 'Character':
            continue
        name = e['asset'].replace('\\','/').split('/')[-1].lower()
        role, _ = actors._actions(name,e,entities,may)
        span = body_ranges.get(i)
        if not span or len(span) != 4:
            raise ValueError('Missing Roll Call death binding')
        first, count, start, length = span
        if not (0 <= first < first+count <= 300000 and 0 <= start < start+length <= 900000
                and not start % 3 and not length % 3):
            raise ValueError('Invalid Roll Call death binding')
        slot, skin, job = meshes.setdefault(span,(len(meshes),name,role))
        if (skin,job) != (name,role):
            raise ValueError('Inconsistent Roll Call death binding')
        bindings.append((i,slot))
    if len(bindings) != len(body_ranges):
        raise ValueError('Unexpected Roll Call death bindings')
    if not bindings:
        with target.open('xb') as out:
            out.write(HEADER.pack(b'RCDEAD01',0,0,0))
        return
    names, rig = _read_rig(iso,may)
    clips = _clips(resources)
    directory = actors._directory(resources,may)
    lower = bank.lower()
    with target.open('xb') as out:
        out.write(HEADER.pack(b'RCDEAD01',len(rig),len(meshes),len(bindings)))
        for joint in rig:
            out.write(JOINT.pack(*joint))
        built = {}
        for span, (_,name,role) in meshes.items():
            key = name,role,span[1]
            if key not in built:
                model = actors.locate(bank,lower,name)
                idle = clip_tracks(*actors._select(directory,role,False)[:2])
                built[key] = _mesh(bank,model,idle,names,rig,clips,span[1])
            out.write(struct.pack('<4I',*span))
            out.write(built[key])
        for row in bindings:
            out.write(struct.pack('<II',*row))
