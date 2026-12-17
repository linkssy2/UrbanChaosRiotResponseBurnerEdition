"""Convert supported Roll Call discs into private, data-only native maps and events."""
import hashlib
import json
import math
from pathlib import Path
import re
import shutil
import struct
import tempfile

from disc import check_cancel
from shader_seed import unlinked
from roll_call_october import MAPS, collision_triangles, read_level
from roll_call_entities import ordered_starts
from roll_call_events import checkpoint_boxes, event_data, particle_assets
from roll_call_actors import convert_actors
from roll_call_ai import ai_data
from roll_call_cinematics import write_cinematic
from roll_call_dialogue import dialogue_data
from roll_call_deaths import write_deaths
from roll_call_hud import write_hud

MISSION_FILES = ('rcai', 'rccine', 'rcscene')
from roll_call_frontend import may_messages, write_menu
from roll_call_music import extract as extract_music

DISCS = {
    'may': (1278246912, 'db6ccc877d1e3054c06884098628b7958a9a9ca2b3c6611c618ef44b964ecd77'),
    'october': (1228832768, '304a063ab60fbee934a46aa11a23c45c540a8a6e411cccf10d7f16984119a3eb'),
}
VIF = bytes.fromhex('040400010080016c')
VERTEX = struct.Struct('<5f4B4H')
HEADER = struct.Struct('<8s7I')


def packets(bank):
    """Yield every static triangle strip in the chained CNT/RET model packets."""
    end = cursor = 0
    for match in re.finditer(VIF, bank):
        at = match.start()
        if at >= end:
            head = at - 8
            if head < 0 or head % 16 or at + 32 > len(bank):
                raise ValueError('Invalid geometry alignment')
            tag, = struct.unpack_from('<I', bank, head)
            end = head + 16 + (tag & 65535)*16
            if tag >> 16 != 0x1000 or end + 16 > len(bank) or bank[end:end+16] != b'\0\0\0\x60' + bytes(12):
                raise ValueError('Invalid geometry DMA chain')
        elif at != cursor:
            raise ValueError('Invalid geometry packet offset')
        if at + 32 > end:
            raise ValueError('Truncated geometry header')
        gif, regs, cycle, cmd = struct.unpack_from('<QQII', bank, at + 8)
        count = gif & 32767
        if not (3 <= count <= 255 and (gif >> 47) & 7 == 4 and regs & 0xfff == 0x512
                and cycle == 0x01000103 and cmd == 0x68008001 | (count << 16)):
            raise ValueError('Unsupported static mesh')
        start = at + 32
        uv = start + 12*count + 4
        if uv > end:
            raise ValueError('Truncated positions')
        command, = struct.unpack_from('<I', bank, uv-4)
        mode = command >> 24
        if mode not in (0x61, 0x69, 0x79) or command & 0xffffff != count << 16 | 0x8002:
            raise ValueError('Unsupported texture coordinates')
        color = ((uv + count*(2 if mode == 0x61 else 6) + 3) & ~3) + 4
        if color > end:
            raise ValueError('Truncated texture coordinates')
        command, = struct.unpack_from('<I', bank, color-4)
        kind = command & 0xff00ffff
        if kind not in (0x62008003, 0x6a008003, 0x6a00c003) or (command >> 16) & 255 != count:
            raise ValueError('Unsupported vertex lighting')
        mono = kind == 0x62008003
        trailer = (color + count*(1 if mono else 3) + 3) & ~3
        cursor = trailer + 24
        if (cursor > end or struct.unpack_from('<I', bank, trailer)[0] != 0x6c018001 + count*3
                or bank[cursor-4:cursor] != b'\0\0\0\x17'):
            raise ValueError('Invalid geometry trailer')
        if end - cursor < 16:
            if any(bank[cursor:end]):
                raise ValueError('Nonzero geometry padding')
        elif bank[cursor:cursor+8] != VIF:
            raise ValueError('Unknown geometry subpacket')
        yield head, count, start, uv, mode == 0x61, color, mono
    if not end:
        raise ValueError('Missing static geometry')


