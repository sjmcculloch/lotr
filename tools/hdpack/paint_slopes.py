#!/usr/bin/env python3
"""Draw the hills' slopes anew: round and clean, shaded like the trees.

    paint_slopes.py --dump <artdump> --hd <hd> --map <2|4|6|10|12>
                    --out <hd2> [--jobs 8] [--only x0,y0,x1,y1]

paint_hills.py (maps 2, 4) and paint_lands.py (6, 10, 12) make the grass of a
hill lighter and darker as the original's pixels are, whose steps then show as
blurred rags. This takes that away again and shades the grass by the same
light and dark in few even tones with clean edges that end in blades of grass.
Nearly all hills are one of two round ones (MOUNDS), stamped here and there:
those are shaded as the mounds they are, lit from the lower right; what else
there is (the bank of map 2's pond) by the original's pixels, smoothed. Plain and _clean cells; only grass is touched.
Once only over the same cells, after those two and before whole_map.py. Reads
<hd>/maps/<map>/, writes the cells that change to <hd2>/maps/<map>/.
Needs numpy.
"""
import argparse
import os
import sys
from multiprocessing import get_context

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import paint_hills as H  # noqa: E402
import paint_lands as L  # noqa: E402
from paint_bridges import rd, wr  # noqa: E402
from paint_hills import blur, filled, HILL_REF  # noqa: E402
from paint_lands import classes  # noqa: E402
from paint_map import read_layout, REF  # noqa: E402
from paint_wilds import smooth, step  # noqa: E402

F, C, T = 4, 512, 32
M = 3                           # tiles of margin for the new slopes
FLAT = 1.08                     # what both painters make level grass
# the two hills, in tiles; -1: any. Their feet and steps, game pixels
BIG = np.array("""
 -1 -1 -1 611 566 624 625 622 565 -1 -1 -1
 -1 -1 610 609 568 626 627 623 567 560 -1 -1
 606 607 608 -1 -1 -1 -1 -1 559 561 562 -1""".split(), int).reshape(3, 12)
SMALL = np.array("""
 -1 -1 611 566 -1 565 -1 -1
 -1 610 609 568 661 567 560 -1
 606 607 608 -1 -1 559 561 562""".split(), int).reshape(3, 8)
MOUNDS = ((BIG, 192, 158, 170, 156, (0.80, 0.70, 0.36)),
          (SMALL, 128, 126, 128, 120, (0.74, 0.58, 0.16)))
G = {}


def find(grid):
    """x, y, rx, ry (game pixels) and steps of each mound of the map"""
    out = []
    for t, dx, dy, rx, ry, steps in MOUNDS:
        h, w = t.shape
        k = t >= 0
        for y in range(grid.shape[0] - h + 1):
            for x in range(grid.shape[1] - w + 1):
                if (grid[y:y + h, x:x + w] == t)[k].mean() > 0.55:
                    out.append((x * T + dx, y * T + dy, rx, ry, steps))
    return out


def mounds(cx, cy):
    """the grass of the cell on them (1 level ground), how much it is on one"""
    near = [m for m in G['mounds'] if abs(m[0] - cx * 128 - 64) < m[2] + 80
            and abs(m[1] - cy * 128 - 64) < m[3] + 80]
    if not near:
        return 1.0, np.zeros((C, C))
    n = C + 2
    ax, ay = np.meshgrid(np.arange(n) - 1 + cx * C, np.arange(n) - 1 + cy * C)
    x, y = (ax + 0.5) / F, (ay + 0.5) / F
    high, on = np.zeros((n, n)), np.zeros((n, n))
    rag = 0.007 * smooth(ax, ay / 2.5, 6, 5) + 0.022 * smooth(ax, ay, 260, 6)
    for mx, my, rx, ry, steps in near:
        r = np.hypot((x - mx) / rx, (y - my) / ry) + rag
        s0, s1, s2 = steps
        # a steep foot, and two low steps up to the top; pixels high
        h = 26 * (1 - np.clip((r - s0) / (1 - s0), 0, 1)) \
            + 3.2 * (1 - np.clip((r - s1) / 0.045, 0, 1)) \
            + 2.6 * (1 - np.clip((r - s2) / 0.045, 0, 1)) \
            + 5 * np.clip(1 - r, 0, 1)
        # (where two meet, a hollow, not a crease)
        soft = np.clip(0.5 + (h - high) / 8, 0, 1)
        high = high + (h - high) * soft + 4 * soft * (1 - soft) * \
            np.minimum(1, np.minimum(h, high) / 6)
        on = np.maximum(on, step(1.12 - r, 0, 0.06))
    gx = (high[1:-1, 2:] - high[1:-1, :-2]) * F / 2
    gy = (high[2:, 1:-1] - high[:-2, 1:-1]) * F / 2
    # facing the light, -1..1
    face = -(gx * 0.75 + gy * 0.66)
    big = np.hypot(gx, gy)
    cos = face / np.maximum(big, 1e-6)
    foot = step(big, 0.42, 0.5)
    # (the steps have a slope like the foot's, but are low)
    low = np.where(high[1:-1, 1:-1] > 26.2, 0.55, 1.0)
    lit = step(cos, 0.16, 0.20) * 0.13 + step(cos, 0.70, 0.74) * 0.07
    dim = step(-cos, 0.16, 0.20) * 0.17 + step(-cos, 0.70, 0.74) * 0.09
    out = 1 + foot * low * (lit - dim)
    # the crown a little in the light, away from it a little darker
    out *= 1 + 0.10 * np.clip(face, -0.4, 0.4) * (1 - foot)
    return out, on[1:-1, 1:-1]


