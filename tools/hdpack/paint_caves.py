#!/usr/bin/env python3
"""A clean edge between rock and floor in caves, and drifts where snow ends.

    paint_caves.py --dump <artdump> --hd <hd> --map <n> --out <hd2>
                   [--jobs 8]

Maps 3, 5, 7, 11 (set 10) and 9, 13 (set 314). paint_indoor.py took the
original's rim of small boulders partly for rock, partly for floor, which
left rusty strips and straight cuts. Here the line between the two is found
from the original's pixels, clean rock and floor (paint_indoor.py's own
textures, so they fit) laid on either side, and a rim of whole boulders set on
it. On map 7 the snow ended with its tiles: now in drifts over the rock.
Goes over the finished cells, plain and _clean (keeping the shadows of the
props in these), once only, after paint_indoor.py, paint_lakes.py and
paint_leftovers.py; then whole_map.py. Needs numpy.
"""
import argparse
import os
import sys
from multiprocessing import get_context

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from paint_bridges import rd, wr  # noqa: E402
from paint_hills import blur  # noqa: E402
from paint_indoor import (CAVE_RGB, RGB_314, ROCK_RGB, SNOW_RGB,  # noqa: E402
                          earth, hf, snow, stone, vnoise)
from paint_map import read_layout  # noqa: E402

F, C, T, M = 4, 512, 32, 1
TONE = 0.8                      # paint_indoor.py's
SET = {'3': '10', '5': '10', '7': '10', '11': '10', '9': '314', '13': '314'}
ROCK = {13, 24, 30, 393, 394, 395, 397}
FLOOR = {31, 36}
LOOSE = {144, 145, 146, 147, 148, 149, 213, 304, 305, 306, 307, 308, 309, 310,
         311, 312, 313, 314, 315, 316, 317}     # with loose stones
RIM = {37, 38, 39, 40, 80, 81, 82, 83, 90, 91, 92, 93, 94, 95, 96, 97, 323,
       324, 336, 356, 360, 368, 383, 384, 385, 386, 387, 389, 390, 391, 392,
       396, 398, 399, 400}
RIM_314 = {108, 109, 110, 349, 381, 461, 464, 472, 477, 478, 479, 480, 483,
           491, 590, 591, 610, 611, 613}
SNOW = set(range(452, 494))
BOULDER = 38                    # pixels from one to the next
G = {}


def tile(t):
    if t not in G['tiles']:
        G['tiles'][t] = rd(os.path.join(G['dump'], 'tiles', G['set'],
                                        '%d.png' % t))[:T, :T, :3].astype(int)
    return G['tiles'][t]


def up(a):
    """the cell's part of game pixels a, four times as large, bilinear"""
    g = (np.arange(C) + 0.5) / F - 0.5 + M * T
    i = np.floor(g).astype(int)
    f = g - i
    rows = a[i] * (1 - f)[:, None] + a[i + 1] * f[:, None]
    return rows[:, i] * (1 - f) + rows[:, i + 1] * f


def step(x, a, b):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def away(m, far):
    """how far each pixel is from mask m, up to far (rounded steps)"""
    d = np.where(m, 0.0, 99.0)
    for _ in range(far):
        p = np.pad(d, 1, mode='edge')
        d = np.minimum.reduce([
            d, p[:-2, 1:-1] + 1, p[2:, 1:-1] + 1, p[1:-1, :-2] + 1,
            p[1:-1, 2:] + 1, p[:-2, :-2] + 1.41, p[:-2, 2:] + 1.41,
            p[2:, :-2] + 1.41, p[2:, 2:] + 1.41])
    return np.minimum(d, far)


