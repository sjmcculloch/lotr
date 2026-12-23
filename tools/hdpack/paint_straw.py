#!/usr/bin/env python3
"""paint_straw.py - straw in the stables and barns of the outdoor maps.

    paint_straw.py --dump <artdump> --hd <hd> --map <id> --out <hd2>

paint_rooms.py and paint_lands.py leave the straw (STRAW, sets 2 and 290;
in set 322 the same numbers are boulders) as the original's dither. This goes over their cells: boards, and on them
stalks, drawn one by one, that thin out where the original's do (the open
side of a stall). Walls keep their pixels. Writes the cells that change, and
their _clean twins, to <hd2>/maps/<map>/. Needs numpy.
"""
import argparse
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pngio import write_png  # noqa: E402
from paint_map import read_layout  # noqa: E402
from paint_indoor import plank, PLANK_RGB  # noqa: E402
from paint_rooms import rgba, STRAW  # noqa: E402

F, T, N = 4, 32, 128            # scale, tile, tile in the cells' pixels
WALL_ABOVE = {401, 403, 406, 408}
WALL_LEFT = {405, 406, 948}
OPEN_LEFT = {401, 402}          # boards show there
OPEN_RIGHT = {407, 408}
TOP, LEFT = 14, 13              # the walls' depth in game pixels
STALKS = 420                    # a tile
SHADES = ((96, 62, 24), (142, 98, 38), (180, 134, 56), (206, 162, 76),
          (228, 190, 104))


