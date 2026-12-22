#!/usr/bin/env python3
"""Paint the rooms of an outdoor map again: wooden floors, and the furniture.

    paint_rooms.py --dump <artdump> --hd <hd> --map <id> --out <hd2>
                   [--tone 0.8] [--jobs 14]

paint_map.py knows the ground out of doors. Inside the houses that stand on
such a map (tile set 2: the inns, shops and barns of the Shire and Bree) it
takes the brown floorboards for dirt, and with them the tables, benches,
stools and counters. This goes over its cells afterwards:

  - In a tile of a room (ROOMS) a pixel is floor where the tile shows the
    plain floor's own pattern (tile 98, boards across, or 384, boards
    along). It becomes paint_indoor.py's planks, darker where the
    original's floor lies in shadow.
  - Every other pixel of the tile (walls, furniture, beds, hearths, straw)
    is the original's, brightened like paint_map.py's kept pixels.
  - The flames of torches and hearths are left clear, so they still move.
  - Tiles that are not of a room keep the pixels they have. In a _clean
    cell (see hdprops.c) the shadows of the props are kept.

Reads <hd>/maps/<map>/, writes the cells that change to <hd2>/maps/<map>/
(the same folder is fine, but then the shadows on a second run are taken
from the first run's floor: start from paint_map.py's cells). Needs numpy.
"""
import argparse
import glob
import os
import sys
from multiprocessing import Pool

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pngio import read_png, write_png  # noqa: E402
from paint_map import read_layout, LUT  # noqa: E402
from paint_indoor import plank, PLANK_RGB  # noqa: E402

F, T = 4, 32
ACROSS, ALONG = 98, 384         # the plain floors
# Tile set 2: everything seen in a room (outer walls, doorsteps and the
# boards of the bridges are not here).
ROOMS = [(96, 111), (116, 119), (131, 133), (157, 159), (196, 200),
         (272, 283), (289, 290), (294, 294), (369, 382), (384, 391), (394, 415),
         (430, 430), (492, 493), (495, 507), (548, 548), (556, 557), (640, 650),
         (665, 673),
         (680, 684), (697, 701), (766, 782), (784, 784), (948, 948), (952, 956),
         (964, 964), (968, 968)]
# the colours of the flames (0x3c-0x3f): left clear, the engine moves them
FIRE = {(252, 184, 0), (252, 192, 64), (252, 212, 112), (252, 228, 156)}
# door sills: only their floor is painted, the rest stays as it is
SILLS = {129, 130, 285, 392, 393, 429, 811}
# straw on boards: all of it as it is
STRAW = {401, 402, 403, 404, 405, 406, 407, 408, 948}
SHARE = 0.36                    # this much of the 5x5 around must match
SHADOW = 3                      # so many pixels of shadow at the floor's edge
DARK = 24                       # r+g+b below this: black, a shadow
SHADE_MIN = 0.55
G = {}


def rgba(path):
    w, h, rows = read_png(path)
    return np.frombuffer(b''.join(bytes(r) for r in rows),
                         np.uint8).reshape(h, w, 4)


def blur(a, r):
    p = np.pad(a.astype(np.float64), r, mode='edge')
    n = 2 * r + 1
    return sum(p[y:y + a.shape[0], x:x + a.shape[1]]
               for y in range(n) for x in range(n)) / (n * n)


def cross(a):
    """how many of the four neighbours are set"""
    p = np.pad(a.astype(int), 1)
    return p[:-2, 1:-1] + p[2:, 1:-1] + p[1:-1, :-2] + p[1:-1, 2:]


def is_room(tid):
    return any(a <= tid <= b for a, b in ROOMS)


