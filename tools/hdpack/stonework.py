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


def stairs(src, no=False):
    """the steps of stairs: grey stripes, one colour for 10 pixels or more,
    around the yellow of their rails; src: rgb, no: where gold is no rail"""
    rail = ((src == (192, 148, 0)) | (src == (168, 108, 0))).all(axis=2)
    rail &= ~np.asarray(no)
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


# what lies or hangs flat in the halls: tile -> (kind, where the tile lies in
# it, in tiles). Carpets: which edges of theirs the tile has
GATE = {217: 0, 218: 1, 220: 1, 219: 2}
DOOR = {'314': {68: 0, 69: 1}, '10': {}}
POOL = {'314': {178: (0, 0), 53: (1, 0), 177: (0, 1), 577: (1, 1)}, '10': {}}
FAR = 999.0
# x0, y0, x1, y1 from the tile's corner; FAR: goes on in the next tile
CARPET = {'314': {500: (8, 0, FAR, FAR), 501: (-FAR, 0, 24, FAR),
                  502: (8, -FAR, FAR, FAR), 503: (-FAR, -FAR, 24, FAR),
                  504: (8, -FAR, FAR, 32), 505: (-FAR, -FAR, 24, 32),
                  448: (0, 16, 32, 56), 449: (0, -16, 32, 24)},
          '10': {140: (0, 11, 15.5, 24.5)}}
RUG = {448: (8, 24, 24, 48), 449: (8, -8, 24, 16)}      # a border inside
PICTURE = {'314': (117, 118), '10': ()}
# gold that is no rail of stairs
NO_RAIL = {'314': {116, 117, 118, 339, 340, 341, 448, 449, 498, 499, 500, 501,
                   502, 503, 504, 505}, '10': {139, 140, 335, 341, 561}}


def other_gold(ids, tset):
    """the tiles whose gold is no rail"""
    a = np.array([[t in NO_RAIL[tset] or t == PILLAR for t in r]
                  for r in ids])
    return np.repeat(np.repeat(a, 32, 0), 32, 1)


def _cells(ids, table):
    return [(j, i, table[ids[j][i]]) for j in range(6) for i in range(6)
            if ids[j][i] in table]


def gates(ids):
    """where they stand, and how far they may reach: one ends at a wall"""
    ends = set((j, i - 1) for j, i, _ in _cells(ids, {220: 1}))
    return [(j, i, 63 if (j, i) in ends else FAR) for j, i in
            set((j, i - k) for j, i, k in _cells(ids, GATE))]


def opened(ids, tset, m, lab, x, y, hall, rock, cave):
    """the ground (m) seen through gates and under and over doors"""
    for j, i, wide in gates(ids):
        gx, gy = x - i * 32, y - j * 32
        k = gy - 3
        m[(lab == 0) & (gx < wide) &
          (((gx > 13) & (gx < 62) & (gy > -13) & (gy < 4)) |
           ((k >= 0) & (k < 21) & (gx - k > 5) & (gx - k < 66)))] = hall
    for j, i, k in _cells(ids, DOOR[tset]):
        gx, gy = x - (i - k) * 32, y - j * 32
        m[(m != hall) & (gy > -14) & (gy < 1) & (gx > 6) & (gx < 66)] = rock


