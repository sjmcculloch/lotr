#!/usr/bin/env python3
"""Give the hills of maps 2 and 4 their slopes back.

    paint_hills.py --dump <artdump> --hd <hd> --map <2|4> --out <hd2>
                   [--jobs 8]

paint_map.py paints a hill as flat grass; paint_lands.py, which did maps 6 and
12, shades its grass by the original's light and dark. This does the same to
the finished cells, plain and _clean: grass is made lighter or darker, nothing
else is touched. Under and close to trees and bushes, whose crowns and shadows
have a light of their own, the slope is carried on from beside them. After
paint_houses.py, before whole_map.py; not twice over the same cells. Reads
<hd>/maps/<map>/, writes the cells that change to <hd2>/maps/<map>/.
Needs numpy.
"""
import argparse
import os
import sys
from multiprocessing import Pool

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from paint_map import read_layout, REF  # noqa: E402
from paint_bridges import rd, wr  # noqa: E402
from paint_lands import HILLS, HILL_REF, classes  # noqa: E402
from paint_wilds import ids  # noqa: E402

F, C, T = 4, 512, 32
# also the straight pieces of the ring round map 2's pond, and its inner ring
SLOPES = HILLS | ids((674, 679), 713, (744, 761), 783, (789, 793), 840, 841,
                     910, 911, 927, (989, 1034))
M = 2                           # tiles of margin round a cell
G = {}
LAST = None


def blur(m, r):
    """mean of m within r pixels each way, its edge carried on"""
    c = np.pad(m.astype(np.float64), r + 1, mode='edge')
    c = c.cumsum(0).cumsum(1)
    n = 2 * r + 1
    return ((c[n:, n:] - c[:-n, n:] - c[n:, :-n] + c[:-n, :-n]) /
            n ** 2)[:m.shape[0], :m.shape[1]]


def tile(t):
    if t not in G['tiles']:
        G['tiles'][t] = rd(os.path.join(G['dump'], 'tiles', '2',
                                        '%d.png' % t))[:T, :T, :3].astype(int)
    return G['tiles'][t]


def up(a):
    """the cell's part of game pixels a, four times as large, bilinear"""
    g = (np.arange(C) + 0.5) / F - 0.5 + M * T
    i = np.floor(g).astype(int)
    f = g - i
    rows = a[i] * (1 - f)[:, None] + a[i + 1] * f[:, None]
    return rows[:, i] * (1 - f) + rows[:, i + 1] * f


def filled(lum, m, r):
    """lum blurred, of the pixels m only; where they are few, from farther"""
    out = None
    for k in (r, 3 * r, 8 * r, 16 * r):
        n = blur(m, k)
        v = blur(np.where(m, lum, 0), k) / np.maximum(n, 1e-6)
        if out is None:
            out, sure = v, np.clip(n / 0.35, 0, 1)
        else:
            w = np.clip(n / 0.2, 0, 1) * (1 - sure)
            out, sure = (out * sure + v * w) / np.maximum(sure + w, 1e-6), \
                sure + w
    return np.where(sure > 0.01, out, HILL_REF)


def shade(cx, cy):
    """what to multiply the grass of the cell with, None if no hill is near"""
    g = G['grid']
    h, w = g.shape
    t = g[np.clip(np.arange(cy * 4 - M, cy * 4 + 4 + M), 0, h - 1)][
        :, np.clip(np.arange(cx * 4 - M, cx * 4 + 4 + M), 0, w - 1)]
    hill = np.isin(t, list(SLOPES))
    if not hill[M - 1:-M + 1, M - 1:-M + 1].any():
        return None
    s = np.concatenate([np.concatenate([tile(int(i)) for i in r], 1)
                        for r in t])
    lum = 0.3 * s[..., 0] + 0.59 * s[..., 1] + 0.11 * s[..., 2]
    grass, _, leaf, _ = classes(s)
    m = grass & (blur(leaf, 5) < 0.02)
    lum2 = filled(lum, m, 2)
    slope = np.log(np.maximum(up(blur(lum2, 2)), 1) / HILL_REF)
    slope = np.sign(slope) * np.maximum(0, abs(slope) - 0.09)
    slope = np.clip(1.08 * np.exp(0.9 * slope), 0.5, 1.38)
    # what paint_map.py had made of it
    was = np.clip((np.maximum(up(filled(lum, m, 5)), 1) / REF[0]) ** 0.25,
                  0.8, 1.08)
    on = up(blur(hill.repeat(T, 0).repeat(T, 1), 4))
    global LAST                 # for paint_slopes.py: the rest, and what of
    LAST = 1 - on, on / was     # it is the slope's
    return 1 + (slope / was - 1) * on


def job(item):
    (cx, cy), names = item
    k = shade(cx, cy)
    if k is None:
        return 0
    done = 0
    for n in names:
        a = rd(os.path.join(G['src'], n))
        if a.shape != (C, C, 4):
            continue
        p = a[..., :3].astype(float)
        # grass, by its green, softly; not trees' crowns, which are bluer
        green = np.clip((p[..., 1] - p[..., 0] * 1.06) /
                        (0.12 * p[..., 1] + 1), 0, 1)
        green *= np.clip((p[..., 0] - p[..., 2] * 1.15) /
                         (0.15 * p[..., 0] + 1), 0, 1)
        q = p * (1 + (k - 1) * green)[..., None]
        q = np.clip(q + 0.5, 0, 255).astype(np.uint8)
        if (q != a[..., :3]).any():
            a[..., :3] = q
            wr(os.path.join(G['out'], n), a)
            done += 1
    return done


def main():
    p = argparse.ArgumentParser()
    p.add_argument('--dump', required=True)
    p.add_argument('--hd', required=True)
    p.add_argument('--map', required=True, choices=('2', '4'))
    p.add_argument('--out', required=True)
    p.add_argument('--jobs', type=int, default=8)
    o = p.parse_args()
    src, out = (os.path.join(d, 'maps', o.map) for d in (o.hd, o.out))
    if os.path.realpath(src) == os.path.realpath(out):
        sys.exit('--out must be another folder than --hd')
    names = {}
    for n in sorted(os.listdir(src)):
        if n.endswith('.png') and n[0].isdigit():
            names.setdefault(tuple(map(int, n.split('_')[:2])), []).append(n)
    G.update(src=src, out=out, dump=o.dump, tiles={}, grid=np.array(
        read_layout(os.path.join(o.dump, 'maps', o.map + '.txt'))[1]))
    with Pool(o.jobs) as pool:
        done = sum(pool.imap_unordered(job, sorted(names.items()), 8))
    print('map %s: %d pictures changed' % (o.map, done))


if __name__ == '__main__':
    main()
