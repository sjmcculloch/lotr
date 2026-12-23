"""The built halls under the ground for paint_indoor.py: walls as cut stone,
exactly where the original has them, clean floors up to their feet, pillars.

A wall is 8 game pixels of top (black outline, 7 px of the light colours) and
16 of face, running east-west (face to the south) or north-south (face to the
east); it leans up and to the left at 45 degrees. masks() finds both by
colour, seen along the wall so its speckle does not matter; masonry() draws
them. All lengths are game pixels, arrays (N, N) as in paint_indoor.py."""
import numpy as np

WALL = {'314': {'top': {(92, 124, 88), (140, 156, 140)},
                'all': {(92, 124, 88), (140, 156, 140), (52, 96, 52),
                        (28, 68, 24), (8, 36, 4), (0, 8, 0)},
                'rgb': ((132, 158, 126), (70, 104, 66))},
        '10': {'top': {(132, 128, 148), (164, 156, 176)},
               'all': {(132, 128, 148), (164, 156, 176), (108, 100, 124),
                       (80, 76, 100), (56, 52, 72), (36, 32, 48)},
               'rgb': ((158, 154, 172), (104, 100, 124))}}
PILLAR = 646
# wall tiles with a torch: where its flame is
_BOTH = {8: (18.3, 9.2), 9: (9.3, 9.7), 41: (26.3, 9.2)}
TORCHES = {'10': {**_BOTH, 495: (9.3, 18.2)},
           '314': {**_BOTH, 75: (9.3, 9.7)}}
BARRELS = (423, 424)


def code(col, colours):
    return np.isin(col, [(r << 16) | (g << 8) | b for r, g, b in colours])


def box(a, rx, ry):
    """sums over (2 rx + 1) x (2 ry + 1), nothing outside"""
    a = np.pad(a.astype(np.float64), ((ry + 1, ry), (rx + 1, rx)))
    c = a.cumsum(0).cumsum(1)
    w, h = 2 * rx + 1, 2 * ry + 1
    return c[h:, w:] - c[:-h, w:] - c[h:, :-w] + c[:-h, :-w]


def masks(col, tset):
    """wall: anything of a wall; top: its top"""
    c = WALL[tset]
    w = code(col, c['all'])
    # its black lines and shadows: black with wall on two sides
    for _ in range(2):
        p = np.pad(w, 1)
        n, s, e, o = p[:-2, 1:-1], p[2:, 1:-1], p[1:-1, 2:], p[1:-1, :-2]
        w |= (col == 0) & ((n & s) | (e & o) | (n & o) | (s & e) | (n & e) |
                           (s & o))
    # the outline on top and left
    p = np.pad(w, 1)
    w |= (col == 0) & (p[2:, 1:-1] | p[1:-1, 2:])
    w &= box(w, 2, 2) >= 7
    light = code(col, c['top']) & w
    share = np.maximum(box(light, 8, 0) / np.maximum(box(w, 8, 0), 5),
                       box(light, 0, 8) / np.maximum(box(w, 0, 8), 5))
    top = w & (share > 0.58)
    p = np.pad(top, 1)
    top |= w & (col == 0) & (p[2:, 1:-1] | p[1:-1, 2:])
    top &= box(top, 1, 1) >= 3
    # its darker specks: close the gaps
    big = box(top, 3, 3) > 0
    top |= w & (box(~big, 3, 3) == 0)
    return w, top


WOOD = {'314': {(64, 32, 12), (28, 16, 8), (44, 12, 4), (88, 56, 28),
                (8, 4, 0)},
        '10': {(92, 64, 20), (40, 28, 12), (64, 44, 4), (116, 80, 36),
               (24, 16, 8)}}
BRIDGE = {370: 0, 650: 0, 660: 0, 661: 0, 371: 1, 651: 1}   # 1: runs north


def boards(ax, ay, north, hf, vnoise):
    """a bridge's planks, laid across the way it runs"""
    a, b = (ay, ax) if north else (ax, ay)
    n, f = a // 22, a % 22
    ph = hf(n, 81) * 40
    s = 0.78 + 0.34 * hf(n, 82)
    s = s * (0.9 + 0.1 * np.sin(f * 0.75 + ph + 2.2 * vnoise(b, n * 50, 60,
                                                             83)) +
             0.14 * vnoise(b, a * 6, 40, 84))
    s = np.where(f < 2, 0.25, np.where(f < 4, s * 1.2,
                                       np.where(f > 19, s * 0.7, s)))
    return s[..., None] * np.array([118, 78, 44.])