def boulders(ax, ay, size, seed):
    """nearest of a jittered grid of points: how clear of the next one,
    from its middle (x, y), and a number for each"""
    gx, gy = ax // size, ay // size
    d1, d2 = np.full(ax.shape, 1e9), np.full(ax.shape, 1e9)
    px, py, no = (np.zeros(ax.shape) for _ in range(3))
    for j in (-2, -1, 0, 1, 2):
        for i in (-2, -1, 0, 1, 2):
            a, b = gx + i, gy + j
            x = (a + 0.12 + 0.76 * hf(a, b, seed)) * size
            y = (b + 0.12 + 0.76 * hf(a, b, seed + 1)) * size
            d = np.hypot(ax - x, ay - y) * (0.88 + 0.24 * hf(a, b, seed + 2))
            near = d < d1
            d2 = np.where(near, d1, np.minimum(d2, d))
            d1 = np.minimum(d1, d)
            px, py = np.where(near, x, px), np.where(near, y, py)
            no = np.where(near, hf(a, b, seed + 3), no)
    return d2 - d1, px, py, no


def cave(out, cx, cy, ax, ay):
    g = G['grid']
    t = g[np.clip(np.arange(cy * 4 - M, cy * 4 + 4 + M), 0, 255)][
        :, np.clip(np.arange(cx * 4 - M, cx * 4 + 4 + M), 0, 255)]
    rims = RIM | (RIM_314 if G['set'] == '314' else set()) | \
        (LOOSE - {147, 148, 304, 305, 306, 307, 312, 313})
    if not np.isin(t, list(rims)).any():
        return False
    big = np.concatenate([np.concatenate([tile(int(i)) for i in r], 1)
                          for r in t])

    def on(s):
        return np.isin(t, list(s)).repeat(T, 0).repeat(T, 1)
    hi, lo = big.max(-1), big.min(-1)
    if G['set'] == '10':
        light = (hi >= 58) & (hi - lo < 6)
    else:
        light = (hi >= 46) & (big[..., 2] > big[..., 0]) & \
            (big[..., 1] < big[..., 2] + 4)
    v = np.where(on(ROCK), 1.0, np.where(on(rims), light * 1.0, 0.0))
    v = blur(blur(v, 2), 2)
    rock = np.where(on(ROCK), True, on(rims) & (v > 0.36))
    ours = on(ROCK | FLOOR | rims)
    # nothing within reach of other things: walls, pits, water
    free = up(np.clip(away(~ours, 5) / 4.0, 0, 1))
    free = np.where(up((~ours) * 1.0) > 0.01, 0, free)
    # pixels deep in the rock, and out on the floor
    deep = up(blur(away(~rock, 26), 1))
    out_ = up(blur(away(rock, 26), 1))
    side = deep - out_
    loose = step(up(blur(blur(on(LOOSE) * 1.0, 5), 5)), 0.0, 0.5)
    # only where there is a line at all
    here = (deep < 25.5) | (out_ < 25.5)
    if not here.any() or not rock.any() or rock.all():
        return False
    rockrgb, cavergb = (RGB_314[1], RGB_314[2]) if G['set'] == '314' else \
        (ROCK_RGB, CAVE_RGB)
    s, _ = stone(ax, ay)
    e, _ = earth(ax, ay)
    wall = np.asarray(rockrgb, float) * (s * TONE * 1.03)[..., None]
    ground = np.asarray(cavergb, float) * (e * TONE)[..., None]
    # boulders stand where their middles are on the line or just behind it
    clear, px, py, no = boulders(ax, ay, BOULDER, 91)
    at = np.s_[np.clip(np.round(py - cy * C).astype(int), 0, C - 1),
               np.clip(np.round(px - cx * C).astype(int), 0, C - 1)]
    wob = 1.6 * (no - 0.5)
    # (past the cell's edge: from the wide picture)
    y = np.clip((py - cy * C) / F + M * T, 0, big.shape[0] - 1).astype(int)
    x = np.clip((px - cx * C) / F + M * T, 0, big.shape[1] - 1).astype(int)
    del at
    mid = (blur(away(~rock, 26), 1) - blur(away(rock, 26), 1))[y, x] + wob
    stand = (mid > -0.6) & (mid < 9.5)
    behind = mid >= 9.5
    vx, vy = (ax - px) / BOULDER, (ay - py) / BOULDER
    r = np.hypot(vx, vy)
    body = stand & (clear > 3.2) & (r < 0.78 + 0.1 * no)
    lit = -(vx * 0.6 + vy * 0.8)
    tone = 0.84 + 0.22 * no
    tone = tone + 0.17 * step(lit, 0.02, 0.10) + 0.10 * step(lit, 0.26, 0.32) \
        - 0.20 * step(-lit, 0.10, 0.18) - 0.10 * step(-lit, 0.32, 0.38)
    tone = tone * (0.95 + 0.1 * hf(ax >> 2, ay >> 2, 6))
    # the floor: the rocks' shade on it, to the lower right as indoors
    solid = stand | behind | (side > 9)
    hs = np.pad(solid * 1.0, 24, mode='edge')
    shade = blur(hs, 7)
    shade = shade[24 - 12:24 - 12 + C, 24 - 10:24 - 10 + C]
    ground = ground * (1 - 0.55 * np.clip(shade * 1.5, 0, 1))[..., None]
    new = np.where(((side > 9) | behind)[..., None], wall, ground)
    new = np.where((stand & ~body)[..., None],
                   np.asarray(rockrgb, float) * 0.17, new)
    new = np.where(body[..., None],
                   np.asarray(rockrgb, float) * (tone * TONE)[..., None], new)
    # how much of it to take: all by the line, less further off
    keep = np.maximum(1 - step(deep, 16, 23), 0) * (side > 0) + \
        (1 - step(out_, 13 - 11 * loose, 22 - 17 * loose)) * \
        (side <= 0)
    keep = np.maximum(keep * here, (stand & (side < 0)) * 1.0) * free
    keep = keep * (out[..., 3] > 250)
    if keep.max() <= 0:
        return False
    out[..., :3] += (new - out[..., :3]) * keep[..., None]
    return True


