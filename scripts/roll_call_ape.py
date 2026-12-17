"""Decode May 2004 PS2 BIGB streams locally; no game content included."""
import struct
import math

LIMIT = 128 * 1024 * 1024


def decompress(data, expected):
    """Original CStreamManager::Decompress at PS2 0x2ea8b8."""
    if not 0 <= expected <= LIMIT:
        raise ValueError('Excessive expanded size')
    result = bytearray()
    cursor = 0
    while cursor < len(data):
        token = data[cursor]; cursor += 1
        if token < 0x40:
            count = token+1
            if cursor+count > len(data):
                raise ValueError('Truncated literal')
            chunk = data[cursor:cursor+count]; cursor += count
        elif token < 0x80:
            count = token-0x3e
            if cursor == len(data):
                raise ValueError('Truncated repeat')
            chunk = bytes([data[cursor]])*count; cursor += 1
        else:
            if cursor == len(data):
                raise ValueError('Truncated back-reference')
            value = (token << 8)|data[cursor]; cursor += 1
            count = (value & 15)+2
            distance = 1-((value-0x10000) >> 4)
            if distance > len(result):
                raise ValueError('Back-reference before output')
            if len(result)+count > expected:
                raise ValueError('Expanded size exceeded')
            for _ in range(count):
                result.append(result[-distance])
            continue
        if len(result)+len(chunk) > expected:
            raise ValueError('Expanded size exceeded')
        result.extend(chunk)
    if len(result) != expected:
        raise ValueError('Expanded size mismatch')
    return bytes(result)


def decode_bank(data):
    if len(data) < 0x198 or data[:4] != b'BIGB' or struct.unpack_from('<II', data, 4) != (0x188, 0x68):
        raise ValueError('Unsupported May BIGB header')
    size1, size2, packed1, packed2 = struct.unpack_from('<IIII', data, 0x88)
    end = 0x198+packed1+packed2
    if end > len(data):
        raise ValueError('Truncated BIGB streams')
    first = decompress(data[0x198:0x198+packed1], size1)
    second = decompress(data[0x198+packed1:end], size2)
    return first, second


def static_packet(data, offset):
    """Decode the May floor's single CNT/RET VIF packet; reject other layouts."""
    # shortcut: one static VU layout only; expand after validating another mesh.
    if offset < 0 or offset+32 > len(data):
        raise ValueError('Invalid DMA offset')
    tag, zero, cycle, unpack = struct.unpack_from('<4I', data, offset)
    end = offset+16+(tag & 0xffff)*16
    if tag >> 16 != 0x1000 or zero or cycle != 0x01000404 or unpack != 0x6c018000 or end+16 > len(data):
        raise ValueError('Unsupported DMA packet')
    if struct.unpack_from('<4I', data, end) != (0x60000000, 0, 0, 0):
        raise ValueError('Unsupported DMA terminator')
    gif, regs = struct.unpack_from('<QQ', data, offset+16)
    count = gif & 0x7fff
    if not 3 <= count <= 255 or ((gif >> 47) & 7) != 4 or (regs & 0xfff) != 0x512:
        raise ValueError('Unsupported primitive')
    pos = offset+32
    if struct.unpack_from('<I', data, pos)[0] != 0x01000103:
        raise ValueError('Unsupported vertex cycle')
    pos += 4
    streams = []
    for command, fmt in ((0x68, '<3f'), (0x69, '<3H'), (0x6a, '<3B')):
        if pos+4 > end or struct.unpack_from('<I', data, pos)[0] != (command << 24 | count << 16 | 0x8001+len(streams)):
            raise ValueError('Unsupported vertex stream')
        pos += 4
        stride = struct.calcsize(fmt)
        if pos+stride*count > end:
            raise ValueError('Truncated vertex stream')
        streams.append([struct.unpack_from(fmt, data, pos+i*stride) for i in range(count)])
        pos = (pos+stride*count+3) & ~3
    if pos+24 != end or struct.unpack_from('<I', data, pos)[0] != (0x6c018000 | (count*3+1)) or struct.unpack_from('<I', data, end-4)[0] != 0x17000000:
        raise ValueError('Unsupported VU trailer')
    vertices, uv_adc, colors = streams
    if not all(math.isfinite(v) for p in vertices for v in p):
        raise ValueError('Nonfinite position')
    triangles = [(i-2+(i & 1), i-1-(i & 1), i) for i in range(2, count) if not uv_adc[i][2] & 0x8000]
    return dict(vertices=vertices, uv=[(u/4096, v/4096) for u,v,_ in uv_adc], colors=colors, triangles=triangles)