def old(cx, cy):
    """what the grass of the cell was multiplied with, and how much of the
    new belongs there: grass * (rest + on * slope)"""
    if G['map'] in ('2', '4'):
        k = H.shade(cx, cy)
        if k is None:
            return None
        return k, H.LAST
    t, s = L.W.window(cx, cy, L.tile)
    hill = L.up(blur(L.W.spread(L.HILLS, t), 4))
    if hill.max() < 0.01:
        return None
    lum = 0.3 * s[..., 0] + 0.59 * s[..., 1] + 0.11 * s[..., 2]
    ws = np.array([L.up(blur(m, 3)) for m in classes(s)])
    tot = np.maximum(ws.sum(0), 1e-3)
    ref = sum(ws[i] * REF[i] for i in range(4)) / tot
    shade = np.clip((np.maximum(L.up(blur(lum, 5)), 1) /
                     np.maximum(ref * tot, 1)) ** 0.25, 0.8, 1.08)
    slope = np.log(np.maximum(L.up(blur(blur(lum, 2), 2)), 1) / HILL_REF)
    slope = np.sign(slope) * np.maximum(0, abs(slope) - 0.09)
    slope = np.clip(FLAT * np.exp(0.9 * slope), 0.5, 1.38)
    return shade + (slope - shade) * hill, (shade * (1 - hill), hill)


def up(a):
    g = (np.arange(C) + 0.5) / F - 0.5 + M * T
    i = np.floor(g).astype(int)
    f = g - i
    rows = a[i] * (1 - f)[:, None] + a[i + 1] * f[:, None]
    return rows[:, i] * (1 - f) + rows[:, i + 1] * f


def slopes(cx, cy):
    """the new shading of the cell's grass, 1 where it is level"""
    g = G['grid']
    h, w = g.shape
    t = g[np.clip(np.arange(cy * 4 - M, cy * 4 + 4 + M), 0, h - 1)][
        :, np.clip(np.arange(cx * 4 - M, cx * 4 + 4 + M), 0, w - 1)]
    s = np.concatenate([np.concatenate([G['tile'](int(i)) for i in r], 1)
                        for r in t])
    lum = 0.3 * s[..., 0] + 0.59 * s[..., 1] + 0.11 * s[..., 2]
    grass, _, leaf, _ = classes(s)
    m = grass & (blur(leaf, 5) < 0.02)
    v = np.log(np.maximum(filled(lum, m, 2), 1) / HILL_REF)
    hill = np.isin(t, list(H.SLOPES)).repeat(T, 0).repeat(T, 1)
    v = v * np.clip(blur(hill, 5) * 2, 0, 1)
    wide = blur(blur(blur(v, 5), 5), 5)     # the foot of the hill
    thin = blur(blur(blur(v, 2), 2), 1)     # its steps
    ax, ay = np.meshgrid(np.arange(C) + cx * C, np.arange(C) + cy * C)
    # the edge in blades of grass: up and down in tufts
    rag = 0.022 * smooth(ax, ay / 2.5, 5, 5) + 0.02 * smooth(ax, ay, 40, 6)
    # (in blades: each strip of pixels a little higher or lower)
    tuft = smooth(ax, ay / 4, 5, 7)
    yy = np.clip(np.arange(C)[:, None] + np.round(9 * tuft).astype(int), 0,
                 C - 1)
    a, b = (np.take_along_axis(up(v), yy, 0) for v in (wide, thin))
    out = np.ones((C, C))
    # the steps higher up: faint
    out *= 1 + 0.09 * step(b + rag, 0.10, 0.15)
    out *= 1 - 0.12 * step(-b + rag, 0.10, 0.15)
    lit = step(a + rag, 0.13, 0.145)
    dim = step(-a + rag, 0.13, 0.145)
    # the lit side: brightest where it faces the light, in two tones
    out = out * (1 - lit) + lit * (1.12 + 0.07 * step(a + rag, 0.26, 0.285))
    out = out * (1 - dim) + dim * (0.80 - 0.09 * step(-a + rag, 0.28, 0.305))
    # and strokes of grass over both, as the mounds have
    blade = smooth(ax, ay / 2.5, 6, 5) - smooth(ax + 3, ay / 2.5, 6, 5)
    return out * (1 + 0.07 * (step(blade, 0.3, 0.45) - step(-blade, 0.3, 0.45))
                  * (lit + dim))


