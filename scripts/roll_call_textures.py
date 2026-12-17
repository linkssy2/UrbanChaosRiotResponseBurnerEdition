"""Recover static PS2 draw materials from locally expanded Roll Call geometry."""
import math
import re
import struct


_ALPHA = bytes(min(255, i * 2) for i in range(256))
_LOW = bytes(i & 15 for i in range(256))
_HIGH = bytes(i >> 4 for i in range(256))
# CSM1 lays out each two 16-entry CLUTs as four groups of eight.
_CLUT = bytes((i & ~24) | ((i & 8) << 1) | ((i & 16) >> 1) for i in range(256))


def _word(bank, offset):
    if offset < 0 or offset + 4 > len(bank):
        raise ValueError('Texture record outside geometry bank')
    return struct.unpack_from('<I', bank, offset)[0]


def _materials(bank):
    # The draw record has a material pointer, DMA pointer and a final FLT_MAX.
    # Records are grouped separately from their packets on larger meshes.
    for match in re.finditer(b'\xff\xff\x7f\x7f', bank):
        ptr = match.start() - 16
        if ptr < 4 or ptr % 4:
            continue
        dma = _word(bank, ptr)
        if dma % 16 or bank[dma+8:dma+16] != b'\x04\x04\x00\x01\x00\x80\x01\x6c':
            continue
        tag = _word(bank, dma)
        if tag >> 16 != 0x1000:
            continue
        end = dma + 16 + 16 * (tag & 0xffff)
        material = _word(bank, ptr-4)
        if bank[end:end+16] != struct.pack('<4I', 0x60000000, 0, 0, 0):
            raise ValueError('Invalid geometry DMA terminator')
        if not material or material % 16 or material + 48 > len(bank):
            raise ValueError('Invalid draw material')
        yield dma, material


def material_colors(bank):
    """Map DMA CNT byte offsets to four-byte RGBA8 material colors."""
    return {dma: bank[m:m+3] + bytes([_ALPHA[bank[m+3]]]) for dma, m in _materials(bank)}


def light_overlays(bank):
    """DrawLater modes 0/1 use GS ALPHA 0x48/0x42 on both discs.

    Reserve vertex tag 0 for sky and 255 for regular surfaces. Lights
    retain the source alpha (128 = unity). All shadows use unity alpha.
    """
    result = {}
    for dma, m in _materials(bank):
        mode = _word(bank, m+28)
        if mode in (0, 1) and _word(bank, m+16):
            alpha = bank[m+3]
            if not 1 <= alpha <= 128 or (mode == 1 and alpha != 128):
                raise ValueError('Unsupported light overlay opacity')
            result[dma] = 129 if mode else alpha
    return result


def projected_lights(bank, may):
    """Resolve static CTXT=1 projections. The .lit fittings are driven by events."""
    draws = dict(_materials(bank))
    projected = {d: m for d, m in draws.items() if bank[d+23] & 1}
    if not projected:
        return {}
    # The scene lighting header follows the last DMA RET and May's pointer block.
    end = max(d + 32 + (_word(bank, d) & 65535)*16 for d in draws)
    header = end + (32 if may else 0)
    if header + 48 > len(bank):
        raise ValueError('Missing Roll Call lighting header')
    direct, sun, count, points = struct.unpack_from('<4I', bank, header+32)
    if direct > 1 or not 0 < count <= 256:
        raise ValueError('Invalid Roll Call light count')
    lights = []
    for i in range(direct + count):
        at = sun if i < direct else points + 96*(i-direct)
        if at < header+48 or at % 16 or at + (80 if i < direct else 96) > len(bank):
            raise ValueError('Invalid Roll Call light extent')
        r, g, b, gain, index, name = struct.unpack_from('<3f4xfI32s', bank, at+16)
        if (index != i or not 0 < gain <= 2 or not all(0 <= c <= 1 for c in (r,g,b))
                or b'\0' not in name):
            raise ValueError('Invalid Roll Call light')
        lights.append((r, g, b, gain, name.split(b'\0', 1)[0].lower().endswith(b'.lit')))
    result = {}
    for dma, material in projected.items():
        index = _word(bank, material+8)
        if index >= len(lights) or _word(bank, material+16):
            raise ValueError('Invalid Roll Call projection material')
        r, g, b, gain, dynamic = lights[index]
        if any(abs(c*255-byte) > 1.01 for c,byte in zip((r,g,b),bank[material:material+3])):
            raise ValueError('Mismatched Roll Call light colour')
        if not dynamic:
            result[dma] = (r*gain, g*gain, b*gain)
    return result


