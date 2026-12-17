"""Bake PS2 equipment idle poses and first-person firearm clips for Roll Call."""
import hashlib
import math
import re
import struct

from disc import check_cancel
from roll_call_october import read_level
from roll_call_textures import _decode, _source, _word


HEADER = struct.Struct('<8s4I')
ARMS = rb'Assets_PlayerArms\\ARM_SleeveArms_Skin.AMF'
# Numeric names match October TestWeapon and Player. Each entry gives the
# original equipment name, SKTP idle clip and the port's camera offset in cm.
_MAY = {
    'pistol': ('HandGun', 0, (0, 160, 0)),
    'shield': ('Shield', 0, (4, 159, 5)),
    '3': ('AssaultRifle', 0, (0, 169, 0)),
    '4': ('ShotGun', 0, (0, 165, 0)),
}
_OCTOBER = {
    'pistol': ('HandGun', 4, (15, 163, -37)),
    'shield': ('Shield', 23, (0, 166, -14)),
    '2': ('Taser', 31, (15, 163, -37)),
    '3': ('AssaultRifle', 14, (10, 164, -24)),
    '4': ('ShotGun', 9, (10, 160, -24)),
    '5': ('MachinePistol', 19, (14, 165, -35)),
    '7': ('BaseBallBat', 35, (14, 160, -15)),
    '8': ('Cleaver', 39, (14, 160, -25)),
    '10': ('Molotov', 42, (20, 161, -26)),
    '11': ('NailBomb', 57, (18, 160, -31)),
    '12': ('CSGasGrenade', 52, (18, 160, -31)),
    '13': ('RiotGrenade', 47, (18, 160, -31)),
}


def _check(data, at, size):
    if at < 0 or size < 0 or at+size > len(data):
        raise ValueError('Truncated Roll Call model or animation')


