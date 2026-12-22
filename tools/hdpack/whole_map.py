#!/usr/bin/env python3
"""Shrink a map's painted ground to one picture for the round map.

    whole_map.py PACK MAP [MAP ...]

Reads PACK/maps/<map>/<cx>_<cy>_<large>.png (512x512 cells; not the
_clean ones) and writes PACK/maps/<map>/whole.png, 2048x2048: 32 pixels a
cell. Where paint_wilds.py's water.txt says so, clear is painted water; what
else the cells leave clear (cells not painted) stays clear: the game shows
the original's tiles there. Run it again after painting the
ground anew. Needs numpy.
"""
import os
import re
import sys
from multiprocessing import Pool

import numpy as np

from paint_rooms import rgba
from pngio import write_png

CELL = 32
WATER = (42, 92, 128)           # the engine's, ripples and all


def shrink(job):
    path, x, y, water = job
    a = rgba(path).astype(np.float32)
    n = a.shape[0] // 4
    for i in range(16):
        if water >> i & 1:
            q = a[i // 4 * n:(i // 4 + 1) * n, i % 4 * n:(i % 4 + 1) * n]
            q[..., :3] += (np.array(WATER, np.float32) - q[..., :3]) * \
                (1 - q[..., 3:] / 255)
            q[..., 3] = 255
    k = a.shape[0] // CELL
    a = a[:k * CELL, :k * CELL]
    a[:, :, :3] *= a[:, :, 3:] / 255
    a = a.reshape(CELL, k, CELL, k, 4).mean((1, 3))
    a[:, :, :3] *= 255 / np.maximum(a[:, :, 3:], 1e-3)
    return x, y, a.clip(0, 255).round().astype(np.uint8)


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    for number in sys.argv[2:]:
        folder = os.path.join(sys.argv[1], 'maps', number)
        jobs, water = [], {}
        if os.path.exists(os.path.join(folder, 'water.txt')):
            with open(os.path.join(folder, 'water.txt')) as f:
                for line in f:
                    x, y, mask = map(int, line.split())
                    water[x, y] = mask
        for name in sorted(os.listdir(folder)):
            m = re.fullmatch(r'(\d+)_(\d+)_\d+\.png', name)
            if m:
                jobs.append((os.path.join(folder, name), int(m[1]),
                             int(m[2]),
                             water.get((int(m[1]), int(m[2])), 0)))
        out = np.zeros((64 * CELL, 64 * CELL, 4), np.uint8)
        with Pool() as pool:
            for x, y, a in pool.imap_unordered(shrink, jobs, 16):
                out[y * CELL:(y + 1) * CELL, x * CELL:(x + 1) * CELL] = a
        path = os.path.join(folder, 'whole.png')
        write_png(path + '.tmp', out.shape[1], out.shape[0],
                  [row.tobytes() for row in out])
        os.replace(path + '.tmp', path)
        print(number, len(jobs), 'cells', os.path.getsize(path) // 1024,
              'KB', flush=True)


if __name__ == '__main__':
    main()
