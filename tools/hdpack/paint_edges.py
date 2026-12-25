#!/usr/bin/env python3
"""Let the outdoor maps end in forest instead of a black wall.

    paint_edges.py --dump <artdump> --hd <hd> --map <0|2|4|6|10|12>
                   --terrain <bin> --spots <txt> --out <hd2> [--jobs 8]

A map's empty cells (large tile 0) are black. Those that can come into view
from ground one can walk to, on the widest window, get a wood made of the
map's own tree props, darker the deeper it is. What of its crowns reaches over
the map goes into props (edge_*.png, drawn over people; appended to
props.txt), its shadow into the _clean cells beside it. --terrain is
terrain_get() of 1024x1024 squares of 8 pixels, a byte each, --spots "id x y w
h" lines, as walk_trees.py has them. Writes to <hd2>/maps/<map>/ and
<hd2>/props/<map>/; not twice over the same pack. Then prop_sizes.py and
whole_map.py --only. Needs numpy.
"""
import argparse
import os
import sys
from collections import deque
from multiprocessing import get_context

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from paint_bridges import rd, wr  # noqa: E402
from paint_hills import blur  # noqa: E402

F, C, P = 4, 512, 128           # pixels a game pixel, a cell; its game pixels
FREE = (0, 2, 4, 5, 7, 9, 10, 11, 12, 14)
VIEW_X, VIEW_Y = 56, 15         # squares seen beside the leader: 448, 120 px
STEP_X, STEP_Y = 34, 22         # a tree about every so many game pixels
OVER = 40                       # how far a crown may reach over the map
MARGIN = 160                    # trees this far off can touch a cell
WATER = (42, 92, 128)
SHADE = 0.42
G = {}


def hf(x, y, k):
    n = (x * 374761393 + y * 668265263 + k * 1274126177) & 0xffffffff
    n = ((n ^ (n >> 13)) * 1103515245) & 0xffffffff
    return ((n ^ (n >> 16)) & 0xffff) / 65536.0


