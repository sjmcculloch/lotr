#!/usr/bin/env python3
"""Paint a map's ground as HD map-cell art, seamless across the whole map.

    paint_map.py --dump <artdump> --hd <hd> --map <id>
                 --grass FILE[@x,y,size] --dirt FILE[@x,y,size]
                 --leaves FILE[@x,y,size] --stone FILE[@x,y,size]
                 [--maps <dir>] [--cells cx0 cy0 cx1 cy1] [--tone 0.66]
                 [--jobs 14]

Reads dumpart's output: <dump>/tiles/<set>/<id>.png, <dump>/census.csv and
<dump>/maps/<map>.txt, <map>_cells.txt (--maps reads the layouts from
another folder, e.g. when an older dump has no maps/). Writes one 512x512
PNG per map cell (4x4 tiles of 32x32 game pixels, at 4x):
    <hd>/maps/<map>/<cx>_<cy>_<large tile>.png

How a cell is painted (see README.md, "Painting a map's ground"):
  - The cell is assembled from the original tiles with a margin of one tile
    of its real neighbours all round, so the cuts between cells match.
  - Each original pixel is classed by colour as grass, dirt, leaves, stone
    or none (black, water-blue). The classes are blurred into weights; a
    pixel is painted with the texture of the strongest class, sampled in
    map coordinates, so the texture runs on across tiles and cells.
    Textures of 32x32 are flipped / transposed per repeat by a hash of the
    repeat's position, which hides the repetition.
  - The texture is shaded by the original's blurred brightness (clamped to
    0.8 .. 1.08, relative to a reference per class), darker where two
    classes meet (a rim), then scaled by --tone.
  - Busy detail (objects: pixels that differ from their neighbours), stone,
    pure dark red-brown (wood, doors) and anything with no class keep
    their original pixels, brightened with a gamma of 0.85, scaled up
    blocky.
  - Palette-cycling tiles (water, ...) are left transparent, so the engine
    shows the original, still animated; a cell made only of them is not
    written.

The colour rules and constants below were tuned on Vol. I tile set 2 (the
Shire, map 0) only. Other tile sets need their own.

The output is deterministic: the same inputs give byte-identical PNGs.
"""
import argparse
import os
import sys
from multiprocessing import Pool

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pngio import read_png, write_png  # noqa: E402

# ---- tuned for Vol. I tile set 2 (the Shire) only -------------------------
# Materials, also the order of the textures: grass, dirt, leaves, stone.
GRASS, DIRT, LEAVES, STONE = 0, 1, 2, 3
# Classing an original pixel (r, g, b) by colour (see material()):
DARK = 24               # r+g+b below this: black, no material
BLUE = 1.5              # b above BLUE x r and x g: water, no material
GREEN = 1.15            # g above GREEN x r and x b: grass or leaves
LEAVES_MIN_R = 0x14     # green with r >= this and g >= LEAVES_MIN_G: leaves
LEAVES_MIN_G = 0x70
GREY = 12               # r, g, b within GREY of each other: stone
# Average brightness of each material in the original (shading reference).
REF = [38.0, 30.0, 75.0, 70.0]
# Darkening where two materials meet (their weights within RIM_BAND).
RIM = [0.80, 0.78, 0.7, 0.75]
RIM_BAND = 0.10
# Shading by the original's brightness: (lum / ref) ** SHADE_POW, clamped.
SHADE_POW = 0.25
SHADE_MIN, SHADE_MAX = 0.8, 1.08
# Keep the original pixel where the blurred "object" measure (share of the
# 8 neighbours with the same colour) is above this, where the material
# weights sum below MIN_WEIGHT, or where "man-made" is above MADE.
OBJECT = 0.55
MIN_WEIGHT = 0.25
MADE = 0.3
PURE = 0.97             # blurred share of dark red-brown (g*4 <= r) pixels
# Gamma applied to kept original pixels (brightens them).
GAMMA = 0.85
# Blur radii (box blur, game pixels).
BLUR_WEIGHT, BLUR_LUM, BLUR_OBJECT, BLUR_MASK = 3, 5, 2, 1
# ---------------------------------------------------------------------------

F = 4                   # HD pixels per game pixel
T = 32                  # tile size, game pixels
MG = T                  # margin: one tile of neighbours all round
N = 4 * T + 2 * MG      # painted region: the cell plus the margin

LUT = [min(255, int(255 * (i / 255.0) ** GAMMA + 0.5)) for i in range(256)]

# set in each worker by init()
G = {}


def parse_tex(spec):
    """'FILE[@x,y,size]' -> (path, x, y, size or None)"""
    path, at, crop = spec.rpartition('@')
    if at and crop.count(',') == 2:
        try:
            x, y, size = (int(v) for v in crop.split(','))
        except ValueError:
            raise ValueError('bad crop in %r (want FILE@x,y,size)' % spec)
        return path, x, y, size
    return spec, 0, 0, None


