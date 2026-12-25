#!/usr/bin/env python3
"""Paint the dry ditch round Bree and the plank bridge at its west gate.

    paint_ditch.py --dump <artdump> --hd <hd> --out <hd2> [--dirt FILE@W,x,y]

Goes over the finished cells of map 4 (plain and _clean), after
paint_bridges.py and before whole_map.py: paint_map.py takes the ditch, and
the bridge's boards, for road. What is ditch comes from the original's pixels:
the slope has many of its two orange browns, the floor many of its two
darkest; roads have the same colours, so only floor that joins a long slope
counts. Shadows of trees in the _clean cells are kept. Reads <hd>/maps/4/,
writes the cells that change to <hd2>/maps/4/. Needs numpy.
"""
import argparse
import os
import sys
from multiprocessing import Pool

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from paint_map import read_layout, parse_tex, load  # noqa: E402
from paint_indoor import hf, plank  # noqa: E402
from paint_wilds import smooth  # noqa: E402
from paint_bridges import rd, wr, wall, dark, put, INK  # noqa: E402

F, C = 4, 512
# tiles looked at: Bree's wall with some room
X0, Y0, X1, Y1 = 28, 28, 108, 148
RED = [(88, 32, 16), (56, 12, 8), (24, 4, 4), (120, 48, 24), (152, 76, 32),
       (64, 16, 8), (40, 0, 0), (72, 24, 12)]
SLOPE = [(120, 48, 24), (152, 76, 32)]
FLOOR = [(24, 4, 4), (40, 0, 0)]
BOARDS = [(224, 120, 32), (144, 52, 20), (184, 80, 28), (104, 32, 16)]
BRIDGE = (35, 93, 42, 95)       # tiles
LONG = 1500                     # pixels of slope that are a ditch
K = 4                           # pixels to a cell of the coarse masks


G = {}


def box(m, r):
    """mean of m in (2r+1)^2"""
    c = np.pad(m.astype(np.float64), r + 1).cumsum(0).cumsum(1)
    n = 2 * r + 1
    h, w = m.shape
    return ((c[n:, n:] - c[:-n, n:] - c[n:, :-n] + c[:-n, :-n])
            [:-1, :-1][:h, :w]) / float(n * n)


def isin(a, cols):
    v = a[..., 0].astype(int) << 16 | a[..., 1].astype(int) << 8 | a[..., 2]
    return np.isin(v, [r << 16 | g << 8 | b for r, g, b in cols])


def patches(m):
    """the joined patches of a coarse mask, as lists of (y, x)"""
    left = {(int(y), int(x)) for y, x in zip(*np.nonzero(m))}
    while left:
        todo = [left.pop()]
        one = []
        while todo:
            y, x = todo.pop()
            one.append((y, x))
            for q in ((y - 1, x), (y + 1, x), (y, x - 1), (y, x + 1)):
                if q in left:
                    left.discard(q)
                    todo.append(q)
        yield one


