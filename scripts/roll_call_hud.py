"""Decode each edition's HUD from its verified 2-01 entity render bank."""
import hashlib
import math
from pathlib import Path
import struct

from roll_call_frontend import _string
from roll_call_october import read_level
from roll_call_textures import _decode, _source, _word
from roll_call_weapons import _model
from shader_seed import unlinked


# Reuse the blank areas of the 1024-square menu texture. Keep all RCHUD001
# coordinates stable for older imports. See xbe_roll_call_ui.inc.
_COMMON = {
    'Health_Bkg': (0, 768, 256, 16),
    'Health_01': (256, 768, 32, 16),
    'Health_02': (288, 768, 32, 16),
    'Ammo_Bg': (320, 768, 64, 32),
    'Ammo_Numbers': (384, 768, 128, 16),
    'Bullet_Pistol': (384, 784, 32, 16),
    'Bullet_Shotgun': (416, 784, 32, 16),
    'Bullet_Shield': (512, 768, 32, 32),
    'Bullet_ZZZ': (544, 768, 32, 32),
    'Grenade_Frag': (576, 768, 32, 32),
    'Bracket_Quadrant': (608, 768, 32, 32),
    'CrossHair_Dot': (640, 768, 64, 64),
    'CrossHair_AssaultRifle': (704, 768, 64, 64),
    'Timer_Bg': (0, 800, 128, 32),
    'Timer_Numbers_Big': (128, 800, 256, 32),
    'Timer_Numbers_Small': (384, 800, 128, 16),
    'TimerBar': (512, 800, 128, 16),
    'TimerBar_Inside': (512, 816, 128, 8),
    'Damage_Left': (0, 832, 128, 128),
    'Damage_Centre': (128, 832, 128, 128),
    'Icon_Operate': (256, 832, 64, 64),
    'Icon_Door': (320, 832, 64, 64),
    'Icon_DontAim': (768, 768, 64, 64),
    'Icon_CantOperate': (832, 768, 64, 64),
    'Icon_Follow': (896, 768, 64, 64),
    'Icon_Break': (960, 768, 64, 64),
    'Icon_Face_Fireman': (768, 640, 128, 128),
    'Icon_Face_Fireman_Glow': (896, 640, 128, 128),
    **{'Frame_'+part: (256+8*i, 896, 8, 8) for i, part in enumerate((
        'TopLeft', 'Top', 'TopRight', 'Left', 'Fill', 'Right', 'BottomLeft', 'Bottom', 'BottomRight'))},
}
_MAY = {
    'Icon_Face_Civilian1': (512, 640, 128, 128),
    'Icon_Face_Civilian1_Glow': (640, 640, 128, 128),
    'Icon_Thermal_Binoculars': (768, 832, 128, 128),
    'Icon_Thermal_Binoculars_Glow': (896, 832, 128, 128),
    'Mission_Complete_Badge': (512, 832, 128, 128),
    'Mission_Complete_Badge_Background': (640, 832, 128, 128),
    'Mission_Complete_Gradient': (512, 576, 512, 64),
    'Mission_Complete_Text': (0, 960, 512, 64),
}
_OCTOBER = {
    'Icon_Hostage': (384, 832, 64, 64),
    'Icon_PickObject': (448, 832, 64, 64),
    'Icon_Face_Operator': (512, 640, 128, 128),
    'Icon_Face_Operator_Glow': (640, 640, 128, 128),
    'Icon_Face_Cop': (768, 512, 128, 128),
    'Statistics': (512, 832, 512, 128),
    'Assignment_Complete': (0, 960, 512, 64),
}


def _textures(bank):
    marker = b'textures' + bytes(8)
    pos = bank.find(marker)
    if pos < 16 or pos % 16 or bank.find(marker, pos+1) >= 0:
        raise ValueError('Invalid Roll Call HUD texture dictionary')
    key, count, table = struct.unpack_from('<3I', bank, pos-16)
    if key != pos or not 0 < count <= 1024 or table != pos+16 or table+8*count > len(bank):
        raise ValueError('Invalid Roll Call HUD texture table')
    result = {}
    for i in range(count):
        name, tex = struct.unpack_from('<II', bank, table+8*i)
        label = _string(bank, name, 256).replace('\\\\', '\\').lower()
        if label.startswith('hud\\hud_') and label.endswith('.shader'):
            if label in result:
                raise ValueError('Duplicate Roll Call HUD shader')
            result[label] = tex
    return result