def attenuation_texture(may):
    # CreateAttenuationTexture, May 0x2e4858 and October 0x33ebf8.
    pixels = bytearray()
    for y in range(64):
        for x in range(64):
            value = max(0, int(255*(1-math.hypot(x-32, y-32)/32)))
            if not may and (x == 63 or y == 63):
                value = 0
            pixels.extend((value, value, value, 255))
    return 64, 64, bytes(pixels)


def _image(bank, packet, size):
    qwords = size // 16
    if (size % 16 or packet % 16 or packet + 32 + size > len(bank) or
            struct.unpack_from('<3I', bank, packet + 12) !=
            (0x50000001 + qwords, 0x8000 + qwords, 0x08000000)):
        raise ValueError('Invalid texture image transfer')
    return bank[packet+32:packet+32+size]


def _source(bank, tex):
    """Resolve a single-layer material or the initial frame of an IFL sequence."""
    for _ in range(3):
        if not tex or tex % 16 or tex + 32 > len(bank):
            raise ValueError('Invalid texture reference')
        if _word(bank, tex+8) == tex+32 and _word(bank, tex+4) == 1:
            tex = _word(bank, tex+32)
        elif _word(bank, tex+8) == tex+16:
            sequence = _word(bank, tex+4)
            if not _word(bank, sequence):
                raise ValueError('Empty texture animation')
            tex = _word(bank, _word(bank, sequence+12))
        else:
            return tex
    raise ValueError('Unsupported nested texture references')


def _decode(bank, tex):
    layout = _word(bank, tex+24)
    if layout == 0x60:
        level = tex + 40
    elif layout in (0x130, 0x164, 0x168) and _word(bank, tex+60) == tex+64:
        level = tex + 64  # First level only. The remaining levels are authored mips.
    else:
        raise ValueError('Unsupported texture layout')
    width, height = _word(bank, level+8), _word(bank, level+12)
    if any(n < 8 or n > 512 or n & (n-1) for n in (width, height)):
        raise ValueError('Invalid texture dimensions')
    psm = bank[tex+14]
    if psm not in (0, 19, 20) or bank[level+3] != psm or bank[level+7] != psm:
        raise ValueError('Unsupported texture storage mode')
    count = width * height
    size = {0: count * 4, 19: count, 20: count // 2}[psm]
    pixels = _image(bank, _word(bank, level+16), size)
    if psm == 0:
        rgba = bytearray(pixels)
    else:
        palette = _word(bank, tex+20)  # Offset zero is a valid CLUT.
        if _word(bank, palette+40) != palette+48:
            raise ValueError('Invalid texture palette')
        colors = _image(bank, palette+48, 1024)
        if psm == 20:
            slot = bank[tex+13]
            if slot > 15:
                raise ValueError('Invalid texture palette slot')
            indices = bytearray(count)
            indices[::2] = pixels.translate(_LOW)
            indices[1::2] = pixels.translate(_HIGH)
            pixels = indices.translate(bytes((slot * 16 + i) & 255 for i in range(256)))
        pixels = pixels.translate(_CLUT)
        rgba = bytearray(count * 4)
        for channel in range(4):
            rgba[channel::4] = pixels.translate(colors[channel::4])
    rgba[3::4] = rgba[3::4].translate(_ALPHA)
    return width, height, bytes(rgba)


def decode_textures(bank):
    """Return DMA CNT offset -> image index and unique (width, height, RGBA8) images.

    Untextured draws have no image entry. Use signed VIF UVs / 4096 and wrap.
    """
    mapping, images, indices = {}, [], {}
    total = 0
    for dma, material in _materials(bank):
        tex = _word(bank, material+16)
        if not tex:
            continue
        tex = _source(bank, tex)
        if tex not in indices:
            image = _decode(bank, tex)
            total += len(image[2])
            if total > 64 * 1024 * 1024:
                raise ValueError('Excessive texture output')
            indices[tex] = len(images)
            images.append(image)
        mapping[dma] = indices[tex]
    return mapping, images
