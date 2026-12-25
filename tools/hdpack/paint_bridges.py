#!/usr/bin/env python3
"""Paint the wooden bridges with stone walls (tiles 160-175 of tile set 2),
and take the last specks of the original off the roads.

    paint_bridges.py --dump <artdump> --hd <hd> --map <id> --out <hd2>
                     [--jobs 4]

Goes over the finished cells of maps 0, 2 and 4, last of all (before
whole_map.py). paint_map.py takes most of a bridge's boards for road and
leaves bits of the original beside its walls: each bridge is drawn anew in its
place, boards, walls and shadows; the bank and the water beside it are carried
on from next to it. A speck is a few dark red pixels alone on a road.
Reads <hd>/maps/<map>/, writes the cells that change to <hd2>/maps/<map>/.
Needs numpy.
"""
import argparse
import os
import sys
from multiprocessing import Pool

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pngio import read_png, write_png  # noqa: E402
from paint_map import read_layout  # noqa: E402
from paint_indoor import hf, plank  # noqa: E402

F, C = 4, 512
TILES = set(range(160, 176))


def rd(path):
    w, h, rows = read_png(path)
    return np.frombuffer(b''.join(bytes(r) for r in rows),
                         np.uint8).reshape(h, w, 4).copy()


def wr(path, a):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    write_png(path + '.tmp', a.shape[1], a.shape[0], [r.tobytes() for r in a])
    os.replace(path + '.tmp', path)


