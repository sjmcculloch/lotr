#!/usr/bin/env python3
"""Grass and dirt roads without repetition, over the finished cells of the
outdoor maps drawn with set 2's colours.

    paint_ground.py --hd <hd> --map 0 --dump <artdump> --out <hd2>
                    [--plain] [--only x0,y0,x1,y1] [--jobs 6]

The painted ground (paint_map.py) is one texture of 32 game pixels over and
over, with the original's one bare spot, one tuft and one lump of road edge.
Here every pixel of grass and dirt is laid anew: tufts of many shapes strewn
thick and thin, bare spots each of its own shape, road edges that wander,
pebbles. Kept: where the roads are, the shadows of trees and houses, all that
is not ground. Everything is a function of the place on the map, so cells
join. Works on the cells as shown (_clean where there is one);
a second time with --plain for the others. Once only over the same cells,
last but whole_map.py. Needs numpy and ffmpeg.
"""
import argparse
import os
import subprocess
import sys
import tempfile
from multiprocessing import get_context

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from paint_bridges import wr  # noqa: E402
from paint_indoor import hf  # noqa: E402
from paint_map import read_layout  # noqa: E402

C = 512
EDGE = 288
TILE = 128
FIELD = list(range(434, 455))
STRAW = [401, 402, 403, 404, 405, 406, 407, 408, 948]
G = {}
ONE = np.float32(1)
LUM = np.array((0.30, 0.59, 0.11))
GRASS = np.array((104.0, 155.0, 28.0))
DIRT = np.array((160.0, 141.0, 90.0))


def noise(x, y, size, seed):
    """paint_indoor's vnoise, its numbers looked up in a table"""
    x, y = x / np.float32(size), y / np.float32(size)
    i, j = np.floor(x), np.floor(y)
    x, y = x - i, y - j
    x, y = x * x * (3 - 2 * x), y * y * (3 - 2 * y)
    i, j = i.astype(np.int32), j.astype(np.int32)
    i0, j0, wide = i.min(), j.min(), i.max() - i.min() + 2
    v, u = np.mgrid[j0:j.max() + 2, i0:i0 + wide].astype(np.int64)
    t = hf(u, v, seed).astype(np.float32).ravel()
    at = (j - j0) * wide + (i - i0)
    a, b = t[at], t[at + wide]
    a += (t[at + 1] - a) * x
    b += (t[at + wide + 1] - b) * x
    return a + (b - a) * y


def step(x, a, b):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def most(a, r):
    """the largest within r pixels each way"""
    for ax in (0, 1):
        n = 1
        while n < 2 * r + 1:
            s = min(n, 2 * r + 1 - n)
            b = np.full_like(a, -1e9)
            if ax:
                b[:, :-s] = a[:, s:]
            else:
                b[:-s] = a[s:]
            a = np.maximum(a, b)
            n += s
        b = np.full_like(a, -1e9)
        if ax:
            b[:, r:] = a[:, :-r]
        else:
            b[r:] = a[:-r]
        a = b
    return a


def least(a, r):
    return -most(-a, r)


def blur(a, r):
    """mean within r pixels each way, the edge carried on"""
    n = 2 * r + 1
    for _ in (0, 1):                # rows, then turned, columns
        c = np.pad(a, ((0, 0), (r + 1, r)), mode='edge').cumsum(
            1, dtype=np.float64)
        a = ((c[:, n:] - c[:, :-n]) / n).astype(np.float32).T
    return a


def closed(a, r):
    return least(most(a, r), r)


# ---- small things, drawn once and strewn ----------------------------------

