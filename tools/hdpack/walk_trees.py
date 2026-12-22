#!/usr/bin/env python3
"""Let the party walk under the HD trees: only their trunks stay in the way.

    walk_trees.py --terrain T.bin --spots S.txt --props <hd>/props/<map>
                  --out walk.txt [--picture P.png]

The original blocks everything a tree's picture covers, crown and all, so a
gap between two trees that looks open is often shut. The props stand on
their trunks and fade when someone is behind them, so there the crown need
not block. This writes the cells (8x8 map pixels) that open as
<hd>/props/<map>/walk.txt, "free <x> <y> <width>" per line; the engine opens
them only while the props are shown (hdprops.c).

T.bin is terrain_get() of all 1024x1024 cells, a byte each, row by row;
S.txt the map's command spots, "id x y w h" in character units (4 a cell).
Both come from a harness outside the repo.

Nothing the original keeps apart may be joined, so a tree is left as it is
  - unless the blocked cells it stands in are those of single trees only
    (no hedge, wall, wood or water touches them);
  - if opening it would join two parts of the map that were not connected;
  - if it would open a way round a command spot (the same test, with the
    spot's places taken out: each alone, and all of them).
"""
import argparse
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pngio import write_png  # noqa: E402

N = 1024
BLOCKED = (1, 3, 6, 8, 13, 15)  # terrain_free(): 3 (rock) until one climbs
CROWN = 1                       # the terrain under trees
NOOK = 12                       # places; smaller shut-in parts do not count
REACH = 4                       # cells from a part to the trees round it


def label(free):
    """number the 4-connected parts of a mask (0: not in it)"""
    parent = [0]

    def find(a):
        while parent[a] != a:
            parent[a] = parent[parent[a]]
            a = parent[a]
        return a

    runs, prev = [], []
    for y in range(free.shape[0]):
        d = np.diff(np.concatenate(([0], free[y].astype(np.int8), [0])))
        row, i = [], 0
        for s, e in zip(np.nonzero(d == 1)[0], np.nonzero(d == -1)[0]):
            k = len(parent)
            parent.append(k)
            while i < len(prev) and prev[i][1] <= s:
                i += 1
            j = i
            while j < len(prev) and prev[j][0] < e:
                a, b = find(prev[j][2]), find(k)
                parent[max(a, b)] = min(a, b)
                j += 1
            row.append((s, e, k))
        runs.append(row)
        prev = row
    out = np.zeros(free.shape, np.int32)
    for y, row in enumerate(runs):
        for s, e, k in row:
            out[y, s:e] = find(k)
    return out


def stand(blocked):
    """where a character can stand: three free cells below its own"""
    f = ~blocked
    s = np.zeros_like(f)
    s[:-1, :-2] = f[1:, :-2] & f[1:, 1:-1] & f[1:, 2:]
    return s


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    for n in ('terrain', 'spots', 'props', 'out'):
        ap.add_argument('--' + n, required=True)
    ap.add_argument('--picture')
    a = ap.parse_args()
    terrain = np.fromfile(a.terrain, np.uint8).reshape(N, N)
    blocked = np.isin(terrain, BLOCKED)

    trees = []
    for line in open(os.path.join(a.props, 'props.txt')):
        w = line.split()
        if len(w) > 3 and w[0] == 'prop' and w[1].startswith('tree'):
            scale = float(w[w.index('scale') + 1]) if 'scale' in w else 1.0
            size = float(w[1].split('_')[1]) * scale    # its crown, px
            trees.append((float(w[2]), float(w[3]), size))

    # what each tree covers, and the trunk that stays
    owner = np.zeros((N, N), bool)
    trunk = np.zeros((N, N), bool)
    for x, y, size in trees:
        r = size / 2 + 10
        x0, x1 = int((x - r) // 8), int((x + r) // 8)
        y0, y1 = int((y - size - 14) // 8), int((y + 14) // 8)
        owner[max(0, y0):y1 + 1, max(0, x0):x1 + 1] = True
        t = max(4.0, size * 0.22)
        trunk[int((y - t * 1.2) // 8):int((y + 2) // 8) + 1,
              int((x - t) // 8):int((x + t) // 8) + 1] = True

    # where each command spot fires, as places to stand
    spots = {}
    for line in open(a.spots):
        k, x, y, w, h = map(int, line.split())
        m = spots.setdefault(k, np.zeros((N, N), bool))
        m[y // 4:(y + h) // 4 + 1, x // 4:(x + w) // 4 + 1] = True

    # whole groups of blocked cells: opened or left as they are
    group = label(blocked)
    bad = np.unique(group[blocked & (~owner | (terrain != CROWN))])
    single = blocked & ~np.isin(group, bad)
    n_single = len(np.unique(group[single]))
    opened = single & ~trunk
    before = stand(blocked)

    def keep_apart(gone, opened):
        """close trees again until, without the places in gone, no two
        parts are joined that were not"""
        old = label(before & ~gone)
        size = np.bincount(old.ravel())
        story = np.unique(old[fires & ~gone])
        # nooks between trees that nothing leads to and nothing is in
        nook = (size < NOOK) & ~np.isin(np.arange(len(size)), story)
        old = np.where(nook[old], 0, old)
        while True:
            new = label(stand(blocked & ~opened) & ~gone)
            both = (old > 0) & (new > 0)
            pairs = np.unique(np.stack([new[both], old[both]], 1), axis=0)
            k, c = np.unique(pairs[:, 0], return_counts=True)
            if not (c > 1).any():
                return opened
            # the trees at the smaller parts
            drop = np.zeros((N + 2 * REACH, N + 2 * REACH), bool)
            for j in k[c > 1]:
                parts = sorted(pairs[pairs[:, 0] == j, 1],
                               key=lambda q: size[q])
                m = np.isin(old, parts[:-1])
                for dy in range(2 * REACH + 1):
                    for dx in range(2 * REACH + 1):
                        drop[dy:dy + N, dx:dx + N] |= m
            drop = drop[REACH:-REACH, REACH:-REACH]
            g = np.unique(group[drop & opened])
            if not len(g):
                sys.exit('cannot keep two parts of the map apart')
            opened = opened & ~np.isin(group, g)

    none = np.zeros((N, N), bool)
    fires = np.logical_or.reduce(list(spots.values()))
    opened = keep_apart(none, opened)
    n_apart = len(np.unique(group[opened]))
    opened = keep_apart(fires, opened)
    for m in spots.values():
        opened = keep_apart(m, opened)

    gained = stand(blocked & ~opened) & ~stand(blocked)
    print('%d trees; groups of single trees %d, joining nothing %d, opened '
          '%d; %d cells open, %d more places to stand'
          % (len(trees), n_single, n_apart, len(np.unique(group[opened])),
             opened.sum(), gained.sum()))
    with open(a.out, 'w') as f:
        f.write('# ground under the crowns of the trees (walk_trees.py), in '
                'cells of 8x8\n# map pixels: free <x> <y> <width>\n')
        for y in range(N):
            d = np.diff(np.concatenate(([0], opened[y].astype(np.int8), [0])))
            for s, e in zip(np.nonzero(d == 1)[0], np.nonzero(d == -1)[0]):
                f.write('free %d %d %d\n' % (s, y, e - s))
    if a.picture:
        c = np.zeros((N, N, 4), np.uint8)
        c[:] = (60, 110, 50, 255)
        c[blocked] = (30, 30, 30, 255)
        c[opened] = (250, 220, 60, 255)
        write_png(a.picture, N, N, [r.tobytes() for r in c])


if __name__ == '__main__':
    main()