def job(item):
    (cx, cy), names = item
    k = old(cx, cy)
    round_, mound = mounds(cx, cy)
    if k is None and not mound.any():
        return 0
    k, (rest, on) = k or (1.0, (1.0, 0.0))
    other = slopes(cx, cy) if (mound < 1).any() and np.any(on) else 1.0
    ratio = (rest + on * FLAT * (1 + (other - 1) * (1 - mound))) * \
        (1 + (round_ - 1) * mound) / np.maximum(k, 0.1)
    if abs(ratio - 1).max() < 0.004:
        return 0
    done = 0
    for n in names:
        a = rd(os.path.join(G['src'], n))
        if a.shape != (C, C, 4):
            continue
        p = a[..., :3].astype(float)
        if G['map'] == '10':
            green = np.clip((p[..., 1] - p[..., 0] * 1.5) /
                            (0.15 * p[..., 1] + 1), 0, 1)
        else:
            green = np.clip((p[..., 1] - p[..., 0] * 1.06) /
                            (0.12 * p[..., 1] + 1), 0, 1)
            green *= np.clip((p[..., 0] - p[..., 2] * 1.15) /
                             (0.15 * p[..., 0] + 1), 0, 1)
        q = p * (1 + (ratio - 1) * green)[..., None]
        q = np.clip(q + 0.5, 0, 255).astype(np.uint8)
        if (q != a[..., :3]).any():
            a[..., :3] = q
            wr(os.path.join(G['out'], n), a)
            done += 1
    return done


def main():
    p = argparse.ArgumentParser()
    for n in ('dump', 'hd', 'out'):
        p.add_argument('--' + n, required=True)
    p.add_argument('--map', required=True, choices=('2', '4', '6', '10', '12'))
    p.add_argument('--jobs', type=int, default=8)
    p.add_argument('--only')
    o = p.parse_args()
    src, out = (os.path.join(d, 'maps', o.map) for d in (o.hd, o.out))
    if os.path.realpath(src) == os.path.realpath(out):
        sys.exit('--out must be another folder than --hd')
    names = {}
    for n in sorted(os.listdir(src)):
        if n.endswith('.png') and n[0].isdigit():
            names.setdefault(tuple(map(int, n.split('_')[:2])), []).append(n)
    if o.only:
        b = list(map(int, o.only.split(',')))
        names = {c: v for c, v in names.items()
                 if b[0] <= c[0] <= b[2] and b[1] <= c[1] <= b[3]}
    grid = np.array(read_layout(os.path.join(o.dump, 'maps',
                                             o.map + '.txt'))[1])
    G.update(map=o.map, src=src, out=out, grid=grid, mounds=find(grid))
    if o.map in ('2', '4'):
        H.G.update(dump=o.dump, tiles={}, grid=grid)
        G['tile'] = H.tile
    else:
        tset = L.SET_OF[o.map]
        L.init({'dump': o.dump, 'set': tset, 'grid': grid, 'tone': 0.66,
                'tex': [np.zeros((8, 8, 3))] * 3, 'wood': 0.8, 'out': out})
        G['tile'] = lambda i: L.tile(i)[:T, :T, :3].astype(int)
    with get_context('fork').Pool(o.jobs) as pool:
        done = sum(pool.imap_unordered(job, sorted(names.items()), 8))
    print('map %s: %d mounds, %d pictures changed' %
          (o.map, len(G['mounds']), done))


if __name__ == '__main__':
    main()