def drifts(out, cx, cy, ax, ay):
    """map 7: snow blown over the rock where its tiles end"""
    m = 2
    g = G['grid']
    t = g[np.clip(np.arange(cy * 4 - m, cy * 4 + 4 + m), 0, 255)][
        :, np.clip(np.arange(cx * 4 - m, cx * 4 + 4 + m), 0, 255)]
    white = np.isin(t, list(SNOW))
    if not white.any() or not np.isin(t, list(ROCK)).any():
        return False

    def cut(a):
        k = (m - M) * T
        return up(a[k:-k, k:-k])
    is_snow = white.repeat(T, 0).repeat(T, 1)
    is_rock = np.isin(t, list(ROCK)).repeat(T, 0).repeat(T, 1)
    d = cut(away(is_snow, 60))
    back = cut(away(is_rock, 24))
    side = d - back
    # its edge wanders, in tongues; it lies in the joints further out, and
    # the stones' tops look out of it near the line
    n = vnoise(ax, ay, 150, 95) * 0.6 + vnoise(ax, ay, 52, 96) * 0.3 + \
        vnoise(ax, ay, 17, 97) * 0.1
    s, _ = stone(ax, ay)
    edge = side + 5 - 62 * (n - 0.30)
    lie = edge + 9 * (np.clip(s, 0.45, 1.2) - 0.75)
    cover = 1 - step(lie, -0.8, 0.8)
    thick = np.clip(-lie / 9, 0, 1)
    w, _ = snow(ax, ay)
    tint = np.asarray(SNOW_RGB, float) * (w * TONE)[..., None]
    # thin at the edge: bluer, with a dark line under it
    tint = tint * (0.84 + 0.16 * thick)[..., None] * \
        (1 - (1 - thick)[..., None] * np.array((0.07, 0.04, 0.0)))
    wall = np.asarray(ROCK_RGB, float) * (s * TONE * 1.03)[..., None]
    wall = wall * (1 - 0.45 * (1 - step(lie, 0.5, 5)))[..., None]
    new = wall + (tint - wall) * cover[..., None]
    ok = (cut(np.isin(t, list(ROCK | SNOW)).repeat(T, 0).repeat(T, 1) * 1.0)
          > 0.99)
    keep = (1 - step(d, 50, 58)) * (1 - step(back, 14, 22)) * ok * \
        (out[..., 3] > 250) * (cut(away(~is_snow & ~is_rock, 6)) > 5)
    if keep.max() <= 0:
        return False
    out[..., :3] += (new - out[..., :3]) * keep[..., None]
    return True


