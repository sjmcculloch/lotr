#!/usr/bin/env python3
"""Moving water for the lakes, pools and streams of the caves of tile set 10
(maps 3, 5, 7 and 11), as map 9's lake has it from paint_indoor.py.

    paint_lakes.py --dump <dumpart's folder> --cells <hd> --map <n> --out <hd>

Reads the painted cells of <cells>/maps/<n>, makes them clear where the
original has water, with smooth shores of wet earth, and writes those that
changed to <out>/maps/<n>, with water.txt and water.png. Then whole_map.py.
Over cells it has done before it changes nothing but the shores' tone, so
start from cells it has not done yet. Needs numpy.
"""
import argparse
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from paint_bridges import rd, wr  # noqa: E402
from paint_indoor import WATER_DARK, read_layout  # noqa: E402
from paint_wilds import water_picture  # noqa: E402

T, F, MG = 32, 4, 8             # a tile, pack pixels a pixel, margin
# tiles with water (the other blue things are beds, windows and books)
WATER = {221, 222, 223, 224, 225, 226, 318, 352, 369, 388, 528, 529, 530, 532,
         533, 534} | set(range(296, 304)) | {326, 327, 328} | \
    set(range(343, 348)) | set(range(372, 381))


def blur(m, r):
    """box blur, twice, of a field"""
    k = np.ones(2 * r + 1) / (2 * r + 1)
    for _ in range(2):
        for ax in (0, 1):
            m = np.apply_along_axis(np.convolve, ax, m, k, 'same')
    return m


def larger(m):
    """a field F times as large, between the pixels' middles"""
    n = m.shape[0]
    p = (np.arange(n * F) + 0.5) / F - 0.5
    i = np.clip(np.floor(p).astype(int), 0, n - 2)
    f = np.clip(p - i, 0, 1)
    a = m[i] * (1 - f)[:, None] + m[i + 1] * f[:, None]
    return a[:, i] * (1 - f) + a[:, i + 1] * f


def fill(rgb, hole):
    """earth from beside them into the holes"""
    hole = hole.copy()
    while hole.any() and not hole.all():
        s = np.zeros(rgb.shape)
        n = np.zeros(hole.shape)
        for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0)):
            ok = np.roll(~hole, (dy, dx), (0, 1))
            if dy:
                ok[0 if dy > 0 else -1] = False
            else:
                ok[:, 0 if dx > 0 else -1] = False
            s += np.roll(rgb, (dy, dx), (0, 1)) * ok[..., None]
            n += ok
        now = hole & (n > 0)
        rgb[now] = s[now] / n[now][:, None]
        hole &= ~now
    return rgb


def main():
    p = argparse.ArgumentParser()
    p.add_argument('--dump', required=True)
    p.add_argument('--cells', required=True)
    p.add_argument('--map', required=True)
    p.add_argument('--out', required=True)
    a = p.parse_args()
    head, grid = read_layout(os.path.join(a.dump, 'maps', a.map + '.txt'))
    _, big = read_layout(os.path.join(a.dump, 'maps', a.map + '_cells.txt'))
    if head[1] != '10':
        sys.exit('map %s is not of tile set 10' % a.map)
    grid = [[int(v) for v in r] for r in grid]
    tiles, wet, maps = {}, [], os.path.join(a.out, 'maps', a.map)

    def water(t):
        """where a tile has water"""
        if t not in tiles:
            tiles[t] = np.zeros((T, T))
            if t in WATER:
                c = rd(os.path.join(a.dump, 'tiles/10/%d.png' % t))[
                    :T, :T, :3].astype(int)
                tiles[t] = (c[..., 2] > c[..., :2].max(2) + 40) * 1.0
        return tiles[t]
    os.makedirs(maps, exist_ok=True)
    h, w = len(grid), len(grid[0])
    for cy in range(h // 4):
        for cx in range(w // 4):
            near = [[grid[y][x] if 0 <= y < h and 0 <= x < w else 0
                     for x in range(4 * cx - 1, 4 * cx + 5)]
                    for y in range(4 * cy - 1, 4 * cy + 5)]
            if not any(t in WATER for r in near for t in r):
                continue
            m = np.concatenate([np.concatenate([water(t) for t in r], 1)
                                for r in near])
            s = np.s_[T - MG:5 * T + MG, T - MG:5 * T + MG]
            ww = larger(blur(m[s], 1))
            s = np.s_[MG * F:-MG * F, MG * F:-MG * F]
            far = larger(blur(m, 3))[T * F:-T * F, T * F:-T * F]
            ww = ww[s]
            if not m[T:-T, T:-T].any():
                continue
            # what the painting left clear for the original's water
            up = m[T:-T, T:-T].repeat(F, 0).repeat(F, 1) > 0
            by = larger(blur(m, 1))[T * F:-T * F, T * F:-T * F] > 0.02
            for kind in ('', '_clean'):
                name = '%d_%d_%s%s.png' % (cx, cy, big[cy][cx], kind)
                path = os.path.join(a.cells, 'maps', a.map, name)
                if not os.path.exists(path):
                    continue
                old = rd(path)
                if old.shape[2] == 3:
                    old = np.dstack([old, np.full(old.shape[:2], 255,
                                                  np.uint8)])
                hole = (old[..., 3] < 255) & by | up
                rgb = fill(old[..., :3].astype(float), hole)
                # wet earth, darker towards the water
                rgb *= (1 - 0.45 * np.clip(far * 2, 0, 1))[..., None]
                alpha = np.where(hole, 255, old[..., 3]) * \
                    np.clip((0.5 - ww) * 8 + 0.5, 0, 1)
                wr(os.path.join(maps, name), np.dstack(
                    [rgb, alpha]).round().astype(np.uint8))
            mask = 0
            for j in range(4):
                for i in range(4):
                    q = np.s_[j * T * F:(j + 1) * T * F,
                              i * T * F:(i + 1) * T * F]
                    if (ww[q] > 0.4).any():
                        mask |= 1 << (j * 4 + i)
            if mask:
                wet.append((cx, cy, mask))
    if wet:
        water_picture(os.path.join(maps, 'water.png'), WATER_DARK)
        with open(os.path.join(maps, 'water.txt'), 'w') as f:
            for r in wet:
                f.write('%d %d %d\n' % r)
    print('map %s: %d cells with water' % (a.map, len(wet)))


if __name__ == '__main__':
    main()
