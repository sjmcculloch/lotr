"""Minimal PNG reader/writer, Python standard library only.

read_png(path) -> (w, h, rows): rows is a list of h bytearrays of w*4 RGBA
bytes. Reads 8-bit RGBA and 8-bit RGB (alpha 255), non-interlaced.

write_png(path, w, h, rows): writes 8-bit RGBA, no filtering, zlib level 9.
The output is deterministic, so rebuilding a pack gives byte-identical
files.
"""
import struct
import zlib

_SIG = b'\x89PNG\r\n\x1a\n'


def read_png(path):
    with open(path, 'rb') as f:
        d = f.read()
    if d[:8] != _SIG:
        raise ValueError('%s: not a PNG file' % path)
    pos, idat = 8, b''
    w = h = ctype = None
    while pos < len(d):
        n, t = struct.unpack('>I4s', d[pos:pos + 8])
        body = d[pos + 8:pos + 8 + n]
        if t == b'IHDR':
            w, h, depth, ctype, _comp, _filt, interlace = \
                struct.unpack('>IIBBBBB', body[:13])
            if depth != 8 or ctype not in (2, 6) or interlace:
                raise ValueError('%s: only 8-bit RGB/RGBA non-interlaced '
                                 'PNGs are supported' % path)
        elif t == b'IDAT':
            idat += body
        elif t == b'IEND':
            break
        pos += 12 + n
    if w is None:
        raise ValueError('%s: no IHDR' % path)
    raw = zlib.decompress(idat)
    bpp = 4 if ctype == 6 else 3
    stride = w * bpp
    out, prev = [], bytearray(stride)
    for y in range(h):
        f = raw[y * (stride + 1)]
        line = bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for i in range(stride):
            a = line[i - bpp] if i >= bpp else 0
            b = prev[i]
            c = prev[i - bpp] if i >= bpp else 0
            if f == 1:
                line[i] = (line[i] + a) & 255
            elif f == 2:
                line[i] = (line[i] + b) & 255
            elif f == 3:
                line[i] = (line[i] + ((a + b) >> 1)) & 255
            elif f == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                pr = a if pa <= pb and pa <= pc else (b if pb <= pc else c)
                line[i] = (line[i] + pr) & 255
        prev = line
        if bpp == 3:
            rgba = bytearray(w * 4)
            for x in range(w):
                rgba[x * 4:x * 4 + 3] = line[x * 3:x * 3 + 3]
                rgba[x * 4 + 3] = 255
            out.append(rgba)
        else:
            out.append(line)
    return w, h, out


def write_png(path, w, h, rows):
    def chunk(t, body):
        return (struct.pack('>I', len(body)) + t + body +
                struct.pack('>I', zlib.crc32(t + body) & 0xffffffff))
    raw = b''.join(b'\0' + bytes(r) for r in rows)
    with open(path, 'wb') as f:
        f.write(_SIG +
                chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, 0)) +
                chunk(b'IDAT', zlib.compress(raw, 9)) + chunk(b'IEND', b''))
