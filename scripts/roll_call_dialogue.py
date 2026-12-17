"""Original Roll Call opening, script, animation and action sounds from a private disc."""
from array import array
from hashlib import sha256
from pathlib import Path
import struct
import sys
import zlib


def cue_id(op, arg):
    """Stable, positive 31-bit event key. Zero skips non-events and the two openings."""
    if op not in (25, 26, 46, 57):
        return 0
    name = (arg if op == 57 else arg[1]).strip().replace('\\', '/').lower()
    if not name or name in ('banks/dialogue/janeescher.amp#beadvised',
                            'banks/setpiece/12-01/introrumble.amp#camerashake'):
        return 0
    return zlib.crc32(name.encode('latin1')) & 0x7fffffff


# RCDIA001 is a 48 kHz stereo PCM16LE clip, or an empty header for levels
# without a corresponding cue. Never substitute the title/movie soundtrack.
RATE = 48000
HEADER = struct.Struct('<8sII')
EMPTY = HEADER.pack(b'RCDIA001', RATE, 0)

# Supported disc offsets and WAVS fact counts, checked against GAME.DIR and
# each .ent.ape's streamed-audio base. The installer pins both full discs.
# May RestartPoint 153 -> EnvScriptPlay 180 -> JaneEscher#BeAdvised, amps 0:
# two simultaneous ampt tracks, references 0 (JE001) and 5 (Opening).
DISPATCH = (0x88b000, 0x3d000, 44100, 436736)
SIREN = (0x942800, 0x5a800, 32250, 322822)
# October 12-01: PLAYER trigger 215 at the initial spawn -> IntroRumble
# #CameraShake, ampt 0 at 7000 ms. SimpleCutscene's Default.amp is empty.
RUMBLE = (0x19151000, 0x2800, 5250, 15177)


def _read(source, spec, stereo=False):
    offset, size, _, _ = spec
    source.seek(offset)
    data = source.read(size)
    if len(data) != size or data[-15] != 1 or (stereo and data[-1039] != 1):
        raise ValueError('Wrong or damaged Roll Call opening cue.')
    return data


