#!/usr/bin/env python3
"""What was left in the original's pixels: lava, fires, holes, a wall of ice,
stones and plants in caves.

    paint_leftovers.py --dump <artdump> --hd <hd> --map <n> --out <hd2>
                       [--jobs 8]

Maps 0, 2, 6, 12 (holes in the ground), 3, 5, 7, 11 (stones and plants; the
wall of ice on 3) and 9, 13 (lava, fires). Goes over the finished cells, plain
and _clean, and writes those that change to <hd2>/maps/<map>/. Lava and coals
are clear there: the game shows moving lava under them (lava.txt, lava.png,
as water.txt and water.png). Once only over the same cells, after all others
but whole_map.py. Needs numpy.
"""
import argparse
import os
import sys
from multiprocessing import get_context

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from paint_bridges import rd, wr  # noqa: E402
from paint_hills import blur  # noqa: E402
from paint_map import read_layout  # noqa: E402
from paint_wilds import smooth, step  # noqa: E402

F, C, T = 4, 512, 32
SET = {'0': '2', '2': '2', '6': '290', '12': '290', '3': '10', '5': '10',
       '7': '10', '11': '10', '9': '314', '13': '314'}
HOLES = ((((425, 426), (427, 428)), 16.0, 15.5),        # tiles, half size
         (((706, 707), (704, 705)), 12.5, 7.5),
         (((604, 605), (720, 721)), 12.5, 7.5))
FIRE = ((70, 71), (72, 73))
ICE = ((329, 330), (331, 332), (333, 334))
STONES = {307, 310, 311, 312, 313, 315, 316, 448, 449, 451, 148}
LAVA = set(range(561, 603)) | set(range(170, 186)) | set(range(52, 59)) | {644}
PLAIN = {31, 36}                # bare cave floor
G = {}


def tile(t):
    if t not in G['tiles']:
        G['tiles'][t] = rd(os.path.join(G['dump'], 'tiles', G['set'],
                                        '%d.png' % t))[:T, :T, :3].astype(int)
    return G['tiles'][t]


def window(cx, cy, m):
    """the cell's tiles and pixels, m more tiles each way"""
    g = G['grid']
    t = g[np.clip(np.arange(cy * 4 - m, cy * 4 + 4 + m), 0, 255)][
        :, np.clip(np.arange(cx * 4 - m, cx * 4 + 4 + m), 0, 255)]
    return t, np.concatenate([np.concatenate([tile(int(i)) for i in r], 1)
                              for r in t])


def up(a, m):
    """the cell's part of game pixels a, four times as large, bilinear"""
    g = (np.arange(C) + 0.5) / F - 0.5 + m * T
    i = np.floor(g).astype(int)
    f = g - i
    rows = a[i] * (1 - f)[:, None] + a[i + 1] * f[:, None]
    return rows[:, i] * (1 - f) + rows[:, i + 1] * f


def places(pattern):
    p, g = np.array(pattern), G['grid']
    h, w = p.shape
    return [(x, y) for y, x in np.argwhere(g[:257 - h, :257 - w] == p[0, 0])
            if (g[y:y + h, x:x + w] == p).all()]


def noise(ix, iy, k):
    n = (ix * 374761393 + iy * 668265263 + k * 1274126177) & 0xffffffff
    n = ((n ^ (n >> 13)) * 1103515245) & 0xffffffff
    return ((n ^ (n >> 16)) & 0xffff) / 65536.0


def cracks(x, y, size, k, wrap=0):
    """0 on the borders of a mesh of cells, and a number for each cell"""
    gx, gy = np.floor(x / size).astype(np.int64), \
        np.floor(y / size).astype(np.int64)
    d1, d2 = np.full(x.shape, 1e9), np.full(x.shape, 1e9)
    who = np.zeros(x.shape)
    for j in (-1, 0, 1):
        for i in (-1, 0, 1):
            a, b = gx + i, gy + j
            p, q = (a % wrap, b % wrap) if wrap else (a, b)
            d = np.hypot(x - (a + 0.15 + 0.7 * noise(p, q, k)) * size,
                         y - (b + 0.15 + 0.7 * noise(p, q, k + 1)) * size)
            near = d < d1
            d2 = np.where(near, d1, np.minimum(d2, d))
            who = np.where(near, noise(p, q, k + 2), who)
            d1 = np.minimum(d1, d)
    return (d2 - d1) / size, who