def wanted(cx, cy):
    """has the cell, or the tiles round it, anything for us (no need to read
    its pictures if not)"""
    g = G['grid']
    t = g[max(0, cy * 4 - 2):cy * 4 + 6, max(0, cx * 4 - 2):cx * 4 + 6]
    if np.isin(t, list(RIM | RIM_314 if G['set'] == '314'
                       else RIM | LOOSE)).any():
        return True
    return G['map'] == '7' and np.isin(t, list(SNOW)).any() and \
        np.isin(t, list(ROCK)).any()


def job(item):
    (cx, cy), names = item
    ax, ay = np.meshgrid(np.arange(C, dtype=np.int64) + cx * C,
                         np.arange(C, dtype=np.int64) + cy * C)
    done = 0
    plain = min(names, key=len)
    a = rd(os.path.join(G['src'], plain))
    out = a.astype(float)
    hit = cave(out, cx, cy, ax, ay)
    if G['map'] == '7':
        hit |= drifts(out, cx, cy, ax, ay)
    if not hit:
        return 0
    for n in names:
        b, new = a, out
        if n != plain:          # the shadows of its props
            b = rd(os.path.join(G['src'], n))
            la, lb = (blur(q[..., :3].astype(float).mean(2), 2)
                      for q in (a, b))
            changed = abs(out[..., :3] - a[..., :3]).max(2) > 0.5
            new = b.astype(float)
            k = np.clip(lb / np.maximum(la, 1), 0.3, 1.0)[..., None]
            new[..., :3] = np.where(changed[..., None], out[..., :3] * k,
                                    new[..., :3])
        q = new.clip(0, 255).round().astype(np.uint8)
        if (q != b).any():
            wr(os.path.join(G['out'], n), q)
            done += 1
    return done


def main():
    p = argparse.ArgumentParser()
    for n in ('dump', 'hd', 'out'):
        p.add_argument('--' + n, required=True)
    p.add_argument('--map', required=True, choices=sorted(SET))
    p.add_argument('--jobs', type=int, default=8)
    p.add_argument('--only', help='x0,y0,x1,y1: these cells')
    o = p.parse_args()
    src, out = (os.path.join(d, 'maps', o.map) for d in (o.hd, o.out))
    if os.path.realpath(src) == os.path.realpath(out):
        sys.exit('--out must be another folder than --hd')
    names = {}
    box = [int(v) for v in o.only.split(',')] if o.only else (0, 0, 63, 63)
    for n in sorted(os.listdir(src)):
        if n.endswith('.png') and n[0].isdigit():
            x, y = map(int, n.split('_')[:2])
            if box[0] <= x <= box[2] and box[1] <= y <= box[3]:
                names.setdefault((x, y), []).append(n)
    G.update(dump=o.dump, set=SET[o.map], map=o.map, src=src, out=out,
             tiles={}, grid=np.array(read_layout(
                 os.path.join(o.dump, 'maps', o.map + '.txt'))[1]))
    os.makedirs(out, exist_ok=True)
    with get_context('fork').Pool(o.jobs) as pool:
        done = sum(pool.imap_unordered(
            job, [i for i in sorted(names.items()) if wanted(*i[0])], 4))
    print('map %s: %d pictures changed' % (o.map, done))


if __name__ == '__main__':
    main()