def _mask_strip(out, chunk, alpha):
    from roll_call_dlc import packets

    # October's camera-attached visor is planar at depth 20. Project the
    # upper-right quarter of the original 53-degree, 4:3 view at pixel centers.
    [(head, count, xyz, uv, plain, _, _)] = packets(chunk)
    if head or plain:
        raise ValueError('Invalid Roll Call visor strip')
    scale = 128 / (20 * math.tan(math.radians(53/2)))
    vertices = []
    for i in range(count):
        x, depth, z = struct.unpack_from('<3f', chunk, xyz+12*i)
        u, v, flags = struct.unpack_from('<hhH', chunk, uv+6*i)
        if not (abs(x) < 17 and abs(z) < 12 and abs(depth-20) < .001
                and 0 <= u <= 4096 and 0 <= v <= 4096):
            raise ValueError('Invalid Roll Call visor vertex')
        vertices.append((x*scale*.75-.5, 127.5-z*scale, u/4096))
        if i < 2 or flags & 0x8000:
            continue
        (ax, ay, au), (bx, by, bu), (cx, cy, cu) = vertices[-3:]
        det = (bx-ax)*(cy-ay) - (by-ay)*(cx-ax)
        if abs(det) < 1e-8:
            continue
        for py in range(max(0, math.ceil(min(ay, by, cy))), min(128, math.floor(max(ay, by, cy))+1)):
            for px in range(max(0, math.ceil(min(ax, bx, cx))), min(128, math.floor(max(ax, bx, cx))+1)):
                s = ((px-ax)*(cy-ay) - (py-ay)*(cx-ax))/det
                t = ((bx-ax)*(py-ay) - (by-ay)*(px-ax))/det
                if min(s, t, 1-s-t) < -1e-7:
                    continue
                sample = round((au+s*(bu-au)+t*(cu-au))*(len(alpha)-1))
                offset = (py*128+px)*4+3
                out[offset] = max(out[offset], alpha[sample])


def _thermal_mask(bank):
    key = rb'Assets_PlayerWeaponsAndEquipment\\EQP_ThermalVisionMask\\EQP_ThermalVisionMask_Skin.amf'
    model = _model(bank, key)
    first, last = struct.unpack_from('<I8xI', bank, model+80)
    if last != first+48 or last > len(bank):
        raise ValueError('Invalid Roll Call visor draws')
    out = bytearray(128*128*4)
    expected = {2: (128, 8, 1440), 3: (8, 8, 1568)}
    for mat, dma, _, _, mode, bone, tag in struct.iter_unpack('<IIIIHHI', bank[first:last]):
        if mat % 16 or dma % 16 or (mode, bone, tag) != (16, 1, 0x7f7fffff):
            raise ValueError('Invalid Roll Call visor material')
        blend = _word(bank, mat+28)
        size = 32+16*(_word(bank, dma) & 65535)
        w, h, rgba = _decode(bank, _source(bank, _word(bank, mat+16)))
        if expected.pop(blend, None) != (w, h, size) or dma+size > len(bank):
            raise ValueError('Invalid Roll Call visor texture or packet')
        # Both black materials use a single horizontal alpha profile.
        _mask_strip(out, bank[dma:dma+size], rgba[4*w*(h//2)+3:4*w*(h//2+1):4])
    return out


def _blit(atlas, x, y, w, h, rgba):
    for row in range(h):
        dst = ((y+row)*1024+x)*4
        if any(atlas[dst:dst+4*w]):
            raise ValueError('Occupied Roll Call HUD rectangle')
        atlas[dst:dst+4*w] = rgba[row*w*4:(row+1)*w*4]


def _pack(bank, may, atlas):
    if len(atlas) != 1024*1024*4 or any(atlas[768*1024*4:]):
        raise ValueError('Wrong or occupied Roll Call menu atlas')
    textures = _textures(bank)
    layout = _COMMON | (_MAY if may else _OCTOBER)
    for label, (x, y, w, h) in layout.items():
        key = 'hud\\hud_' + label.lower() + '.shader'
        if key not in textures:
            raise ValueError('Missing Roll Call HUD texture ' + label)
        width, height, rgba = _decode(bank, _source(bank, textures[key]))
        if (width, height) != (w, h) or len(rgba) != 4*w*h:
            raise ValueError('Invalid Roll Call HUD texture size ' + label)
        _blit(atlas, x, y, w, h, rgba)
    if not may:
        _blit(atlas, 896, 512, 128, 128, _thermal_mask(bank))
    atlas[-16:] = b'RCHUD002RCHUD001'


def write_hud(iso, may, target):
    """Finish a newly staged menu atlas, keeping the original menu pixels intact."""
    target = Path(target)
    unlinked(target, root=target.parent)
    if not target.is_file() or target.stat().st_nlink != 1 or target.stat().st_size != 1024*1024*4:
        raise ValueError('Invalid Roll Call menu atlas')
    bank = read_level(iso, '2-01', 'ent', may=may)[0]
    atlas = bytearray(target.read_bytes())
    _pack(bank, may, atlas)
    with target.open('r+b') as stream:
        stream.seek(512*1024*4)
        stream.write(atlas[512*1024*4:])
    return hashlib.sha256(atlas).hexdigest()