def tuft(seed, blades, height, spread):
    """rgba 0..1 of a tuft; it stands on the middle of its lowest row"""
    k = 4
    h, w = int(height * 1.25) + 4, int(spread + height * 1.3) + 6
    rgb = np.zeros((h * k, w * k, 3))
    al = np.zeros((h * k, w * k))
    yy, xx = np.mgrid[:h * k, :w * k]
    r = np.random.RandomState(seed)
    tones = np.array(((58, 108, 20), (76, 128, 22), (90, 144, 25),
                      (130, 180, 46)), float)
    order = sorted(range(blades), key=lambda i: r.rand())
    for n, i in enumerate(order):
        u = (i + 0.5) / blades * 2 - 1 + r.uniform(-.2, .2)
        x0 = w / 2.0 + u * spread / 2.0
        ln = height * (1 - 0.35 * abs(u)) * r.uniform(.7, 1.1)
        lean = u * height * 0.55 + r.uniform(-.15, .15) * height
        c = tones[min(3, int(n * 4.0 / blades))] * r.uniform(.94, 1.06)
        for t in np.linspace(0, 1, int(ln * 2.2) + 2):
            x = (x0 + lean * t * t) * k
            y = (h - 2 - ln * (t - .12 * t * t)) * k
            wd = (1.75 * (1 - t) + .45) * k
            y0, y1 = int(max(0, y - wd)), int(y + wd + 2)
            q0, q1 = int(max(0, x - wd)), int(x + wd + 2)
            m = (xx[y0:y1, q0:q1] - x) ** 2 + \
                (yy[y0:y1, q0:q1] - y) ** 2 <= wd * wd
            rgb[y0:y1, q0:q1][m] = c * (0.80 + 0.28 * t)
            al[y0:y1, q0:q1][m] = 1
    a = al.reshape(h, k, w, k).mean((1, 3))
    p = (rgb * al[..., None]).reshape(h, k, w, k, 3).mean((1, 3))
    return np.dstack([p / np.maximum(a, 1e-6)[..., None], a])


def pebble(seed, size):
    k = 4
    n = int(size * 3) + 6
    r = np.random.RandomState(seed)
    y, x = (np.mgrid[:n * k, :n * k] + .5) / k - n / 2.0
    a = r.uniform(0, np.pi)
    u, v = x * np.cos(a) + y * np.sin(a), y * np.cos(a) - x * np.sin(a)
    f = r.uniform(.62, .95)
    d = np.sqrt(u * u + (v / f) ** 2) + \
        .12 * size * np.sin(3 * np.arctan2(v, u) + r.uniform(0, 6))
    e = np.sqrt((u + 0) ** 2 + (v / f) ** 2)
    body = np.array(((139, 126, 96), (152, 134, 98), (128, 118, 96),
                     (170, 152, 108))[r.randint(4)], float)
    lit = np.clip(.95 + .30 * (x + y) / size / 1.4, .62, 1.22)
    rgb = body * lit[..., None]
    rim = (d > size - 1.1)[..., None]
    rgb = np.where(rim, body * .60, rgb)
    al = (d <= size) * 1.0
    # its shadow, away from the light, up and left
    sh = np.hypot(x + size * .35, y + size * .35) <= size * .95
    rgb = np.where(al[..., None] > 0, rgb, (92.0, 76.0, 46.0))
    al = np.maximum(al, sh * .45)
    del e
    p = (rgb * al[..., None]).reshape(n, k, n, k, 3).mean((1, 3))
    a = al.reshape(n, k, n, k).mean((1, 3))
    return np.dstack([p / np.maximum(a, 1e-6)[..., None], a])


def put(rgb, s, x, y):
    """s with its middle at x and its foot at y"""
    h, w = s.shape[:2]
    x0, y0 = int(x) - w // 2, int(y) - h
    a0, b0 = max(0, -x0), max(0, -y0)
    a1, b1 = min(w, rgb.shape[1] - x0), min(h, rgb.shape[0] - y0)
    if a1 <= a0 or b1 <= b0:
        return
    s = s[b0:b1, a0:a1]
    d = rgb[y0 + b0:y0 + b1, x0 + a0:x0 + a1]
    d += (s[..., :3] - d) * s[..., 3:]