def tile(tid):
    """(colours, floor kind per pixel: 0 none, 1 across, 2 along, shade)"""
    if tid not in G['tiles']:
        def art(i):
            return rgba(os.path.join(G['dump'], 'tiles', G['set'],
                                     '%d.png' % i))[:, :, :3].astype(int)
        t = art(tid)
        kind = np.zeros((T, T), int)
        shade = np.ones((T, T))
        lum = t.sum(2)
        dark = lum < DARK
        best = 0
        for k, ref in ((1, art(ACROSS)), (2, art(ALONG))):
            same = (t == ref).all(2)
            if tid in STRAW or same.sum() <= best:
                continue
            best = same.sum()
            own = {tuple(c) for c in ref.reshape(-1, 3)}
            mine = np.array([[tuple(c) in own for c in row] for row in t])
            sel = (blur(same, 2) >= SHARE) & (same | mine | dark)
            # the shadow along a wall or a table: dark, and at the floor
            for _ in range(SHADOW):
                sel |= (dark | (t == ref.min((0, 1))).all(2) | same) & \
                    (cross(sel) > 0)
            kind = np.where(sel, k, 0)
            shade = np.where(sel, np.clip(blur(lum, 2) / blur(ref.sum(2), 2),
                                          SHADE_MIN, 1.0), 1.0)
        G['tiles'][tid] = (t, kind, shade)
    return G['tiles'][tid]


def paint(path):
    name = os.path.basename(path)[:-4]
    cx, cy = (int(v) for v in name.split('_')[:2])
    ids = [[int(G['grid'][cy * 4 + j][cx * 4 + i]) for i in range(4)]
           for j in range(4)]
    rooms = [(i, j) for j in range(4) for i in range(4)
             if is_room(ids[j][i]) or ids[j][i] in SILLS]
    if not rooms:
        return 0
    out = rgba(path).copy()
    light = None
    if name.endswith('_clean'):
        plain = rgba(path[:-10] + '.png')[:, :, :3].astype(float).sum(2)
        light = np.clip((out[:, :, :3].astype(float).sum(2) + 1) /
                        (plain + 1), 0.4, 1.0)
    n = T * F
    for i, j in rooms:
        t, kind, shade = tile(ids[j][i])
        big = np.array(LUT)[t].repeat(F, 0).repeat(F, 1).astype(float)
        kd = kind.repeat(F, 0).repeat(F, 1)
        sh = shade.repeat(F, 0).repeat(F, 1)
        ay, ax = np.meshgrid(np.arange(n) + (cy * 4 + j) * n,
                             np.arange(n) + (cx * 4 + i) * n, indexing='ij')
        for k, u, v in ((1, ax, ay), (2, ay, ax)):
            s = plank(u, v)[0] * sh * G['tone']
            wood = np.minimum(255, s[:, :, None] * np.array(PLANK_RGB))
            big = np.where((kd == k)[:, :, None], wood, big)
        box = (slice(j * n, j * n + n), slice(i * n, i * n + n))
        if light is not None:
            big *= light[box][:, :, None]
        if ids[j][i] in SILLS:
            out[box][kd > 0, :3] = big[kd > 0].astype(np.uint8)
            continue
        out[box][:, :, :3] = big.astype(np.uint8)
        fire = np.array([[tuple(c) in FIRE for c in row] for row in t])
        out[box][:, :, 3] = np.where(fire, 0, 255).repeat(F, 0).repeat(F, 1)
    write_png(os.path.join(G['out'], name + '.png'), out.shape[1],
              out.shape[0], [r.tobytes() for r in out])
    return 1


def init(cfg):
    G.update(cfg, tiles={})


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    for n in ('dump', 'hd', 'map', 'out'):
        ap.add_argument('--' + n, required=True)
    ap.add_argument('--tone', type=float, default=0.8)
    ap.add_argument('--jobs', type=int, default=os.cpu_count() or 1)
    a = ap.parse_args()
    head, grid = read_layout(os.path.join(a.dump, 'maps', a.map + '.txt'))
    if head[1] != '2':
        ap.error('map %s has tile set %s; the rules are for set 2'
                 % (a.map, head[1]))
    out = os.path.join(a.out, 'maps', a.map)
    os.makedirs(out, exist_ok=True)
    cfg = {'dump': a.dump, 'set': head[1], 'grid': grid, 'tone': a.tone,
           'out': out}
    # the clean ones first: they need the plain ones as they were
    files = sorted(glob.glob(os.path.join(a.hd, 'maps', a.map, '*.png')))
    clean = [f for f in files if f.endswith('_clean.png')]
    total = 0
    with Pool(max(1, a.jobs), init, (cfg,)) as pool:
        for part in (clean, [f for f in files if f not in set(clean)]):
            total += sum(pool.imap_unordered(paint, part, 8))
    print('painted the rooms of %d cells into %s' % (total, out))


if __name__ == '__main__':
    main()