def reached(terrain, spots):
    """the squares one can walk to from the command spots"""
    free = np.isin(np.fromfile(terrain, np.uint8).reshape(1024, 1024), FREE)
    seen = np.zeros_like(free)
    q = deque()
    for line in open(spots):
        _, x, y, w, h = map(int, line.split())
        for j in range(y // 4, min(1023, (y + h) // 4) + 1):
            for i in range(x // 4, min(1023, (x + w) // 4) + 1):
                if free[j, i] and not seen[j, i]:
                    seen[j, i] = True
                    q.append((j, i))
    while q:
        y, x = q.popleft()
        for j, i in ((y + 1, x), (y - 1, x), (y, x + 1), (y, x - 1)):
            if 0 <= i < 1024 and 0 <= j < 1024 and free[j, i] \
                    and not seen[j, i]:
                seen[j, i] = True
                q.append((j, i))
    return seen


def shrink(a, scale):
    """picture a (8 pixels a game pixel) at F * scale, by areas"""
    h, w = a.shape[:2]
    k = F * scale / 8
    nh, nw = max(1, round(h * k)), max(1, round(w * k))
    p = a.astype(np.float64)
    p[..., :3] *= p[..., 3:] / 255
    s = np.pad(p, ((1, 0), (1, 0), (0, 0))).cumsum(0).cumsum(1)

    def at(n, m):
        e = np.linspace(0, m, n + 1)
        i = np.minimum(e.astype(int), m - 1)
        return i, e - i
    iy, fy = at(nh, h)
    ix, fx = at(nw, w)
    s = s[iy] * (1 - fy)[:, None, None] + s[iy + 1] * fy[:, None, None]
    s = s[:, ix] * (1 - fx)[None, :, None] + s[:, ix + 1] * fx[None, :, None]
    d = s[1:, 1:] - s[:-1, 1:] - s[1:, :-1] + s[:-1, :-1]
    return d * (nh / h) * (nw / w)      # premultiplied, 0..255


def sprites(folder):
    out = []
    for line in open(os.path.join(folder, 'props.txt')):
        w = line.split()
        if len(w) > 5 and w[0] == 'image' and w[1].startswith('tree'):
            a = rd(os.path.join(folder, w[2]))
            size = int(w[1].split('_')[1])
            for s in (0.8, 0.95) if size > 35 else (1.0, 1.25):
                out.append((shrink(a, s), float(w[3]) * F * s / 8,
                            float(w[4]) * F * s / 8, size))
    return out


def void_at(x, y):
    """is there nothing at game pixel x, y? (beyond the 64 cells: nothing)"""
    i, j = int(x // P), int(y // P)
    if i < 0 or j < 0:
        return False
    return i > 63 or j > 63 or bool(G['void'][j, i])


def deep(x, y, d):
    return all(void_at(x + a * d, y + b * d)
               for a in (-1, 0, 1) for b in (-1, 0, 1))


def tree(ix, iy):
    """the tree of place ix, iy of the wood, or None"""
    x = (ix + (iy & 1) * 0.5 + 0.35 * (hf(ix, iy, 1) - 0.5)) * STEP_X
    y = (iy + 0.5 * (hf(ix, iy, 2) - 0.5)) * STEP_Y
    if not void_at(x, y):
        return None
    n = len(G['trees'])
    first = int(hf(ix, iy, 3) * n)
    for k in range(n):
        im, ax, ay, _ = G['trees'][(first + k * 7) % n]
        h, w = im.shape[:2]
        x0, y0 = x - ax / F, y - ay / F
        x1, y1 = x0 + w / F, y0 + h / F
        # not farther over the map than its crown should, feet not at all
        if void_at(x0 + OVER, y1 - 8) and void_at(x1 - 14, y1 - 8) \
                and void_at((x0 + x1) / 2, y0 + OVER) \
                and void_at(x0 + OVER, y0 + OVER) \
                and void_at(x1 - 14, y0 + OVER) \
                and void_at(x, y - 10) and void_at(x, y + 6):
            return (y, x, (first + k * 7) % n)
    return None


def wood(cx, cy):
    """the trees over the cell: premultiplied rgb and alpha (0..1)"""
    out = np.zeros((C, C, 4))
    X, Y = cx * P, cy * P
    todo = []
    for iy in range((Y - MARGIN) // STEP_Y, (Y + P + MARGIN) // STEP_Y + 2):
        for ix in range((X - MARGIN) // STEP_X - 1,
                        (X + P + MARGIN) // STEP_X + 2):
            t = tree(ix, iy)
            if t:
                todo.append(t)
    for y, x, k in sorted(todo):
        im, ax, ay, _ = G['trees'][k]
        h, w = im.shape[:2]
        x0, y0 = round((x - X) * F - ax), round((y - Y) * F - ay)
        # its shadow on those behind it, then itself
        for dx, dy, what in ((-14, -12, 0), (0, 0, 1)):
            a0, b0 = x0 + dx, y0 + dy
            l, t = max(0, -a0), max(0, -b0)
            r, b = min(w, C - a0), min(h, C - b0)
            if l >= r or t >= b:
                continue
            at = np.s_[b0 + t:b0 + b, a0 + l:a0 + r]
            q = im[t:b, l:r]
            a = q[..., 3:] / 255
            if what:
                out[at][..., :3] = out[at][..., :3] * (1 - a) + q[..., :3]
                out[at][..., 3:] += (1 - out[at][..., 3:]) * a
            else:
                out[at][..., :3] *= 1 - 0.35 * a
    return out


def depth(cx, cy):
    """game pixels from each pixel of the cell to the map"""
    g = (np.arange(C) + 0.5) / F
    best = np.full((C, C), 1e9)
    for j in range(-5, 6):
        for i in range(-5, 6):
            x, y = cx + i, cy + j
            if not (0 <= x < 64 and 0 <= y < 64) or G['void'][y, x]:
                continue
            dx = np.maximum(0, np.maximum(i * P - g, g - (i + 1) * P))
            dy = np.maximum(0, np.maximum(j * P - g, g - (j + 1) * P))
            best = np.minimum(best, np.hypot(dx[None, :], dy[:, None]))
    return best


def step(d, a, b):
    t = np.clip((d - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def cell_file(cx, cy, clean):
    e = G['files'].get((cx, cy, G['cells'][cy, cx]), {})
    return e.get(True) if clean and True in e else e.get(False)


def under(cx, cy, d):
    """the ground below the wood: the map's own, turned round its edge"""
    out = np.zeros((C, C, 3)) + (34, 52, 14)
    for i, j in ((-1, 0), (1, 0), (0, -1), (0, 1)):
        x, y = cx + i, cy + j
        if not (0 <= x < 64 and 0 <= y < 64) or G['void'][y, x]:
            continue
        n = cell_file(x, y, True)
        if n is None:
            continue
        a = rd(os.path.join(G['src'], n)).astype(float)
        a = a[:, ::-1] if i else a[::-1]
        al = a[..., 3:] / 255
        a = a[..., :3] * al + np.array(WATER) * (1 - al)
        return a * (1 - 0.72 * step(d, 0, 26))[..., None]
    return out


def job(c):
    cx, cy = c
    if G['void'][cy, cx]:
        d = depth(cx, cy)
        w = wood(cx, cy)
        out = under(cx, cy, d) * (1 - w[..., 3:]) + w[..., :3]
        out *= (1 - 0.82 * step(d, 20, 400))[..., None]
        a = np.full((C, C, 4), 255, np.uint8)
        a[..., :3] = np.clip(out + 0.5, 0, 255)
        wr(os.path.join(G['out'], '%d_%d_0.png' % c), a)
        if True in G['files'].get((cx, cy, 0), {}):     # with trees' shadows
            wr(os.path.join(G['out'], '%d_%d_0_clean.png' % c), a)
        return 1, []
    # a cell of the map beside it: the crowns as props, their shadow
    w = wood(cx, cy)
    # (its shadow falls up and to the left: from the cells beside, too)
    al = np.zeros((C + 128, C + 128))
    for i, j in ((0, 0), (1, 0), (0, 1), (1, 1)):
        x, y = cx + i, cy + j
        part = w if i == j == 0 else wood(x, y)
        q = part[..., 3][:C if not j else 128, :C if not i else 128]
        al[j * C:j * C + q.shape[0], i * C:i * C + q.shape[1]] = q
    sh = blur(al, 5)[32:32 + C, 40:40 + C] * SHADE
    if sh.max() < 0.01 and w[..., 3].max() < 0.01:
        return 0, []
    n = cell_file(cx, cy, True)
    done, lines = 0, []
    if n is not None:
        a = rd(os.path.join(G['src'], n))
        al0 = a[..., 3] / 255.0
        # over clear water too
        al1 = al0 + (1 - al0) * sh
        k = al0 * (1 - sh) / np.maximum(al1, 1e-6)
        a[..., :3] = np.clip(a[..., :3] * k[..., None] + 0.5, 0, 255)
        a[..., 3] = np.clip(al1 * 255 + 0.5, 0, 255)
        n = '%d_%d_%d_clean.png' % (cx, cy, G['cells'][cy, cx])
        wr(os.path.join(G['out'], n), a)
        done = 1
    H = C // 2
    for j in (0, 1):
        for i in (0, 1):
            q = w[j * H:j * H + H, i * H:i * H + H]
            ys, xs = np.nonzero(q[..., 3] > 0.02)
            if len(ys) < 12:
                continue
            y0, y1, x0, x1 = ys.min(), ys.max() + 1, xs.min(), xs.max() + 1
            # whole game pixels, for a sharp picture
            y0, x0 = y0 // F * F, x0 // F * F
            y1, x1 = -(-y1 // F) * F, -(-x1 // F) * F
            q = q[y0:y1, x0:x1]
            im = np.zeros(q.shape, np.uint8)
            im[..., :3] = np.clip(q[..., :3] / np.maximum(q[..., 3:], 1e-6)
                                  + 0.5, 0, 255)
            im[..., 3] = np.clip(q[..., 3] * 255 + 0.5, 0, 255)
            name = 'edge_%d_%d_%d' % (cx, cy, j * 2 + i)
            wr(os.path.join(G['pout'], name + '.png'), im)
            lines.append('image %s %s.png 0 0 %d\nprop %s %d %d sorty 400\n' %
                         (name, name, F, name,
                          cx * P + (i * H + x0) // F,
                          cy * P + (j * H + y0) // F))
    return done, lines


def main():
    p = argparse.ArgumentParser()
    for n in ('dump', 'hd', 'map', 'terrain', 'spots', 'out'):
        p.add_argument('--' + n, required=True)
    p.add_argument('--jobs', type=int, default=8)
    p.add_argument('--only', help='x0,y0,x1,y1: just these cells')
    o = p.parse_args()
    if os.path.realpath(o.hd) == os.path.realpath(o.out):
        sys.exit('--out must be another folder than --hd')
    src = os.path.join(o.hd, 'maps', o.map)
    props = os.path.join(o.hd, 'props', o.map)
    text = open(os.path.join(props, 'props.txt')).read()
    if 'image edge_' in text:
        sys.exit('this pack has its edges already')
    cells = np.array([list(map(int, r.split())) for r in open(
        os.path.join(o.dump, 'maps', o.map + '_cells.txt'))][1:])
    void = cells == 0
    files = {}
    for n in os.listdir(src):
        w = n[:-4].split('_')
        if n.endswith('.png') and n[0].isdigit():
            files.setdefault(tuple(map(int, w[:3])), {})[len(w) > 3] = n
    G.update(cells=cells, void=void, files=files, src=src,
             trees=sprites(props), out=os.path.join(o.out, 'maps', o.map),
             pout=os.path.join(o.out, 'props', o.map))
    seen = reached(o.terrain, o.spots)
    sums = np.pad(seen.astype(np.int64), ((1, 0), (1, 0))).cumsum(0).cumsum(1)
    todo = set()
    for y in range(64):
        for x in range(64):
            x0, y0 = max(0, x * 16 - VIEW_X), max(0, y * 16 - VIEW_Y)
            x1 = min(1024, x * 16 + 16 + VIEW_X)
            y1 = min(1024, y * 16 + 16 + VIEW_Y)
            if sums[y1, x1] - sums[y0, x1] - sums[y1, x0] + sums[y0, x0] \
                    and void[max(0, y - 1):y + 2, max(0, x - 1):x + 2].any():
                todo.add((x, y))
    if o.only:
        a = list(map(int, o.only.split(',')))
        todo = {c for c in todo if a[0] <= c[0] <= a[2] and a[1] <= c[1] <=
                a[3]}
    os.makedirs(G['pout'], exist_ok=True)
    with get_context('fork').Pool(o.jobs) as pool:
        r = pool.map(job, sorted(todo), 2)
    with open(os.path.join(G['pout'], 'props.txt'), 'w') as f:
        f.write(text.rstrip('\n') + '\n# the wood at the map\'s edge\n' +
                ''.join(''.join(q[1]) for q in r))
    print('map %s: %d cells, %d props' % (o.map, sum(q[0] for q in r),
                                          sum(len(q[1]) for q in r)))


if __name__ == '__main__':
    main()