def coarse(m, least):
    h, w = m.shape
    return m.reshape(h // K, K, w // K, K).mean((1, 3)) >= least


def fine(points, shape):
    a = np.zeros((shape[0] // K, shape[1] // K), bool)
    if points:
        a[tuple(np.array(points).T)] = True
    return a.repeat(K, 0).repeat(K, 1)


def earth_or(red, both):
    """not the wall, nor grass away from the ditch"""
    return both | (box(red, 2) > 0.3)


def ditch(o):
    """slope, floor of the original picture o"""
    red = isin(o, RED)
    near = np.maximum(box(red, 4), 1e-6)
    earth = near > 0.72
    sl = earth & (box(isin(o, SLOPE), 4) / near > 0.27)
    fl = earth & (box(isin(o, FLOOR), 4) / near > 0.17) & ~sl
    # a slope is long: not the straw of a stable
    long_ = [q for one in patches(coarse(sl, 0.4)) if len(one) * K * K >= LONG
             for q in one]
    keep = sl & fine(long_, sl.shape)
    seed = set(long_)
    joined = [q for one in patches(coarse(sl | fl, 0.4))
              if not seed.isdisjoint(one) for q in one]
    # one piece, with no road between the two nor along the wall's foot
    both = keep | (fl & fine(joined, sl.shape))
    grown = box(both, 9) > 1e-9
    both |= (box(~grown, 9) < 1e-9) & earth_or(red, both)
    lit = box(keep, 5) > box(both & ~keep, 5)
    return both & lit, both & ~lit


def up4(m):
    """a mask four times as large, its edge soft and a little uneven"""
    a = np.kron(m.astype(np.float32), np.ones((F, F), np.float32))
    return box(a, 5)


def job(item):
    """one cell's pictures; how many changed"""
    src, out, tex, pic = G['src'], G['out'], G['tex'], G['pic']
    slope, floor = G['slope'], G['floor']
    bx0, by0, bx1, by1 = G['bridge']
    m = 32                      # game pixels of margin round a cell
    done = 0
    (cx, cy), files = item
    x, y = cx * 128 - X0 * 32, cy * 128 - Y0 * 32
    if x < m or y < m or x + 128 + m > pic.shape[1] \
       or y + 128 + m > pic.shape[0]:
        return 0
    part = np.s_[y - m:y + 128 + m, x - m:x + 128 + m]
    bridge = x < bx1 and x + 128 > bx0 and y < by1 + 8 and y + 128 > by0 - 8
    if not (slope[part].any() or floor[part].any() or bridge):
        return 0
    cut = np.s_[m * F:m * F + C, m * F:m * F + C]
    v, u = np.mgrid[0:C, 0:C]
    ax, ay = u + cx * C, v + cy * C
    # masks, wobbled a little
    s, f = up4(slope[part])[cut], up4(floor[part])[cut]
    wob = 0.22 * (smooth(ax, ay, 22, 91) + 0.5 * smooth(ax, ay, 9, 92))
    all_ = s + f
    inside = all_ + wob > 0.5
    low = (f > 0.02) & (f / np.maximum(all_, 1e-6) + wob > 0.5)
    # how far down: 0 at the lip, 1 at the foot of the slope
    wide_f = box(np.kron(floor[part].astype(np.float32),
                         np.ones((F, F), np.float32)), 26)[cut]
    wide_a = box(np.kron((slope | floor)[part].astype(np.float32),
                         np.ones((F, F), np.float32)), 14)[cut]
    down = np.clip(wide_f * 2, 0, 1)
    dirt = tex[ay % tex.shape[0], ax % tex.shape[1], :3]
    # streaks of earth and lumps
    lump = smooth(ax, ay, 34, 93) * 0.10 + smooth(ax, ay, 11, 94) * 0.10
    run = smooth(ax * 2 + ay, ay * 2 - ax, 15, 95) * 0.12
    # (light from the lower right: the west slope is lit)
    k = 1.0 - 0.26 * down + lump * 0.5 + run * 0.5
    rgb_s = dirt * np.array((0.75, 0.64, 0.54)) * k[..., None]
    rgb_f = dirt * np.array((0.52, 0.44, 0.41)) * \
        (0.96 + lump * 0.7 - 0.16 * np.clip(wide_f * 1.2 - 0.4, 0, 1)
         )[..., None]
    # the shadow the slope's foot and the lip draw
    rgb = np.where(low[..., None], rgb_f, rgb_s)
    foot = np.abs(f / np.maximum(all_, 1e-6) + wob - 0.5) < 0.06
    rgb[foot & (f > 0.02) & (s > 0.02)] *= 0.72
    lip = (all_ + wob < 0.62) & (wide_a < 0.62)
    rgb[lip & ~low] *= 0.66
    for n in files:
        a = rd(os.path.join(src, n))
        old = a.copy()
        if a.shape != (C, C, 4):
            continue
        q = a[..., :3].astype(int)
        # dark red left over from the original at the foot of the wall
        odd = (q[..., 0] < 112) & (q[..., 0] * 10 > q[..., 1] * 17) & \
            (q[..., 0] > q[..., 2] + 14) & (box(np.kron(
                floor[part].astype(np.float32),
                np.ones((F, F), np.float32)), 60)[cut] > 0.01)
        stone = (np.abs(q[..., 0] - q[..., 2]) < 26) & ~odd
        here = (inside & ~stone) | odd
        new = np.where((low | odd)[..., None], rgb_f, rgb)
        plain = n.replace('_clean', '')
        if plain != n and os.path.exists(os.path.join(src, plain)):
            b = rd(os.path.join(src, plain))[..., :3].astype(float)
            ratio = (q.sum(2) + 1.0) / (b.sum(2) + 1.0)
            new = new * np.where(ratio < 0.85, np.maximum(ratio, 0.45),
                                 1.0)[..., None]
        a[here, :3] = np.clip(new[here], 0, 255).astype(np.uint8)
        a[here, 3] = 255
        if bridge:
            paint_bridge(a, (bx0 - x) * F, (by0 - y) * F)
        if (a != old).any():
            wr(os.path.join(out, n), a)
            done += 1
    return done


def main():
    p = argparse.ArgumentParser()
    p.add_argument('--dump', required=True)
    p.add_argument('--hd', required=True)
    p.add_argument('--out', required=True)
    p.add_argument('--dirt', required=True)
    p.add_argument('--jobs', type=int, default=8)
    o = p.parse_args()
    src, out = (os.path.join(d, 'maps', '4') for d in (o.hd, o.out))
    if os.path.realpath(src) == os.path.realpath(out):
        sys.exit('--out must be another folder than --hd')
    grid = read_layout(os.path.join(o.dump, 'maps', '4.txt'))[1]
    tiles = {}

    def tile(t):
        if t not in tiles:
            tiles[t] = rd(os.path.join(o.dump, 'tiles', '2', '%d.png' % t))
        return tiles[t]
    pic = np.concatenate([np.concatenate([tile(grid[y][x])
                                          for x in range(X0, X1)], 1)
                          for y in range(Y0, Y1)])
    slope, floor = ditch(pic)
    bx0, by0, bx1, by1 = [(v - (X0, Y0, X0, Y0)[i]) * 32
                          for i, v in enumerate(BRIDGE)]
    names = {}
    for n in os.listdir(src):
        if n.endswith('.png') and n[0].isdigit():
            names.setdefault(tuple(map(int, n.split('_')[:2])), []).append(n)
    tex = np.array(load(*parse_tex(o.dirt)), float)
    G.update(src=src, out=out, tex=tex, pic=pic, slope=slope, floor=floor,
             bridge=(bx0, by0, bx1, by1))
    with Pool(o.jobs) as pool:
        done = sum(pool.imap_unordered(job, sorted(names.items())))
    print('map 4: %d cells changed' % done)


def paint_bridge(a, x, y):
    """boards from tile corner x, y on, and its two walls; a is one cell"""
    pad = 1024
    big = np.zeros((C + 2 * pad, C + 2 * pad, 4), np.uint8)
    big[pad:pad + C, pad:pad + C] = a
    x, y = x + pad, y + pad
    # in game pixels from the corner, as the original has them
    x0, x1, y0, y1 = x + 19 * F, x + 205 * F, y + 14 * F, y + 65 * F
    dark(big, x0 - 10, x0, y0 + 40, y1 - 40, 0.3)
    put(big, x0 - 3, x1 + 3, y0 - 3, y1 + 3, INK)
    v, u = np.mgrid[y0:y1, x0:x1]
    s, rgb = plank(u - x + 4096, v - y + 4096)
    put(big, x0, x1, y0, y1, s[..., None] * np.array(rgb, float)
        * np.array((1.16, 1.06, 0.98)))
    for e in (x0, x1 - 14):                         # beams across the ends
        v, u = np.mgrid[0:y1 - y0, 0:14]
        t = 0.8 + 0.08 * np.sin(v * 0.05 + u * 0.7)
        t = np.where(u < 2, t * 1.2, np.where(u > 11, t * 0.45, t))
        put(big, e, e + 14, y0, y1, t[..., None] * np.array(rgb, float))
    side = big.transpose(1, 0, 2)                   # its walls lie across
    for t in (y + 1 * F, y + 48 * F):
        k = np.linspace(0, 0.55, 26)[None, :]
        dark(side, t - 26, t, x + 32 * F - 10, x + 190 * F - 8,
             np.minimum(k * 1.6, 0.5))
        wall(side, t, x + 32 * F, x + 190 * F)
    a[:] = big[pad:pad + C, pad:pad + C]


if __name__ == '__main__':
    main()