def close(a, r):
    big = box(a, r, r) > 0
    return a | (box(~big, r, r) == 0)


def run(stop, axis):
    """how many cells back along axis the last stop is (1 = next to it)"""
    n = stop.shape[axis]
    i = np.arange(n).reshape((-1, 1) if axis == 0 else (1, -1))
    last = np.maximum.accumulate(np.where(stop, i, -10 ** 6), axis)
    return i - last


def scale2x(a):
    """a label map twice as large, its slanted edges cut clean"""
    p = np.pad(a, 1, mode='edge')
    b, d, f, h = p[:-2, 1:-1], p[1:-1, :-2], p[1:-1, 2:], p[2:, 1:-1]
    o = np.empty((a.shape[0] * 2, a.shape[1] * 2), a.dtype)
    e = (b != h) & (d != f)
    o[::2, ::2] = np.where(e & (d == b), d, a)
    o[::2, 1::2] = np.where(e & (b == f), f, a)
    o[1::2, ::2] = np.where(e & (d == h), d, a)
    o[1::2, 1::2] = np.where(e & (h == f), f, a)
    return o


def fill(seed, near, stop, steps=22):
    """seed (0 none) spread over near, never through stop"""
    s = seed.copy()
    for _ in range(steps):
        p = np.pad(s, 1)
        for q in (p[:-2, 1:-1], p[2:, 1:-1], p[1:-1, :-2], p[1:-1, 2:]):
            s = np.where((s == 0) & near & ~stop, q, s)
    return s


def slant(top, steps):
    """for what lies down and right of a top's edge: how far (hd pixels,
    along the slant) and whether from its south edge"""
    k = np.where(top, 0, 10 ** 6)
    p = np.pad(top, 1)
    south = p[:-2, 1:-1] & ~top         # the top is right above
    for _ in range(steps):
        q = np.pad(k, 1, constant_values=10 ** 6)[:-2, :-2] + 1
        t = np.pad(south, 1)[:-2, :-2]
        better = q < k
        fresh = better & (q == 1)
        south = np.where(fresh, south, np.where(better, t, south))
        k = np.where(better, q, k)
    return k, south


def masonry(lab, ax, ay, F, tset, hf, vnoise):
    """lab: 1 top, 2 face, at hd size; ax, ay: hd pixels on the map.
    Returns rgb (float) and how much the floor is shaded by the walls"""
    top, face = lab == 1, lab == 2
    rgb_top, rgb_face = (np.array(c, float) for c in WALL[tset]['rgb'])
    grain = 0.93 + 0.09 * vnoise(ax, ay, 14, 71) + \
        0.05 * hf(ax >> 1, ay >> 1, 72)
    # --- tops: long dressed stones with a rounded edge
    l, r = run(~top, 1), run(~top[:, ::-1], 1)[:, ::-1]
    u, d = run(~top, 0), run(~top[::-1], 0)[::-1]
    wide = np.minimum(l + r, 999) >= np.minimum(u + d, 999)
    knot = (l + r > 9 * F) & (u + d > 9 * F)
    a = np.where(wide, ax, ay) / F
    n = np.floor(a / 13.0 + 0.31 * wide)
    f = (a / 13.0 + 0.31 * wide - n) * 13
    n = np.where(knot, 0, n).astype(np.int64)
    f = np.where(knot, 5, f)
    s = (0.9 + 0.17 * hf(n, np.where(wide, ay, ax) // (32 * F),
                         wide.astype(np.int64), 73)) * grain
    s = np.where(f < 0.45, s * 0.5, np.where(f < 0.95, s * 1.12, s))
    e0, e1 = np.minimum(l, u) / F, np.minimum(r, d) / F
    s = np.where(e0 < 1.7, s * 1.17, s)
    s = np.where(e1 < 1.6, s * 0.84, s)
    s = np.where((e0 < 0.6) | (e1 < 0.4), s * 0.3, s)
    out = s[..., None] * rgb_top
    # --- faces: two courses of blocks, their joints along the slant
    k, south = slant(top, 24 * F)
    k = np.minimum(k, 99 * F) / F
    b = np.where(south, ax, ay) / F - k
    c = np.floor(k / 8.0)
    kin = k - c * 8.0
    ci = c.astype(np.int64)
    w = 17.0
    q = b / w + 0.5 * (ci & 1) + 0.2 * south
    n = np.floor(q)
    f = (q - n) * w
    si = south.astype(np.int64)
    s = (0.86 + 0.26 * hf(n.astype(np.int64), ci, si, 74)) * grain
    s = np.where((f < 0.5) | (kin < 0.45), s * 0.52,
                 np.where((f < 1.05) | (kin < 1.0), s * 1.15,
                          np.where((f > w - 0.6) | (kin > 7.3), s * 0.84, s)))
    s = s * np.where(south, 1.0, 0.82) * (1.12 - 0.018 * k)
    s = np.where(k < 1.3, s * 0.62, s)
    s = np.where(k > 15.4, s * 0.55, s)
    out = np.where(face[..., None], s[..., None] * rgb_face, out)
    # --- the floor at its foot
    kf, _ = slant(top | face, 9 * F)
    shade = np.where(top | face, 1, np.clip(0.5 + kf / (14.0 * F), 0, 1))
    return out, shade


