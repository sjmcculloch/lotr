#!/usr/bin/env python3
"""Paint the rivers, pebble banks, boulders and ruins of an outdoor map.

    paint_wilds.py --dump <artdump> --hd <hd> --map <id> --out <hd2>
                   --grass T --dirt T --leaves T [--tone 0.66]
                   [--props-walls 320-344,353] [--cells cx0 cy0 cx1 cy1]
                   [--jobs 14]

paint_map.py leaves water clear (the original's shows) and keeps the
original's pixels for stone. This goes over its cells afterwards, tile set 2
only, after clean_cells.py and paint_rooms.py; textures are given as there.

  - Water becomes clear with a soft shore, foam and shallows: the engine
    draws its moving water under it (maps/<map>/water.png, water.txt; see
    hd.c). Next to masonry, bridges and docks the edge stays the original's.
  - Pebbles are drawn anew, as many as the original has around there.
  - A boulder keeps its place, shape and light: each patch of light grey is
    one stone, its outline smoothed and its shades made into a few flat ones.
  - The ground between is painted as by paint_map.py.

Every random choice comes from the place on the map, so cells join. Also
writes water.txt (cx cy and a mask of the cell's 16 tiles) and water.png.
paint_lands.py calls paint() for maps 6, 10 and 12, with its own lists.
Tiles in --props-walls are left alone in _clean cells (there a prop stands).
Reads <hd>/maps/<map>/, writes the cells that change to <hd2>/maps/<map>/.
Needs numpy.
"""
import argparse
import os
import re
import sys
from multiprocessing import Pool

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pngio import write_png  # noqa: E402
from paint_map import read_layout, LUT, parse_tex, load, REF  # noqa: E402
from paint_rooms import rgba, blur  # noqa: E402

F, T = 4, 32
MG = T
N = 6 * T                       # a cell and a tile all round
C = 4 * T * F


def ids(*spec):
    out = set()
    for s in spec:
        out |= set(range(s[0], s[1] + 1)) if isinstance(s, tuple) else {s}
    return out


# open country: all of it is painted here
WILD = ids(41, 42, 44, 45, 61, 62, (69, 72), 75, 76, 92, 94, (144, 145), 147,
           149,
           (151, 155), 178, 179, (180, 182), (184, 195), 207, (302, 344),
           352, 353, 358, 360, 419, 420, 431, 491, 515, 516, 519,
           520, 523, 524, (533, 543), 549, 550, 552, 554, 651,
           652, (656, 659), 662, 663, 689, 690, (708, 712), (722, 737),
           (762, 764), (785, 788), 796, 799, (804, 809), (848, 871),
           (873, 895), (898, 903), 979, 980, 981)
# of these the ones with boulders or ruins; in the others stone is pebbles
ROCKY = ids((302, 344), 352, 353, 358, 360, 419, 420, 549, 550, 651, 652, 662, 663, 689,
            690, 708, 711, 712, (762, 764), (848, 864), 979)
# pieces of walls that fell down: their courses are kept, only smoothed
MASONRY = ids(302, (311, 316), 318, 319)
# with walls, bridges or docks in: only their water and pebbles are
BUILT = ids(150, 158, (164, 167), (169, 173), 176, 177, 183, 292, 293, 295,
            (482, 487), (628, 632))
STONE_MIN = 50                  # lighter grey than this: a stone's face
BIG = 14                        # game pixels: from here on a boulder
STEP = 13                       # HD pixels between pebbles
RAMP = np.array([(40, 42, 50), (66, 69, 78), (98, 101, 107), (132, 134, 135),
                 (166, 166, 160)], float)
G = {}


def noise(ix, iy, k):
    """0..1 from a place, the same each time"""
    h = (ix * 73856093 ^ iy * 19349663 ^ k * 83492791) & 0xffffffff
    h = (h ^ h >> 13) * 1274126177 & 0xffffffff
    return ((h ^ h >> 16) & 0xffff) / 65535.0


def smooth(ax, ay, size, k):
    """smooth noise -1..1, features of size HD pixels"""
    x, y = ax / size, ay / size
    ix, iy = np.floor(x).astype(np.int64), np.floor(y).astype(np.int64)
    fx, fy = x - ix, y - iy
    fx, fy = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy)
    a = noise(ix, iy, k) * (1 - fx) + noise(ix + 1, iy, k) * fx
    b = noise(ix, iy + 1, k) * (1 - fx) + noise(ix + 1, iy + 1, k) * fx
    return (a * (1 - fy) + b * fy) * 2 - 1


