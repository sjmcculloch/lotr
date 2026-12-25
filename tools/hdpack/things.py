#!/usr/bin/env python3
"""Draw the things that are no people anew: the wooden door (shape 317, map 1)
and the raft (221, map 5), which the engine otherwise shows with the original's
pixels. (The swan ship, 65, is on no map of Vol. I.)

    things.py --out <hd>

Writes <hd>/shapes/<shape>_0.png, four times the original's size, drawn here
from nothing but the measures below. Needs numpy.
"""
import argparse
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from paint_bridges import wr  # noqa: E402
from paint_indoor import hf  # noqa: E402

F, S = 4, 4                     # pack pixels a game pixel, samples a pixel
INK = np.array((34, 22, 14.))


def grid(w, h):
    """the samples' places in game pixels"""
    k = F * S
    return np.meshgrid((np.arange(w * k) + 0.5) / k,
                       (np.arange(h * k) + 0.5) / k)


def noise(x, y, seed):
    i, j = np.floor(x).astype(np.int64), np.floor(y).astype(np.int64)
    a, b = x - i, y - j
    a, b = a * a * (3 - 2 * a), b * b * (3 - 2 * b)
    return (hf(i, j, seed) * (1 - a) + hf(i + 1, j, seed) * a) * (1 - b) + \
        (hf(i, j + 1, seed) * (1 - a) + hf(i + 1, j + 1, seed) * a) * b


def wood(along, across, board, seed, rgb=(126, 80, 46)):
    """a board's colour: grain along it, each a little different"""
    k = 0.86 + 0.26 * hf(board.astype(np.int64), 0 * board.astype(np.int64),
                         seed)
    g = noise(along / 9 + 31 * board, across * 2.6, seed + 1)
    k = k * (0.86 + 0.28 * g)
    k = np.where(noise(along / 14 + 7 * board, across * 5, seed + 2) > 0.8,
                 k * 0.8, k)
    return k[..., None] * np.array(rgb, float)


def spread(m, r):
    """m and all within r samples of it"""
    out = m.copy()
    for _ in range(r):
        p = np.pad(out, 1)
        out = p[1:-1, 1:-1] | p[:-2, 1:-1] | p[2:, 1:-1] | p[1:-1, :-2] | \
            p[1:-1, 2:]
    return out


def finish(rgb, m, line=5):
    """an outline inside the shape's edge, then down to pack pixels"""
    edge = m & spread(~np.pad(m, 1), line)[1:-1, 1:-1]
    rgb = np.where(edge[..., None], INK, rgb)
    h, w = m.shape[0] // S, m.shape[1] // S
    a = m.astype(float)

    def small(v):
        return v.reshape(h, S, w, S).mean((1, 3))
    al = small(a)
    out = np.dstack([small(rgb[..., i] * a) / np.maximum(al, 1e-6)
                     for i in range(3)] + [al * 255])
    return out.clip(0, 255).round().astype(np.uint8)


def door():
    x, y = grid(55, 21)
    # its top lies level, its front leans as the walls do
    top = (y < 6) & (x > 0.2) & (x < 40.8)
    u = x - np.maximum(y - 6, 0) * 0.98 - np.where(top, 0, 0.2)
    front = (y >= 6) & (y < 20.8) & (u > 0) & (u < 40.6)
    b = np.floor(u / 6.8)
    f = u / 6.8 - b
    rgb = wood(y, u, b, 81) * 0.92
    rgb *= np.where((f < 0.07) | (f > 0.95), 0.45, 1)[..., None]
    rgb *= (1.02 - 0.018 * np.maximum(y - 6, 0))[..., None]
    for at in (9, 16):          # two iron bands with nails
        band = front & (abs(y - at) < 1.15)
        iron = np.array((74, 74, 82)) * (1.12 - 0.35 * (y - at + 1.1))[
            ..., None]
        rgb = np.where(band[..., None], iron, rgb)
        rgb = np.where((front & (y > at + 1.15) & (y < at + 1.7))[..., None],
                       rgb * 0.55, rgb)
        nail = band & (np.hypot((f - 0.5) * 6.8, y - at) < 0.55)
        rgb = np.where(nail[..., None], (150, 150, 160), rgb)
    lit = wood(x, y, b * 0, 85, (164, 110, 66))
    lit *= np.where((f < 0.05) | (f > 0.97), 0.6, 1)[..., None]
    rgb = np.where((y < 6)[..., None], lit, rgb)
    rgb = np.where((abs(y - 6) < 0.3)[..., None], INK, rgb)
    return finish(rgb, top | front)


def raft():
    x, y = grid(49, 39)
    x, y = x - 3, y - 2         # where the original has its logs
    n = 9
    d = 32 / n
    b = np.floor(y / d)
    v = y / d - b - 0.5         # across a log
    ends = 1.6 * hf(b.astype(np.int64), 0 * b.astype(np.int64), 91)
    more = 1.6 * hf(b.astype(np.int64), 1 + 0 * b.astype(np.int64), 91)
    m = (b >= 0) & (b < n) & (x > ends + 0.6 * (2 * v) ** 4) & \
        (x < 41.5 - more - 0.6 * (2 * v) ** 4)
    rgb = wood(x, y, b, 92, (138, 94, 56)) * \
        (1.12 - 0.5 * (v + 0.35) ** 2 - 0.5 * np.maximum(v, 0))[..., None]
    rgb = np.where((abs(v) > 0.44)[..., None], INK, rgb)
    for at in (6.5, 32.5):      # two beams across, tied with rope
        beam = (abs(x - at) < 1.9) & (y > -0.6) & (y < 32.6)
        fall = (x > at + 1.9) & (x < at + 3) & m
        rgb = np.where(fall[..., None], rgb * 0.55, rgb)
        w = wood(y, x, 0 * b + at, 95, (156, 108, 64)) * \
            (1.08 - 0.18 * (x - at + 1))[..., None]
        w = np.where((abs(abs(x - at) - 1.75) < 0.2)[..., None], INK, w)
        rgb = np.where(beam[..., None], w, rgb)
        rope = beam & (abs((b % 2) - 0) < 0.5) & (abs(v) < 0.26)
        twist = 0.85 + 0.25 * np.sin((x + y * 1.6) * 5)
        rgb = np.where(rope[..., None], twist[..., None] *
                       np.array((206, 180, 128)), rgb)
        m |= beam
    return finish(rgb, m)


def main():
    p = argparse.ArgumentParser()
    p.add_argument('--out', required=True)
    out = os.path.join(p.parse_args().out, 'shapes')
    os.makedirs(out, exist_ok=True)
    for n, a in ((317, door()), (221, raft())):
        wr(os.path.join(out, '%d_0.png' % n), a)
        print('%d_0.png %dx%d' % (n, a.shape[1], a.shape[0]))


if __name__ == '__main__':
    main()
