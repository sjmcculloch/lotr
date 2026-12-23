#!/usr/bin/env python3
"""Paint an indoor map's floors, caves and rock as HD map-cell art.

    paint_indoor.py --dump <artdump> --hd <hd> --map <id>
                    [--maps <dir>] [--cells cx0 cy0 cx1 cy1]
                    [--margin 4 2] [--tone 0.8] [--jobs 14]

The indoor counterpart of paint_map.py, for Vol. I tile sets 10 (the
indoor maps 1, 3, 5, 7, 11) and 314 (Moria, 9, and Dol Guldur, 13). Reads
dumpart's output (tiles/<set>/<id>.png, maps/<map>.txt, <map>_cells.txt)
and writes one 512x512 PNG per map cell:
    <hd>/maps/<map>/<cx>_<cy>_<large tile>.png

Unlike paint_map.py it needs no textures: the materials are drawn
procedurally, in map coordinates, so there is nothing to tile or join.

How a cell is painted (the cell plus one tile of its real neighbours, so
two cells agree where they meet), checking in this order (ice first):
  - Solid dark objects (a 5x5 square of one dark grey: the plinths) keep
    their original pixels, with a 3 pixel rim.
  - Cave floor: near-black, with brown flecks (tiles 31, 36), and the
    dithered black of cave mouths. Where the neighbourhood is mostly dark
    greys, black and flecks, with little light grey, or a third black.
    The shares are interpolated between game pixels so its edge is
    smooth. Painted as dark packed earth with pebbles.
  - Floor (the brown speckle of houses, tile 56, FLOOR_COLOURS): planks
    running east-west. Only out to FLOOR_GROW pixels from where a 19x19
    square is almost all floor colour or black, so crates (solid 16x16
    blocks of the same browns) keep their pixels; lone black specks
    touching floor are floor too.
  - Hall floor (tile 1: a third darkest grey, no black): square-cut
    flagstones, so built halls differ from the rock around them.
  - Rock (tile 13, ROCK_COLOURS): rounded stones with dark cracks, lit
    from the top left. Rock colours next to wall-only colours (light
    greys, wall-trim browns) belong to the wall, and grey regions smaller
    than ROCK_MIN_AREA are objects (the stove). Flecks and greys left at
    a cave's ragged edge go to the rock.
  - Map 7's icy area (tiles 452-493, as its colours are wall colours
    too): snow drifts where the light ice colours win, a cracked ice
    sheet where the low ones do (the walkable floor); the ladders drawn
    in it keep their pixels.
  - All are shaded by the original's blurred brightness (relative to the
    material's own average, sampled between game pixels), so the shadows
    walls cast stay.
  - Everything else (walls, doors, furniture, lamps, rugs) keeps its
    original pixels, brightened with a gamma of 0.85, scaled up blocky.
  - In palette-cycling tiles (wall lamps, fire, water) the materials are
    painted as anywhere else and the rest is left transparent, so the
    engine shows the lamp, fire or water animated.

Set 314 is drawn like set 10 in other colours (SET_314): its greys are
told apart as set 10's and the materials painted in its own bluish ones.
It has no house floors. What is carved into its stone floor in the floor's
own greys (tombs, wells, pits' rims: CARVED) is found by comparing with
the plain floor tile and keeps its pixels; the eyes in Dol Guldur's floor
(EYES) are cut into the flagstones as lines. Its lake is left clear, with
smooth shores, and gets the game's moving water (water.txt, water.png as
paint_wilds.py writes them, darker).

Plain rock cells (large tile 0) further than --margin from anything else
are not painted: the view never reaches them.

The output is deterministic: the same inputs give byte-identical PNGs.
Needs numpy (Debian/Ubuntu: apt install python3-numpy). Every step is
done on whole arrays in the same order of operations as a per-pixel
loop would, so the masks and textures are exact.
"""
import argparse
import os
import sys
from multiprocessing import Pool

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pngio import read_png, write_png  # noqa: E402
from paint_map import read_layout, read_cycling  # noqa: E402
import stonework  # noqa: E402

# ---- tuned for Vol. I tile set 10 ----------------------------------------
FLOOR, ROCK, CAVE, HALL, SNOW, ICE = 0, 1, 2, 3, 4, 5
FLOOR_COLOURS = {(76, 48, 24), (60, 36, 20), (92, 60, 32), (40, 28, 12),
                 (108, 68, 36), (24, 16, 8)}
ROCK_COLOURS = {(60, 60, 60), (76, 76, 76), (40, 40, 40), (96, 96, 96),
                (20, 20, 20)}
BLACK = (0, 0, 0)       # in both: cracks in rock, specks in the floor
DARK_GREYS = {(40, 40, 40), (20, 20, 20)}
CAVE_BROWNS = {(40, 28, 12), (60, 36, 20)}   # flecks in the cave floor
CAVE_SHARE = 0.6        # dark greys + black + flecks around a cave pixel
CAVE_GREY = 0.5         # of which dark greys at least (not plank floor)
CAVE_BLACK = 0.4        # or this much black: dithered cave mouths
CAVE_LIGHT = 0.25       # and less than this of the light greys
LIGHT_GREYS = {(60, 60, 60), (76, 76, 76), (96, 96, 96)}
DARKEST = (20, 20, 20)
HALL_DARK = 0.2         # hall floor (tile 1): a third darkest grey ...
HALL_BLACK = 0.06       # ... and no black (rock, tile 13, has 15%)
HALL_LIGHT = 0.25       # ... and light greys (cave floor has none)
SOLID = 2               # a pixel inside a (2*SOLID+1)^2 square of one dark
SOLID_NEAR = 3          # colour is an object (plinth); kept with this rim
FLOOR_CORE = 9          # planks grow from where a (2*9+1)^2 square is
FLOOR_DENSE = 0.95      # this much floor colour or black (crates, 16x16 px
                        # each, never get there), and out by FLOOR_GROW