def step(a, lo, hi):
    t = np.clip((a - lo) / (hi - lo), 0, 1)
    return t * t * (3 - 2 * t)


def up(a, x0=MG, y0=MG, w=4 * T, h=4 * T):
    """game pixels x0.. as HD pixels, bilinear"""
    def axis(o, n):
        g = (np.arange(n * F) + 0.5) / F - 0.5 + o
        i = np.floor(g).astype(int)
        return np.clip(i, 0, N - 1), np.clip(i + 1, 0, N - 1), g - i
    xa, xb, fx = axis(x0, w)
    ya, yb, fy = axis(y0, h)
    fy = fy[:, None]
    p, q = a[ya], a[yb]
    return (p[:, xa] * (1 - fx) + p[:, xb] * fx) * (1 - fy) + \
        (q[:, xa] * (1 - fx) + q[:, xb] * fx) * fy


def label(m):
    """4-connected patches, numbered by their greatest pixel"""
    lab = np.where(m, np.arange(1, m.size + 1).reshape(m.shape), 0)
    while True:
        p = np.pad(lab, 1)
        n = np.where(m, np.max([lab, p[:-2, 1:-1], p[2:, 1:-1],
                                p[1:-1, :-2], p[1:-1, 2:]], 0), 0)
        if (n == lab).all():
            return lab
        lab = n


