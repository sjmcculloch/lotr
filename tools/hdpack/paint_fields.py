#!/usr/bin/env python3
"""Turn the bare sand of the ploughed fields into ploughed earth.

    paint_fields.py --dump <artdump> --hd <hd> --map <0|4|6|10> --out <hd2>
                    [--jobs 8]

The original's fields are a lighter, redder earth than its roads;
paint_map.py and paint_lands.py paint both alike. Here the earth of the
finished cells, plain and _clean, gets brown soil in furrows where the
original has its field colours; the crops, the grass and what lies in shadow
stay. Not twice over the same cells; before whole_map.py. Reads
<hd>/maps/<map>/, writes the cells that change to <hd2>/maps/<map>/.
Needs numpy.
"""
import argparse
import os
import sys
from multiprocessing import Pool

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from paint_map import read_layout  # noqa: E402
from paint_bridges import rd, wr  # noqa: E402
from paint_hills import blur, up  # noqa: E402
from paint_indoor import hf  # noqa: E402

F, C, T, M = 4, 512, 32, 2
FIELD = list(range(434, 455))
# tile set, the original's two field colours, our sand, our soil
KINDS = {'0': ('2', ((120, 64, 24), (140, 84, 36)), (166, 144, 92),
               (136, 101, 64)),
         '6': ('290', ((120, 64, 24), (140, 84, 36)), (167, 145, 93),
               (136, 101, 64)),
         '10': ('322', ((60, 32, 12), (68, 44, 8)), (115, 92, 61),
                (93, 67, 43))}
KINDS['4'] = KINDS['0']
G = {}


def tile(t):
    if t not in G['tiles']:
        a = rd(os.path.join(G['dump'], 'tiles', G['set'], '%d.png' % t))
        a = a[:T, :T, :3]
        G['tiles'][t] = sum((a == c).all(2) for c in G['own']) > 0
    return G['tiles'][t]


def noise(x, y, size, seed):
    """smooth noise, 0..1"""
    u, v = x / size, y / size
    i, j = np.floor(u).astype(np.int64), np.floor(v).astype(np.int64)
    a, b = u - i, v - j
    a, b = a * a * (3 - 2 * a), b * b * (3 - 2 * b)
    return (hf(i, j, seed) * (1 - a) + hf(i + 1, j, seed) * a) * (1 - b) + \
        (hf(i, j + 1, seed) * (1 - a) + hf(i + 1, j + 1, seed) * a) * b


def soil(x, y):
    """furrows from west to east, 9 game pixels apart: light and dark"""
    wave = 5 * noise(x, y * 0, 150, 71) + 5 * noise(x, y, 60, 72)
    p = ((y + wave) / 36.0) % 1.0
    k = 1 + 0.06 * np.sin(p * 2 * np.pi)
    # the furrow is broken up, so that it does not look like boards
    deep = 0.16 * np.clip(2.2 * noise(x, y, 34, 76) - 0.35, 0, 1)
    k = np.where(p > 0.84, k - deep, np.where(p > 0.74, k - deep / 2, k))
    # clods on the ridges, crumbs in the furrows
    c = hf(x // 5, y // 4, 73)
    k = np.where((c > 0.95) & (p < 0.75), k * 1.14, k)
    k = np.where((c < 0.05) & (p < 0.75), k * 0.86, k)
    return k * (0.95 + 0.1 * noise(x, y, 220, 74))


def job(item):
    (cx, cy), names = item
    g = G['grid']
    h, w = g.shape
    t = g[np.clip(np.arange(cy * 4 - M, cy * 4 + 4 + M), 0, h - 1)][
        :, np.clip(np.arange(cx * 4 - M, cx * 4 + 4 + M), 0, w - 1)]
    if not np.isin(t, FIELD).any():
        return 0
    own = np.concatenate([np.concatenate([tile(int(i)) for i in r], 1)
                          for r in t])
    # its tiles and those beside them: some of the field's are not in the list
    near = np.pad(np.isin(t, FIELD), 1)
    near = sum(near[1 + j:near.shape[0] - 1 + j, 1 + i:near.shape[1] - 1 + i]
               for j in (-1, 0, 1) for i in (-1, 0, 1)) > 0
    own &= near.repeat(T, 0).repeat(T, 1)
    y, x = np.mgrid[0:C, 0:C].astype(np.int64)
    x, y = x + cx * C, y + cy * C
    # (the wider one closes the gaps beside the crops)
    dens = up(np.maximum(blur(own, 5), 0.6 * blur(own, 11))) + 0.10 * (noise(x, y, 40, 75) - 0.5)
    field = np.clip((dens - 0.13) / 0.015, 0, 1)
    # not the single spots of it in the grass
    field *= up(blur(own, 24)) > 0.13
    if not field.any():
        return 0
    rim = np.clip((dens - 0.13) / 0.05, 0, 1)       # its edge lies lower
    new = np.array(G['soil'], float) * (soil(x, y) *
                                        (0.78 + 0.22 * rim))[..., None]
    done = 0
    for n in names:
        a = rd(os.path.join(G['src'], n))
        if a.shape != (C, C, 4):
            continue
        p = a[..., :3].astype(float)
        ratio = p / np.array(G['sand'], float)
        # sand, also in shadow: its own hue
        hue = ratio.max(2) - ratio.min(2)
        lum = ratio.mean(2)
        m = np.clip((0.16 * lum - hue) / (0.06 * lum + 0.001), 0, 1) * \
            (lum > 0.3) * field
        q = new * np.clip(lum, 0, 1.1)[..., None]
        q = (p * (1 - m[..., None]) + q * m[..., None] + 0.5)
        q = q.clip(0, 255).astype(np.uint8)
        if (q != a[..., :3]).any():
            a[..., :3] = q
            wr(os.path.join(G['out'], n), a)
            done += 1
    return done


def main():
    p = argparse.ArgumentParser()
    p.add_argument('--dump', required=True)
    p.add_argument('--hd', required=True)
    p.add_argument('--map', required=True, choices=sorted(KINDS))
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
    kind = KINDS[o.map]
    G.update(src=src, out=out, dump=o.dump, tiles={}, set=kind[0],
             own=kind[1], sand=kind[2], soil=kind[3], grid=np.array(
        read_layout(os.path.join(o.dump, 'maps', o.map + '.txt'))[1]))
    with Pool(o.jobs) as pool:
        done = sum(pool.imap_unordered(job, sorted(names.items()), 8))
    print('map %s: %d pictures changed' % (o.map, done))


if __name__ == '__main__':
    main()