def load(path, bx=0, by=0, size=None):
    """square of RGB tuples (size x size from bx, by; default the width)"""
    w, h, rows = read_png(path)
    size = size or w
    if bx + size > w or by + size > h:
        raise ValueError('%s: %d,%d+%d is outside the %dx%d image'
                         % (path, bx, by, size, w, h))
    return [[tuple(rows[by + y][(bx + x) * 4:(bx + x) * 4 + 3])
             for x in range(size)] for y in range(size)]


def read_layout(path):
    with open(path) as f:
        lines = f.read().split('\n')
    head = lines[0].split()
    return head, [list(map(int, ln.split())) for ln in lines[1:]
                  if ln.strip()]


def read_cycling(census, tset):
    cycling = set()
    with open(census) as f:
        for line in f:
            p = line.strip().split(',')
            if len(p) > 2 and p[0] == 'tile' and p[2] == 'cycle' \
                    and p[1].startswith(tset + '/'):
                cycling.add(int(p[1].split('/')[1]))
    return cycling


def init(cfg):
    G.clear()
    G.update(cfg)
    G['tiles'] = {}


def tile(tid):
    cache = G['tiles']
    if tid not in cache:
        cache[tid] = load(os.path.join(G['dump'], 'tiles', G['set'],
                                       '%d.png' % tid))
    return cache[tid]


def material(c):
    r, g, b = c
    if r + g + b < DARK:
        return -1
    if b > r * BLUE and b > g * BLUE:
        return -1
    if g > r * GREEN and g > b * GREEN:
        return LEAVES if (r >= LEAVES_MIN_R and g >= LEAVES_MIN_G) else GRASS
    if abs(r - g) < GREY and abs(g - b) < GREY:
        return STONE
    if r > g:
        return DIRT
    return -1


def clamp(v):
    return 0 if v < 0 else (N - 1 if v > N - 1 else v)


def blur(a, r):
    k = float((2 * r + 1) ** 2)
    b = [[sum(row[clamp(x + d)] for d in range(-r, r + 1)) for x in range(N)]
         for row in a]
    return [[sum(b[clamp(y + d)][x] for d in range(-r, r + 1)) / k
             for x in range(N)] for y in range(N)]