def swept(m, lab, st, cave, hall, rock, F, dark, rug):
    """crumbs of earth on a hall's floor become floor"""
    mg = m[F // 2::F, F // 2::F]
    c = mg == cave
    big = box(c, 5, 5) >= 80        # of 121: earth, not a crumb
    crumb = c & ~close(box(big, 6, 6) > 0, 1)
    near = (box(mg == hall, 6, 6) >= 25) | (box(st, 6, 6) > 12)
    crumb = np.repeat(np.repeat(crumb & near, F, 0), F, 1)
    m[(m == cave) & crumb & (lab == 0)] = hall
    if (st | rug).any():        # and the black corners by stairs and rugs
        bit = dark & ~st & (box(st | rug, 12, 12) > 6)
        bit &= box(mg == hall, 8, 8) > box(mg == rock, 8, 8)
        m[((m < 0) | (m == cave)) & (lab == 0) &
          np.repeat(np.repeat(bit, F, 0), F, 1)] = hall


def gold(t):
    return t[..., None] * np.array([232, 172, 52.])


def cloth(rgb, d, x, y, ox, oy, vnoise):
    """a red carpet with a gold braid; d: how far inside its edge"""
    on = d > 0
    s = 0.9 + 0.14 * vnoise(ox, oy, 30, 90) + \
        0.07 * np.sin(ox * 1.57) * np.sin(oy * 1.57)
    s = s * np.clip(0.72 + d / 20, 0, 1)
    c = s[..., None] * np.array([142, 20, 22.])
    braid = np.sin((x + y) * 2 * np.pi / 2.0)
    c = np.where((d < 1.9)[..., None], gold(0.78 + 0.26 * braid), c)
    c = np.where((np.abs(d - 4.3) < 0.32)[..., None], gold(0.62 * s), c)
    c = np.where(((d < 0.35) | (np.abs(d - 2.1) < 0.25))[..., None],
                 c * 0.35, c)
    rgb[on] = c[on]
    sh = (d <= 0) & (d > -1.6)
    rgb[sh] *= 0.6


def flat(rgb, ids, tset, raw, lab, st, x, y, ox, oy, up, lerp, blur, vnoise):
    """draws them over rgb (float, hd size); x, y: game pixels from the
    painting's corner, raw: the original's pixels, st: its stairs' steps.
    Returns where it drew"""
    drew = np.zeros(x.shape, bool)
    f = x[0] - 0.5
    grain = 0.93 + 0.1 * vnoise(ox, oy, 14, 91)
    # --- stairs: a shadow under each step's edge, worn stone, rope rails
    if st.any():
        on = st[up]
        lum = np.maximum(rgb.mean(axis=2), 1)
        k = (8 + 0.84 * lum) / lum * grain
        p = np.pad(np.where(on, lum, 0), 4)
        n, w = lum.shape
        for r, a in ((1, 0.74), (2, 0.88), (3, 0.95)):
            up4 = [p[4 + dy * r:4 + dy * r + n, 4 + dx * r:4 + dx * r + w]
                   for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0))]
            hi = np.maximum.reduce(up4)
            k = np.where((hi > lum + 3) & (k > 0), np.minimum(k, k * a), k)
            if r == 1:
                lo = np.minimum.reduce([np.where(q > 0, q, 999)
                                        for q in up4])
                k = np.where(lo < lum - 3, k * 1.07, k)
        rgb[on] = (rgb * k[..., None])[on]
        drew |= on
    rail = ((raw == (192, 148, 0)) | (raw == (168, 108, 0))).all(axis=2)
    rail &= ~other_gold(ids, tset)
    if rail.any():
        v = lerp(blur(close(rail, 2), 1), f, f)
        t = 0.5 + 0.5 * np.sin((x + y) * 2 * np.pi / 4.0)
        c = gold((0.45 + 0.5 * t) * np.clip(0.35 + 0.75 * v, 0, 1))
        c = np.where((v < 0.6)[..., None], np.array([34, 22, 8.]), c)
        on = v > 0.42
        rgb[on] = c[on]
        drew |= on
    # --- carpets
    for tile, (x0, y0, x1, y1) in CARPET[tset].items():
        for j, i, _ in _cells(ids, {tile: 0}):
            gx, gy = x - i * 32, y - j * 32
            d = np.minimum(np.minimum(gx - x0, x1 - gx),
                           np.minimum(gy - y0, y1 - gy))
            here = (gx >= 0) & (gx < 32) & (gy >= 0) & (gy < 32)
            here = here if tile != 140 else d > -2
            q = rgb.copy()
            cloth(q, d, x, y, ox, oy, vnoise)
            if tile in RUG:
                a0, b0, a1, b1 = RUG[tile]
                e = np.minimum(np.minimum(gx - a0, a1 - gx),
                               np.minimum(gy - b0, b1 - gy))
                q2 = q.copy()
                cloth(q2, e, x, y, ox, oy, vnoise)
                q[e > 0] = q2[e > 0]
            rgb[here] = q[here]
            drew |= here & (d > -1.6)
    # --- the red basins of Moria
    seen = set((j - b, i - a) for j, i, (a, b) in _cells(ids, POOL[tset]))
    if seen:
        lum = lerp(blur(raw[:, :, 0].astype(float), 1), f, f)
    for j, i in seen:
        gx, gy = x - i * 32, y - j * 32
        d = np.minimum(np.minimum(gx - 25, 63.5 - gx),
                       np.minimum(gy - 25, 64 - gy))
        s = (0.88 + 0.12 * vnoise(ox, oy, 40, 92)) * \
            (1 + np.clip((lum - 132) / 60, -0.2, 0.45))
        deep = np.minimum(gx - 27, gy - 27)
        s = s * np.clip(0.5 + deep / 9, 0.5, 1)
        c = s[..., None] * np.array([150, 22, 20.])
        c = np.where((d < 2)[..., None],
                     (grain * np.where(deep < 0, 0.6, 1.1))[..., None] *
                     np.array([84, 84, 98.]), c)
        c = np.where(((d < 0.5) | (np.abs(d - 2) < 0.3))[..., None], 14, c)
        rgb[d > 0] = c[d > 0]
        drew |= d > 0
    # --- pictures on the walls: a slanted frame, the night sky in it
    for j, i, south in _cells(ids, {t: k == 0 for k, t in
                                    enumerate(PICTURE[tset])}):
        gx, gy = x - i * 32, y - j * 32
        if south:
            k = gy - 8
            u = gx - 8.2 - k * 0.86
            d = np.minimum(np.minimum(k, 7 - k), np.minimum(u, 10 - u))
        else:
            k = gx - 8
            u = gy - 8.2 - k
            d = np.minimum(np.minimum(k, 7 - k), np.minimum(u, 9.4 - u))
        star = np.sin(u * 2.1 + k) * np.sin(k * 2.3)
        c = (0.7 + 0.06 * k + 0.9 * (star > 0.86))[..., None] * \
            np.array([46, 56, 158.])
        c = np.where((d < 1.45)[..., None],
                     gold((1.05 - 0.05 * k) * grain), c)
        c = np.where(((d < 0.3) | (np.abs(d - 1.5) < 0.25))[..., None],
                     np.array([30, 20, 10.]), c)
        sh = (d > -1.2) & (d <= 0) & (k > 0)
        rgb[sh] *= 0.6
        rgb[d > 0] = c[d > 0]
        drew |= d > 0
    # --- wooden doors
    for j, i in set((j, i - k) for j, i, k in _cells(ids, DOOR[tset])):
        gx, gy = x - i * 32, y - j * 32
        k = gy - 7.0
        u = gx - 16 - k * 0.95
        n = np.floor(u / 5.4)
        e = u - n * 5.4
        s = (0.86 + 0.1 * np.sin(n * 2.6)) * \
            (0.92 + 0.16 * vnoise(np.round(u * 9).astype(np.int64),
                                  oy >> 3, 9, 93))
        s = np.where(e < 0.45, 0.42, np.where(e < 0.95, s * 1.18, s))
        s = s * (1.05 - 0.018 * k)
        c = s[..., None] * np.array([112, 68, 34.])
        band = (np.abs(k - 3.2) < 1.0) | (np.abs(k - 11.6) < 1.0)
        nail = (np.abs(e - 2.9) < 0.42)
        c = np.where(band[..., None], np.where(nail, 1.5, 0.85)[..., None] *
                     np.array([66, 66, 74.]), c)
        ring = np.hypot(gx - 51.2, gy - 16.2)
        c = np.where((ring < 1.9)[..., None], gold(1.05 - 0.2 * ring), c)
        c = np.where(((np.abs(ring - 1.9) < 0.3) | (ring < 0.7))[..., None],
                     20, c)
        lint = (gx > 16) & (gx < 48.3) & (gy > 0.6) & (gy <= 7)
        c = np.where((k <= 0)[..., None],
                     (np.where(gy < 1.3, 0.3, np.where(
                         gy < 5.2, 0.62, 0.95)) * grain)[..., None] *
                     np.array([84, 50, 26.]), c)
        on = lint | ((k > 0) & (k < 15) & (u > 0) & (u < 32))
        line = on & (k > 0) & ((u < 0.5) | (u > 31.5) | (k > 14.5) |
                               (k < 0.4))
        c[line] = (18, 11, 6)
        rgb[on] = c[on]
        drew |= on
    # --- gates of iron bars
    for j, i, wide in gates(ids):
        gx, gy = x - i * 32, y - j * 32
        free = ~((lab == 1) & (gx > 40)) & (gx < wide)
        k = gy - 4.5
        u = gx - 9.5 - k

        def bars(k, u):
            """how far from the middle of the nearest bar, in its half
            widths"""
            q = np.full(x.shape, 9.0)
            n = np.clip(np.rint(u / 6.9), 0, 8)
            q = np.where((k > 0) & (k < 15.5), np.abs(u - n * 6.9) / 0.95, q)
            for y0, h in ((0, 1.35), (7.6, 0.8), (15.5, 1.35)):
                q = np.minimum(q, np.where((u > -1) & (u < 56.2),
                                           np.abs(k - y0) / h, 9))
            return q
        sh = (bars(k - 2.2, u - 0.5) < 1) & free & (lab != 1)
        rgb[sh] *= 0.55
        q = bars(k, u)
        on = (q < 1.5) & free
        s = np.where(q < 0.45, 1.18, 0.82) * grain
        c = s[..., None] * np.array([138, 140, 154.])
        c = np.where((q > 0.98)[..., None], 14, c)
        rgb[on] = c[on]
        drew |= on
    return drew