def atlas(images):
    # Power-of-two rows. The renderer wraps within each rectangle.
    width = 2048
    rects = [None]*len(images)
    x = y = height = 0
    for i in sorted(range(len(images)), key=lambda n: -images[n][1]):
        w, h, pixels = images[i]
        if not (1 <= w <= 1024 and 1 <= h <= 1024 and len(pixels) == 4*w*h):
            raise ValueError('Invalid material image')
        if x+w > width:
            x, y = 0, height
        rects[i] = (x, y, w, h)
        x += w
        height = max(height, y+h)
    if not 0 < height <= 8192:
        raise ValueError('Excessive texture atlas')
    result = bytearray(width*height*4)
    for (w, h, pixels), (x, y, _, _) in zip(images, rects):
        for j in range(h):
            off = ((y+j)*width+x)*4
            result[off:off+w*4] = pixels[j*w*4:(j+1)*w*4]
    return width, height, rects, result


def mesh(bank, rects, lights=None):
    from roll_call_textures import light_overlays, material_colors
    overlays = light_overlays(bank)
    materials = material_colors(bank)
    vertices, indices = bytearray(), bytearray()
    base = 0
    for head, n, start, uv, plain, color, mono in packets(bank):
        projection = lights.get(head) if lights and bank[start-17] & 1 else None
        if bank[start-17] & 1 and projection is None:
            continue
        if projection and (not mono or plain or max(bank[color:color+n]) > 127):
            raise ValueError('Invalid Roll Call light strip')
        rect = rects[head]
        # Signed V3-8 selects the material tint. PRIM.ABE also appears on
        # additive lights and subtractive shadows, whose DrawLater mode wins.
        signed_blend = bank[color-1] == 0x6a and bank[color-3] == 0x80 and bank[start-18] & 0x20
        if signed_blend:
            tint = tuple((v+1)//2 for v in materials[head][:3])
        # The prototype sky dome is Z-up and follows the camera. Its local
        # vertices all lie on a 249.195 cm hemisphere in these disc revisions.
        sky = all(abs(math.hypot(*v)-249.195) < .1
                  for v in struct.iter_unpack('<3f', bank[start:start+n*12]))
        tag = 131 if projection else 0 if sky else overlays.get(head, 130 if signed_blend else 255)
        for i in range(n):
            xyz = struct.unpack_from('<3f', bank, start+12*i)
            if not all(-1e6 <= v <= 1e6 for v in xyz):
                raise ValueError('Invalid geometry coordinate')
            if plain:
                u = v = 0
                adc, = struct.unpack_from('<H', bank, uv+2*i)
            else:
                u, v, adc = struct.unpack_from('<hhH', bank, uv+6*i)
            if projection:
                rgb = tuple(round(bank[color+i]*channel) for channel in projection)
            elif signed_blend:
                rgb = tint
            else:
                rgb = (bank[color+i],)*3 if mono else bank[color+3*i:color+3*i+3]
            vertices.extend(VERTEX.pack(*xyz, u/4096, v/4096, *rgb, tag, *rect))
            if i >= 2 and not adc & 0x8000:
                end = base+i
                indices.extend(struct.pack('<III', end-2+(i&1), end-1-(i&1), end))
        base += n
        if base > 300000:
            raise ValueError('Excessive geometry')
    if not indices:
        raise ValueError('Empty map')
    return vertices, indices


def _digest(path):
    # The Linux setup worker also runs on Python 3.10.
    digest = hashlib.sha256()
    with path.open('rb') as f:
        for block in iter(lambda: f.read(1024 * 1024), b''):
            digest.update(block)
    return digest.hexdigest()


def _blood_pool(bank):
    from roll_call_textures import _source, _decode
    pos = bank.find(b'textures' + bytes(8))
    if pos >= 16 and pos % 16 == 0:
        key, count, table = struct.unpack_from('<3I', bank, pos-16)
        if key == pos and table == pos+16 and 0 < count <= 1024 and table+8*count <= len(bank):
            for i in range(count):
                name, tex = struct.unpack_from('<II', bank, table+8*i)
                label = bank[name:name+128].split(b'\0', 1)[0].rsplit(b'\\', 1)[-1]
                if label.lower() == b'fx_bloodsplat_expand.shader':
                    image = _decode(bank, _source(bank, tex))
                    if image[:2] == (64, 64):
                        return image
    raise ValueError('Missing or invalid Roll Call blood pool texture')


def convert(iso, may, level, target, cancel):
    from roll_call_textures import attenuation_texture, decode_textures, material_colors, projected_lights
    bank, _, geom = read_level(iso, level, may=may)
    actor_bank, _, resources = read_level(iso, level, 'ent', may=may)
    raw = resources[level+'.ent']
    starts = ordered_starts(raw)
    boxes = checkpoint_boxes(raw)
    surfaces = bytearray()
    faces = collision_triangles(geom[level+'.geohk'], may=may, surfaces=surfaces)
    if not (1 <= len(starts) <= 128 and 1 <= len(faces) <= 65536):
        raise ValueError('Invalid prototype collision or starts')
    if cancel is not None:
        check_cancel(cancel)
    events = target.with_suffix('.rcevt')
    actors = target.with_suffix('.rcactors')
    body_ranges = {}
    drops = []
    hitboxes = []
    count = convert_actors(actor_bank, resources, level, may, actors, body_ranges=body_ranges,
                           drops=drops, hitboxes=hitboxes)
    if len(hitboxes) != len(set(body_ranges.values())):
        raise ValueError('Incomplete Roll Call character hit volumes.')
    deaths = target.with_suffix('.rcdeath')
    write_deaths(iso, may, level, actor_bank, resources, deaths, body_ranges)
    with target.with_suffix('.rcai').open('xb') as out:
        out.write(ai_data(raw, actor_bank, resources))
    write_cinematic(actor_bank, resources, level, may, target.with_suffix('.rccine'))
    dialogue = target.with_suffix('.rcdia')
    cue_durations = {}
    with dialogue.open('xb') as out:
        out.write(dialogue_data(iso, may, level, actor_bank, raw, cue_durations))
    mission = {ext: _digest(target.with_suffix('.'+ext)) for ext in MISSION_FILES}
    if cancel is not None:
        check_cancel(cancel)
    slots, images = decode_textures(bank)
    images = list(images)
    paints = {}
    for head, rgba in material_colors(bank).items():
        if head not in slots:
            if rgba not in paints:
                paints[rgba] = len(images)
                images.append((1, 1, rgba))
            slots[head] = paints[rgba]
    effects = particle_assets(raw, actor_bank, resources, images)
    lights = projected_lights(bank, may)
    if lights:
        for head in lights:
            slots[head] = len(images)
        images.append(attenuation_texture(may))
    if body_ranges:
        images.append(_blood_pool(actor_bank))
    del actor_bank, resources
    w, h, rectangles, pixels = atlas(images)
    if body_ranges:
        with deaths.open('ab') as out:
            out.write(struct.pack('<4I', *rectangles[-1]))
            out.write(struct.pack('<8sI', b'RCDROP01', len(drops)))
            out.writelines(drops)
            out.write(struct.pack('<8sI', b'RCMDHK01', len(hitboxes)))
            out.writelines(hitboxes)
    with events.open('xb') as f:
        f.write(event_data(raw, effects, rectangles, cue_durations, may_messages(iso) if may else None, surfaces))
    vertices, indices = mesh(bank, {head: rectangles[idx] for head, idx in slots.items()}, lights)
    nv, ni = len(vertices)//VERTEX.size, len(indices)//4
    with target.open('xb') as out:
        out.write(HEADER.pack(b'ROLLMAP2', nv, ni, len(faces), len(starts), w, h, len(boxes)))
        out.write(vertices)
        out.write(indices)
        for a, b, c in faces:
            out.write(struct.pack('<9f', *a, *b, *c))
        for start in starts:
            out.write(struct.pack('<16f', *start))
        for index, bounds in boxes:
            out.write(struct.pack('<I6f', index, *bounds))
        out.write(pixels)
    return dict(vertices=nv, triangles=ni//3, collision=len(faces), spawns=len(starts),
                textures=len(images)-len(paints), checkpoints=len(boxes), sha256=_digest(target),
                actors=count, actors_sha256=_digest(actors), events_sha256=_digest(events),
                mission=mission, dialogue_sha256=_digest(dialogue), deaths_sha256=_digest(deaths))


def install(iso, data, edition, progress, cancel=None):
    if edition not in DISCS:
        raise ValueError('Choose May or October.')
    size, identity = DISCS[edition]
    progress('Verifying prototype disc', 1)
    iso, data = Path(iso), Path(data)
    unlinked(iso, root=iso)
    if not iso.is_file() or iso.stat().st_size != size:
        raise ValueError('Choose the matching ' + edition.title() + ' 2004 Roll Call ISO.')
    hash_ = hashlib.sha256()
    with iso.open('rb') as source:
        while chunk := source.read(4 << 20):
            if cancel is not None:
                check_cancel(cancel)
            hash_.update(chunk)
    if hash_.hexdigest() != identity:
        raise ValueError('The Roll Call prototype disc does not match this edition.')
    may = edition == 'may'
    levels = ('2-01',) if may else MAPS
    assets = {'menu.rcui'} if may else {'menu.rcui', 'menu.wav'}
    from roll_call_weapons import weapon_files, write_weapons
    weapons = weapon_files(may)
    old_weapons = {'pistol.rcgun', 'shield.rcgun'}
    maps = {'manifest.json'} | {k+'.rcmap' for k in levels}
    extras = {k+ext for k in levels for ext in ('.rcevt', '.rcactors')}
    mission = {k+'.'+ext for k in levels for ext in MISSION_FILES}
    dialogue = {k+'.rcdia' for k in levels}
    deaths = {k+'.rcdeath' for k in levels}
    layouts = ((1, maps, None), (2, maps | assets, None),
               (3, maps | assets | extras | old_weapons, old_weapons),
               (3, maps | assets | extras | weapons, weapons),
               (4, maps | assets | extras | weapons | {'sounds.rcpcm'}, weapons),
               (5, maps | assets | extras | weapons | {'sounds.rcpcm'} | mission, weapons),
               (6, maps | assets | extras | weapons | {'sounds.rcpcm'} | mission | dialogue, weapons),
               (10, maps | assets | extras | weapons | {'sounds.rcpcm'} | mission | dialogue | deaths, weapons))
    folder = data / 'xbe-runtime/roll-call'
    dest = folder / edition
    previous = folder / ('.previous-' + edition)
    for path in (dest, previous):
        unlinked(path, root=data)
        if iso.resolve().is_relative_to(path.resolve()):
            raise ValueError('Keep the original ISO outside the output directory.')
    folder.mkdir(parents=True, exist_ok=True)
    for existing in (previous, dest):
        if not existing.exists():
            continue
        names = {p.name for p in existing.iterdir()} if existing.is_dir() else set()
        for expected, files, existing_weapons in layouts:
            if names == files:
                break
        else:
            raise ValueError('Unexpected files in the Roll Call folder. Move the folder before reinstalling.')
        for p in existing.iterdir():
            unlinked(p, root=data)
            if p.name not in names or not p.is_file() or p.stat().st_nlink != 1:
                raise ValueError('Unexpected item in the Roll Call folder. Move it before reinstalling.')
        marker = existing / 'manifest.json'
        if marker.stat().st_size > 65536:
            raise ValueError('Invalid Roll Call manifest.')
        prior = json.loads(marker.read_text(encoding='utf-8'))
        version = prior.get('version') if isinstance(prior, dict) else None
        # Layouts 6 through 9 and 10 through 15 share file names. Verify the recorded digests
        # for the installed generation before replacing it.
        supported = {6:(6,7,8,9), 10:(10,11,12,13,14,15)}.get(expected, (expected,))
        if (type(version) is not int or version not in supported
                or prior.get('edition') != edition
                or not isinstance(prior.get('maps'), dict) or set(prior['maps']) != set(levels)):
            raise ValueError('Existing Roll Call installation does not match this edition.')
        if version >= 4 and _digest(existing/'sounds.rcpcm') != prior.get('sounds_sha256'):
            raise ValueError('Existing Roll Call sound files have changed. Move them before reinstalling.')
        if version >= 2:
            if not isinstance(prior.get('frontend'), dict) or set(prior['frontend']) != assets:
                raise ValueError('Invalid Roll Call menu manifest.')
            for filename in assets:
                if _digest(existing/filename) != prior['frontend'][filename]:
                    raise ValueError('Existing Roll Call menu files have changed. Move them before reinstalling.')
        if version >= 3:
            if not isinstance(prior.get('weapons'), dict) or set(prior['weapons']) != existing_weapons:
                raise ValueError('Invalid Roll Call weapon manifest.')
            for filename in existing_weapons:
                if _digest(existing/filename) != prior['weapons'][filename]:
                    raise ValueError('Existing Roll Call weapon files have changed. Move them before reinstalling.')
        for level, record in prior['maps'].items():
            if (not isinstance(record, dict) or _digest(existing/(level+'.rcmap')) != record.get('sha256')
                    or version >= 3 and (_digest(existing/(level+'.rcevt')) != record.get('events_sha256')
                                      or _digest(existing/(level+'.rcactors')) != record.get('actors_sha256'))):
                raise ValueError('Existing Roll Call files have changed. Move them before reinstalling.')
            if version >= 5 and record.get('mission') != {
                    ext: _digest(existing/(level+'.'+ext)) for ext in MISSION_FILES}:
                raise ValueError('Existing Roll Call mission files have changed. Move them before reinstalling.')
            if version >= 6 and record.get('dialogue_sha256') != _digest(existing/(level+'.rcdia')):
                raise ValueError('Existing Roll Call dialogue files have changed. Move them before reinstalling.')
            if version >= 10 and record.get('deaths_sha256') != _digest(existing/(level+'.rcdeath')):
                raise ValueError('Existing Roll Call death files have changed. Move them before reinstalling.')
    if previous.exists():
        if dest.exists():
            raise ValueError('A previous Roll Call backup exists. Move it to a safe location before reinstalling.')
        previous.rename(dest)
    stage = Path(tempfile.mkdtemp(prefix='.'+edition+'-', dir=folder))
    try:
        info = {}
        for i, level in enumerate(levels):
            if cancel is not None:
                check_cancel(cancel)
            progress('Converting Roll Call ' + edition.title() + ' map ' + level, 5 + i*87//len(levels))
            info[level] = convert(iso, may, level, stage/(level+'.rcmap'), cancel)
        progress('Converting the original Roll Call equipment', 92)
        if cancel is not None:
            check_cancel(cancel)
        gear = write_weapons(iso, may, stage, cancel)
        if set(gear) != weapons or any(_digest(stage/name) != gear[name] for name in weapons):
            raise ValueError('Incomplete Roll Call weapon conversion.')
        progress('Converting the original Roll Call menu', 97)
        write_menu(iso, may, stage/'menu.rcui')
        frontend = {'menu.rcui': write_hud(iso, may, stage/'menu.rcui')}
        music = extract_music(iso, edition, stage/'menu.wav', cancel)
        if music:
            frontend['menu.wav'] = music['sha256']
        if set(frontend) != assets:
            raise ValueError('Incomplete Roll Call menu conversion.')
        from roll_call_music import write_sounds
        sounds = write_sounds(iso, edition, stage/'sounds.rcpcm', cancel)
        if _digest(stage/'sounds.rcpcm') != sounds:
            raise ValueError('Invalid Roll Call weapon sound conversion.')
        (stage/'manifest.json').write_text(json.dumps(dict(version=15, edition=edition, maps=info, sounds_sha256=sounds,
                                                          frontend=frontend, weapons=gear),
                                                      indent=2)+'\n', encoding='utf-8', newline='\n')
        if cancel is not None:
            check_cancel(cancel)
        if dest.exists():
            dest.rename(previous)
        try:
            stage.rename(dest)
        except OSError:
            if previous.exists():
                previous.rename(dest)
            raise
        if previous.exists():
            shutil.rmtree(previous)
        return info
    finally:
        if stage.exists():
            shutil.rmtree(stage)