def clip_tracks(skt, clip_index):
    """Return {bone: (quaternion XYZW, translation delta)} for KFNM key zero.

    The prototype embeds the clips in SKTP. Its PS2 stream stores the first
    frame's Q15/Q10 rotations together, followed by float translations.
    A negative track encodes the complement of a constant-translation bone.
    """
    if not skt.startswith(b'SKTP') or not 0 <= clip_index < 4096:
        raise ValueError('Invalid Roll Call animation template')
    at = next((m.start() for i, m in enumerate(re.finditer(b'KFNM', skt))
               if i == clip_index), None)
    if at is None:
        raise ValueError('Missing Roll Call animation')
    _check(skt, at, 42)
    fmt, flags, count, frames, _, size = struct.unpack_from('<IHIIiI', skt, at+20)
    if (fmt != 0 or flags not in (0, 1, 8, 9) or not 1 <= count <= 256
            or not 1 <= frames <= 65536 or size < count*20):
        raise ValueError('Unsupported Roll Call animation layout')
    tracks = at+42
    masks = tracks+4*count
    start = masks + (((count+7)//8)*frames if flags & 8 else 0)
    _check(skt, start, size+4*frames)
    result = {}
    for j in range(count):
        bone, = struct.unpack_from('<i', skt, tracks+j*4)
        if bone < 0:
            bone = ~bone
        if (bone >= 256 or bone in result or
                (flags & 8 and skt[masks+j//8] & (1 << (j % 8)))):
            raise ValueError('Invalid first animation key')
        x, y, z, w = struct.unpack_from('<4h', skt, start+8*j)
        quat = (x/32767, y/32767, z/32767, w/1024)
        delta = struct.unpack_from('<3f', skt, start+8*count+12*j)
        # The mirrored scene root is kept as its original AMF basis.
        if ((bone and not .995 <= math.hypot(*quat) <= 1.005)
                or not all(-10000 <= v <= 10000 for v in delta)):
            raise ValueError('Invalid Roll Call animation transform')
        result[bone] = quat, delta
    return result


def mul(a, b):
    return tuple(sum(a[4*r+k]*b[4*k+c] for k in range(4)) for r in range(4) for c in range(4))


def _local(q, t):
    x, y, z, w = q
    d = 2 / sum(v*v for v in q)
    return (1-d*(y*y+z*z), d*(x*y+w*z), d*(x*z-w*y), 0,
            d*(x*y-w*z), 1-d*(x*x+z*z), d*(y*z+w*x), 0,
            d*(x*z+w*y), d*(y*z-w*x), 1-d*(x*x+y*y), 0,
            *t, 1)


def _skeleton(bank, model):
    count = _word(bank, model+0x80)
    rows = _word(bank, _word(bank, model+0x74)+4)
    if not 1 <= count <= 256 or not rows or rows % 16:
        raise ValueError('Invalid Roll Call skeleton')
    _check(bank, rows, count*160)
    return rows, count


def pose(bank, model, skt, clip_index):
    """Resolve the first authored key of an SKTP clip."""
    return pose_tracks(bank, model, clip_tracks(skt, clip_index))


def pose_tracks(bank, model, tracks):
    """World matrices in cm, row vectors. Some parents follow their children."""
    rows, count = _skeleton(bank, model)
    scales = _word(bank, _word(bank, model+0x74)+12)
    _check(bank, scales, count*4)
    if any(not 0 <= i < count for i in tracks):
        raise ValueError('Animation does not fit this skeleton')
    world = [None]*count
    visiting = set()

    def visit(i):
        if i >= count or i in visiting:
            raise ValueError('Invalid Roll Call bone hierarchy')
        if world[i] is not None:
            return world[i]
        visiting.add(i)
        row = rows+i*160
        local = struct.unpack_from('<16f', bank, row)
        if not all(-10000 <= v <= 10000 for v in local):
            raise ValueError('Invalid bone transform')
        if i and i in tracks and local[15]:
            q, delta = tracks[i]
            # Animation translations are fractions of this skeleton's bone
            # length. Applying the raw values separates the May support hand.
            scale, = struct.unpack_from('<f', bank, scales+i*4)
            if not 0 < scale <= 10000:
                raise ValueError('Invalid bone length')
            local = _local(q, tuple(local[12+j]+scale*delta[j] for j in range(3)))
        parent, = struct.unpack_from('<H', bank, row+128)
        world[i] = mul(local, visit(parent)) if i else local
        visiting.remove(i)
        return world[i]

    return [visit(i) for i in range(count)]


def _model(bank, key):
    # The AMF catalogue is a table of (virtual name pointer, model pointer).
    # Only use fixed internal resource keys, never turn them into host paths.
    name = bank.index(key+b'\0')
    if name % 16:
        raise ValueError('Invalid model catalogue')
    for ref in re.finditer(re.escape(struct.pack('<I', name)), bank):
        entry = ref.start()
        if entry % 4 or entry+8 > len(bank):
            continue
        model = _word(bank, entry+4)
        if (model and model % 16 == 0 and model+0x94 <= len(bank)
                and _word(bank, model+0x50) == model+0x94):
            return model
    raise ValueError('Missing equipment draw table')


def _weights(bank, model, bones):
    skin = _word(bank, model+0x70)
    if not skin:
        return
    if _word(bank, skin) != 1:
        raise ValueError('Unsupported Roll Call skin layout')
    table = _word(bank, skin+4)
    _check(bank, table, 16)
    n, palette, vertices, count = struct.unpack_from('<4I', bank, table)
    if not 1 <= n <= len(bones) or not 1 <= count <= 65536:
        raise ValueError('Invalid skin palette size')
    _check(bank, palette, n*2)
    _check(bank, vertices, count*32)
    ids = struct.unpack_from(f'<{n}H', bank, palette)
    if max(ids) >= len(bones):
        raise ValueError('Unknown skin bone')
    # The VU skin stream prefetches the *next* vertex's palette indices.
    # The final record supplies the first vertex's three lookups.
    for i in range(count):
        at = vertices + 32*i
        prev = vertices + 32*((i-1) % count)
        a, b, c = struct.unpack_from('<I6xH6xH', bank, prev+12)
        x, y, z = struct.unpack_from('<3H', bank, at+24)
        total = x+y+z
        if not 4090 <= total <= 4096 or any(j % 4 or j >= n*4 for j in (a, b, c)):
            raise ValueError('Invalid skin influence')
        transforms = [(weight, bones[ids[j//4]]) for weight, j in zip((x, y, z), (a, b, c)) if weight]
        matrix = tuple(sum(w*m[i] for w, m in transforms)/total for i in range(16))
        yield bank[at:at+12], matrix


def _template(bank, model, resources):
    skt = _word(bank, model+0x6c)
    end = bank.find(b'\0', skt, skt+256)
    key = bank[skt:end].decode('ascii')
    if end < 0 or key not in resources:
        raise ValueError('Missing equipment animation')
    return resources[key]


def _vertices(bank, model, world, shield=False):
    from roll_call_dlc import packets
    rows, _ = _skeleton(bank, model)
    bones = [mul(struct.unpack_from('<16f', bank, rows+160*i+64), mat)
             for i, mat in enumerate(world)]
    weights = _weights(bank, model, bones)
    first, opaque, _, last = struct.unpack_from('<4I', bank, model+0x50)
    count = _word(bank, model+0x90)
    if (not 1 <= count <= 128 or last != first+24*count or
            not first < opaque <= last or (opaque-first) % 24):
        raise ValueError('Invalid equipment draw count')
    _check(bank, first, last-first)
    # The blend stream follows physical DMA order, not material order.
    records = struct.iter_unpack('<IIIIHHI', bank[first:last])
    for material, dma, _, _, mode, bone, marker in sorted(records, key=lambda row: row[1]):
        if marker != 0x7f7fffff or material % 16 or material+48 > len(bank):
            raise ValueError('Invalid equipment material reference')
        # Do not draw a duplicate reflection/additive pass, or fill the
        # transparent sight panel of the shield in the opaque renderer.
        blend = _word(bank, material+28)
        if blend == 0 or (mode == 0x1c and blend == 4):
            continue
        if blend == 2 and shield:
            continue
        if (mode not in (16, 24) or dma % 16 or (bone != 65535 and bone >= len(bones))
                or blend not in (2, 3)):
            raise ValueError('Unsupported equipment material')
        texture = _source(bank, _word(bank, material+16))
        length = 32+16*(_word(bank, dma) & 65535)
        _check(bank, dma, length)
        block = bank[dma:dma+length]
        for head, n, start, uv, plain, normals, mono in packets(block):
            if head or plain or mono or block[normals-1] != 0x6a:
                raise ValueError('Unsupported equipment vertex data')
            for i in range(n):
                pos = start+12*i
                if bone == 65535:
                    match = next(weights, None)
                    if not match or match[0] != block[pos:pos+12]:
                        raise ValueError('Skin vertices do not match VIF positions')
                    matrix = match[1]
                else:
                    matrix = bones[bone]
                v = struct.unpack_from('<3f', block, pos)
                normal = struct.unpack_from('<3b', block, normals+3*i)
                xyz = tuple(matrix[12+k] + sum(v[j]*matrix[4*j+k] for j in range(3)) for k in range(3))
                if not all(-1000 <= value <= 1000 for value in xyz):
                    raise ValueError('Invalid equipment vertex')
                # Directional light baked for the static view-model pass.
                light = sum(normal[j]*matrix[4*j+k]*s for j in range(3)
                            for k, s in enumerate((.35, .75, .56)))
                shade = round(105 + min(127, max(0, light))*.53)
                u, v, adc = struct.unpack_from('<hhH', block, uv+6*i)
                yield texture, xyz, u/4096, v/4096, shade, i, adc
    if next(weights, None) is not None:
        raise ValueError('Unconsumed skin influences')


def _flare_bone(may, name):
    # The October reference also has a DummyFlarePoint at the scene origin.
    # DummyFlare is the actual socket on the end of the barrel.
    return {'HandGun': 22, 'AssaultRifle': 23, 'ShotGun': 41}[name] if may else 77


def _firearm(bank, models, skt, may, name, idle, eye, count, cancel):
    from roll_call_actors import _keys
    # May has Fire, LowerWeapon and RaiseWeapon (the shotgun pumps on 7).
    # October shares one SKTP for the sleeves and the gun. TaserHit sits
    # between its Fire and Reload, unlike the other Fire/Reload pairs.
    clips = ((4, 2, 7 if name == 'ShotGun' else 3) if may else
             (24, 26) if name == 'Taser' else (idle-4, idle-3))
    offsets = [m.start() for m in re.finditer(b'KFNM', skt)]
    output = bytearray(struct.pack('<8sI', b'RCGUNAN1', len(clips)))
    rifle = clip_tracks(skt, idle) if may and name == 'AssaultRifle' else None
    socket = _flare_bone(may, name)
    for clip in clips:
        if clip >= len(offsets):
            raise ValueError('Missing Roll Call firearm clip')
        _check(skt, offsets[clip], 42)
        rate, = struct.unpack_from('<f', skt, offsets[clip]+8)
        frames, = struct.unpack_from('<I', skt, offsets[clip]+30)
        firing = clip == clips[0]
        metadata = frames*(16 if firing else 4)
        if (not .125 <= rate <= 60 or not 2 <= frames <= 96 or
                len(output)+4+metadata+frames*count*8 > 64*1024*1024):
            raise ValueError('Invalid Roll Call firearm clip')
        output.extend(struct.pack('<I', frames))
        times = len(output)
        output.extend(bytes(metadata))
        for frame, (t, tracks) in enumerate(_keys(skt, clip)):
            if cancel is not None:
                check_cancel(cancel)
            if rifle and clip == 4:
                # May's rifle Fire uses shotgun joint numbers. Remap the
                # support arm, retaining the rifle's own accessory binds.
                tracks = rifle | {i+15 if i >= 24 else i: v for i, v in tracks.items() if i <= 40}
            struct.pack_into('<f', output, times+4*frame, t/rate)
            start = len(output)
            for i, model in enumerate(models):
                world = pose_tracks(bank, model, tracks)
                if firing and not i:
                    if socket >= len(world):
                        raise ValueError('Missing Roll Call muzzle socket')
                    x, y, z = world[socket][12:15]
                    muzzle = eye[0]-x, y-eye[1], eye[2]-z
                    if not all(abs(v) <= 1000 for v in muzzle):
                        raise ValueError('Invalid Roll Call muzzle socket')
                    struct.pack_into('<3f', output, times+4*frames+12*frame, *muzzle)
                for _, (x, y, z), *_ in _vertices(bank, model, world):
                    # Reuse the cinematic renderer's signed 1/16 cm vertices.
                    output.extend(struct.pack('<3hxx', round((eye[0]-x)*16),
                                              round((y-eye[1])*16), round((eye[2]-z)*16)))
            if len(output)-start != count*8:
                raise ValueError('Roll Call firearm vertex count mismatch')
    return output


def _lcd_numbers(pixels):
    # The October LCD_Ammo material contains only "05". Select the original
    # strokes of those two digits to make the six states of its ammunition
    # counter. The first digit and the full magazine stay pixel-exact.
    if len(pixels) != 32*32*4:
        raise ValueError('Invalid Roll Call taser counter')
    frames = bytearray(pixels * 6)
    for digit in range(5):
        for y in range(3, 27):
            for x in range(15, 27):
                # Sample the 0 for both vertical strokes and the 5 for the
                # centre bar. An unlit segment uses the dark LCD interior.
                if 14 <= y <= 16 and digit in (2, 3, 4):
                    continue
                sy = y
                if (y < 7 or y >= 23) and digit in (0, 2, 3):
                    lit = True
                elif x < 21:
                    lit = digit == 0 or digit == (4 if y < 14 else 2)
                else:
                    lit = digit != 2 or y < 14
                if digit in (1, 4):
                    lit = lit and 5 <= y < 25
                    sy = min(22, max(7, y))
                at = 4*((digit*32+y)*32+x)
                src = 4*(sy*32+x-12 if lit else 10*32+20)
                frames[at:at+4] = pixels[src:src+4]
    return 32, 192, frames


def _taser_displays(bank, slots, images):
    # The IFL has a 20 Hz, one-second cycle. Preserve its actual frame
    # order including the reverse half instead of parking on frame zero.
    ref = bank.find(b'EQP_Taser2_LCD_Charge.ifl\0')-16
    if ref < 0 or _word(bank, ref+8) != ref+16:
        raise ValueError('Missing Roll Call taser charge animation')
    seq = _word(bank, ref+4)
    _check(bank, seq, 16)
    count, rate, _, table = struct.unpack_from('<IfII', bank, seq)
    if count != 20 or rate != 20:
        raise ValueError('Invalid Roll Call taser charge timing')
    _check(bank, table, 4*count)
    frames = []
    for texture in struct.unpack_from('<20I', bank, table):
        w, h, pixels = _decode(bank, _source(bank, texture))
        if (w, h, len(pixels)) != (64, 16, 4096):
            raise ValueError('Invalid Roll Call taser charge frame')
        frames.append(pixels)
    charge = slots.get(_source(bank, ref))
    counter = [i for i, (w, h, _) in enumerate(images) if (w, h) == (32, 32)]
    if charge is None or len(counter) != 1 or charge == counter[0]:
        raise ValueError('Invalid Roll Call taser display materials')
    images[charge] = (64, 320, b''.join(frames))
    images[counter[0]] = _lcd_numbers(images[counter[0]][2])


def _write(bank, resources, may, target, specification, cancel=None):
    from roll_call_dlc import VERTEX, atlas
    name, idle, eye = specification
    key = (r'Assets_PlayerWeaponsAndEquipment\\EQP_' + name + r'\\EQP_' + name +
           ('_skin.AMF' if name == 'NailBomb' else '_Skin.AMF')).encode('ascii')
    keys = [key]
    if not may:
        keys.append(ARMS)
    images, slots, rows, indices = [], {}, [], bytearray()
    projectile = 0
    models = [_model(bank, key) for key in keys]
    skt = _template(bank, models[0], resources)
    for key, model in zip(keys, models):
        if _template(bank, model, resources) != skt:
            raise ValueError('Mismatched Roll Call weapon and sleeve animations')
        draws = _vertices(bank, model, pose(bank, model, skt, idle), name == 'Shield')
        for texture, (x, y, z), u, v, shade, i, adc in draws:
            if texture not in slots:
                if len(images) >= 12:
                    raise ValueError('Too many equipment materials')
                slots[texture] = len(images)
                w, h, pixels = _decode(bank, texture)
                # PS2 surface alpha controls the omitted reflection pass.
                opaque = bytearray(pixels)
                opaque[3::4] = b'\xff'*(w*h)
                images.append((w, h, opaque))
            at = len(rows)
            if at >= 65536:
                raise ValueError('Excessive equipment geometry')
            rows.append((eye[0]-x, y-eye[1], eye[2]-z, u, v, shade, slots[texture]))
            if i >= 2 and not adc & 0x8000:
                indices.extend(struct.pack('<3I', at-2+(i&1), at-1-(i&1), at))
        if key != ARMS and name in ('Molotov', 'NailBomb', 'CSGasGrenade', 'RiotGrenade'):
            projectile = len(indices)//4
    if not indices:
        raise ValueError('Empty equipment mesh')
    if name == 'Taser':
        _taser_displays(bank, slots, images)
    width, height, rects, pixels = atlas(images)
    output = bytearray(HEADER.pack(b'ROLLGUN1', len(rows), len(indices)//4, width, height))
    for x, y, z, u, v, shade, slot in rows:
        output.extend(VERTEX.pack(x, y, z, u, v, shade, shade, shade, 255, *rects[slot]))
    output.extend(indices)
    output.extend(pixels)
    if name in ('HandGun', 'ShotGun', 'AssaultRifle', 'MachinePistol', 'Taser'):
        output.extend(_firearm(bank, models, skt, may, name, idle, eye, len(rows), cancel))
    if projectile:
        # The first mesh is the throwable. The remaining indices are the hands.
        output.extend(struct.pack('<8sI', b'RCITEM01', projectile))
    with target.open('xb') as out:
        out.write(output)
    return hashlib.sha256(output).hexdigest()


def write_weapon(iso, may, target, *, shield=False):
    """Write one private camera-space view model. +X right, +Y up, +Z forward."""
    bank, _, resources = read_level(iso, '2-01', 'ent', may=may)
    spec = (_MAY if may else _OCTOBER)['shield' if shield else 'pistol']
    return _write(bank, resources, may, target, spec)


def weapon_files(may):
    return {name+'.rcgun' for name in (_MAY if may else _OCTOBER)}


def write_weapons(iso, may, folder, cancel=None):
    """Export into the importer's private staging directory, expanding ENT once."""
    if cancel is not None:
        check_cancel(cancel)
    bank, _, resources = read_level(iso, '2-01', 'ent', may=may)
    result = {}
    for name, spec in (_MAY if may else _OCTOBER).items():
        if cancel is not None:
            check_cancel(cancel)
        filename = name+'.rcgun'
        result[filename] = _write(bank, resources, may, folder/filename, spec, cancel)
    return result