FLOOR_GROW = 20
BLUR_CAVE = 3
# Map 7's icy area: raised ice (tile 459: the light three) and the
# walkable floor between (454, edged by 453/461: the low three). Its
# colours are all wall colours too, and walls are up to 20 px wide, so
# the area is found by its tiles (452-493, used on map 7 only). The two
# ladders (479, 494) are drawn in ice colours too, over plain tile 455:
# in their tiles the pixels that differ from 455, with a 1 px rim, stay.
LADDER_TILES = frozenset((479, 494))
LADDER_BASE = 455
ICE_TILES = frozenset(range(452, 494)) | LADDER_TILES
ICE_HIGH = {(192, 192, 192)}
ICE_LOW = {(108, 100, 124), (80, 76, 100), (56, 52, 72)}
ICE_COLOURS = ICE_HIGH | ICE_LOW | {(132, 128, 148), (164, 156, 176)}
ROCK_EDGE = 0.3         # rock share that takes leftover flecks by caves
ROCK_MIN_AREA = 900     # smaller grey regions are objects (stoves), not rock
WALL_NEAR = 2           # rock colours this close to a wall colour are wall
SHARE = 0.6             # blurred share of the material needed to paint it
BLACK_SHARE = 0.85      # black is floor only deep inside it (stoves, ...),
                        # or as a lone speck touching floor (by the walls)
REF = [49.0, 51.0, 34.0, 51.0, 151.0, 124.0]   # brightness in the original
SHADE = [(0.45, 1.12), (0.7, 1.08), (0.15, 1.2), (0.6, 1.1),   # (lum / ref)
         (0.6, 1.15), (0.45, 1.15)]
SHADE_POW = [0.8, 0.5, 1.0, 0.6, 0.8, 0.8]
GAMMA = 0.85
BLUR_CLASS, BLUR_LUM = 2, 4
# Planks: HD pixels (4 per game pixel).
PLANK_W, PLANK_L = 24, 256
PLANK_RGB = (132, 86, 50)
# Stones: HD pixels.
STONE = 88
ROCK_RGB = (104, 98, 92)
# Cave floor: dark packed earth with pebbles, HD pixels.
CAVE_RGB = (66, 58, 50)
PEBBLE = 22
# Hall floor: square-cut flagstones in running bond, HD pixels.
FLAG_W, FLAG_H = 72, 56
HALL_RGB = (98, 96, 104)
# Ice: snow drifts on the raised ice, a cracked ice sheet on the floor.
SNOW_RGB = (200, 198, 222)
ICE_RGB = (150, 152, 184)
ICE_CRACK = 150
# Tile set 314: colour -> what it is in set 10, for telling materials apart
SET_314 = {(72, 72, 88): (96, 96, 96), (52, 56, 68): (76, 76, 76),
           (36, 36, 52): (60, 60, 60), (20, 20, 32): (40, 40, 40),
           (8, 8, 12): (20, 20, 20), (28, 16, 8): (40, 28, 12),
           (48, 32, 16): (60, 36, 20)}
RGB_314 = {1: (88, 88, 106), 2: (58, 54, 56), 3: (92, 94, 114)}
WATER_314 = {(0, 0, 112)}   # beds have it too, so by place:
LAKES = {9: (7, 34, 12, 39)}    # map: cells x0 y0 x1 y1
FLOOR_TILE = 1
CARVED = frozenset((32, 33, 34, 35, 64, 129, 130, 131, 132, 260, 261, 262,
                    263, 264, 265, 330, 331, 332, 333, 411, 418, 419, 420,
                    252, 253, 254, 255, 256, 257, 258, 259, 268, 269, 270,
                    271, 272, 273, 274, 275))
CARVED_SHARE = 0.75     # of a 5x5 square, unlike the plain floor
EYES = {508: 0, 509: 1}     # left and right half
WATER_DARK = 0.62
# ---------------------------------------------------------------------------

F = 4
T = 32
MG = T
N = 4 * T + 2 * MG
OUT = 4 * T * F

LUT = np.array([min(255, int(255 * (i / 255.0) ** GAMMA + 0.5))
                for i in range(256)], dtype=np.uint8)
G = {}


def code(rgb):
    return (rgb[0] << 16) | (rgb[1] << 8) | rgb[2]


def codes(colours):
    return np.array(sorted(code(c) for c in colours), dtype=np.int64)


C_FLOOR = codes(FLOOR_COLOURS)
C_ROCK = codes(ROCK_COLOURS)
C_DARK = codes(DARK_GREYS)
C_BROWN = codes(CAVE_BROWNS)
C_LIGHT = codes(LIGHT_GREYS)
C_BLACK = code(BLACK)
C_DARKEST = code(DARKEST)
C_ICE = codes(ICE_COLOURS)
C_ICE_HIGH = codes(ICE_HIGH)
C_ICE_LOW = codes(ICE_LOW)


def init(cfg):
    G.clear()
    G.update(cfg)
    G['tiles'] = {}


def tile(tid):
    """a tile's pixels, (T, T, 3) uint8"""
    cache = G['tiles']
    if tid not in cache:
        w, h, rows = read_png(os.path.join(G['dump'], 'tiles', G['set'],
                                           '%d.png' % tid))
        a = np.frombuffer(b''.join(bytes(r) for r in rows), dtype=np.uint8)
        cache[tid] = a.reshape(h, w, 4)[:, :, :3]
    return cache[tid]


def ladder(tid):
    """the ladder's pixels in a ladder tile, (T, T) bool: where it differs
    from the plain ice tile it was drawn on, with a 1 px rim"""
    key = ('ladder', tid)
    cache = G['tiles']
    if key not in cache:
        d = ~(tile(tid) == tile(LADDER_BASE)).all(axis=2)
        g = d.copy()
        g[1:, :] |= d[:-1, :]
        g[:-1, :] |= d[1:, :]
        g2 = g.copy()
        g2[:, 1:] |= g[:, :-1]
        g2[:, :-1] |= g[:, 1:]
        cache[key] = g2
    return cache[key]