def mix(out, m, colour):
    out[..., :3] += (np.asarray(colour) - out[..., :3]) * m[..., None]


def lava_picture(path):
    """a seamless square: rgb plates of crust on molten rock, alpha veins"""
    y, x = np.mgrid[:C, :C].astype(float)
    a = 2 * np.pi / C
    wx = x + 9 * np.sin(3 * a * y + 1) + 6 * np.sin(5 * a * x + 2 * a * y)
    wy = y + 9 * np.sin(2 * a * x + 2) + 6 * np.sin(4 * a * y + 3 * a * x)
    e, who = cracks(wx, wy, C / 5, 11, 5)
    e2, _ = cracks(wx + 3, wy + 5, C / 11, 21, 11)
    hot = np.clip(1 - e / 0.30, 0, 1) + 0.22 * np.clip(1 - e2 / 0.22, 0, 1) \
        + 0.25 * (who - 0.5)
    ramp = np.array(((84, 15, 8), (140, 26, 6), (206, 66, 10),
                     (246, 134, 24), (255, 206, 84)), float)
    lv = np.clip(hot * 4.2, 0, 4)
    lo = np.floor(lv).astype(int)
    fr = step(lv - lo, 0.3, 0.7)[..., None]
    rgb = ramp[lo] * (1 - fr) + ramp[np.minimum(4, lo + 1)] * fr
    e3, _ = cracks(wx + 11, wy + 31, C / 4, 31, 4)
    vein = np.clip(1 - e3 / 0.07, 0, 1) * 110
    wr(path, np.dstack([rgb, vein]).clip(0, 255).round().astype(np.uint8))


def floor_like(cx, cy):
    """bare cave floor of this map, from elsewhere"""
    return G['floor'].astype(float)


def paint_lava(cx, cy, a, ax, ay):
    m = 2
    t, s = window(cx, cy, m)
    red = (s[..., 0] > 90) & (s[..., 1] < 30) & (s[..., 2] < 30) & \
        np.isin(t, list(LAVA)).repeat(T, 0).repeat(T, 1)
    if not red.any():
        return None
    lava = blur(blur(red, 2) > 0.5, 1)
    v = up(blur(lava, 1), m) + 0.10 * smooth(ax, ay, 14, 41)
    pool = step(v, 0.47, 0.53)
    here = t[m:-m, m:-m]
    out = a.astype(float)
    # the tile left clear for the game's pixels, but no lava: floor, or
    # the rock where the original has rock
    clear = a[..., 3] < 128
    rgb = np.where(clear[..., None], floor_like(cx, cy)[..., :3],
                   out[..., :3])
    # a dark crust round it, and its light on all around
    near = up(blur(lava, 5), m)
    far = up(blur(blur(lava, 12), 12), m)
    crust = step(v + 0.10 * smooth(ax, ay, 7, 42), 0.10, 0.22)
    e, who = cracks(ax + 5 * smooth(ax, ay, 20, 43), ay, 26, 44)
    stone = (30 + 26 * who)[..., None] * np.array((1.0, 0.82, 0.76))
    stone *= (0.45 + 0.55 * step(e, 0.05, 0.16))[..., None]
    out = np.dstack([rgb, np.full((C, C), 255.0)])
    mix(out, crust, stone)
    out[..., :3] *= 1 + far[..., None] * np.array((1.5, 0.45, 0.05))
    out[..., :3] += near[..., None] * np.array((96, 30, 2.0))
    # plates of crust afloat along the shore
    e, who = cracks(ax, ay, 44, 47)
    deep = up(blur(lava, 4), m)
    raft = step(e, 0.10, 0.16) * (who > 0.45 + 1.2 * (deep - 0.6)) * \
        step(deep, 0.5, 0.6)
    out[..., 3] = 255 * np.maximum(1 - pool, raft * 0.86)
    mix(out, raft * pool, np.array((74, 22, 12)))
    mask = 0
    wet = pool > 0.01
    for i in range(16):
        y, x = i // 4 * 128, i % 4 * 128
        if wet[y:y + 128, x:x + 128].any():
            mask |= 1 << i
    return out, mask, here