def stalks(canvas, inside, density, ox, oy):
    """draw the stalks that start inside; layer by layer, light ones last"""
    h, w = inside.shape
    rng = np.random.default_rng(ox * 1009 + oy * 9176 + 5)
    n = STALKS * (h // N) * (w // N)
    layer = np.sort(rng.random(n))
    for k in range(n):
        x, y = rng.random() * w, rng.random() * h
        turn, size = rng.random() * np.pi, rng.uniform(16, 40)
        bend, wide = rng.uniform(-5, 5), rng.uniform(1.0, 1.7)
        tint = rng.uniform(.9, 1.1)
        if not inside[int(y), int(x)] or rng.random() > density[int(y), int(x)]:
            continue
        dx, dy = np.cos(turn), np.sin(turn) * .8
        x0, y0 = x - dx * size / 2, y - dy * size / 2
        a, b = int(max(0, min(x0, x0 + dx * size) - 8)), \
            int(min(w, max(x0, x0 + dx * size) + 9))
        c, d = int(max(0, min(y0, y0 + dy * size) - 8)), \
            int(min(h, max(y0, y0 + dy * size) + 9))
        gy, gx = np.mgrid[c:d, a:b] + .5
        along = np.clip(((gx - x0) * dx + (gy - y0) * dy)
                        / (dx * dx + dy * dy) / size, 0, 1)
        curve = bend * 4 * along * (1 - along)
        away = np.hypot(gx - x0 - along * size * dx + curve * dy,
                        gy - y0 - along * size * dy - curve * dx)
        rgb = np.array(SHADES[min(4, int(layer[k] * 5.4))]) * tint
        part = canvas[c:d, a:b]
        for wider, col in ((1.3, rgb * .45), (0, rgb)):
            m = np.clip(wide + wider + .5 - away, 0, 1)[:, :, None]
            m = m * (.55 if wider else 1)
            part[:] = part * (1 - m) + col * m


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    for n in ('dump', 'hd', 'map', 'out'):
        ap.add_argument('--' + n, required=True)
    ap.add_argument('--tone', type=float, default=.8)
    a = ap.parse_args()
    head, grid = read_layout(os.path.join(a.dump, 'maps', a.map + '.txt'))
    if head[1] not in ('2', '290'):
        sys.exit('no straw in tile set ' + head[1])
    src = os.path.join(a.hd, 'maps', a.map)
    out = os.path.join(a.out, 'maps', a.map)
    os.makedirs(out, exist_ok=True)
    grid = np.array([[int(v) for v in r] for r in grid])
    straw = np.isin(grid, list(STRAW))
    cells = sorted({(x // 4, y // 4) for y, x in zip(*np.nonzero(straw))})

    # stalls: tiles that touch, painted in one go
    seen, stalls = np.zeros_like(straw), []
    for y, x in zip(*np.nonzero(straw)):
        if seen[y, x]:
            continue
        todo, got = [(y, x)], []
        seen[y, x] = True
        while todo:
            v, u = todo.pop()
            got.append((v, u))
            for q, p in ((v + 1, u), (v - 1, u), (v, u + 1), (v, u - 1)):
                if 0 <= q < grid.shape[0] and 0 <= p < grid.shape[1] \
                        and straw[q, p] and not seen[q, p]:
                    seen[q, p] = True
                    todo.append((q, p))
        stalls.append(got)

    painted = {}                # tile -> its pixels, and which are floor
    for got in stalls:
        y0, x0 = (min(g[i] for g in got) for i in (0, 1))
        y1, x1 = (max(g[i] for g in got) + 1 for i in (0, 1))
        inside = np.zeros(((y1 - y0) * N, (x1 - x0) * N), bool)
        density = np.ones(inside.shape)
        shade = np.ones(inside.shape)
        gy, gx = np.mgrid[0:N, 0:N] / F
        for v, u in got:
            t = grid[v, u]
            box = np.s_[(v - y0) * N:(v - y0 + 1) * N,
                        (u - x0) * N:(u - x0 + 1) * N]
            m = np.ones((N, N), bool)
            if t in WALL_ABOVE:
                m &= gy >= TOP
                shade[box] *= np.clip(.62 + (gy - TOP) / 16, .62, 1)
            if t in WALL_LEFT:
                m &= gx >= LEFT
                shade[box] *= np.clip(.72 + (gx - LEFT) / 14, .72, 1)
            if t in OPEN_LEFT:
                density[box] *= np.clip((gx + 1) / 14, .06, 1) ** 1.6
            if t in OPEN_RIGHT:
                density[box] *= np.clip((33 - gx) / 14, .06, 1) ** 1.6
            inside[box] = m
        ay, ax = np.mgrid[y0 * N:y1 * N, x0 * N:x1 * N]
        wood = plank(ay, ax)[0] * a.tone * .92
        canvas = np.minimum(255, wood[:, :, None] * np.array(PLANK_RGB))
        stalks(canvas, inside, density, int(x0), int(y0))
        canvas *= shade[:, :, None]
        for v, u in got:
            box = np.s_[(v - y0) * N:(v - y0 + 1) * N,
                        (u - x0) * N:(u - x0 + 1) * N]
            painted[v, u] = canvas[box], inside[box]

    n = 0
    names = os.listdir(src)
    for cx, cy in cells:
        for name in names:
            if not name.startswith('%d_%d_' % (cx, cy)) \
                    or not name.endswith('.png'):
                continue
            pic = rgba(os.path.join(src, name)).copy()
            light = 1.0
            if name.endswith('_clean.png'):     # shadows of the props
                plain = rgba(os.path.join(src, name[:-10] + '.png'))
                light = np.clip((pic[:, :, :3].astype(float).sum(2) + 1)
                                / (plain[:, :, :3].astype(float).sum(2) + 1),
                                .4, 1)
            for (v, u), (p, m) in painted.items():
                if (u // 4, v // 4) != (cx, cy):
                    continue
                box = np.s_[(v % 4) * N:(v % 4 + 1) * N,
                            (u % 4) * N:(u % 4 + 1) * N]
                q = p * (light[box][:, :, None] if name.endswith('_clean.png')
                         else 1)
                pic[box][m, :3] = np.clip(q[m], 0, 255).astype(np.uint8)
                pic[box][m, 3] = 255
            write_png(os.path.join(out, name), pic.shape[1], pic.shape[0],
                      [r.tobytes() for r in pic])
            n += 1
    print('map %s: %d stalls, %d cells written' % (a.map, len(stalls), n))


if __name__ == '__main__':
    main()