def shift(a, d, axis):
    """a moved by d along axis, edge pixels repeated (a[clamp(i + d)])"""
    idx = np.clip(np.arange(N) + d, 0, N - 1)
    return np.take(a, idx, axis=axis)


def blur(a, r):
    """box blur, edges clamped; sums taken in the order of the plain loop
    (d = -r .. r, rows then columns), so results are bit for bit the same"""
    k = float((2 * r + 1) ** 2)
    a = a.astype(np.float64)
    b = 0
    for d in range(-r, r + 1):
        b = b + shift(a, d, 1)
    c = 0
    for d in range(-r, r + 1):
        c = c + shift(b, d, 0)
    return c / k


def dilate(a, r):
    """True where a is set anywhere in the (2r+1)^2 square around"""
    a = a.astype(bool)
    b = np.zeros_like(a)
    for d in range(-r, r + 1):
        b |= shift(a, d, 1)
    c = np.zeros_like(a)
    for d in range(-r, r + 1):
        c |= shift(b, d, 0)
    return c


def drop_small(a, area):
    """clear 8-connected regions of a smaller than area pixels"""
    grid = a.tolist()
    out = a.copy()
    seen = [[False] * N for _ in range(N)]
    for y in range(N):
        for x in range(N):
            if not grid[y][x] or seen[y][x]:
                continue
            seen[y][x] = True
            stack, comp = [(y, x)], []
            while stack:
                cy, cx = stack.pop()
                comp.append((cy, cx))
                for dy in (-1, 0, 1):
                    for dx in (-1, 0, 1):
                        ny, nx = cy + dy, cx + dx
                        if 0 <= ny < N and 0 <= nx < N and grid[ny][nx] \
                                and not seen[ny][nx]:
                            seen[ny][nx] = True
                            stack.append((ny, nx))
            if len(comp) < area:
                ys, xs = zip(*comp)
                out[list(ys), list(xs)] = False
    return out


M32 = np.uint64(0xffffffff)


def h32(*v):
    """small deterministic integer hash, elementwise"""
    x = np.uint64(0x9E3779B9)
    for n in v:
        n = (np.asarray(n, dtype=np.int64) & 0xffffffff).astype(np.uint64)
        x = ((x ^ n) * np.uint64(0x85EBCA6B)) & M32
        x ^= x >> np.uint64(13)
        x = (x * np.uint64(0xC2B2AE35)) & M32
        x ^= x >> np.uint64(16)
    return x


def hf(*v):
    return h32(*v).astype(np.float64) / 4294967296.0


def hmod(m, *v):
    return (h32(*v) % np.uint64(m)).astype(np.int64)


def plank(ax, ay):
    row = ay // PLANK_W
    yin = ay % PLANK_W
    off = hmod(PLANK_L, row, 7)
    board = (ax + off) // PLANK_L
    xin = (ax + off) % PLANK_L
    tint = 0.86 + 0.22 * hf(row, board)
    ph = hf(row, board, 3) * 6.283
    grain = (np.sin(ax * 0.045 + yin * 0.55 + ph) * 0.05 +
             np.sin(ax * 0.011 + ph * 2.0 + yin * 0.21) * 0.06)
    kx = hmod(PLANK_L - 60, row, board, 5) + 30
    dx, dy = (xin - kx) / 7.0, (yin - PLANK_W / 2.0) / 4.0
    d = dx * dx + dy * dy
    knot = np.where((hmod(5, row, board, 9) == 0) & (d < 1.0),
                    0.72 + 0.2 * d, 1.0)
    s = tint * (1.0 + grain) * knot
    s = np.where((yin == 0) | (yin == PLANK_W - 1) | (xin < 2), s * 0.42,
                 np.where((yin == 1) | (xin == 2), s * 1.12,
                          np.where(yin == PLANK_W - 2, s * 0.8, s)))
    nail = (np.isin(xin, (7, 8)) | np.isin(PLANK_L - xin, (7, 8))) & \
        (np.isin(yin, (5, 6)) | np.isin(PLANK_W - yin, (6, 7)))
    return np.where(nail, s * 0.55, s), PLANK_RGB


def stone(ax, ay):
    gx, gy = ax // STONE, ay // STONE
    best0 = np.full(ax.shape, 1e18)
    best1 = np.full(ax.shape, 1e18)
    bpx, bpy = np.zeros(ax.shape), np.zeros(ax.shape)
    bcx, bcy = np.zeros(ax.shape, np.int64), np.zeros(ax.shape, np.int64)
    for j in (-1, 0, 1):
        for i in (-1, 0, 1):
            cx, cy = gx + i, gy + j
            px = (cx + 0.15 + 0.7 * hf(cx, cy, 1)) * STONE
            py = (cy + 0.15 + 0.7 * hf(cx, cy, 2)) * STONE
            d = (ax - px) ** 2 + (ay - py) ** 2
            first = d < best0
            second = ~first & (d < best1)
            best1 = np.where(first, best0, np.where(second, d, best1))
            best0 = np.where(first, d, best0)
            bpx = np.where(first, px, bpx)
            bpy = np.where(first, py, bpy)
            bcx = np.where(first, cx, bcx)
            bcy = np.where(first, cy, bcy)
    edge = np.sqrt(best1) - np.sqrt(best0)
    r = 0.55 * STONE
    vx, vy = (ax - bpx) / r, (ay - bpy) / r
    lit = -(vx * 0.55 + vy * 0.75)
    s = 0.82 + 0.3 * lit
    s = np.where(edge < 6.0, s * np.where(lit < 0, 0.8, 1.15), s)
    s = s * (0.88 + 0.2 * hf(bcx, bcy, 4))
    s = s * (0.95 + 0.1 * hf(ax >> 2, ay >> 2, 6))
    s = np.maximum(0.3, np.minimum(1.3, s))
    return np.where(edge < 3.0, 0.28, s), ROCK_RGB