def pillar(x, y, tset, ax, ay, hf, vnoise):
    """a square pillar; x, y: game pixels from its tile's corner. Returns
    rgb, where it is, and the shade it casts on the floor"""
    grain = 0.93 + 0.1 * vnoise(ax, ay, 12, 75) + 0.05 * hf(ax >> 1, ay >> 1,
                                                            76)
    base = np.array([150, 150, 168.])
    rgb = np.zeros(x.shape + (3,))
    on = np.zeros(x.shape, bool)

    def put(m, s):
        rgb[m] = (np.broadcast_to(s, x.shape) * grain)[m][:, None] * base
        on[m] = True

    def block(x0, y0, z, h, tops, line):
        """a square block (x0, y0, side z at its top), h high"""
        for i, (lit, flat) in enumerate(((0.62, True), (0.42, False))):
            k = (y - y0 - z) if flat else (x - x0 - z)
            j = (x - x0 - k) if flat else (y - y0 - k)
            m = (k >= 0) & (k < h) & (j >= 0) & (j < z)
            s = lit * (1.1 - 0.025 * k)
            s = np.where((j < 0.5) | (j > z - 0.5) | (k > h - 0.5), s * 0.5,
                         np.where((j > 0.35 * z) & (j < 0.65 * z) & (h > 6),
                                  s * 0.85, s))
            put(m, s)
        u, v = x - x0, y - y0
        m = (u >= 0) & (u < z) & (v >= 0) & (v < z)
        e = np.minimum(np.minimum(u, v), np.minimum(z - u, z - v))
        s = np.where(e < 0.5, 0.35, np.where(e < 1.6, np.where(
            np.minimum(u, v) < 1.6, 1.12, 0.86), tops))
        if line:
            s = np.where((e > 3.1) & (e < 3.6), 0.6, s)
        put(m, s)
    sh = np.clip(1 - np.maximum(np.abs(x - 25), np.abs(y - 25)) / 14.0, 0, 1)
    block(14.0, 14.0, 15.5, 2.2, 0.8, False)    # its foot
    block(10.3, 10.3, 11.4, 6.2, 0.9, False)    # the shaft
    block(8.0, 8.0, 14.0, 2.4, 0.98, True)      # and the capital
    return rgb, on, 1 - 0.55 * sh


