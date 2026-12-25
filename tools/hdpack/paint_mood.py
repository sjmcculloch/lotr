#!/usr/bin/env python3
"""Dol Guldur in colours of its own: sick and grey outside, the more so the
nearer the great fortress; inside dark violet walls on greenish stone (it has
Moria's drawings, and looked just like it).

    paint_mood.py --dump <artdump> --hd <hd> --map 12|13 --out <hd2>
                  [--jobs 8] [--only x0,y0,x1,y1]

Only colours change, and the shape of the ground for patches of dead grass.
Goes over the finished cells (plain and _clean), water.png and the pictures of
the props (sizes.txt stays right); once only, after all others, then
whole_map.py. Needs numpy.
"""
import argparse
import os
import shutil
import sys
from multiprocessing import get_context

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from paint_bridges import rd, wr  # noqa: E402
from paint_indoor import vnoise  # noqa: E402

C = 512
FORT = (35 * 128, 2 * 128, 47.5 * 128, 14.5 * 128)      # map pixels
LUM = np.array((0.30, 0.59, 0.11))
G = {}


def step(x, a, b):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def gloom(x, y):
    """how sick the land is there (map pixels), 0..1"""
    dx = np.maximum(np.maximum(FORT[0] - x, x - FORT[2]), 0)
    dy = np.maximum(np.maximum(FORT[1] - y, y - FORT[3]), 0)
    return 0.50 + 0.50 * np.exp(-(np.hypot(dx, dy) / 2600.0) ** 2)


def outside(rgb, k, dead=None):
    """k: gloom; dead: where the grass is (0..1), None on props"""
    r, g, b = rgb[..., 0], rgb[..., 1], rgb[..., 2]
    lum = rgb @ LUM
    if dead is not None:
        grass = step(g - np.maximum(r, b), 14, 40) * (g > 60)
        m = (grass * dead)[..., None]
        dry = (lum * 0.98)[..., None] * np.array((1.10, 0.95, 0.62))
        rgb = rgb + (dry - rgb) * m
        lum = rgb @ LUM
    k = np.asarray(k)[..., None] if np.ndim(k) else k
    grey = lum[..., None] * np.array((0.98, 1.00, 0.86))
    out = rgb + (grey - rgb) * 0.54 * k
    return out * (1 - 0.30 * k)


def inside(rgb):
    r, g, b = rgb[..., 0], rgb[..., 1], rgb[..., 2]
    lum = rgb @ LUM
    # the walls' green, and what is greyish blue: floor and rock
    wall = step(g - np.maximum(r, b), 3, 16)[..., None]
    sat = rgb.max(-1) - rgb.min(-1)
    stone = (step(b - r, -6, 4) * (1 - step(sat, 40, 60)))[..., None] * \
        (1 - wall)
    iron = (np.power(np.maximum(lum, 0) / 255.0, 1.35) * 255)[..., None] * \
        np.array((0.98, 0.91, 1.04))
    floor = (lum * 0.90)[..., None] * np.array((0.86, 1.04, 0.90))
    out = rgb * (1 - 0.08 * (1 - wall - stone))
    # firelight fading out on the stone: brown, not purple
    faint = (r > b - 6) & (sat < 45)
    out[..., 2] = np.where(faint, np.minimum(out[..., 2], g * 0.80),
                           out[..., 2])
    out[..., 1] = np.where(faint, np.maximum(out[..., 1], lum * 0.86),
                           out[..., 1])
    return out * (1 - wall - stone) + iron * wall + floor * stone


def cell(item):
    n, cx, cy = item
    a = rd(os.path.join(G['src'], n))
    rgb = a[..., :3].astype(float)
    if G['map'] == '13':
        new = inside(rgb)
    else:
        ax, ay = np.meshgrid(np.arange(C, dtype=np.int64) + cx * C,
                             np.arange(C, dtype=np.int64) + cy * C)
        k = gloom(ax / 4.0, ay / 4.0)
        # dead patches: ragged, along the blades
        v = 0.55 * vnoise(ax, ay, 420, 121) + 0.27 * vnoise(ax, ay, 130, 122) \
            + 0.10 * vnoise(ax, ay, 34, 123) + \
            0.08 * vnoise(ax * 3, ay, 13, 124)
        dead = step(v + 0.10 * (k - 0.5), 0.545, 0.575) * (0.35 + 0.45 * k)
        new = outside(rgb, k, dead)
    q = a.copy()
    q[..., :3] = new.clip(0, 255).round()
    q[a[..., 3] == 0] = a[a[..., 3] == 0]
    wr(os.path.join(G['out'], n), q)
    return 1


def prop(item):
    n, k = item
    a = rd(os.path.join(G['psrc'], n))
    rgb = a[..., :3].astype(float)
    new = inside(rgb) if G['map'] == '13' else outside(rgb, k)
    q = a.copy()
    q[..., :3] = new.clip(0, 255).round()
    wr(os.path.join(G['pout'], n), q)
    return 1


def main():
    p = argparse.ArgumentParser()
    for n in ('hd', 'out'):
        p.add_argument('--' + n, required=True)
    p.add_argument('--dump')
    p.add_argument('--map', required=True, choices=('12', '13'))
    p.add_argument('--jobs', type=int, default=8)
    p.add_argument('--only', help='x0,y0,x1,y1: these cells, no props')
    p.add_argument('--part', default='0/1', help='i/n: a share of the work')
    o = p.parse_args()
    src, out = (os.path.join(d, 'maps', o.map) for d in (o.hd, o.out))
    psrc, pout = (os.path.join(d, 'props', o.map) for d in (o.hd, o.out))
    if os.path.realpath(src) == os.path.realpath(out):
        sys.exit('--out must be another folder than --hd')
    box = [int(v) for v in o.only.split(',')] if o.only else (0, 0, 63, 63)
    i, n = map(int, o.part.split('/'))
    cells = []
    for f in sorted(os.listdir(src)):
        if f.endswith('.png') and f[0].isdigit():
            x, y = map(int, f.split('_')[:2])
            if box[0] <= x <= box[2] and box[1] <= y <= box[3]:
                cells.append((f, x, y))
    # a picture's place: where it stands, or the middle of its places
    files, at = {}, {}
    with open(os.path.join(psrc, 'props.txt')) as f:
        for w in map(str.split, f):
            if w[:1] == ['image']:
                files[w[1]] = w[2]
            elif w[:1] == ['prop']:
                at.setdefault(files[w[1]], []).append(
                    float(gloom(float(w[2]), float(w[3]))))
    props = [] if o.only else [
        (f, float(np.mean(at.get(f, [0.7])))) for f in
        sorted(set(files.values()))]
    G.update(map=o.map, src=src, out=out, psrc=psrc, pout=pout)
    os.makedirs(out, exist_ok=True)
    os.makedirs(pout, exist_ok=True)
    with get_context('fork').Pool(o.jobs) as pool:
        a = sum(pool.imap_unordered(cell, cells[i::n], 8))
        b = sum(pool.imap_unordered(prop, props[i::n], 16))
    water = os.path.join(src, 'water.png')
    if i == 0 and o.map == '12' and os.path.exists(water):
        q = rd(water)
        q[..., :3] = outside(q[..., :3].astype(float), 0.55).clip(0, 255)
        wr(os.path.join(out, 'water.png'), q)
    if i == 0 and not o.only:
        for f in ('props.txt', 'walk.txt'):
            if os.path.exists(os.path.join(psrc, f)):
                shutil.copy(os.path.join(psrc, f), os.path.join(pout, f))
    print('map %s: %d cells, %d props' % (o.map, a, b))


if __name__ == '__main__':
    main()