def bridges(layout):
    """cells (cx, cy) of each bridge's upper half"""
    return [(x // 4, y // 4) for y, r in enumerate(layout)
            for x, t in enumerate(r)
            if t in TILES and x % 4 == 0 and y % 8 in (0, 4)
            and layout[y][x + 1] in TILES
            and not any(layout[y - 1][x + i] in TILES for i in range(3))]


def mirror(a, x0, x1, y0, y1, left):
    """x0..x1 filled with what lies beyond it, turned round its edge"""
    w = x1 - x0
    src = a[y0:y1, x0 - w:x0] if left else a[y0:y1, x1:x1 + w]
    a[y0:y1, x0:x1] = src[:, ::-1]


def carry_on(a, x0, x1, y0, y1, period):
    """x0..x1 filled with what lies `period` to the right of it (the bank
    repeats there), joined along the seam that shows least"""
    w = 10 * F
    new = a[y0:y1, x0 - w + period:x1 + period].copy()
    old = a[y0:y1, x0 - w:x0].copy()
    # (premultiplied: water is clear)
    pa = new[:, :w, :3] * (new[:, :w, 3:] / 255.0)
    pb = old[..., :3] * (old[..., 3:] / 255.0)
    e = ((pa - pb) ** 2).sum(2) + 1
    cost = e.copy()
    for y in range(1, len(e)):
        c = np.pad(cost[y - 1], 1, constant_values=1e18)
        cost[y] += np.minimum(np.minimum(c[:-2], c[1:-1]), c[2:])
    x = int(cost[-1].argmin())
    for y in range(len(e) - 1, -1, -1):
        new[y, :x] = old[y, :x]
        if y:
            lo = max(0, x - 1)
            x = lo + int(cost[y - 1, lo:x + 2].argmin())
    a[y0:y1, x0 - w:x1] = new


def dark(a, x0, x1, y0, y1, k):
    """shadow k (0-1, broadcast) over it, water (clear) too"""
    p = a[y0:y1, x0:x1].astype(float)
    k = np.broadcast_to(k, p.shape[:2])[..., None]
    al = p[..., 3:] / 255
    out = k + al * (1 - k)
    p[..., :3] = p[..., :3] * al * (1 - k) / np.maximum(out, 1e-6)
    p[..., 3:] = out * 255
    a[y0:y1, x0:x1] = np.clip(p + 0.5, 0, 255).astype(np.uint8)


def put(a, x0, x1, y0, y1, rgb):
    a[y0:y1, x0:x1, :3] = np.clip(rgb, 0, 255).astype(np.uint8)
    a[y0:y1, x0:x1, 3] = 255


INK = (26, 18, 12)


def wall(a, x, y0, y1):
    """a parapet: its top, lit, and its side of courses of stone"""
    top, side = 7 * F, 8 * F
    h = y1 - y0
    v, u = np.mgrid[0:h, 0:top]
    yy = v + y0
    put(a, x - 3, x + top + side + 3, y0 - 3, y1 + 3, INK)
    n = yy // 46
    s = 0.93 + 0.1 * hf(n, n * 0 + x) + 0.05 * (hf(u // 3, yy // 3, 9) - 0.5)
    s = np.where(u < 4, s * 1.1, np.where(u > top - 5, s * 0.86, s))
    j = yy % 46
    s = np.where(j == 0, s * 0.55, np.where(j == 1, s * 1.06, s))
    put(a, x, x + top, y0, y1, np.array((206, 203, 194.)) * s[..., None])
    v, u = np.mgrid[0:h, 0:side]
    yy = v + y0
    course = u // 11
    k = (yy + course * 13) // 26
    j, i = (yy + course * 13) % 26, u % 11
    s = 0.74 + 0.3 * hf(k, course, 3) + 0.06 * (hf(u // 2, yy // 2, 5) - 0.5)
    s = np.where((j < 2) | (i < 2), 0.36,
                 np.where((j == 2) | (i == 2), s * 1.12,
                          np.where((j == 25) | (i == 10), s * 0.84, s)))
    s = s * (1 - 0.28 * u / side)
    put(a, x + top, x + top + side, y0, y1,
        np.array((132, 130, 128.)) * s[..., None])


def paint(a, left, right):
    """a: the bridge's two cells, one above the other; left, right: those
    beside it; returns the seam's part of those too"""
    a = np.concatenate([left, a, right], 1)
    o = C
    # the bank, the water and the road beside it, as further out
    carry_on(a, o, o + 18 * F, 10 * F, 236 * F, 4 * 32 * F)
    mirror(a, o + 18 * F, o + 36 * F, 10 * F, 32 * F, True)
    mirror(a, o + 18 * F, o + 36 * F, 223 * F, 246 * F, True)
    mirror(a, o + 85 * F, o + 98 * F, 10 * F, 32 * F, False)
    mirror(a, o + 85 * F, o + 98 * F, 223 * F, 246 * F, False)
    # over the ends
    a[12 * F:19 * F, o + 28 * F:o + 98 * F] = \
        a[5 * F:12 * F, o + 28 * F:o + 98 * F]
    a[237 * F:244 * F, o + 28 * F:o + 98 * F] = \
        a[244 * F:251 * F, o + 28 * F:o + 98 * F]

    # boards, lying along it
    x0, x1, y0, y1 = o + 33 * F, o + 88 * F, 19 * F, 237 * F
    dark(a, x0 - 10, x0, y0 - 6, y1 - 4, 0.3)
    put(a, x0 - 3, x1 + 3, y0 - 3, y1 + 3, INK)
    v, u = np.mgrid[y0:y1, x0:x1]
    s, rgb = plank(v, u - x0)
    put(a, x0, x1, y0, y1, s[..., None] * np.array(rgb, float)
        * np.array((1.16, 1.06, 0.98)))
    # beams across, at both ends
    for y in (y0, y1 - 14):
        v, u = np.mgrid[0:14, 0:x1 - x0]
        s = 0.8 + 0.08 * np.sin(u * 0.05 + v * 0.7)
        s = np.where(v < 2, s * 1.2, np.where(v > 11, s * 0.45, s))
        put(a, x0, x1, y, y + 14, s[..., None] * np.array(rgb, float))

    # walls: shadows first (the light comes from the lower right)
    y0, y1 = 32 * F, 223 * F
    for x, w in ((o + 17 * F, 36), (o + 81 * F, 26)):
        k = np.linspace(0, 0.55, w)[None, :]
        dark(a, x - w, x, y0 - 10, y1 - 8, np.minimum(k * 1.6, 0.5))
        wall(a, x, y0, y1)
    return a[:, o:2 * o], a[:, :o]


def across(a, x, y, w, rows, jetty=False, above=None, flush=False,
           tone=1):
    """a bridge lying east to west over the cell a: x, y its tiles' corner
    and w their width in game pixels; rows: where its north wall, its boards
    and its south wall start, from y; a jetty ends in the water; above:
    the cell north of a, to take off the bits of the original north of the
    walls' ends; flush: its boards and walls end where its tiles do. a may be
    more than one cell"""
    # always drawn at the same place, so that it is the same in every cell
    at = 4 * C
    big = np.zeros((2 * at, 2 * at, 4), np.uint8)
    cut = np.s_[at - y * F:at - y * F + a.shape[0],
                at - x * F:at - x * F + a.shape[1]]
    big[cut] = a
    if above is not None:
        big[cut[0].start - C:cut[0].start, cut[1]] = above
    x, (north, top, south) = at, (at + v * F for v in rows)
    # the ends of the walls and the boards, as the original has them
    x0, x1 = x + 19 * F, x + (104 if jetty else w - 19) * F
    y0, y1 = top, south + 17 * F
    w0, w1 = x + 32 * F, x + (100 if jetty else w - 34) * F
    if flush:
        x0, x1, w0, w1 = x + 2, x + w * F - 2, x + 3, x + (w - 1) * F
    if above is not None:
        for u0, u1 in ((w0 - 4 * F, w0 + 5 * F), (w1 - 38 * F, w1 + 5 * F)):
            if not (jetty and u0 > w0):
                big[north - 20 * F:north, u0:u1] = \
                    big[north - 40 * F:north - 20 * F, u0:u1]
    dark(big, x0 - 10, x0, y0 + 40, y1 - 40, 0.3)
    put(big, x0 - 3, x1 + 3, y0 - 3, y1 + 3, INK)
    v, u = np.mgrid[y0:y1, x0:x1]
    s, rgb = plank(u, v)
    put(big, x0, x1, y0, y1, s[..., None] * np.array(rgb, float)
        * np.array((1.16, 1.06, 0.98)) * tone)
    for e in (x0, x1 - 14):                         # beams across the ends
        v, u = np.mgrid[0:y1 - y0, 0:14]
        t = 0.8 + 0.08 * np.sin(v * 0.05 + u * 0.7)
        t = np.where(u < 2, t * 1.2, np.where(u > 11, t * 0.45, t))
        put(big, e, e + 14, y0, y1, t[..., None] * np.array(rgb, float)
            * tone)
    side = big.transpose(1, 0, 2)                   # its walls lie across
    for t in (north, south):
        k = np.linspace(0, 0.55, 26)[None, :]
        dark(side, t - 26, t, w0 - 10, w1 - 8, np.minimum(k * 1.6, 0.5))
        wall(side, t, w0, w1)
    a[:] = big[cut]


# Lothlorien: x, y, width in tiles, and what it is (tile set 322 has other
# numbers): 'flush' ends with its tiles, a 'pier' has posts instead of walls
LORIEN = ((56, 149, 8, 'bridge'), (123, 117, 6, 'bridge'),
          (100, 149, 4, 'flush'), (184, 129, 7, 'pier'))


BROWN = .8                      # its boards, as those of its houses


# Rivendell: one of the same kind, and a short one from north to south
RIVENDELL = ((11, 105, 6, 'bridge'), (164, 55.5, 4, 'standing'))
LISTED = {6: RIVENDELL, 10: LORIEN}


def standing(a, x, y):
    """Rivendell's bridge from north to south, 154 game pixels long; x, y:
    its tiles' corner on a, some cells (cell px)"""
    y0, y1 = y + 3 * F, y + 157 * F                 # boards
    w0, w1 = y0 + 13 * F, y1 - 14 * F               # walls
    # the bank and the water west of it, as further east; the road beside
    # its ends, and what is left of the original east of it
    carry_on(a, x - 6 * F, x + 17 * F, y0 - 4 * F, y1 + 8 * F, 128 * F)
    for t, b in ((y0 - 4 * F, w0), (w1, y1 + 8 * F)):
        mirror(a, x + 17 * F, x + 36 * F, t, b, True)
        mirror(a, x + 84 * F, x + 106 * F, t, b, False)
    mirror(a, x + 94 * F, x + 106 * F, y0 - 4 * F, y1 + 8 * F, False)
    unmark(a, x + 14 * F, x + 106 * F, y0 - 14 * F, y0)
    n = 9 * F
    b = np.s_[x + 14 * F:x + 106 * F]
    a[y0 - n:y0, b] = a[y0 - 2 * n:y0 - n, b][::-1]
    a[y1:y1 + n, b] = a[y1 + n:y1 + 2 * n, b][::-1]
    x0, x1 = x + 33 * F, x + 88 * F
    dark(a, x0 - 10, x0, y0 - 6, y1 - 4, 0.3)
    put(a, x0 - 3, x1 + 3, y0 - 3, y1 + 3, INK)
    v, u = np.mgrid[y0:y1, x0:x1]
    s, rgb = plank(v, u - x0)
    wood = np.array(rgb, float)
    put(a, x0, x1, y0, y1,
        s[..., None] * wood * np.array((1.16, 1.06, 0.98)))
    for t in (y0, y1 - 14):                         # beams across the ends
        v, u = np.mgrid[0:14, 0:x1 - x0]
        s = 0.8 + 0.08 * np.sin(u * 0.05 + v * 0.7)
        s = np.where(v < 2, s * 1.2, np.where(v > 11, s * 0.45, s))
        put(a, x0, x1, t, t + 14, s[..., None] * wood)
    for t, w in ((x + 17 * F, 36), (x + 81 * F, 26)):
        k = np.linspace(0, 0.55, w)[None, :]
        dark(a, t - w, t, w0 - 10, w1 - 8, np.minimum(k * 1.6, 0.5))
        wall(a, t, w0, w1)


def unmark(a, x0, x1, y0, y1):
    """dark bits of the original on the earth: as it is further down"""
    p = a[y0:y1, x0:x1].astype(int)
    m = grow((p[..., :3].sum(2) < 215) & (p[..., 3] == 255), 5)
    for d in (12 * F, -12 * F, 7 * F):
        q = a[y0 + d:y1 + d, x0:x1]
        ok = m & ~grow(q[..., :3].astype(int).sum(2) < 215, 2)
        a[y0:y1, x0:x1][ok] = q[ok]
        m &= ~ok


def pier(a, x, y, w):
    """a landing on posts, x, y its tiles' corner on a (cell px), w its width
    in game pixels"""
    x0, x1, y0, y1 = x + 19 * F, x + (w - 8) * F, y, y + 63 * F
    # the shore and the water, where the original's posts were
    n = 32 * F
    b = np.s_[x + 66 * F:x1 + 9 * F]
    a[y1:y1 + n, b] = a[y1 + n:y1 + 2 * n, b][::-1]
    n = 10 * F
    a[y0:y1 + 8 * F, x1:x1 + n] = a[y0:y1 + 8 * F, x1 + n:x1 + 2 * n][:, ::-1]
    v, u = np.mgrid[0:a.shape[0], 0:a.shape[1]].astype(float)
    r = 3.6 * F
    for px, py, l in ((75, 60, 17), (138, 60, 17), (203, 60, 17),
                      (208, 16, 12)):
        px, py = x + (px + 3) * F, y + py * F
        t = np.clip(((u - px) + (v - py)) / 2, 0, l * F)
        d = np.hypot(u - px - t, v - py - t)
        side = ((u - px) - (v - py)) / 2 ** .5 / r      # across it
        end = np.hypot(u - px - l * F, v - py - l * F)
        ring = (abs(end - r * 1.7) < 2.2) & (u + v > px + py + 2 * l * F - 6)
        lit = np.where(ring, .55, 0)[..., None]
        a[..., :3] = (a[..., :3] * (1 - lit) + 235 * lit).astype(np.uint8)
        a[..., 3] = np.maximum(a[..., 3], (lit[..., 0] * 255).astype(int))
        for m, c in ((d < r + 3, INK), (d < r, None)):
            if c is None:
                s = (.95 + .35 * side) * (.92 + .12 * hf(
                    (side * 3).astype(int), (t / 40).astype(int), 4))
                a[m, :3] = np.clip(s[..., None] * np.array((112, 70, 44.)),
                                   0, 255)[m].astype(np.uint8)
            else:
                a[m, :3] = c
            a[m, 3] = 255
    dark(a, x0, x1 + 2 * F, y1, y1 + 7 * F,
         np.linspace(.5, 0, 7 * F)[:, None])
    put(a, x0 - 3, x1 + 3, y0 - 3, y1 + 3, INK)
    v, u = np.mgrid[y0:y1, x0:x1]
    s, rgb = plank(u, v)
    wood = np.array(rgb, float) * BROWN
    put(a, x0, x1, y0, y1,
        s[..., None] * wood * np.array((1.16, 1.06, 0.98)))
    for e in (x0, x1 - 14):
        v, u = np.mgrid[0:y1 - y0, 0:14]
        t = 0.8 + 0.08 * np.sin(v * 0.05 + u * 0.7)
        t = np.where(u < 2, t * 1.2, np.where(u > 11, t * 0.45, t))
        put(a, e, e + 14, y0, y1, t[..., None] * wood)


def lorien(a, x, y, w, kind, tone=BROWN):
    """one of LISTED on a, some cells; x, y: its corner there, cell px"""
    if kind == 'standing':
        return standing(a, x, y)
    if kind == 'pier':
        unmark(a, x, x + 19 * F - 12, y - 4 * F, y + 66 * F)
        return pier(a, x, y, w)
    # the shade and the stones north of it are the original's, and marks on
    # the earth by its ends
    north, n = y - 15 * F, 18 * F
    e = 0 if kind == 'flush' else 32
    b = np.s_[x + (e - 4) * F:x + (w + 4 - e) * F]
    a[north - n:north, b] = a[north - 2 * n:north - n, b][::-1]
    if e:
        n = 12 if tone == BROWN else 0
        unmark(a, x - 4 * F, x + 19 * F - n, y - 4 * F, y + 72 * F)
        unmark(a, x + (w - 19) * F + n * 2 // 3, x + (w + 4) * F, y - 4 * F, y + 72 * F)
        if not n:               # the ends of the original's boards
            q = x + 19 * F, x + (w - 19) * F
            mirror(a, q[0] - 12, q[0], y - 3 * F, y + 68 * F, True)
            mirror(a, q[1], q[1] + 12, y - 3 * F, y + 68 * F, False)
    else:                       # leaves hang near there: earth from beside it
        m = 26 * F
        r = np.s_[north - n:north]
        v, u = np.mgrid[0:n, 0:m]
        # an uneven edge, stone by stone
        k = u + 34 * hf(u // 15, v // 13, 21) + 22 * hf(v // 30, v * 0, 22)
        k = np.clip((21 * F - k) / 5., 0, 1)[..., None]
        for to, fro in ((np.s_[x - 4 * F:x + m - 4 * F],
                         np.s_[x - 4 * F - m:x - 4 * F]),
                        (np.s_[x + (w + 4) * F - m:x + (w + 4) * F],
                         np.s_[x + (w + 4) * F:x + (w + 4) * F + m])):
            q = k if to.start < x else k[:, ::-1]
            a[r, to] = (a[r, to] * (1 - q) + a[r, fro][:, ::-1] * q +
                        .5).astype(np.uint8)
    # the end of its north wall
    u, m = x + (w - (34 if e else 1)) * F, 7 * F
    a[north - 2 * F:y, u:u + m] = \
        a[north - 2 * F:y, u + m:u + 2 * m][:, ::-1]
    # and below its south wall
    s = y + 63 * F
    a[s:s + 4 * F, b] = a[s + 4 * F:s + 8 * F, b][::-1]
    k = np.linspace(.0, .5, 7 * F)[:, None]
    c = np.s_[x + e * F:x + (w - e) * F]
    dark(a, c.start, c.stop, north - 7 * F, north, k)
    across(a, x // F, y // F, w, (-15, 0, 48), flush=kind == 'flush',
           tone=tone)


def lying(layout):
    """(x, y, tiles wide, jetty) of the bridges that lie east to west; y the
    upper of the two rows with boards"""
    out = []
    for y, r in enumerate(layout):
        for x, t in enumerate(r):
            if t == 634 and x + 1 < len(r) and r[x + 1] == 156:
                n = 1
                while x + n < len(r) and r[x + n] == 156:
                    n += 1
                if r[x + n] in (150, 654):
                    out.append((x, y, n + 1, r[x + n] == 150))
    return out


def box(m, r):
    c = np.pad(m.astype(np.int32), r + 1).cumsum(0).cumsum(1)
    n = 2 * r + 1
    return (c[n:, n:] - c[:-n, n:] - c[n:, :-n] + c[:-n, :-n])[:-1, :-1]


def grow(m, r):
    return box(m, r)[:m.shape[0], :m.shape[1]] > 0


def specks(a):
    """clean the cell; how many pixels changed"""
    # looked for in every other pixel: the original's are 4x4 here
    n = C // 2
    p = a[::2, ::2].astype(np.int16)
    r, g, b = p[..., 0], p[..., 1], p[..., 2]
    solid = p[..., 3] == 255
    road = solid & (r > 118) & (r > g) & (g > b + 18) & (r - g < 60)
    odd = solid & (r < 112) & ((r * 10 > g * 16) | (r + g + b < 90))
    if not odd.any() or not road.any():
        return 0
    R = 18
    around = box(road, R)[:n, :n] / float((2 * R + 1) ** 2)
    bad = odd & (around > 0.72)
    bad[:R] = bad[-R:] = False
    bad[:, :R] = bad[:, -R:] = False
    if not bad.any():
        return 0
    dirt = solid & (r > g + 5) & (g > b)
    # small, and alone: no other within 40 pixels
    own = box(odd, 6)[:n, :n]
    bad &= (own <= 45) & (box(odd, 20)[:n, :n] == own) & \
        (box(~dirt & ~odd, 10)[:n, :n] < 18)
    if not bad.any():
        return 0
    m = grow(bad, 3).repeat(2, 0).repeat(2, 1)
    clear = (road & ~grow(odd, 2)).repeat(2, 0).repeat(2, 1)
    # in the tone of the road around it
    many = np.maximum(box(road, 8)[:n, :n], 1)
    tone = np.stack([box(np.where(road, p[..., k], 0), 8)[:n, :n] / many
                     for k in range(3)], 2).repeat(2, 0).repeat(2, 1)
    done = 0
    for dx, dy in ((30, 0), (-30, 0), (0, 30), (0, -30), (48, 20), (-48, -20)):
        ok = m & np.roll(clear, (dy, dx), (0, 1))
        a[ok, :3] = np.clip(np.roll(a[..., :3] - tone, (dy, dx), (0, 1))[ok]
                            + tone[ok] + 0.5, 0, 255)
        done += int(ok.sum())
        m &= ~ok
    return done


G = {}


def job(name):
    a = rd(os.path.join(G['src'], name))
    if a.shape != (C, C, 4):
        return name, 0
    n = specks(a)
    if n:
        wr(os.path.join(G['out'], name), a)
    return name, n


def init(g):
    G.update(g)


def main():
    p = argparse.ArgumentParser()
    p.add_argument('--dump', required=True)
    p.add_argument('--hd', required=True)
    p.add_argument('--map', required=True, type=int)
    p.add_argument('--out', required=True)
    p.add_argument('--jobs', type=int, default=4)
    p.add_argument('--bridges', action='store_true', help='only those')
    p.add_argument('--lying', action='store_true',
                   help='only the bridges that lie east to west')
    o = p.parse_args()
    layout = read_layout(os.path.join(o.dump, 'maps', '%d.txt' % o.map))[1]
    src = os.path.join(o.hd, 'maps', str(o.map))
    out = os.path.join(o.out, 'maps', str(o.map))
    names = sorted(n for n in os.listdir(src)
                   if n.endswith('.png') and n[0].isdigit())
    look = [] if o.bridges or o.lying else names
    if os.path.realpath(src) == os.path.realpath(out):
        sys.exit('--out must be another folder than --hd')
    g = {'src': src, 'out': out}
    done = 0
    with Pool(o.jobs, init, (g,)) as pool:
        for name, n in pool.imap_unordered(job, look, 16):
            done += n > 0
    print('map %d: specks taken off %d of %d cells' % (o.map, done,
                                                       len(look)))

    def cell(cx, cy, clean=''):
        n = [x for x in names if x.startswith('%d_%d_' % (cx, cy))
             and x.endswith('_clean.png') == bool(clean)]
        return n[0] if n else None

    for cx, cy in [] if o.lying else bridges(layout):
        two = [cell(cx, cy), cell(cx, cy + 1)]
        west = [cell(cx - 1, cy), cell(cx - 1, cy + 1)]
        both = np.concatenate([rd(os.path.join(src, n)) for n in two])
        east = [cell(cx + 1, cy), cell(cx + 1, cy + 1)]
        west_a, east_a = [
            np.concatenate([rd(os.path.join(src, n)) for n in side])
            for side in (west, east)]
        for n, a in zip((two, west), paint(both, west_a, east_a)):
            for i in (0, 1):
                wr(os.path.join(out, n[i]), a[i * C:i * C + C])
        print('map %d: bridge at cell %d,%d (%s)' % (o.map, cx, cy,
                                                     ', '.join(two)))
    if o.map in LISTED:
        for x, y, n, kind in LISTED[o.map]:
            cx0, cy0 = x // 4 - 1, int(y) // 4 - 1
            cx1, cy1 = (x + n - 1) // 4 + 2, \
                (int(y) + (5 if kind == 'standing' else 1)) // 4 + 2
            for clean in ('', '_clean'):
                had = {}
                a = np.zeros(((cy1 - cy0) * C, (cx1 - cx0) * C, 4), np.uint8)
                for q in np.ndindex(cy1 - cy0, cx1 - cx0):
                    f = cell(cx0 + q[1], cy0 + q[0], clean)
                    had[q] = f
                    f = f or cell(cx0 + q[1], cy0 + q[0])
                    a[q[0] * C:q[0] * C + C, q[1] * C:q[1] * C + C] = \
                        rd(os.path.join(src, f))
                was = a.copy()
                lorien(a, (x * 32 - cx0 * 128) * F, int(y * 32 - cy0 * 128) * F,
                       n * 32, kind, BROWN if o.map == 10 else 1)
                for q, f in had.items():
                    b = np.s_[q[0] * C:q[0] * C + C, q[1] * C:q[1] * C + C]
                    if f and not np.array_equal(a[b], was[b]):
                        wr(os.path.join(out, f), a[b])
            print('map %d: %s at tile %d,%d' % (o.map, kind, x, y))
    for x, y, n, jetty in lying(layout) if o.map not in LISTED else []:
        some = 0
        for name in names:
            cx, cy = (int(v) for v in name.split('_')[:2])
            dx, dy = x * 32 - cx * 128, y * 32 - cy * 128
            if not (-n * 32 < dx < 128 and -80 < dy < 128 + 40):
                continue
            for d in (out, src):    # its specks may be off already
                if os.path.exists(os.path.join(d, name)):
                    a = rd(os.path.join(d, name))
                    break
            up = cell(cx, cy - 1, '_clean' in name) or cell(cx, cy - 1)
            across(a, dx, dy, n * 32, (-15, 0, 48), jetty,
                   rd(os.path.join(src, up)) if up else None)
            wr(os.path.join(out, name), a)
            some += 1
        print('map %d: %s at tile %d,%d (%d pictures)' % (
            o.map, 'jetty' if jetty else 'bridge', x, y, some))


if __name__ == '__main__':
    main()