def paint_fire(out, ax, ay, tx, ty):
    """a pit of coals between stones where the fire was"""
    # (the fire: right and below in its four tiles)
    x, y = ax / F - (tx * T + 33.5), ay / F - (ty * T + 36.5)
    if abs(x).min() > 60 or abs(y).min() > 60:
        return 0
    box = np.maximum(abs(x), abs(y)) * 0.55 + np.hypot(x, y) * 0.45
    box = box + 0.5 * smooth(ax, ay, 18, 51)
    # soot, over what was left of the original's; floor beside it whole
    glow = np.exp(-np.maximum(0, box - 13) / 13)
    n = 14
    ang = np.arctan2(y, x) / (2 * np.pi) * n
    k = np.floor(ang).astype(np.int64)
    side = abs(ang - k - 0.5) * 2           # 0 mid-stone, 1 between two
    size = noise(k % n, tx + 7 * ty, 52)
    ring = np.hypot((box - 16.5) / (3.6 + size), side * 0.98)
    ground = np.clip(1 - (box - 17) / 13, 0, 1)
    was = (out[..., 3] < 250) | (out[..., :3].sum(2) < 40)
    mix(out, np.maximum(step(ground, 0, 0.5) * 0.72, was * (box < 26)),
        np.array((24, 21, 22)))
    out[..., 3] = np.where(box < 30, 255, out[..., 3])
    lit = step(-x * 0.7 - y * 0.7 + 0, -6, 6)
    tone = 58 + 26 * size + 26 * step(ring, 0.75, 0.3) + 14 * (1 - lit)
    mix(out, step(ring, 1.02, 0.94), np.array((14, 12, 13)))
    mix(out, step(ring, 0.86, 0.78), tone[..., None] *
        np.array((1.0, 0.96, 0.98)))
    out[..., :3] += (glow * (box > 13))[..., None] * np.array((88, 36, 4.0))
    # the coals: black lumps, the fire between them clear
    e, who = cracks(ax + 4 * smooth(ax, ay, 11, 55), ay, 19, 53)
    bed = step(box, 14.2, 13.4)
    lump = step(e, 0.16, 0.26) * (who > 0.22)
    mix(out, bed, (30 + 34 * who * step(e, 0.3, 0.6))[..., None] *
        np.array((1.0, 0.62, 0.5)))
    out[..., 3] = np.minimum(out[..., 3], 255 * (1 - bed * (1 - lump * 0.92)))
    mask = 0
    for i in range(16):
        q = np.s_[i // 4 * 128:i // 4 * 128 + 128, i % 4 * 128:i % 4 * 128 +
                  128]
        if (bed[q] > 0.01).any():
            mask |= 1 << i
    return mask


def paint_hole(out, ax, ay, tx, ty, rx, ry):
    x, y = ax / F - (tx + 1) * T, ay / F - (ty + 1) * T
    if abs(x).min() > 40 or abs(y).min() > 40:
        return False
    r = np.hypot(x / rx, y / ry) + 0.035 * smooth(ax, ay, 26, 61) + \
        0.02 * smooth(ax, ay, 9, 62)
    # trodden earth round it, then the wall one sees far below the rim
    mix(out, step(r, 1.34, 1.16) * 0.55, np.array((112, 86, 50)))
    mix(out, step(r, 1.13, 1.09), np.array((38, 26, 16)))
    n = 15
    ang = np.arctan2(y / ry, x / rx) / (2 * np.pi) * n + 0.2 * smooth(
        ax, ay, 40, 64)
    k = np.floor(ang).astype(np.int64)
    side = abs(ang - k - 0.5) * 2
    tone = 0.85 + 0.3 * noise(k % n, tx, 63)
    rim = step(r, 1.10, 1.06) * step(r, 0.88, 0.92) * step(side, 0.96, 0.86)
    lit = 0.80 + 0.22 * step(x * 0.7 + y * 0.7, -6, 8)
    mix(out, rim, (tone * lit)[..., None] * np.array((136, 104, 62)))
    inside = step(r, 0.93, 0.90)
    # deeper towards the lower right, as things lean here
    d = np.hypot((x - 0.24 * rx) / (rx * 0.94), (y - 0.30 * ry) / (ry * 0.94))
    lv = np.clip((d + 0.05 * smooth(ax, ay, 12, 65) - 0.72) / 0.13, 0, 3)
    lo = np.floor(lv).astype(int)
    fr = step(lv - lo, 0.35, 0.65)[..., None]
    ramp = np.array(((7, 5, 4), (30, 20, 13), (56, 38, 23), (82, 57, 34)),
                    float)
    mix(out, inside, ramp[lo] * (1 - fr) + ramp[np.minimum(3, lo + 1)] * fr)
    out[..., 3] = np.where(r < 1.1, 255, out[..., 3])
    return True