def vnoise(ax, ay, size, seed):
    """smooth value noise in [0, 1)"""
    fx, fy = ax / float(size), ay / float(size)
    ix, iy = np.floor(fx).astype(np.int64), np.floor(fy).astype(np.int64)
    tx, ty = fx - ix, fy - iy
    tx, ty = tx * tx * (3 - 2 * tx), ty * ty * (3 - 2 * ty)
    a = hf(ix, iy, seed) + (hf(ix + 1, iy, seed) - hf(ix, iy, seed)) * tx
    b = hf(ix, iy + 1, seed) + \
        (hf(ix + 1, iy + 1, seed) - hf(ix, iy + 1, seed)) * tx
    return a + (b - a) * ty


def earth(ax, ay):
    s = 0.84 + 0.22 * vnoise(ax, ay, 96, 11) + 0.12 * vnoise(ax, ay, 24, 12)
    s = s * (0.94 + 0.12 * hf(ax >> 1, ay >> 1, 13))
    gx, gy = ax // PEBBLE, ay // PEBBLE
    out = np.zeros(ax.shape)
    done = np.zeros(ax.shape, bool)
    for j in (-1, 0, 1):
        for i in (-1, 0, 1):
            cx, cy = gx + i, gy + j
            on = ~done & (hmod(3, cx, cy, 14) == 0)
            r = 3.0 + 4.0 * hf(cx, cy, 15)
            px = (cx + 0.2 + 0.6 * hf(cx, cy, 16)) * PEBBLE
            py = (cy + 0.2 + 0.6 * hf(cx, cy, 17)) * PEBBLE
            vx, vy = (ax - px) / r, (ay - py) / r
            hit = on & (vx * vx + vy * vy < 1.0)
            out = np.where(hit, s * (1.05 - 0.35 * (vx * 0.55 + vy * 0.75)),
                           out)
            done |= hit
            vx, vy = vx - 0.45, vy - 0.55     # its shadow, bottom right
            s = np.where(on & ~hit & (vx * vx + vy * vy < 1.0), s * 0.7, s)
    return np.where(done, out, s), CAVE_RGB