def torch(rgb, x, y):
    """a torch on the wall over rgb; x, y: game pixels from its flame, which
    stays open for the game's own flicker. Returns that hole"""
    g = np.exp(-(x ** 2 + (y + 1) ** 2) / 34.0)[..., None]
    rgb[:] = np.minimum(255, rgb * (1 + 1.0 * g * np.array([1, .84, .5])) +
                        g * np.array([52, 36, 8]))
    # the stick leans to the lower right, its head charred
    k = (x * 0.66 + y * 0.75)
    side = x * 0.75 - y * 0.66
    wide = 1.5 - 0.07 * k
    on = (k > 0.6) & (k < 8.4)
    rgb[on & (np.abs(side) < wide + 0.5)] = (14, 10, 8)
    stick = on & (np.abs(side) < wide) & (k < 7.9)
    s = np.where(side > 0.35, 1.25, np.where(side < -0.6, 0.6, 0.9))
    s = np.where(k < 2.6, s * 0.45, s)
    rgb[stick] = (s[..., None] * np.array([112, 74, 38]))[stick]
    band = stick & (k > 2.6) & (k < 3.5)
    rgb[band] = (s[..., None] * np.array([120, 116, 120]))[band]

    def flame(size):
        t = (y - 1.0) / (5.6 * size)            # 0 at its foot, -1 the tip
        half = 1.9 * size * np.sqrt(np.clip(-t * 3.2, 0, 1)) * \
            np.clip(1 + t, 0, 1) ** 0.7
        return (t < 0) & (np.abs(x - 0.5 * np.clip(-t, 0, 1)) < half)
    rgb[flame(1.0)] = (232, 120, 24)
    rgb[flame(0.74)] = (255, 196, 70)
    rgb[flame(0.46)] = (255, 244, 190)
    return np.abs(x) < .5 * np.clip((y + 2.0) / 1.3, 0, 1) * \
        np.clip((.55 - y) / .5, 0, 1)


def stairs(src):
    """the steps of stairs: grey stripes, one colour for 10 pixels or more,
    around the yellow of their rails; src: rgb"""
    rail = ((src == (192, 148, 0)) | (src == (168, 108, 0))).all(axis=2)
    if not rail.any():
        return rail
    c = src[..., 0] * 65536 + src[..., 1] * 256 + src[..., 2]
    grey = (src.max(2) - src.min(2) < 40) & (c > 0)
    out = np.zeros(c.shape, bool)
    for axis in (0, 1):
        new = np.ones(c.shape, bool)
        same = np.diff(c, axis=axis) == 0
        if axis == 0:
            new[1:] = ~same
        else:
            new[:, 1:] = ~same
        n = np.cumsum(new, axis=axis)           # the run each pixel is in
        lines = n if axis == 0 else n.T
        for k in range(lines.shape[1]):
            size = np.bincount(lines[:, k])[lines[:, k]]
            if axis == 0:
                out[:, k] |= size >= 10
            else:
                out[k] |= size >= 10
    out &= grey
    out &= box(out, 3, 3) >= 24         # a lone line is rock's
    return close(out, 1) & (box(rail, 40, 40) > 12)


# tombs: where a tile lies in its tomb (in tiles) and which kind it is part
# of; each kind's stone, to the outside of its black outline
TOMBS = {'10': {}, '314': {}}
for _kind, _rows in (
        ('tall', ((32, 33), (34, 35))), ('tall', ((260, 261), (262, 263))),
        ('tall', ((None, 270), (None, 271))),
        ('tall', ((None, 264), (None, 265))),
        ('tall 314', ((None, None), (418, 419))),
        ('tall 314', ((None, None), (None, 420))),
        ('wide', ((252, 253, 258, 256), (272, 273, 275, 274))),
        ('wide', ((None, None, None, None), (254, 255, 259, 257)))):
    for _y, _row in enumerate(_rows):
        for _x, _id in enumerate(_row):
            if _id is not None:
                for _set in _kind.split()[1:] or TOMBS:
                    TOMBS[_set][_id] = (_kind.split()[0],
                                        -1 if _x == 3 else _x, _y)
TOMB = {'tall': (7, 6, 60, 60), 'wide': (-1, 14, 68, 52)}


def tomb(tset, tile, x, y):
    """how far outside a tomb's stone (negative: inside); x, y: game pixels
    from the tile's corner"""
    kind, tx, ty = TOMBS[tset][tile]
    x0, y0, x1, y1 = TOMB[kind]
    x, y = x + tx * 32, y + ty * 32
    dx, dy = np.maximum(x0 - x, x - x1), np.maximum(y0 - y, y - y1)
    return np.maximum(np.maximum(dx, dy), (dx + dy + 7.5) * 0.707)