def paint_ice(out, ax, ay, tx, ty):
    x, y = ax / F - (tx + 1) * T, ay / F - ty * T
    if abs(x).min() > 40 or y.max() < 0 or y.min() > 96:
        return False
    # bare floor where its old picture was
    under = step(np.maximum(abs(x) / 21, abs(y - 48) / 44), 1.0, 0.86)
    mix(out, under, floor_like(0, 0)[..., :3])
    end = np.sqrt(np.clip(1 - (abs(y - 48) / 46) ** 6, 0, 1))
    half = (13 + 2.2 * smooth(ay, ay * 0, 34, 71)) * end
    v = abs(x) / np.maximum(half, 0.1) + 0.16 * smooth(ax, ay, 13, 72)
    fall = np.hypot((x + 4) / (half + 5), 0) * 1.0
    mix(out, 0.5 * step(fall, 1.0, 0.7) * (end > 0.2), np.array((10, 9, 12)))
    # crystals leaning on each other: long cells, each of one tone
    e, who = cracks((ax + 0.35 * ay) * 1.0, (ay - 0.25 * ax) * 0.45, 26, 73)
    tone = 0.62 + 0.38 * who
    right = step(x + 2.5 * smooth(ax, ay, 22, 74), -2, 1)
    rgb = np.where(right[..., None] > 0.5, (206, 226, 244), (138, 160, 204)) \
        * (0.78 + 0.28 * tone)[..., None]
    rgb = rgb + (step(e, 0.42, 0.55) * 22)[..., None]
    edge = step(e, 0.0, 0.09)
    rgb = rgb * (0.70 + 0.30 * edge)[..., None]
    mix(out, step(v, 1.10, 1.04) * (end > 0.05), np.array((46, 54, 84)))
    mix(out, step(v, 0.98, 0.92) * (end > 0.05), rgb.clip(0, 255))
    out[..., 3] = np.where(under > 0, 255, out[..., 3])
    return True


def blobs(m):
    """centres and sizes of the connected parts of mask m"""
    seen, out = np.zeros_like(m), []
    for y, x in np.argwhere(m):
        if seen[y, x]:
            continue
        todo, part = [(y, x)], []
        seen[y, x] = True
        while todo:
            j, i = todo.pop()
            part.append((j, i))
            for q, p in ((j + 1, i), (j - 1, i), (j, i + 1), (j, i - 1)):
                if 0 <= q < m.shape[0] and 0 <= p < m.shape[1] and m[q, p] \
                        and not seen[q, p]:
                    seen[q, p] = True
                    todo.append((q, p))
        part = np.array(part)
        out.append((part[:, 1].mean() + 0.5, part[:, 0].mean() + 0.5,
                    len(part)))
    return out