def paint(cell):
    cx, cy = cell
    grid, GW, GH = G['grid'], G['gw'], G['gh']
    cycling, TEX, tone = G['cycling'], G['tex'], G['tone']
    ids = [[grid[min(GH - 1, max(0, cy * 4 - 1 + j))]
                [min(GW - 1, max(0, cx * 4 - 1 + i))]
            for i in range(6)] for j in range(6)]
    if all(ids[j][i] in cycling for j in range(1, 5) for i in range(1, 5)):
        return 0
    src = [[None] * N for _ in range(N)]
    anim = [[0.0] * N for _ in range(N)]
    for j in range(6):
        for i in range(6):
            t = tile(ids[j][i])
            a = ids[j][i] in cycling
            for y in range(T):
                src[j * T + y][i * T:(i + 1) * T] = t[y]
                if a:
                    anim[j * T + y][i * T:(i + 1) * T] = [1.0] * T
    mat = [[material(p) for p in row] for row in src]
    Wt = [blur([[1.0 if v == i else 0.0 for v in row] for row in mat],
               BLUR_WEIGHT) for i in range(4)]
    lum = blur([[0.3 * p[0] + 0.59 * p[1] + 0.11 * p[2] for p in row]
                for row in src], BLUR_LUM)
    same = [[sum(1 for dy in (-1, 0, 1) for dx in (-1, 0, 1)
                 if (dx or dy) and src[clamp(y + dy)][clamp(x + dx)]
                 == src[y][x]) / 8.0
             for x in range(N)] for y in range(N)]
    obj = blur(same, BLUR_OBJECT)
    pure = blur([[1.0 if (mat[y][x] == DIRT and src[y][x][1] * 4
                          <= src[y][x][0]) or sum(src[y][x]) < DARK else 0.0
                  for x in range(N)] for y in range(N)], BLUR_MASK)
    made = blur([[1.0 if (mat[y][x] == STONE or (pure[y][x] > PURE and
                                                 mat[y][x] == DIRT)
                          or anim[y][x]) else 0.0
                  for x in range(N)] for y in range(N)], BLUR_MASK)
    rows = []
    for Y in range(MG * F, (MG + 4 * T) * F):
        gy = (Y + 0.5) / F - 0.5
        y0 = int(gy // 1)
        fy = gy - y0
        ya = clamp(y0)
        yb = clamp(y0 + 1)
        row = bytearray()
        for X in range(MG * F, (MG + 4 * T) * F):
            if anim[Y // F][X // F]:
                row += b'\0\0\0\0'
                continue
            gx = (X + 0.5) / F - 0.5
            x0 = int(gx // 1)
            fx = gx - x0
            xa = clamp(x0)
            xb = clamp(x0 + 1)
            w00 = (1 - fx) * (1 - fy)
            w10 = fx * (1 - fy)
            w01 = (1 - fx) * fy
            w11 = fx * fy

            def bl(a):
                return (a[ya][xa] * w00 + a[ya][xb] * w10 +
                        a[yb][xa] * w01 + a[yb][xb] * w11)
            ws = [bl(Wt[i]) for i in range(4)]
            tot = sum(ws)
            if bl(obj) > OBJECT or tot < MIN_WEIGHT or bl(made) > MADE:
                p = src[Y // F][X // F]
                row += bytes((LUT[p[0]], LUT[p[1]], LUT[p[2]], 255))
                continue
            best = max(range(4), key=lambda i: ws[i])
            second = max(ws[i] for i in range(4) if i != best)
            ref = sum(ws[i] * REF[i] for i in range(4)) / tot
            shade = (bl(lum) / (ref * tot)) ** SHADE_POW
            shade = SHADE_MIN if shade < SHADE_MIN else \
                (SHADE_MAX if shade > SHADE_MAX else shade)
            if ws[best] - second < RIM_BAND * tot:
                shade *= RIM[best]
            tx = TEX[best]
            n = len(tx)
            AX = X + (cx * 4 - 1) * T * F
            AY = Y + (cy * 4 - 1) * T * F
            u = AX % n
            v = AY % n
            if n == 32:
                hsh = ((AX // n) * 73856093 ^ (AY // n) * 19349663
                       ^ best * 83492791) >> 3
                if hsh & 1:
                    u = n - 1 - u
                if hsh & 2:
                    v = n - 1 - v
                if hsh & 4:
                    u, v = v, u
            p = tx[v][u]
            shade *= tone
            row += bytes((min(255, int(p[0] * shade)),
                          min(255, int(p[1] * shade)),
                          min(255, int(p[2] * shade)), 255))
        rows.append(bytes(row))
    write_png(os.path.join(G['out'], '%d_%d_%d.png'
                           % (cx, cy, G['cells'][cy][cx])),
              4 * T * F, 4 * T * F, rows)
    return 1


def main():
    ap = argparse.ArgumentParser(
        description="Paint a map's ground as seamless HD map-cell art "
                    "(hd/maps/<map>/<cx>_<cy>_<large>.png, 512x512 per "
                    "cell) from dumpart's tiles and four textures. The "
                    "colour rules that pick grass / dirt / leaves / stone / "
                    "keep the original were tuned for Vol. I tile set 2 "
                    "(the Shire) only.",
        epilog='See tools/hdpack/README.md, "Painting a map\'s ground".')
    ap.add_argument('--dump', required=True,
                    help="dumpart's output folder (tiles/, census.csv, maps/)")
    ap.add_argument('--maps',
                    help='folder with <map>.txt and <map>_cells.txt '
                         '(default <dump>/maps)')
    ap.add_argument('--hd', required=True,
                    help='HD pack folder; writes <hd>/maps/<map>/')
    ap.add_argument('--map', required=True, type=int, help='map id')
    for name in ('grass', 'dirt', 'leaves', 'stone'):
        ap.add_argument('--' + name, required=True, metavar='FILE[@x,y,size]',
                        help='%s texture, seamless; @x,y,size crops a square '
                             '(default: the whole image, its width square)'
                             % name)
    ap.add_argument('--cells', type=int, nargs=4,
                    metavar=('CX0', 'CY0', 'CX1', 'CY1'),
                    help='paint only these cells (inclusive; default all)')
    ap.add_argument('--tone', type=float, default=0.66,
                    help='brightness of the painted textures (default 0.66)')
    ap.add_argument('--jobs', type=int, default=os.cpu_count() or 1,
                    help='worker processes (default: one per CPU)')
    a = ap.parse_args()

    mapid = str(a.map)
    maps = a.maps or os.path.join(a.dump, 'maps')
    head, grid = read_layout(os.path.join(maps, mapid + '.txt'))
    tset, GW, GH = head[1], int(head[2]), int(head[3])
    _, cells = read_layout(os.path.join(maps, mapid + '_cells.txt'))
    try:
        tex = [load(*parse_tex(getattr(a, n)))
               for n in ('grass', 'dirt', 'leaves', 'stone')]
    except (OSError, ValueError) as e:
        ap.error(str(e))
    out = os.path.join(a.hd, 'maps', mapid)
    cfg = {'dump': a.dump, 'set': tset, 'grid': grid, 'gw': GW, 'gh': GH,
           'cells': cells, 'tex': tex, 'tone': a.tone, 'out': out,
           'cycling': read_cycling(os.path.join(a.dump, 'census.csv'),
                                   tset)}
    x0, y0, x1, y1 = a.cells or [0, 0, GW // 4 - 1, GH // 4 - 1]
    if not (0 <= x0 <= x1 < GW // 4 and 0 <= y0 <= y1 < GH // 4):
        ap.error('--cells out of range (map is %dx%d cells)'
                 % (GW // 4, GH // 4))
    os.makedirs(out, exist_ok=True)
    todo = [(x, y) for y in range(y0, y1 + 1) for x in range(x0, x1 + 1)]
    with Pool(max(1, a.jobs), init, (cfg,)) as pool:
        n = sum(pool.imap_unordered(paint, todo, 4))
    print('painted %d of %d cells into %s' % (n, len(todo), out))


if __name__ == '__main__':
    main()