def strewn(ox, oy, w, h, gap, seed, chance):
    """places on a jittered grid; chance(x, y) of window places"""
    i = np.arange(ox // gap - 1, (ox + w) // gap + 2)
    j = np.arange(oy // gap - 1, (oy + h) // gap + 2)
    i, j = [v.ravel().astype(np.int64) for v in np.meshgrid(i, j)]
    x = (i + hf(i, j, seed)) * gap - ox
    y = (j + hf(i, j, seed + 1)) * gap - oy
    ok = hf(i, j, seed + 2) < chance(
        np.clip(x, 0, w - 1).astype(int), np.clip(y, 0, h - 1).astype(int))
    x, y, p = x[ok], y[ok], hf(i, j, seed + 3)[ok]
    o = np.argsort(y, kind='stable')
    return x[o], y[o], p[o]


# ---- the ground -----------------------------------------------------------

def kept(rgb, ox, oy):
    """what looks like ground but is a ploughed field or straw"""
    h, w = rgb.shape[:2]
    ty = np.clip(np.arange(oy, oy + h) // TILE, 0, len(G['tiles']) - 1)
    tx = np.clip(np.arange(ox, ox + w) // TILE, 0, len(G['tiles'][0]) - 1)
    t = G['tiles'][ty[:, None], tx[None]]
    r, g, b = rgb[..., 0], rgb[..., 1], rgb[..., 2]
    field = np.isin(t, FIELD)
    if field.any():
        soil = field & (r > g * 1.27) & (b < g * .76) & (b > g * .45)
        soil = least(most(soil * ONE, 22), 21) > .5
        field = soil & (most(field * ONE, 2) > .5)
    return field | np.isin(t, STRAW)


def ground(rgb, alpha, ox, oy):
    """rgb (float) of a piece of map whose corner is at ox, oy"""
    h, w = alpha.shape
    r, g, b = rgb[..., 0], rgb[..., 1], rgb[..., 2]
    green = (g > r * 1.22) & (r > g * .42) & (b < g * .35)
    brown = (r > g * 1.03) & (r < g * 1.32) & (b > g * .46) & (b < g * .80)
    field = kept(rgb, ox, oy)
    not_ours = field | (alpha == 0)
    # the original's in-between colours, where grass meets dirt
    olive = (r > g * .80) & (r <= g * 1.05) & (b < g * .74)
    olive &= blur((green | brown) * ONE, 10) > .5
    brown |= olive & (r > g * .93)
    on = (green | brown | olive) & ~not_ours
    # dark dots too, but not pebbles
    dots = (closed(on * ONE, 3) > .5) & (
        (b < r * .82) | (blur(green * ONE, 6) > .6))
    on = (on | dots) & ~not_ours
    # not a lamp's or a hearth's light, nor what stands on its mantelpiece
    flame = most(((r > 205) & (r > b + 40) & (alpha > 0)) * ONE, 70) > .5
    on &= ~flame | (most(least(on * ONE, 12), 14) > .5)
    on &= blur(on * ONE, 40) > .22
    lum = (rgb @ LUM).astype(np.float32)
    # shadows: what is dark over more than a tuft's or a rim's width
    s = np.where(on, lum / np.where(brown, DIRT @ LUM, GRASS @ LUM), 0)
    s3 = closed(s, 3)
    s9 = closed(s, 9)
    wall = blur(ONE - (on | field), 12) > .02
    core = most(least(((s3 < .63) & on) * ONE, 7), 7) > .5
    near = most(core * ONE, 16) > .5                    # with thin roots
    far = most(core * ONE, 48) > .5                     # soft edges
    sh = np.where(near | wall, s3, np.where(far, s9, 1))
    sh = np.where(sh > .90, 1, np.where(sh > .8, 1 - (.90 - sh) * 2, sh))
    sh = blur(sh, 1)
    ax, ay = np.meshgrid(np.arange(w, dtype=np.int64) + ox,
                         np.arange(h, dtype=np.int64) + oy)

    fx, fy = ax.astype(np.float32), ay.astype(np.float32)

    def n(size, seed):
        # each turned another way, or their squares show
        a = seed * 2.399
        c, q = np.float32(np.cos(a)), np.float32(np.sin(a))
        return noise(fx * c - fy * q, fx * q + fy * c, size, seed) - .5

    # how far into the dirt (pixels; less than 0: grass)
    def share(m, a, b):
        return blur(blur(m * on, a), b) / np.maximum(
            blur(blur(on * ONE, a), b), .02)

    road = share(brown, 24, 20) > .5            # without the bare spots
    f = share(road, 30, 24)
    d = (f - .5) * 130 + 44 * n(120, 301) + 24 * n(43, 302) + 13 * n(16, 303)
    # no crumbs of grass on the road
    crumb = (d < 0) & (most(least((d < 0) * ONE, 14), 20) < .5)
    d = np.where(most(crumb * ONE, 18) > .5, np.maximum(d, 16), d)
    gap = 210
    i = np.arange(ox // gap - 1, (ox + w) // gap + 2)
    j = np.arange(oy // gap - 1, (oy + h) // gap + 2)
    wob = 26 * n(30, 311) + 12 * n(12, 312)
    for ii in i:
        for jj in j:
            q = [float(hf(np.int64(ii), np.int64(jj), 320 + k))
                 for k in range(6)]
            if q[0] > .30:
                continue
            x, y = (ii + q[1]) * gap - ox, (jj + q[2]) * gap - oy
            if not (0 <= x < w and 0 <= y < h) or sh[int(y), int(x)] < .8:
                continue
            size, flat = 12 + 26 * q[3] ** 1.5, .55 + .4 * q[4]
            x0, x1 = max(0, int(x - 90)), min(w, int(x + 90))
            y0, y1 = max(0, int(y - 90)), min(h, int(y + 90))
            if x0 >= x1 or y0 >= y1:
                continue
            u, v = ax[y0:y1, x0:x1] - ox - x, ay[y0:y1, x0:x1] - oy - y
            t = (q[5] - .5) * 1.6
            u, v = u + v * t, v / flat
            d[y0:y1, x0:x1] = np.maximum(
                d[y0:y1, x0:x1], size - np.hypot(u, v) + wob[y0:y1, x0:x1])
    d = d + 8 * n(6, 304)

    # grass: three greens in ragged patches
    rag = .10 * n(5, 331) + .10 * n(13, 332)
    t = .5 + .75 * n(560, 333) + .55 * n(170, 334) + .28 * n(52, 335) + rag
    gr = GRASS * (1 + .02 * n(3, 336))[..., None]
    gr = gr * (1 - .075 * step(.42 - t, -.03, .03))[..., None]
    lit = step(t, .60, .66)[..., None]
    gr = gr * (1 + lit * np.array((.10, .05, .10)))
    # dirt: trodden lighter in the middle, stained
    t = .5 + .6 * n(330, 341) + .5 * n(90, 342) + .25 * n(28, 343)
    di = DIRT * (1 + .05 * step(d, 30, 90) + .035 * n(3, 344)
                 - .065 * step(.45 - t, -.05, .05)
                 + .045 * step(t, .60, .70))[..., None]
    # the grass stands higher: its shadow falls up and to the left
    soft = blur(d, 5)
    gy, gx = np.gradient(soft)
    away = np.clip(-(gx + gy) / np.maximum(np.hypot(gx, gy), .05), -1.4, 1.4)
    wide = 5.5 + 3.0 * away
    di = di * (1 - .30 * (1 - step(d, wide - 1, wide + 1.5))
               - .10 * (1 - step(d, wide + 5, wide + 9)))[..., None]
    gr = gr * (1 - .24 * step(d, -4.5, -2.5) - .07 * step(d, -14, -9)
               )[..., None]
    dirt = step(d, -.7, .7)[..., None]
    new = gr + (di - gr) * dirt

    # pebbles and grit
    much = .5 + n(260, 351) + .6 * n(80, 352)
    for gap, seed, lo, hi, size in ((17, 360, .10, .42, (1.0, 1.7)),
                                    (43, 370, .02, .42, (2.3, 4.2)),
                                    (150, 380, .02, .40, (4.8, 7.5))):
        x, y, p = strewn(ox, oy, w, h, gap, seed, lambda x, y: np.where(
            d[y, x] > 9, lo + (hi - lo) * step(much[y, x], .4, .9), 0))
        for x, y, p in zip(x, y, p):
            st = PEBBLES[size][int(p * 12)]
            put(new, st, x, y + st.shape[0] // 2)
    # tufts: thick here, thin there, and along the edges of roads
    thick = .5 + 1.0 * n(300, 353) + .7 * n(95, 354)
    for gap, seed, lo, hi, kind, edge in ((19, 400, .10, .62, 0, .75),
                                          (52, 410, .03, .55, 1, .65),
                                          (130, 420, .02, .55, 2, .35)):
        x, y, p = strewn(ox, oy, w, h, gap, seed, lambda x, y: np.where(
            d[y, x] > -2, 0, np.where(
                d[y, x] > -20, edge,
                lo + (hi - lo) * step(thick[y, x], .42, .95))))
        for x, y, p in zip(x, y, p):
            put(new, TUFTS[kind][int(p * len(TUFTS[kind]))], x, y + 3)
    new = new * sh[..., None]
    m = np.minimum(on * ONE, blur(on * ONE, 1))[..., None]
    return rgb + (new - rgb) * m


PEBBLES = {s: [pebble(900 + i, s[0] + (s[1] - s[0]) * i / 11.0)
               for i in range(12)]
           for s in ((1.0, 1.7), (2.3, 4.2), (4.8, 7.5))}
TUFTS = ([tuft(100 + i, 2 + i % 3, 6 + i % 5, 5 + i % 4) for i in range(30)],
         [tuft(200 + i, 5 + i % 4, 11 + i % 7, 13 + i % 7)
          for i in range(24)],
         [tuft(300 + i, 11 + i % 7, 15 + i % 9, 26 + 2 * (i % 9))
          for i in range(20)])


def unpack(src, names, raw):
    """all cells as bare pixels, by ffmpeg: pngio takes a second for one"""
    names = sorted(names)
    links = raw + '.links'
    os.makedirs(links)
    for i, f in enumerate(names):
        os.symlink(os.path.abspath(os.path.join(src, f)),
                   os.path.join(links, '%05d.png' % i))
    subprocess.run(['ffmpeg', '-loglevel', 'error', '-y', '-i',
                    os.path.join(links, '%05d.png'), '-vsync', '0', '-f',
                    'rawvideo', '-pix_fmt', 'rgba', raw], check=True)
    for i in range(len(names)):
        os.unlink(os.path.join(links, '%05d.png' % i))
    os.rmdir(links)
    if os.path.getsize(raw) != len(names) * C * C * 4:
        sys.exit('ffmpeg left out some cells')
    return dict((f, i) for i, f in enumerate(names))


def cell(name):
    return np.memmap(G['raw'], np.uint8, 'r', G['at'][name] * C * C * 4,
                     (C, C, 4))


def block(at):
    """a few cells, with as much round them as shapes and blurs reach"""
    x0, y0, x1, y1 = at
    a = np.zeros(((y1 - y0 + 3) * C, (x1 - x0 + 3) * C, 4), np.uint8)
    for cy in range(y0 - 1, y1 + 2):
        for cx in range(x0 - 1, x1 + 2):
            if (cx, cy) in G['names']:
                Y, X = (cy - y0 + 1) * C, (cx - x0 + 1) * C
                a[Y:Y + C, X:X + C] = cell(G['names'][cx, cy])
                if G['names'][cx, cy].split('_')[2] in ('0', '0.png'):
                    a[Y:Y + C, X:X + C, 3] = 0      # beyond the world's end
    a = a[C - EDGE:EDGE - C, C - EDGE:EDGE - C]
    new = ground(a[..., :3].astype(np.float32), a[..., 3], x0 * C - EDGE,
                 y0 * C - EDGE).clip(0, 255).round().astype(np.uint8)
    n = 0
    for cy in range(y0, y1 + 1):
        for cx in range(x0, x1 + 1):
            if (cx, cy) in G['want']:
                Y, X = (cy - y0) * C + EDGE, (cx - x0) * C + EDGE
                q = a[Y:Y + C, X:X + C].copy()
                q[..., :3] = np.where(q[..., 3:] > 0,
                                      new[Y:Y + C, X:X + C], q[..., :3])
                wr(os.path.join(G['out'], G['names'][cx, cy]), q)
                n += 1
    return n


def main():
    p = argparse.ArgumentParser()
    p.add_argument('--hd', required=True)
    p.add_argument('--out', required=True)
    p.add_argument('--map', default='0')
    p.add_argument('--dump', required=True)
    p.add_argument('--only', default='0,0,63,63')
    p.add_argument('--plain', action='store_true', help='the cells shown '
                   'with the props off, where there is a _clean one too')
    p.add_argument('--jobs', type=int, default=6)
    o = p.parse_args()
    src, out = (os.path.join(q, 'maps', o.map) for q in (o.hd, o.out))
    if os.path.realpath(src) == os.path.realpath(out):
        sys.exit('--out must be another folder than --hd')
    os.makedirs(out, exist_ok=True)
    x0, y0, x1, y1 = map(int, o.only.split(','))
    names, has = {}, set()
    for f in sorted(os.listdir(src)):
        if f[0].isdigit() and f.endswith('.png'):
            k = tuple(map(int, f.split('_')[:2]))
            if 'clean' in f:
                has.add(k)
            if k not in names or ('clean' in f) != o.plain:
                names[k] = f
    want = has if o.plain else set(names)
    want = set(k for k in want if names[k].split('_')[2] not in ('0', '0.png'))
    G.update(src=src, out=out, names=names, want=want, tiles=np.array(
        read_layout(os.path.join(o.dump, 'maps', o.map + '.txt'))[1]))
    blocks = [(x, y, min(x + 1, x1), min(y + 1, y1))
              for y in range(y0, y1 + 1, 2) for x in range(x0, x1 + 1, 2)]
    blocks = [b for b in blocks if any(
        (x, y) in want for x in range(b[0], b[2] + 1)
        for y in range(b[1], b[3] + 1))]
    near = set((x, y) for b in blocks for x in range(b[0] - 1, b[2] + 2)
               for y in range(b[1] - 1, b[3] + 2)) & set(names)
    with tempfile.TemporaryDirectory(dir=o.out) as tmp:
        G['raw'] = os.path.join(tmp, 'cells')
        G['at'] = unpack(src, [names[k] for k in near], G['raw'])
        with get_context('fork').Pool(o.jobs) as pool:
            print('%d cells' % sum(pool.imap_unordered(block, blocks)))


if __name__ == '__main__':
    main()