def texture(k, ax, ay):
    tex = G['tex'][k]
    n = len(tex)
    u, v = ax % n, ay % n
    if n == 32:
        h = ((ax // n) * 73856093 ^ (ay // n) * 19349663 ^ k * 83492791) >> 3
        u = np.where(h & 1, n - 1 - u, u)
        v = np.where(h & 2, n - 1 - v, v)
        u, v = np.where(h & 4, v, u), np.where(h & 4, u, v)
    return tex[v, u]


def tile(t):
    if t not in G['tiles']:
        G['tiles'][t] = rgba(os.path.join(G['dump'], 'tiles', '2',
                                          '%d.png' % t))[:, :, :3].astype(int)
    return G['tiles'][t]


def window(cx, cy, tile=None):
    tile = tile or G.get('tile') or globals()['tile']
    g = G['grid']
    h, w = g.shape
    t = [[int(g[min(h - 1, max(0, cy * 4 - 1 + j)),
                min(w - 1, max(0, cx * 4 - 1 + i))]) for i in range(6)]
         for j in range(6)]
    return t, np.concatenate([np.concatenate([tile(i) for i in r], 1)
                              for r in t], 0)


def natural(t):
    """bare ground: every colour in it is one of the open country's"""
    if t not in G['bare']:
        if not G['colours']:
            for k in (92, 152, 323, 327, 358, 419, 524):
                for c in tile(k).reshape(-1, 3):
                    if max(c) - min(c) > 12 and c[2] <= max(c[0], c[1]):
                        G['colours'].add(tuple(int(v) for v in c))
        own = np.unique((G.get('tile') or tile)(t).reshape(-1, 3), axis=0)
        G['bare'][t] = all(tuple(int(v) for v in c) in G['colours']
                           for c in own)
    return G['bare'][t]


def country(t, skip):
    """game pixels to paint: WILD, and bare ground next to it (paint_map.py
    keeps slivers of the original there)"""
    m = np.pad(np.array([[i in WILD - skip for i in r] for r in t]), 1)
    near = np.zeros((6, 6), bool)
    for y in range(3):
        for x in range(3):
            near |= m[y:y + 6, x:x + 6]
    for y in range(6):
        for x in range(6):
            near[y, x] &= m[y + 1, x + 1] or natural(t[y][x])
    return near.repeat(T, 0).repeat(T, 1)


def spread(sets, t):
    return np.array([[i in sets for i in r] for r in t]) \
        .repeat(T, 0).repeat(T, 1)


def blue(s):
    r, g, b = s[..., 0], s[..., 1], s[..., 2]
    return (b > r * 1.5) & (b > g * 1.5) & (s.sum(2) >= 24)


def paint(job):
    cx, cy, large, clean = job
    t, src = window(cx, cy)
    skip = G['walls'] if clean else set()
    wild = country(t, skip)
    built = spread(BUILT, t)
    inner = (slice(MG, MG + 4 * T),) * 2
    if not (wild | built)[inner].any():
        return None
    r, g, b = src[..., 0], src[..., 1], src[..., 2]
    lum = 0.3 * r + 0.59 * g + 0.11 * b
    water = blue(src)
    grey = (abs(r - g) < 12) & (abs(g - b) < 12)
    # beside a wall: pebbles have the dark brown of the ground among them,
    # masonry and wood do not
    brown = (r >= 24) & (r <= 90) & (g * 2 < r) & (b * 2 < r)
    hard = (grey & (lum > 170)) | (r > 125) & (g > 40) & ~grey
    loose = built & (grey | brown) & (blur(brown, 2) > 0.11) & \
        (blur(hard, 1) < 0.01) & (blur(grey & (lum > 24), 2) > 0.1)
    loose = built & (grey | brown) & ~hard & (blur(loose, 1) > 0.5)
    wild |= loose
    leaf = (g > r * 1.15) & (g > b * 1.15) & (r >= 0x14) & (g >= 0x70)
    grass = (g > r * 1.15) & (g > b * 1.15) & ~leaf
    dirt = ~(water | grey | leaf | grass)
    ax, ay = np.meshgrid(np.arange(C, dtype=np.int64) + cx * C,
                         np.arange(C, dtype=np.int64) + cy * C)

    # the ground: grass, dirt or leaves, whichever is around most
    ws = [up(blur(m, 3)) for m in (grass, dirt, leaf & (not clean))]
    ws[1] = ws[1] + 0.02
    ws = np.array(ws)
    best = ws.argmax(0)
    order = np.sort(ws, 0)
    ground = grass | dirt
    lit = up(blur(lum * ground, 5)) / np.maximum(up(blur(ground, 5)), 1e-3)
    ref = (ws[0] * REF[0] + ws[1] * REF[1]) / np.maximum(ws[0] + ws[1], 1e-3)
    shade = np.where(lit > 1, np.clip((np.maximum(lit, 1) / ref) ** 0.25,
                                      0.8, 1.08), 0.95)
    rim = order[2] - order[1] < 0.10 * order.sum(0)
    shade = np.where(rim, shade * np.array([0.8, 0.78, 0.7])[best], shade)
    out = np.zeros((C, C, 3))
    for k in range(3):
        m = best == k
        if m.any():
            out[m] = texture(k, ax[m], ay[m])
    out *= (shade * G['tone'])[..., None]
    alpha = np.ones((C, C))

    # boulders: patches of light grey
    rocky = spread(ROCKY - skip, t)
    face = grey & (lum >= STONE_MIN) & rocky
    lab = label(face)
    n = np.bincount(lab.ravel(), minlength=N * N + 1)
    n[0] = 0
    big = n[lab] >= BIG
    # a course of masonry is long and thin: a stone has 3x3 pixels in it
    brick = spread(MASONRY - skip, t)
    core = lab * (blur(lab > 0, 1) > 0.999)
    thick = np.zeros(N * N + 1, bool)
    thick[core.ravel()] = True
    big &= thick[lab] | ~brick
    wall = brick & grey & (blur(grey & brick & (lum < 200), 2) > 0.55)
    # their shaded sides: the darkest grey but black, two pixels of it
    for _ in range(2):
        p = np.pad(np.where(big, lab, 0), 1)
        near = np.max([p[:-2, 1:-1], p[2:, 1:-1], p[1:-1, :-2],
                       p[1:-1, 2:]], 0)
        more = grey & (lum >= 24) & rocky & ~big & (near > 0)
        lab = np.where(more, near, lab)
        big = big | more
    rock = (blur(big, 4) > 0.22) & rocky    # the dark between boulders
    wall &= ~big
    rock &= ~wall
    pebble = grey & wild & ~big & ~rock & ~wall

    # water: the soft line between it and all else
    some = wild & (~built | loose)
    w = up(blur(water & some, 3)) / np.maximum(up(blur(some, 3)), 1e-3)
    w = w + 0.10 * smooth(ax, ay, 21, 5) + 0.05 * smooth(ax, ay, 9, 6)
    wet = up(blur(water, 3)) > 0.02
    w = np.where(wet, w, 0)
    out *= (1 - 0.38 * step(w, 0.22, 0.46))[..., None]
    shore = step(w, 0.45, 0.51)
    foam = step(w, 0.49, 0.53) * (1 - step(w, 0.55, 0.62))
    shallow = 0.55 * (1 - step(w, 0.55, 0.92))
    a = np.maximum(0.75 * foam, shallow)
    mix = (foam * 0.75 / np.maximum(a, 1e-3))[..., None]
    sea = np.array((196, 222, 226.)) * mix + \
        np.array((92, 152, 160.)) * (1 - mix)
    out = out * (1 - shore)[..., None] + sea * shore[..., None]
    alpha = (1 - shore) + a * shore

    # pebbles: a jittered grid of round stones, nearest wins
    dens = blur(pebble, 3)
    if dens.max() > 0.03:
        gx, gy = ax // STEP, ay // STEP
        d1 = np.full((C, C), 1e9)
        px, py = np.zeros((C, C)), np.zeros((C, C))
        who = np.zeros((C, C))
        size = np.ones((C, C))
        wide = blur(water & some, 3)
        for j in range(-1, 2):
            for i in range(-1, 2):
                ix, iy = gx + i, gy + j
                x = (ix + 0.15 + 0.7 * noise(ix, iy, 1)) * STEP
                y = (iy + 0.15 + 0.7 * noise(ix, iy, 2)) * STEP
                qx = np.clip((x / F - cx * 4 * T + MG).astype(int), 0, N - 1)
                qy = np.clip((y / F - cy * 4 * T + MG).astype(int), 0, N - 1)
                on = (dens[qy, qx] > 0.10 + 0.42 * noise(ix, iy, 3)) & \
                    (wide[qy, qx] < 0.52)
                rad = STEP * (0.42 + 0.24 * noise(ix, iy, 4))
                dx, dy = ax - x, (ay - y) * 1.15
                d = np.where(on, np.sqrt(dx * dx + dy * dy) / rad, 1e9)
                m = d < d1
                d1 = np.where(m, d, d1)
                px, py = np.where(m, dx, px), np.where(m, dy, py)
                who = np.where(m, noise(ix, iy, 7), who)
                size = np.where(m, rad, size)
        thick = step(up(dens), 0.35, 0.6) * (1 - shore)
        out *= (1 - 0.45 * thick)[..., None]
        light = 2.1 + 1.1 * (who - 0.5) - 1.5 * (py - 0.5 * px) / size
        light = np.clip(np.round(light), 1, 4).astype(int)
        cover = 1 - step(d1, 0.94, 1.06)
        colour = RAMP[light] * (0.94 + 0.16 * who)[..., None]
        colour = np.where((d1 > 0.80)[..., None], RAMP[0], colour)
        out = out * (1 - cover)[..., None] + colour * cover[..., None]
        alpha = np.maximum(alpha, cover)

    if wall.any():
        # fallen walls: the original's courses, soft and in a few shades
        m = up(blur(wall | (big & brick), 1))
        s = np.maximum(up(blur(np.roll(wall, (1, -2), (0, 1)), 2)), 0)
        out *= (1 - 0.45 * step(s, 0.1, 0.6))[..., None]
        tight = (4 * lum + sum(np.roll(lum, d, x) for d in (1, -1)
                               for x in (0, 1))) / 8
        lv = np.clip((up(tight) - 10) / 30 + 0.2 * smooth(ax, ay, 14, 9),
                     0, 4)
        lo = np.floor(lv).astype(int)
        fr = step(lv - lo, 0.35, 0.65)[..., None]
        colour = RAMP[lo] * (1 - fr) + RAMP[np.minimum(4, lo + 1)] * fr
        edge = 1 - step(m, 0.52, 0.66)
        colour = colour * (1 - edge)[..., None] + \
            np.array((30, 31, 38.)) * edge[..., None]
        m = step(m, 0.42, 0.52)
        out = out * (1 - m)[..., None] + colour * m[..., None]
        alpha = np.maximum(alpha, m)

    if big.any():
        dark = up(blur((grey & rock) | big, 1))
        fall = up(blur(np.roll(big, (1, -2), (0, 1)), 2))
        out *= (1 - 0.45 * step(fall, 0.1, 0.6))[..., None]
        m = step(dark, 0.42, 0.55)
        out = out * (1 - m)[..., None] + np.array((26, 26, 32.)) \
            * m[..., None]
        alpha = np.maximum(alpha, m)
        val, li = np.zeros((C, C)), np.zeros((C, C))
        for k in np.unique(lab[big]):
            ys, xs = np.nonzero(lab == k)
            x0, y0 = max(0, xs.min() - 3), max(0, ys.min() - 3)
            x1, y1 = min(N, xs.max() + 4), min(N, ys.max() + 4)
            X0, Y0 = (x0 - MG) * F, (y0 - MG) * F
            X1, Y1 = (x1 - MG) * F, (y1 - MG) * F
            if X1 <= 0 or Y1 <= 0 or X0 >= C or Y0 >= C:
                continue
            one = np.zeros((N, N))
            one[ys, xs] = 1
            soft = blur(one[y0:y1, x0:x1], 1)
            fl = blur((one * lum)[y0:y1, x0:x1], 1) / np.maximum(soft, 1e-3)
            for arr in (soft, fl):
                one[y0:y1, x0:x1] = arr
                if arr is soft:
                    v = up(one, x0, y0, x1 - x0, y1 - y0)
                else:
                    f = up(one, x0, y0, x1 - x0, y1 - y0)
            box = (slice(max(0, Y0), min(C, Y1)), slice(max(0, X0),
                                                        min(C, X1)))
            cut = (slice(max(0, -Y0), Y1 - Y0 - max(0, Y1 - C)),
                   slice(max(0, -X0), X1 - X0 - max(0, X1 - C)))
            v, f = v[cut], f[cut]
            more = v > val[box]
            li[box] = np.where(more, f, li[box])
            val[box] = np.where(more, v, val[box])
        lv = np.clip((li - 28) / 27 + 0.45 + 0.25 * smooth(ax, ay, 14, 8),
                     1, 4)
        lo = np.floor(lv).astype(int)
        fr = step(lv - lo, 0.42, 0.58)[..., None]
        colour = RAMP[lo] * (1 - fr) + RAMP[np.minimum(4, lo + 1)] * fr
        cover = step(val, 0.40, 0.50)
        edge = 1 - step(val, 0.50, 0.60)
        colour = colour * (1 - edge)[..., None] + \
            np.array((30, 31, 38.)) * edge[..., None]
        out = out * (1 - cover)[..., None] + colour * cover[..., None]
        alpha = np.maximum(alpha, cover)

    # into the cell: open country whole, of the built tiles the water
    base = os.path.join(G['in'], '%d_%d_%d' % (cx, cy, large))
    path = base + ('_clean' if clean else '') + '.png'
    here = lambda m: m[inner].repeat(F, 0).repeat(F, 1)  # noqa: E731
    old = rgba(path).copy() if os.path.exists(path) else None
    if old is None:
        old = np.zeros((C, C, 4), np.uint8)
    if clean:
        # the props' shadows
        plain = rgba(base + '.png').astype(float) \
            if os.path.exists(base + '.png') else old.astype(float)
        light = np.clip((old[..., :3].astype(float).sum(2) + 1) /
                        (plain[..., :3].sum(2) + 1), 0.4, 1.0)
        light = np.where((plain[..., 3] > 0) & (old[..., 3] > 0) &
                         ~here(leaf), light, 1.0)
        out *= light[..., None]
        # bare ground a prop or its shadow changed is right as it is
        changed = (plain[..., :3] != old[..., :3]).any(2)
    new = np.dstack([out, alpha * 255]).clip(0, 255).round().astype(np.uint8)
    res = np.where(here(wild)[..., None], new, old)
    if clean:
        own = here(spread(WILD, t) | loose)
        res = np.where((changed & ~own)[..., None], old, res)
    if built[inner].any():
        # a shadow on the water is black dots there: make it one
        black = (lum < 8) & (blur(water, 2) > 0.12)
        pool = water | black
        dim = up(blur(black & built, 2)) / \
            np.maximum(up(blur(pool & built, 2)), 1e-3)
        own = window(cx, cy, G['own'])[1] if 'own' in G else src
        kept = np.dstack([np.array(LUT)[own], np.full(src.shape[:2], 255)])
        kept = here(kept)
        sea = here(pool)
        kept[sea, :3] = (6, 14, 26)
        kept[sea, 3] = (np.clip(dim, 0, 0.8) * 255)[sea]
        res = np.where(here(built & ~loose)[..., None],
                       kept.astype(np.uint8), res)
    write_png(os.path.join(G['out'], os.path.basename(path)), C, C,
              [q.tobytes() for q in res])
    mask = 0
    for j in range(4):
        for i in range(4):
            box = (slice((j + 1) * T, (j + 2) * T),
                   slice((i + 1) * T, (i + 2) * T))
            # (the soft shore may reach into the next tile)
            if (blur(water & (wild | built), 3)[box] > 0.02).any():
                mask |= 1 << (j * 4 + i)
    return cx, cy, mask


def surface(size=512, seed=4):
    """the engine's water: seamless, RGB the water, alpha its ripples"""
    rng = np.random.default_rng(seed)
    y, x = np.mgrid[0:size, 0:size].astype(float)
    k = 2 * np.pi / size
    wx = x + 8 * np.sin(3 * k * y + 1) + 3 * np.sin(3 * k * x + 2 * k * y)
    wy = y + 8 * np.sin(2 * k * x + 4) + 3 * np.sin(3 * k * y - 3 * k * x)
    d1, d2 = np.full((size, size), 1e9), np.full((size, size), 1e9)
    # (jittered, so that no two are close: their line would fill a patch)
    grid = np.stack(np.mgrid[0:11, 0:11], -1).reshape(-1, 2)
    for px, py in (grid + 0.2 + 0.6 * rng.random((121, 2))) * size / 11:
        dx = (wx - px + size / 2) % size - size / 2
        dy = ((wy - py + size / 2) % size - size / 2) * 1.5
        d = np.hypot(dx, dy)
        d2 = np.where(d < d1, d1, np.minimum(d2, d))
        d1 = np.minimum(d, d1)
    line = 1 - step(d2 - d1, 1.5, 6.5)
    # broken lines, not a net
    part = np.sin(5 * k * x + 3 * np.sin(2 * k * y)) * \
        np.sin(4 * k * y + 2 * np.sin(3 * k * x))
    line *= step(part, -0.15, 0.45)
    deep = 0.5 + 0.5 * np.sin(2 * k * x + 2 * np.sin(k * y)) * \
        np.sin(3 * k * y + np.sin(2 * k * x))
    rgb = np.array((36, 84, 120.)) + deep[..., None] * np.array((8, 14, 16.))
    return np.dstack([rgb, line * 255]).round().astype(np.uint8)


def water_picture(path, light=1.0):
    """writes water.png; light below 1 for water underground"""
    s = surface().astype(float) * (light, light, light, light ** 1.5)
    s = s.round().astype(np.uint8)
    write_png(path, s.shape[1], s.shape[0], [q.tobytes() for q in s])


def init(cfg):
    G.update(cfg, tiles={}, bare={}, colours=set())


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    for n in ('dump', 'hd', 'map', 'out', 'grass', 'dirt', 'leaves'):
        ap.add_argument('--' + n, required=True)
    ap.add_argument('--tone', type=float, default=0.66)
    ap.add_argument('--props-walls', default='')
    ap.add_argument('--cells', type=int, nargs=4)
    ap.add_argument('--jobs', type=int, default=os.cpu_count() or 1)
    a = ap.parse_args()
    head, grid = read_layout(os.path.join(a.dump, 'maps', a.map + '.txt'))
    if head[1] != '2':
        ap.error('map %s has tile set %s; the rules are for set 2'
                 % (a.map, head[1]))
    _, large = read_layout(os.path.join(a.dump, 'maps',
                                        a.map + '_cells.txt'))
    walls = set()
    for s in filter(None, a.props_walls.split(',')):
        lo, _, hi = s.partition('-')
        walls |= set(range(int(lo), int(hi or lo) + 1))
    out = os.path.join(a.out, 'maps', a.map)
    os.makedirs(out, exist_ok=True)
    tex = [np.array(load(*parse_tex(getattr(a, n))), float)
           for n in ('grass', 'dirt', 'leaves')]
    cfg = {'dump': a.dump, 'grid': np.array(grid), 'tex': tex,
           'tone': a.tone, 'walls': walls, 'out': out,
           'in': os.path.join(a.hd, 'maps', a.map)}
    x0, y0, x1, y1 = a.cells or (0, 0, len(grid[0]) // 4 - 1,
                                 len(grid) // 4 - 1)
    have = {tuple(int(v) for v in m.groups()) for m in
            (re.match(r'(\d+)_(\d+)_(\d+)_clean\.png$', f)
             for f in os.listdir(cfg['in'])) if m}
    jobs = []
    for y in range(y0, y1 + 1):
        for x in range(x0, x1 + 1):
            n = large[y][x]
            jobs.append((x, y, n, False))
            if (x, y, n) in have:
                jobs.append((x, y, n, True))
    with Pool(max(1, a.jobs), init, (cfg,)) as pool:
        done = [d for d in pool.imap_unordered(paint, jobs, 4) if d]
    with open(os.path.join(out, 'water.txt'), 'w') as f:
        for x, y, m in sorted(set(done), key=lambda d: (d[1], d[0])):
            if m:
                f.write('%d %d %d\n' % (x, y, m))
    water_picture(os.path.join(out, 'water.png'))
    print('painted %d cells into %s' % (len(done), out))


if __name__ == '__main__':
    main()