def flag(ax, ay):
    row = ay // FLAG_H
    off = (FLAG_W // 2) * (row & 1) + hmod(9, row, 21)
    col = (ax + off) // FLAG_W
    xin, yin = (ax + off) % FLAG_W, ay % FLAG_H
    s = 0.86 + 0.2 * hf(row, col, 22)
    s = s * (0.92 + 0.1 * vnoise(ax, ay, 18, 23) +
             0.06 * hf(ax >> 1, ay >> 1, 24))
    s = np.where((xin < 3) | (yin < 3), 0.3,
                 np.where((xin < 6) | (yin < 6), s * 1.14,
                          np.where((xin >= FLAG_W - 3) | (yin >= FLAG_H - 3),
                                   s * 0.72, s)))
    return s, HALL_RGB


def snow(ax, ay):
    s = 0.9 + 0.12 * vnoise(ax, ay, 160, 31) + 0.06 * vnoise(ax, ay, 40, 32)
    s = s * (0.97 + 0.06 * hf(ax >> 1, ay >> 1, 34))
    return np.where(hf(ax >> 1, ay >> 1, 33) > 0.996, s * 1.22, s), SNOW_RGB


def ice(ax, ay):
    # thin cracks: where the two nearest of a jittered grid of points are
    # nearly equally far
    gx, gy = ax // ICE_CRACK, ay // ICE_CRACK
    b0 = np.full(ax.shape, 1e18)
    b1 = np.full(ax.shape, 1e18)
    for j in (-1, 0, 1):
        for i in (-1, 0, 1):
            cx, cy = gx + i, gy + j
            px = (cx + 0.1 + 0.8 * hf(cx, cy, 41)) * ICE_CRACK
            py = (cy + 0.1 + 0.8 * hf(cx, cy, 42)) * ICE_CRACK
            d = (ax - px) ** 2 + (ay - py) ** 2
            first = d < b0
            b1 = np.where(first, b0, np.where(d < b1, d, b1))
            b0 = np.where(first, d, b0)
    edge = np.sqrt(b1) - np.sqrt(b0)
    s = 0.9 + 0.1 * vnoise(ax, ay, 64, 43) + \
        0.05 * np.sin(ax * 0.021 + ay * 0.047 + 6.283 * vnoise(ax, ay, 90, 44))
    s = np.where(edge < 1.5, s * 0.72, np.where(edge < 3.0, s * 1.08, s))
    return np.where(hf(ax >> 1, ay >> 1, 45) > 0.997, s * 1.25, s), ICE_RGB


TEXTURE = [plank, stone, earth, flag, snow, ice]


def eye(x, y):
    """the eye cut into two floor tiles: how dark the cut is at game pixel
    x, y from its middle"""
    ax, ay = np.abs(x), np.abs(y)
    lid = 8.5 * (1 - (ax / 24.0) ** 2)
    inner = 5.5 * (1 - (ax / 15.0) ** 2)
    r = np.hypot(x, y)
    d = np.minimum(np.abs(ay - lid) / np.hypot(1, 17 * ax / 576.0),
                   np.abs(ay - inner) / np.hypot(1, 11 * ax / 225.0))
    d = np.where(ax > 24, 9, np.where((ax > 15) & (ay < lid - 2), 9, d))
    d = np.minimum(d, np.abs(r - 3.4))
    cut = np.clip(1.5 - d * 1.3, 0, 1)
    return np.maximum(cut, np.clip(2.6 - r, 0, 1))


def lerp(a, fx, fy):
    """a sampled between pixels (bilinear), at the grids fx (columns) and
    fy (rows)"""
    ix, iy = np.floor(fx).astype(np.int64), np.floor(fy).astype(np.int64)
    tx, ty = (fx - ix)[None, :], (fy - iy)[:, None]
    x0, x1 = np.clip(ix, 0, N - 1), np.clip(ix + 1, 0, N - 1)
    y0, y1 = np.clip(iy, 0, N - 1), np.clip(iy + 1, 0, N - 1)
    a00, a01 = a[np.ix_(y0, x0)], a[np.ix_(y0, x1)]
    a10, a11 = a[np.ix_(y1, x0)], a[np.ix_(y1, x1)]
    top = a00 + (a01 - a00) * tx
    bot = a10 + (a11 - a10) * tx
    return top + (bot - top) * ty


def paint(cell):
    cx, cy = cell
    grid, GW, GH = G['grid'], G['gw'], G['gh']
    cycling, tone = G['cycling'], G['tone']
    ids = [[grid[min(GH - 1, max(0, cy * 4 - 1 + j))]
                [min(GW - 1, max(0, cx * 4 - 1 + i))]
            for i in range(6)] for j in range(6)]
    if all(ids[j][i] in cycling for j in range(1, 5) for i in range(1, 5)):
        return None
    src = np.zeros((N, N, 3), np.uint8)
    anim = np.zeros((N, N), bool)
    in_ice = np.zeros((N, N), bool)
    for j in range(6):
        for i in range(6):
            src[j * T:(j + 1) * T, i * T:(i + 1) * T] = tile(ids[j][i])
            if ids[j][i] in ICE_TILES:
                in_ice[j * T:(j + 1) * T, i * T:(i + 1) * T] = \
                    ~ladder(ids[j][i]) if ids[j][i] in LADDER_TILES \
                    else True
            if ids[j][i] in cycling:
                anim[j * T:(j + 1) * T, i * T:(i + 1) * T] = True
    s32 = src.astype(np.int64)
    col = (s32[:, :, 0] << 16) | (s32[:, :, 1] << 8) | s32[:, :, 2]
    is_water = np.zeros((N, N), bool)
    is_floor = np.isin(col, C_FLOOR)
    s314 = G['set'] == '314'
    if s314:
        is_floor[:] = False
        x0, y0, x1, y1 = LAKES.get(G['map'], (0, 0, -1, -1))
        if x0 <= cx <= x1 and y0 <= cy <= y1:
            is_water = np.isin(col, codes(WATER_314))
        was = col.copy()
        for a, b in SET_314.items():
            hit = was == code(a)
            col[hit] = code(b)
            s32[hit] = b
    is_rock = np.isin(col, C_ROCK)
    is_black = col == C_BLACK
    is_dark = np.isin(col, C_DARK)
    is_brown = np.isin(col, C_BROWN)

    is_ice = np.isin(col, C_ICE)
    ice_zone = is_ice & in_ice
    wall = dilate(~(is_floor | is_rock | is_black | ice_zone | is_water |
                    (is_brown & s314)), WALL_NEAR)
    # black counts here: furniture casts dithered black shadows on floors,
    # while the gaps between crates are hall-floor grey
    core = blur(is_floor | is_black, FLOOR_CORE) >= FLOOR_DENSE
    isf = is_floor & dilate(core, FLOOR_GROW)
    isr = drop_small((is_rock | is_black) & ~wall, ROCK_MIN_AREA)
    wf, wr = blur(isf, BLUR_CLASS), blur(isr, BLUR_CLASS)
    wg = blur(is_dark, BLUR_CAVE)
    wb = blur(is_black, BLUR_CAVE)
    wl = blur(np.isin(col, C_LIGHT), BLUR_CAVE)
    w20 = blur(col == C_DARKEST, BLUR_CAVE)
    wd = blur(is_dark | is_brown | is_black, BLUR_CAVE)
    # solid: inside a square of one dark grey (only away from the border)
    solid = np.zeros((N, N), bool)
    for c in C_DARK:
        same = (col == c).astype(np.int64)
        cnt = blur(same, SOLID) * (2 * SOLID + 1) ** 2
        solid |= (col == c) & (np.rint(cnt) == (2 * SOLID + 1) ** 2)
    solid[:SOLID, :] = solid[N - SOLID:, :] = False
    solid[:, :SOLID] = solid[:, N - SOLID:] = False
    solid = dilate(solid, SOLID_NEAR)
    carved = CARVED if s314 else frozenset(
        stonework.TOMBS['10'] if G['halls'] else ())
    if s314 or any(t in carved for r in ids for t in r):
        # the carvings, and nothing else, by what they were drawn over
        unlike = np.zeros((N, N), bool)
        cut = np.zeros((N, N), bool)
        for j in range(6):
            for i in range(6):
                if ids[j][i] in carved:
                    at = np.s_[j * T:(j + 1) * T, i * T:(i + 1) * T]
                    unlike[at] = (tile(ids[j][i]) !=
                                  tile(FLOOR_TILE)).any(axis=2)
                    cut[at] = True
        solid = (solid & ~cut & (not s314)) | \
            (cut & dilate(blur(unlike, 2) >= CARVED_SHARE, 1))
        if G['halls']:
            # tombs: exactly their stone, not the ragged shadow round it
            gx, gy = np.meshgrid(np.arange(T) + 0.5, np.arange(T) + 0.5)
            for j in range(6):
                for i in range(6):
                    if ids[j][i] in stonework.TOMBS[G['set']]:
                        solid[j * T:(j + 1) * T, i * T:(i + 1) * T] = \
                            stonework.tomb(G['set'], ids[j][i], gx, gy) < 0
    if G['halls']:
        raw = src.astype(np.int64)
        # fire and lava in a floor: left open, so that they burn
        fire = anim & (raw[:, :, 0] > 110) & (raw[:, :, 2] < 130) & \
            (raw[:, :, 0] > raw[:, :, 2] + 90)
        for j in range(6):
            for i in range(6):
                if ids[j][i] in stonework.TORCHES[G['set']]:
                    fire[j * T:(j + 1) * T, i * T:(i + 1) * T] = False
        solid |= stonework.close(stonework.box(fire, 2, 2) * fire >= 6, 3) & \
            anim
        solid |= stonework.stairs(raw, stonework.other_gold(ids, G['set']))
        for j in range(6):
            for i in range(6):
                if ids[j][i] in stonework.BARRELS:
                    at = np.s_[j * T:(j + 1) * T, i * T:(i + 1) * T]
                    wood = raw[at][:, :, 0] > raw[at][:, :, 2] + 12
                    solid[at] |= stonework.close(wood, 2)
    # lone black specks touching floor
    speck = np.zeros((N, N), bool)
    blk = is_black[1:-1, 1:-1]
    nbb = (is_black[:-2, 1:-1] | is_black[2:, 1:-1] |
           is_black[1:-1, :-2] | is_black[1:-1, 2:])
    nbf = (is_floor[:-2, 1:-1] | is_floor[2:, 1:-1] |
           is_floor[1:-1, :-2] | is_floor[1:-1, 2:])
    speck[1:-1, 1:-1] = blk & ~nbb & nbf
    lum = blur(0.3 * s32[:, :, 0] + 0.59 * s32[:, :, 1] +
               0.11 * s32[:, :, 2], BLUR_LUM)

    # the output grid, HD pixels; sy/sx the game pixel under each
    # (all of it, so that walls and floors know what is beyond the cell)
    hd = np.arange(0, N * F)
    gs = hd // F
    up = np.ix_(gs, gs)
    f = (hd + 0.5) / F - 0.5
    p_solid = solid[up]
    # ice: floor where its low colours outweigh the high, edge smooth
    w_lo = lerp(blur(np.isin(col, C_ICE_LOW), BLUR_CAVE), f, f)
    w_hi = lerp(blur(np.isin(col, C_ICE_HIGH), BLUR_CAVE), f, f)
    p_ice = ice_zone[up]
    ice_floor = p_ice & (w_lo > w_hi)
    # cave edges from the shares interpolated between game pixels, so
    # they run smooth instead of in 4x4 steps
    cave = (((lerp(wd, f, f) >= CAVE_SHARE) & (lerp(wg, f, f) >= CAVE_GREY) &
             (lerp(wl, f, f) < CAVE_LIGHT)) |
            (lerp(wb, f, f) >= CAVE_BLACK))
    pf, pb, pbrown = is_floor[up], is_black[up], is_brown[up]
    pwf, pwr, pisr = wf[up], wr[up], isr[up]
    floor = (pf & (pwf >= SHARE)) | \
        (pb & ((pwf >= BLACK_SHARE) | speck[up]))
    hall = (w20[up] >= HALL_DARK) & (wb[up] < HALL_BLACK) & \
        (wl[up] >= HALL_LIGHT) & pisr
    rock = (pwr >= SHARE) & pisr
    rock_edge = ~p_solid & (pisr | (pbrown & (pwf < SHARE))) & \
        (pwr >= ROCK_EDGE)
    m = np.select([p_solid, ice_floor, p_ice, cave, floor, hall, rock,
                   rock_edge],
                  [-1, ICE, SNOW, CAVE, FLOOR, HALL, ROCK, ROCK], -1)
    if s314:
        for j in range(6):
            for i in range(6):
                if ids[j][i] in EYES:
                    m[(gs // T == j)[:, None] & (gs // T == i)[None, :]] = \
                        HALL
    lake = np.zeros(m.shape, bool)
    if is_water.any():
        # smooth shores: the shares between game pixels again; by the
        # water nothing is kept but what is neither water, earth nor rock
        ww = lerp(blur(is_water, 2), f, f)
        kept = (m < 0) & ~is_water[up]
        lake = (ww > 0.5) & ~kept
        m = np.where(is_water[up] & ~lake, CAVE, m)
        shore = ~lake & (ww > 0.22) & (m >= 0)

    # the walls of the built halls, and clean floors up to them
    lab = None
    halls = G['halls'] and (s314 or not in_ice.any())
    if halls:
        w, top = stonework.masks(was if s314 else col, G['set'])
        lit = np.zeros((N, N), bool)
        for j in range(6):
            for i in range(6):
                if ids[j][i] in stonework.TORCHES[G['set']]:
                    lit[j * T:(j + 1) * T, i * T:(i + 1) * T] = True
        w |= lit & stonework.close(w, 5)
        top |= lit & w & stonework.close(top, 3)
    if halls and (w.any() or (m == HALL).any()):
        lab = stonework.scale2x(stonework.scale2x(
            np.where(top, 1, np.where(w, 2, 0)).astype(np.uint8)))
        mg = m[F // 2::F, F // 2::F]
        # tiles with nothing on them but ground and walls: all of it is
        # ground, also the odd brown pixel of the shadow by a wall
        ground = is_rock | is_black | is_brown
        plain = np.zeros((N, N), bool)
        for j in range(6):
            for i in range(6):
                at = np.s_[j * T:(j + 1) * T, i * T:(i + 1) * T]
                odd = ~(ground[at] | w[at])
                plain[at] = odd.sum() <= 24 and not anim[at].any() and \
                    ids[j][i] not in carved and \
                    ids[j][i] not in stonework.BRIDGE and \
                    ids[j][i] != stonework.PILLAR
        free = ~w & ~solid & (is_rock | is_black |
                              (plain & (dilate(w, 9) | (mg != CAVE))))
        seed = np.zeros((N, N), np.int64)
        for k in (HALL, ROCK, CAVE):
            r = 4 if k == HALL else 7
            seed[(stonework.box(mg == k, r, r) >= 0.97 * (2 * r + 1) ** 2) &
                 ~w] = k
        # specks and ragged edges: whatever lies in a hall is its floor
        in_hall = stonework.box(seed == HALL, 13, 13) > 60
        band = stonework.box(mg == CAVE, 6, 6) < 95     # no pit, a line
        near = free & np.where(mg == CAVE, in_hall & band,
                               dilate(w, 13) | (mg < 0) | in_hall)
        near |= mg == HALL
        # what was taken for cave or rock along a hall's walls (never what
        # is kept of the original: that has no ground, -1)
        near |= (mg >= 0) & ~w & ~solid & dilate(w, 9) & in_hall & \
            (band | (mg != CAVE))
        got = stonework.fill(seed, near, w)
        got = np.where(near & (got > 0), got, 0)[up]
        m = np.where((got > 0) & (lab == 0), got, m)
        m = np.where((lab == 0) & (m < 0) & w[up], HALL, m)
    if lab is not None:
        gy, gx = np.meshgrid(f + 0.5, f + 0.5, indexing='ij')
        steps = stonework.stairs(raw, stonework.other_gold(ids, G['set']))
        stonework.opened(ids, G['set'], m, lab, gx, gy, HALL, ROCK, CAVE)
        if not in_ice.any():
            stonework.swept(m, lab, steps, CAVE, HALL, ROCK, F,
                            (raw.max(axis=2) < 100) & ~anim &
                            (raw.max(axis=2) - raw.min(axis=2) < 30),
                            stonework.other_gold(ids, G['set']) &
                            (raw == (192, 148, 0)).all(axis=2))
    tombs = []
    for j in range(6):
        for i in range(6):
            if halls and ids[j][i] in stonework.TOMBS[G['set']]:
                at = np.s_[j * T * F:(j + 1) * T * F,
                           i * T * F:(i + 1) * T * F]
                gx, gy = np.meshgrid(f[at[1]] + 0.5 - i * T,
                                     f[at[0]] + 0.5 - j * T)
                d = stonework.tomb(G['set'], ids[j][i], gx, gy)
                m[at] = np.where(d < 0, -1, np.where(
                    w[up][at], m[at], HALL))
                tombs.append((at, d, stonework.tomb(G['set'], ids[j][i],
                                                    gx - 2, gy - 2)))

    out = np.zeros((N * F, N * F, 4), np.uint8)
    orig = src[up]
    if halls:       # what is kept: its steps smoothed
        big = stonework.scale2x(stonework.scale2x(
            (src.astype(np.int64) * (65536, 256, 1)).sum(axis=2)))
        orig = np.stack([big >> 16, (big >> 8) & 255, big & 255],
                        axis=2).astype(np.uint8)
    out[:, :, :3] = LUT[orig]
    out[:, :, 3] = np.where(anim[up], 0, 255)
    out[(m < 0) & anim[up]] = 0
    plum = lerp(lum, f, f)    # smooth: no 4x4 steps in the shading
    oy, ox = np.meshgrid(hd + (cy * 4 - 1) * T * F,
                         hd + (cx * 4 - 1) * T * F, indexing='ij')
    for k in (FLOOR, ROCK, CAVE, HALL, SNOW, ICE):
        sel = m == k
        if not sel.any():
            continue
        lo, hi = SHADE[k]
        sh = (plum[sel] / REF[k]) ** SHADE_POW[k]
        sh = np.where(sh < lo, lo, np.where(sh > hi, hi, sh))
        s, rgb = TEXTURE[k](ox[sel], oy[sel])
        if s314:
            rgb = RGB_314.get(k, rgb)
        s = s * (sh * tone)
        px = np.stack([np.minimum(255, (c * s).astype(np.int64))
                       for c in rgb] + [np.full(s.shape, 255)], axis=1)
        out[sel] = px.astype(np.uint8)
    for j in range(6):
        for i in range(6):
            if s314 and ids[j][i] in EYES:
                gx = f[None, :] - (i + 1 - EYES[ids[j][i]]) * T + 0.5
                gy = f[:, None] - j * T - T // 2 + 0.5
                on = (gs // T == i)[None, :] & (gs // T == j)[:, None]
                k = np.where(on & (m == HALL), eye(gx, gy), 0)
                out[:, :, :3] = (out[:, :, :3] * (1 - 0.72 * k[..., None])
                                 ).astype(np.uint8)
    if lab is not None:
        rgb, shade = stonework.masonry(lab, ox, oy, F, G['set'], hf, vnoise)
        on = lab > 0
        out[on, :3] = np.clip(rgb[on] * tone / 0.8, 0, 255).astype(np.uint8)
        out[on, 3] = 255
        for j in range(6):
            for i in range(6):
                if ids[j][i] in stonework.TORCHES[G['set']]:
                    lx, ly = stonework.TORCHES[G['set']][ids[j][i]]
                    at = np.s_[max(0, j - 1) * T * F:(j + 2) * T * F,
                               max(0, i - 1) * T * F:(i + 2) * T * F]
                    gx, gy = np.meshgrid(f[at[1]] + 0.5 - i * T - lx,
                                         f[at[0]] + 0.5 - j * T - ly)
                    px = out[at][:, :, :3].astype(float)
                    hole = stonework.torch(px, gx, gy)
                    out[at][:, :, :3] = px
                    out[at][hole] = 0
        by = (m >= 0) & ~on
        out[by, :3] = (out[by, :3] * shade[by][:, None]).astype(np.uint8)
    for at, d, ds in tombs:         # the shadow a tomb casts
        sh = np.where((d < 0) | (m[at] < 0), 1,
                      np.clip(0.45 + 0.3 * np.maximum(ds, 0), 0.45, 1))
        out[at][:, :, :3] = (out[at][:, :, :3] * sh[..., None]
                             ).astype(np.uint8)
    if halls and any(t in stonework.BRIDGE for r in ids for t in r):
        way = np.array([[stonework.BRIDGE.get(t, 2) for t in r] for r in ids])
        way = way[gs // T][:, gs // T]
        wood = stonework.code(was if s314 else col,
                              stonework.WOOD[G['set']])
        wood = (stonework.box(wood, 1, 1) >= 5)[up] & (way < 2)
        rgb = np.where((way == 1)[..., None],
                       stonework.boards(ox, oy, True, hf, vnoise),
                       stonework.boards(ox, oy, False, hf, vnoise))
        out[wood, :3] = np.clip(rgb[wood] * tone / 0.8, 0, 255)
        out[wood, 3] = 255
    for j in range(6):
        for i in range(6):
            if halls and ids[j][i] == stonework.PILLAR and s314:
                at = np.s_[j * T * F:min(N, (j + 1) * T + 4) * F,
                           i * T * F:min(N, (i + 1) * T + 4) * F]
                gx, gy = np.meshgrid(f[at[1]] + 0.5 - i * T,
                                     f[at[0]] + 0.5 - j * T)
                rgb, on, sh = stonework.pillar(gx, gy, G['set'], ox[at],
                                               oy[at], hf, vnoise)
                o = out[at]
                s, c = flag(ox[at], oy[at])
                bare = (s * 1.05 * tone * sh)[..., None] * \
                    np.array(RGB_314[HALL], float)
                put = (m[at] < 0) | (sh < 1)
                o[put, :3] = np.clip(bare[put], 0, 255)
                o[on, :3] = np.clip(rgb[on] * tone / 0.8, 0, 255)
    if lab is not None:         # stairs, rails, carpets, gates, doors
        gy, gx = np.meshgrid(f + 0.5, f + 0.5, indexing='ij')
        px = out[:, :, :3].astype(float)
        on = stonework.flat(px, ids, G['set'], raw, lab, steps, gx, gy, ox,
                            oy, up, lerp, blur, vnoise)
        out[on, :3] = np.clip(px[on], 0, 255).astype(np.uint8)
        px = np.clip(px, 0, 255).astype(np.uint8)
        near = (out[:, :, 3] == 255) & ~on      # shadows beside them
        out[near, :3] = px[near]
        out[on, 3] = 255
    mask = 0
    mid = np.s_[MG * F:(MG + 4 * T) * F, MG * F:(MG + 4 * T) * F]
    if lake.any():
        # wet earth along the shore, and the water itself clear
        out[shore, :3] = (out[shore, :3] * 0.7).astype(np.uint8)
        out[lake] = 0
        lake = lake[mid]
        for j in range(4):
            for i in range(4):
                if lake[j * T * F:(j + 1) * T * F,
                        i * T * F:(i + 1) * T * F].any():
                    mask |= 1 << (j * 4 + i)
    write_png(os.path.join(G['out'], '%d_%d_%d.png'
                           % (cx, cy, G['cells'][cy][cx])),
              OUT, OUT, [r.tobytes() for r in out[mid]])
    return cx, cy, mask


def main():
    ap = argparse.ArgumentParser(
        description="Paint an indoor map's floors (planks), halls "
                    "(flagstones), caves (earth) and rock (stones) as HD "
                    "map-cell art, hd/maps/<map>/<cx>_<cy>_<large>.png. "
                    "Colour rules tuned for Vol. I tile sets 10 and 314.")
    ap.add_argument('--dump', required=True,
                    help="dumpart's output folder (tiles/, census.csv, maps/)")
    ap.add_argument('--maps', help='folder with <map>.txt and '
                                   '<map>_cells.txt (default <dump>/maps)')
    ap.add_argument('--hd', required=True,
                    help='HD pack folder; writes <hd>/maps/<map>/')
    ap.add_argument('--map', required=True, type=int, help='map id')
    ap.add_argument('--cells', type=int, nargs=4,
                    metavar=('CX0', 'CY0', 'CX1', 'CY1'),
                    help='paint only these cells (inclusive; default all)')
    ap.add_argument('--margin', type=int, nargs=2, default=[4, 2],
                    metavar=('MX', 'MY'),
                    help='paint plain rock cells (large tile 0) only this '
                         'many cells from anything else (default 4 2: the '
                         'widest view, 864 px, reaches 3.4 cells to each '
                         'side of the leader, 0.8 up and down)')
    ap.add_argument('--tone', type=float, default=0.8,
                    help='brightness of the painted materials (default 0.8)')
    ap.add_argument('--old-walls', action='store_true',
                    help="keep the original's walls and pillars")
    ap.add_argument('--jobs', type=int, default=os.cpu_count() or 1,
                    help='worker processes (default: one per CPU)')
    a = ap.parse_args()

    mapid = str(a.map)
    maps = a.maps or os.path.join(a.dump, 'maps')
    head, grid = read_layout(os.path.join(maps, mapid + '.txt'))
    tset, GW, GH = head[1], int(head[2]), int(head[3])
    if tset not in ('10', '314'):
        print('warning: map %s uses tile set %s; the colour rules are for '
              'sets 10 and 314' % (mapid, tset), file=sys.stderr)
    _, cells = read_layout(os.path.join(maps, mapid + '_cells.txt'))
    out = os.path.join(a.hd, 'maps', mapid)
    cfg = {'map': a.map, 'dump': a.dump, 'set': tset, 'grid': grid,
           'gw': GW, 'gh': GH,
           'cells': cells, 'tone': a.tone, 'out': out,
           'halls': not a.old_walls,
           'cycling': read_cycling(os.path.join(a.dump, 'census.csv'),
                                   tset)}
    x0, y0, x1, y1 = a.cells or [0, 0, GW // 4 - 1, GH // 4 - 1]
    if not (0 <= x0 <= x1 < GW // 4 and 0 <= y0 <= y1 < GH // 4):
        ap.error('--cells out of range (map is %dx%d cells)'
                 % (GW // 4, GH // 4))
    os.makedirs(out, exist_ok=True)
    mx, my = a.margin
    CW, CH = GW // 4, GH // 4
    busy = [(x, y) for y in range(CH) for x in range(CW)
            if int(cells[y][x]) != 0]

    def near(x, y):
        return any(abs(x - bx) <= mx and abs(y - by) <= my
                   for bx, by in busy)
    todo = [(x, y) for y in range(y0, y1 + 1) for x in range(x0, x1 + 1)
            if int(cells[y][x]) != 0 or near(x, y)]
    with Pool(max(1, a.jobs), init, (cfg,)) as pool:
        done = [r for r in pool.imap_unordered(paint, todo, 4) if r]
    n = len(done)
    wet = sorted(r for r in done if r[2])
    if wet:
        from paint_wilds import water_picture
        water_picture(os.path.join(out, 'water.png'), WATER_DARK)
        with open(os.path.join(out, 'water.txt'), 'w') as f:
            for r in wet:
                f.write('%d %d %d\n' % r)
    print('painted %d of %d cells (%d skipped: plain rock out of view) '
          'into %s' % (n, len(todo), (x1 - x0 + 1) * (y1 - y0 + 1)
                       - len(todo), out))


if __name__ == '__main__':
    main()