def paint_stones(out, cx, cy, ax, ay):
    m = 1
    t, s = window(cx, cy, m)
    here = np.isin(t, list(STONES))
    if not here.any():
        return False
    on = here.repeat(T, 0).repeat(T, 1)
    r, g, b = s[..., 0], s[..., 1], s[..., 2]
    grey = (abs(r - g) < 14) & (abs(g - b) < 18)
    rock = blur(grey & (r > 66), 7) > 0.42          # walls, not stones
    rock = blur(rock, 3) > 0.02
    stone = on & grey & (r > 88) & ~rock
    leafy = on & (g > r + 25) & (b < 60)
    # floor over what was left of them
    old = blur(blur((stone | leafy | (on & (r > b + 24) & (r > 60))) & ~rock,
                    4) > 0.02, 1)
    old = step(up(old, m), 0.3, 0.75)
    if G['floor'] is not None:
        mix(out, old, floor_like(cx, cy)[..., :3])
    x0, y0 = ax[0, 0] / F - m * T, ay[0, 0] / F - m * T
    X, Y = ax / F - x0, ay / F - y0
    todo = [(y, x, n, 0) for x, y, n in blobs(stone) if n > 1] + \
        [(y, x, n, 1) for x, y, n in blobs(blur(leafy, 1) > 0.3) if n > 8]
    for y, x, n, what in sorted(todo):
        size = min(4.6, 1.3 + 0.62 * np.sqrt(n)) if not what else \
            min(8.0, 2.4 + 0.42 * np.sqrt(n))
        ix, iy = int((x + x0) * 8), int((y + y0) * 8)
        if x + 14 < m * T or x - 14 > m * T + 128 or y + 14 < m * T or \
                y - 14 > m * T + 128:
            continue
        a0 = [max(0, int((v - m * T - 13) * F)) for v in (x, y)]
        a1 = [min(C, int((v - m * T + 13) * F)) for v in (x, y)]
        if a0[0] >= a1[0] or a0[1] >= a1[1]:
            continue
        at = np.s_[a0[1]:a1[1], a0[0]:a1[0]]
        dx, dy = X[at] - x, Y[at] - y
        q = out[at]
        turn = noise(ix, iy, 81) * 6.283
        ang = np.arctan2(dy, dx)
        if not what:
            rad = np.hypot(dx, dy * 1.12) / (size * (1 + 0.10 * np.cos(
                3 * ang + turn) + 0.06 * np.cos(5 * ang - turn)))
            mix(q, 0.5 * step(np.hypot(dx - 1.0, dy - 0.9) / size, 1.25, 0.8),
                np.array((8, 7, 7)))
            mix(q, step(rad, 1.12, 1.02), np.array((20, 18, 18)))
            light = -(dx + dy) / size / 1.4     # as the caves' rock
            c = 74 + 16 * noise(ix, iy, 82) + 22 * step(light, -0.35, -0.2) \
                + 22 * step(light, 0.2, 0.35)
            mix(q, step(rad, 0.92, 0.84), c[..., None] *
                np.array((1.0, 0.97, 0.93)))
        else:
            # a tuft of fern: leaves all round, the lit ones lighter
            leaves = 9 + int(4 * noise(ix, iy, 83))
            mix(q, 0.5 * step(np.hypot(dx - 1.3, dy - 1.1) / size, 1.1, 0.6),
                np.array((8, 7, 7)))
            for ring, long, col in ((0, 1.0, (30, 74, 38)),
                                    (1, 0.72, (52, 112, 50)),
                                    (2, 0.42, (92, 156, 66))):
                w = ang / 6.2832 * leaves + turn + 0.5 * ring
                side = abs(w - np.floor(w) - 0.5) * 2
                far = np.hypot(dx, dy) / (size * long * (
                    0.82 + 0.3 * noise(np.floor(w).astype(np.int64) % leaves,
                                       iy, 84 + ring)))
                leaf = far + 0.55 * side ** 2
                mix(q, step(leaf, 1.10, 1.0), np.array((14, 26, 16)))
                mix(q, step(leaf, 0.94, 0.86), np.array(col) *
                    (0.92 + 0.16 * step(-(dx + dy) / size, -0.2, 0.4))
                    [..., None])
    return True


def job(item):
    (cx, cy), names = item
    ax, ay = np.meshgrid(np.arange(C, dtype=np.int64) + cx * C,
                         np.arange(C, dtype=np.int64) + cy * C)
    mask, done = 0, 0
    for n in names:
        # (a cell that is lava all over had no picture)
        path = os.path.join(G['src'], n)
        a = rd(path) if os.path.exists(path) else \
            np.zeros((C, C, 4), np.uint8)
        out, hit = a.astype(float), False
        if G['set'] == '314':
            v = paint_lava(cx, cy, a, ax, ay)
            if v:
                out, mask, hit = v[0], v[1], True
            for x, y in G['fires']:
                k = paint_fire(out, ax, ay, x, y)
                mask |= k
                hit = hit or (out != a).any()
        elif G['set'] == '10':
            hit = paint_stones(out, cx, cy, ax, ay)
            for x, y in G['ice']:
                hit |= paint_ice(out, ax, ay, x, y)
        for x, y, rx, ry in G['holes']:
            hit |= paint_hole(out, ax, ay, x, y, rx, ry)
        out = out.clip(0, 255).round().astype(np.uint8)
        if hit and ((out != a).any() or not os.path.exists(path)):
            wr(os.path.join(G['out'], n), out)
            done += 1
    return cx, cy, mask, done