def _samples(blocks, spec):
    from ps2_audio import decode_adpcm
    _, _, rate, frames = spec
    pcm = array('h', decode_adpcm(blocks)[:frames*2])
    if sys.byteorder == 'big':
        pcm.byteswap()
    if len(pcm) != frames:
        raise ValueError('Truncated Roll Call opening audio.')
    pcm.append(0)
    out = array('h')
    for pos in range(0, frames*RATE, rate):
        i, frac = divmod(pos, RATE)
        out.append(pcm[i] + ((pcm[i+1]-pcm[i])*frac+RATE//2)//RATE)
    return out


def _opening(source, may):
    if may:
        voice = _samples(_read(source, DISPATCH), DISPATCH)
        stereo = _read(source, SIREN, True)
        sides = []
        for offset in (0, 1024):
            stream = b''.join(stereo[i:i+1024] for i in range(offset, len(stereo), 2048))
            sides.append(_samples(stream, SIREN))
        if len(voice) > len(sides[0]):
            raise ValueError('Invalid Roll Call dispatch duration.')
        # Preserve the stereo vehicle layer. Equal gains with headroom for
        # simultaneous dialogue and sirens are a host-side mix choice.
        voice.extend(array('h', [0])*(len(sides[0])-len(voice)))
        for side in sides:
            for i, value in enumerate(side):
                mixed = (value + voice[i])*4//5
                if not -32768 <= mixed <= 32767:
                    raise ValueError('Damaged Roll Call dispatch mix.')
                side[i] = mixed
    else:
        cue = array('h', [0])*(7*RATE)
        cue.extend(_samples(_read(source, RUMBLE), RUMBLE))
        sides = cue, cue
    frames = len(sides[0])
    output = array('h', [0])*(frames*2)
    output[::2], output[1::2] = sides
    if sys.byteorder == 'big':
        output.byteswap()
    return HEADER.pack(b'RCDIA001', RATE, frames) + output.tobytes()


DIALOGUE_SHA256 = {
    (True, '2-01'): '12003e9f47154b45b307509e7a00d2c6220c93497a447ec8534a4f527c7f0d58',
    (False, '12-01'): 'c914e9e02f5f9de0676531ab93d2274df73f61f451c4ba3a1e6887b53ff222fb',
}


# Absolute resident and streamed audio bases in each pinned GAME.WAD.
# WAVE data is resident. WAVS "strz" is just a prefetch of the full "strm".
_BASES = {
    (True, '2-01'): (0x5ba000, 0x723000),
    (False, '1-01'): (0x9d99800, 0x9f5c000),
    (False, '2-01'): (0xc842800, 0xc9fe800),
    (False, '3-01'): (0x1048d800, 0x10660000),
    (False, '4-01'): (0x13ba9800, 0x13d5b000),
    (False, '12-01'): (0x1717a800, 0x1733a000),
}


def _requested(level):
    events = {'success', 'fail'}
    for row in level['entities'] + level['triggers']:
        # May 0x46a344 plays this once when control changes to the end camera.
        if level.get('revision')==9 and row['kind']=='EndOfLevelCamera':
            events.add('banks/dialogue/newsreader.amp#dramaticsurge')
        for script in row['scripts']:
            for op, arg in script['commands'] or ():
                if op in (25, 26, 46, 57) and cue_id(op, arg):
                    events.add((arg if op == 57 else arg[1]).strip().lower().replace('\\', '/'))
        if row['kind'] != 'SoundRegion' or not row['links']:
            continue
        data = row['payload']
        if len(data) not in (24, 28):
            continue
        v = struct.unpack('<%di' % (len(data)//4), data)
        if v[:2] != (0, 0) or v[2] != len(v)-5 or v[-2:] != (0, 0):
            continue
        link = row['links'][0].lower().replace('\\', '/')
        if link.startswith('music/'):
            events.add(link.split('#')[-1])
        elif link.startswith('banks/npc/'):
            events.add(link)
    return sorted(events)


def _catalog(data):
    import re
    waves, banks = {}, {}
    if len(data) > 8*1024*1024:
        raise ValueError('Invalid Roll Call audio directory.')
    for match in re.finditer(rb'RIFF....(WAVS|WAVE|AMPC)', data, re.S):
        pos = match.start()
        size, = struct.unpack_from('<I', data, pos+4)
        if size > 1024*1024 or pos+size+8 > len(data):
            raise ValueError('Invalid Roll Call RIFF chunk.')
        part = data[pos:pos+size+8]
        if match[1] == b'AMPC':
            if b'ampv' in part:
                key = part[20:110].split(b'\0')[0].decode('latin1').lower().split('.')[0]
                banks[key] = part
        elif part[12:16] == b'guid':
            waves[part[20:36]] = part
    return waves, banks


def _events(bank):
    names, table = bank.index(b'ampz')+8, bank.index(b'ampv')+8
    count, = struct.unpack_from('<I', bank, table)
    if count > 1024:
        raise ValueError('Excessive Roll Call cue count.')
    for j in range(count):
        slot, offset = struct.unpack_from('<HI', bank, table+6+16*j)
        yield bank[names+offset:names+offset+110].split(b'\0')[0].decode('latin1').lower(), slot


def _choices(bank, group):
    """The first ampw is the list tag. Each following chunk is a weighted group."""
    pos = bank.index(b'ampw') + 4
    if not 0 <= group <= 127:
        raise ValueError('Invalid Roll Call variant group.')
    for _ in range(group+1):
        if pos+12 > len(bank) or bank[pos:pos+4] != b'ampw':
            raise ValueError('Missing Roll Call variants.')
        size, count = struct.unpack_from('<II', bank, pos+4)
        if not 1 <= count <= 12 or size != 4+12*count or pos+8+size > len(bank):
            raise ValueError('Invalid Roll Call variant size.')
        start, pos = pos+12, pos+8+size
    choices = []
    previous = 0
    for index in range(count):
        ref, lo, hi = struct.unpack_from('<H6xHH', bank, start+12*index)
        if lo != previous or not lo < hi <= 32767:
            raise ValueError('Invalid Roll Call variant weight.')
        choices.append((ref, hi))
        previous = hi
    if previous != 32767:
        raise ValueError('Incomplete Roll Call variant weights.')
    return choices


def _tracks(bank, event):
    """ampv event -> amps sound's track offset and count -> ampt -> amrf GUID."""
    for name, slot in _events(bank):
        if name != event:
            continue
        if slot == 65535:
            return None
        row = bank.index(b'amps')+12+28*slot
        relative, layers = struct.unpack_from('<I2xH', bank, row)
        if not 1 <= layers <= 12:
            raise ValueError('Invalid Roll Call cue layers.')
        position = bank.index(b'ampt') + relative
        tracks = []
        for _ in range(layers):
            if bank[position:position+4] != b'ampt':
                raise ValueError('Invalid Roll Call track offset.')
            size, = struct.unpack_from('<I', bank, position+4)
            delay, mode, repeat, ref = struct.unpack_from('<I2xHH2xH', bank, position+20)
            if (not 28 <= size <= 4096 or position+8+size > len(bank) or
                    mode not in (0, 32, 4, 0x84, 0xa4, 0x104) or repeat > 1 or delay > 180000):
                raise ValueError('Unsupported Roll Call track mode.')
            # Long null-reference tracks carry score markers, not samples.
            if ref != 65535:
                refs = bank.index(b'amrf')+8
                if mode & 4 and layers != 1:
                    raise ValueError('Unsupported layered Roll Call variant.')
                variants = _choices(bank, ref) if mode & 4 else [(ref, 0)]
                for sample, upper in variants:
                    if sample >= struct.unpack_from('<I', bank, refs)[0]:
                        raise ValueError('Invalid Roll Call track reference.')
                    guid = refs+4+20*sample
                    # Bit 0 retains the loop flag. A nonzero upper bound
                    # chooses one sample instead of playing all variants.
                    tracks.append((bank[guid:guid+16], delay, (upper << 1) | int(not repeat)))
            position += 8+size
        return tracks  # Empty groups explicitly silence this bank.
    return None


def _wave(source, part, bases):
    fmt = part.index(b'fmt ')
    codec, channels, rate = struct.unpack_from('<HHI', part, fmt+8)
    frames, = struct.unpack_from('<I', part, fmt+36)
    index = fmt+40
    if part[index:index+4] == b'strz':
        index += 16
    if part[index:index+4] == b'wsmp':
        # The resident fire bed loops from the first through the last block.
        if (index+60 > len(part) or channels != 1 or
                struct.unpack_from('<10I', part, index+4) !=
                (36, 20, 0, 0, 0, 1, 16, 0, 0, ((frames-1)//28)*16)):
            raise ValueError('Invalid Roll Call sample loop.')
        index += 44
    streamed = part[8:12] == b'WAVS'
    offset, size = struct.unpack_from('<II', part, index+8)
    if (part[index:index+4] != b'strm' or codec != 0x600 or channels not in (1, 2) or not 4000 <= rate <= RATE or
            not 0 < frames <= rate*120 or not 0 < size <= 8*1024*1024 or
            size % (2048 if channels == 2 else 16) or frames > size//(16*channels)*28):
        raise ValueError('Invalid Roll Call cue format.')
    source.seek(bases[streamed]+offset)
    clip = source.read(size)
    if len(clip) != size:
        raise ValueError('Truncated Roll Call cue.')
    # Store planar, bounded ADPCM. One continuous history per channel, with
    # the fact count retaining the original duration even for a padded sector.
    length = ((frames+27)//28)*16
    output = bytearray(struct.pack('<III', rate, frames, channels))
    for side in range(channels):
        blocks = clip if channels == 1 else b''.join(
            clip[i:i+1024] for i in range(side*1024, size, 2048))
        if max(blocks[::16]) > 0x4f or max(blocks[1::16]) > 7:
            raise ValueError('Invalid Roll Call cue data.')
        output.extend(blocks[:length])
    return output


# Keep in SoundCue order. A blank event is the explicit stop for the fire loop.
_ACTIONS = (
    ('player', 'pistolload'), ('player', 'shotgunload'), ('player', 'assaultrifleload'),
    ('player', 'machinepistolload'), ('player', 'shieldactivate'), ('player', 'shielddeactivate'),
    ('npcweapons', 'pistolfire'), ('npcweapons', 'shotgunfire'), ('fire', 'fireout'),
    ('molotov', 'explode'), ('genericexplosions', 'grenade'), ('footsteps', 'concrete'),
    ('impacts', 'flesh'), ('impacts', 'concrete'), ('banger', 'die'), ('player', 'getshot'),
    ('fire', 'smallfire'), ('fire', ''), ('brute', 'die'),
    ('npcweapons', 'gunfloorrattle'), ('npcweapons', 'batdrop'),
    ('player', 'pistolcock'),
)


# May SLPS_000.00 0x5222B0 resolves behaviour animation numbers to
# LevelSpecific names. GCA_Character_Template.skt stores their Sound/File
# triggers in KFNM records, independent of the character's default event.
# Each row names the behaviour (or chief), speaker, bank and timed triggers.
# Trigger phases divided by clip rates give 1833 ms and 500 ms respectively.
_MAY_SPEECH = (
    (289, 281, 'bobchambers', (('heyyou', 0), ('whatthe', 1833))),
    (281, 281, 'bobchambers', (('abouttime', 0),)),
    (283, 281, 'bobchambers', (('okson', 500),)),
    (42, 41, 'jakescipio', (('therespeople', 0),)),
    (47, 41, 'jakescipio', (('dealwith', 0),)),
    (172, 169, 'bangerdia', (('keepback', 0),)),
    (229, 227, 'harryfriedman', (('thanksman', 0),)),
    (312, 309, 'frankhollinger', (('igotshot', 0),)),
)


def _cues(level, banks):
    score = next((v for k, v in banks.items() if 'music' in k or k == 'rollcalldemo'), None)
    explicit, lanes = set(), {}
    for name in _requested(level):
        if '#' in name:
            prefix, event = name.split('#', 1)
            label = prefix.split('/')[-1].split('.')[0]
            bank = banks.get(label)
            key = cue_id(25, (0, name))
            lane = lanes[label] = zlib.crc32(prefix.encode('latin1'))
            explicit.add((label, event.removesuffix('.wav')))
        else:
            bank, event = score, name
            key, lane = cue_id(57, name), 0
        if not key or not bank:
            continue
        layers = _tracks(bank, event.removesuffix('.wav'))
        if layers is None:
            continue  # Two authored music names are absent from the shipped banks.
        yield key, lane, layers

    if level.get('revision') == 9:
        for index, speaker, label, triggers in _MAY_SPEECH:
            if max(index, speaker) >= len(level['entities']):
                continue
            actor = level['entities'][speaker]
            prefix = 'banks/dialogue/' + label + '.amp'
            if actor['kind'] != 'Character' or not any(
                    path.lower().replace('\\', '/').split('#')[0] == prefix for path in actor['links']):
                continue
            layers = []
            for event, offset in triggers:
                tracks = _tracks(banks[label], event)
                if not tracks:
                    raise ValueError('Missing Roll Call animation speech.')
                layers.extend((guid, delay + offset, flags) for guid, delay, flags in tracks)
            yield 0x40000000 + index, zlib.crc32(prefix.encode('latin1')), layers

    # The October mission links name LCA_<event>.KFA animations. Select
    # only an exact unambiguous AMPC match in this level. Explicit calls
    # already own their timing (WoundedCop#SomeoneHelp in 12-01).
    owners = {}
    for label, bank in banks.items():
        for event, slot in _events(bank):
            if slot != 65535:
                owners[event] = label if event not in owners else None
    for index, entity in enumerate(level['entities']):
        if entity['kind'] not in ('PlayAnimBehaviour', 'PlayLoopedAnimBehaviour',
                                   'InteractiveScriptedBehaviour', 'MedicHealPlayer') or not entity['links']:
            continue
        path = entity['links'][0].replace('\\', '/').lower()
        filename = path.split('/')[-1]
        if not path.startswith('assets_characteranimation/levelspecific/') or not (
                filename.startswith('lca_') and filename.endswith('.kfa')):
            continue
        event = filename[4:-4]
        label = owners.get(event)
        if label and (label, event) not in explicit:
            layers = _tracks(banks[label], event)
            if layers:
                lane = lanes.get(label, zlib.crc32(label.encode('latin1')))
                yield 0x40000000 + index, lane, layers

    for i, (label, event) in enumerate(_ACTIONS, 1):
        if event == 'pistolcock' and level.get('revision') != 9:
            continue
        if label not in banks:
            continue
        if level.get('revision') == 9 and event == 'shotgunfire':
            event = 'shotgunblastenemy'
        key = 0x50000000 + i
        layers = _tracks(banks[label], event) if event else []
        if layers is not None:
            yield key, key if event else key-1, layers
    for index, entity in enumerate(level['entities']):
        if entity['kind'] != 'Explosion' or not entity['links']:
            continue
        path, _, event = entity['links'][0].lower().replace('\\', '/').partition('#')
        bank = banks.get(path.split('/')[-1].split('.')[0])
        if bank and event:
            layers = _tracks(bank, event)
            if layers:
                key = 0x60000000 + index
                yield key, key, layers


def _mission(source, data, raw, bases, cue_durations=None):
    from roll_call_entities import parse_level
    waves, banks = _catalog(data)
    samples, directory = bytearray(), bytearray()
    indices, ids, durations = {}, set(), {}
    for key, lane, layers in _cues(parse_level(raw), banks):
        if key in ids or len(ids) >= 128:
            raise ValueError('Duplicate or excessive Roll Call sound events.')
        ids.add(key)
        directory.extend(struct.pack('<III', key, lane, len(layers)))
        for guid, delay, flags in layers:
            if guid not in indices:
                if guid not in waves or len(indices) >= 128:
                    raise ValueError('Missing Roll Call cue sample.')
                indices[guid] = len(indices)
                clip = _wave(source, waves[guid], bases)
                rate, frames = struct.unpack_from('<II', clip)
                durations[guid] = frames / rate
                samples.extend(clip)
                if len(samples) > 30*1024*1024:
                    raise ValueError('Excessive Roll Call cue data.')
            directory.extend(struct.pack('<III', indices[guid], delay, flags))
        if cue_durations is not None:
            # Blocking script sounds use finite layers. Empty stop events,
            # loops and random action variants have no fixed completion time.
            if layers and all(not flags for _, _, flags in layers):
                cue_durations[key] = max(delay / 1000 + durations[guid] for guid, delay, _ in layers)
    return struct.pack('<8sII', b'RCCUES02', len(indices), len(ids)) + samples + directory


BANK_SHA256 = {
    (True, '2-01'): '3ca495143dc88072bbbb5479dd036e90f85557e9ab779a01da0904bd6aaa9d96',
    (False, '1-01'): 'c5ca318054ed9246581da13c00fddc40fcbd269573993ec8c2b75c167f81b7f8',
    (False, '2-01'): 'cadcde99f7d9f26bb828054562bd8d93e825430b408e306a3719d1c368a8cf72',
    (False, '3-01'): '2b297bae71ab8e89951e1d5151cbbfb5e4a78f5a1c17b78f1a9bbe454d4e26be',
    (False, '4-01'): '3395402aec9c8447fe9d893577e921645d541c2451fe3de0ff8b1003a5212e4a',
    (False, '12-01'): 'babffc611865d220e1f8fd39180c5802cda6846df6d77f20354c45bd7f83192f',
}


def dialogue_data(iso, may, level, actor_bank=None, raw=None, cue_durations=None):
    """Append mission cues to the opening track, preserving empty arena files."""
    key = may, level
    if key not in _BASES:
        return EMPTY
    from shader_seed import unlinked
    path = Path(iso).absolute()
    unlinked(path, root=path)
    if not path.is_file():
        raise ValueError('Select the Roll Call prototype ISO.')
    with path.open('rb') as source:
        opening = _opening(source, may) if key in DIALOGUE_SHA256 else EMPTY
        if key in DIALOGUE_SHA256 and sha256(opening).hexdigest() != DIALOGUE_SHA256[key]:
            raise ValueError('Roll Call opening cue verification failed.')
        if actor_bank is None or raw is None:
            from roll_call_october import read_level
            actor_bank, _, resources = read_level(iso, level, 'ent', may=may)
            raw = resources[level+'.ent']
        data = opening + _mission(source, actor_bank, raw, _BASES[key], cue_durations)
    if sha256(data).hexdigest() != BANK_SHA256[key]:
        raise ValueError('Roll Call mission sound verification failed.')
    return data