def main():
    p = argparse.ArgumentParser()
    for n in ('dump', 'hd', 'out'):
        p.add_argument('--' + n, required=True)
    p.add_argument('--map', required=True, choices=sorted(SET))
    p.add_argument('--jobs', type=int, default=8)
    o = p.parse_args()
    src, out = (os.path.join(d, 'maps', o.map) for d in (o.hd, o.out))
    if os.path.realpath(src) == os.path.realpath(out):
        sys.exit('--out must be another folder than --hd')
    names = {}
    for n in sorted(os.listdir(src)):
        if n.endswith('.png') and n[0].isdigit():
            names.setdefault(tuple(map(int, n.split('_')[:2])), []).append(n)
    G.update(dump=o.dump, set=SET[o.map], src=src, out=out, tiles={},
             floor=None, grid=np.array(read_layout(
                 os.path.join(o.dump, 'maps', o.map + '.txt'))[1]))
    grid = G['grid']
    G['fires'] = places(FIRE) if G['set'] == '314' else []
    G['ice'] = places(ICE) if G['set'] == '10' else []
    G['holes'] = [(x, y, rx, ry) for t, rx, ry in HOLES
                  for x, y in places(t)] if G['set'] in ('2', '290') else []
    near = set()
    if G['set'] in ('10', '314'):
        # (maps of one set share their floor: 5 and 7 have no bare cell)
        for m in [o.map] + [k for k in sorted(SET) if SET[k] == G['set']]:
            d = os.path.join(o.hd, 'maps', m)
            g = np.array(read_layout(
                os.path.join(o.dump, 'maps', m + '.txt'))[1])
            for n in sorted(os.listdir(d)) if os.path.isdir(d) else ():
                if not n.endswith('.png') or not n[0].isdigit():
                    continue
                cx, cy = map(int, n.split('_')[:2])
                if np.isin(g[cy * 4:cy * 4 + 4, cx * 4:cx * 4 + 4],
                           list(PLAIN)).all():
                    a = rd(os.path.join(d, n))
                    if (a[..., 3] == 255).all():
                        G['floor'] = a
                        break
            if G['floor'] is not None:
                break
        what = np.isin(grid, list(STONES)) if G['set'] == '10' else \
            np.isin(grid, list(LAVA))
        for y, x in np.argwhere(what):
            near |= {((x + i) // 4, (y + j) // 4) for i in (-1, 0, 1)
                     for j in (-1, 0, 1)}
    for x, y in G['fires'] + G['ice'] + [h[:2] for h in G['holes']]:
        near |= {((x + i) // 4, (y + j) // 4) for i in (-1, 0, 1, 2)
                 for j in (-1, 0, 1, 2, 3)}
    if G['set'] == '314':
        large = np.loadtxt(os.path.join(o.dump, 'maps', o.map + '_cells.txt'),
                           int, skiprows=1)
        for y, x in np.argwhere(np.isin(grid, list(LAVA))):
            names.setdefault((x // 4, y // 4), ['%d_%d_%d.png' % (
                x // 4, y // 4, large[y // 4, x // 4])])
    todo = [(c, v) for c, v in sorted(names.items()) if c in near]
    os.makedirs(out, exist_ok=True)
    with get_context('fork').Pool(o.jobs) as pool:
        r = pool.map(job, todo, 2)
    lava = [v for v in r if v[2]]
    if lava:
        with open(os.path.join(out, 'lava.txt'), 'w') as f:
            f.writelines('%d %d %d\n' % v[:3] for v in lava)
        lava_picture(os.path.join(out, 'lava.png'))
    print('map %s: %d pictures changed, %d with lava; floor %s' %
          (o.map, sum(v[3] for v in r), len(lava), G['floor'] is not None))


if __name__ == '__main__':
    main()
