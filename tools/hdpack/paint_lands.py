#!/usr/bin/env python3
"""Paint the outdoor maps of the later regions as HD map-cell art.

    paint_lands.py --dump <artdump> --map 6|10|12 --out <hd>
                   --grass T --dirt T --leaves T [--tone 0.66]
                   [--cells cx0 cy0 cx1 cy1] [--jobs 14]

For Rivendell (6) and Dol Guldur (12), tile set 290, and Lothlorien (10),
tile set 322; writes <hd>/maps/<map>/<cx>_<cy>_<large tile>.png, water.txt
and water.png in one go. Textures are given as for paint_map.py, whose
rules, and paint_rooms.py's and paint_wilds.py's, are used here on whole
arrays. Set 290 has mostly set 2's tiles. Set 322 is set 2's drawing with
other colours in the same places of the palette: its colours are turned into
set 2's to tell what a pixel is (LORIEN), and what is painted gets its own:
deep green grass, golden leaves. Pixels that are kept keep their own colours.

What these maps have that the Shire has not:
  - Mountains (CRAG): slanting slabs of rock.
  - The snow of the high paths (SNOW).
  - Floors in the trees of Lothlorien, with leaves around (ROOMS).
  - The roofs of Dol Guldur (SLATE): the original's rows, soft.
  - Marsh (MARSH): its pools.

Every random choice comes from the place on the map, so cells join. Cells
of nothing but large tile black are not written. Needs numpy.
"""
import argparse
import os
import sys
from multiprocessing import Pool

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import paint_wilds as W  # noqa: E402
from paint_wilds import F, T, MG, N, C, ids, up, step, smooth  # noqa: E402
from paint_indoor import plank, snow, PLANK_RGB, hf  # noqa: E402
from paint_map import read_layout, parse_tex, load, LUT, REF  # noqa: E402
from paint_rooms import rgba, blur, FIRE  # noqa: E402
import paint_rooms  # noqa: E402
from pngio import write_png  # noqa: E402

SET_OF = {'6': '290', '12': '290', '10': '322'}
# the palettes of sets 2 and 322, colours 1-8 and 16-59 (the rest is water)
LORIEN = [
    ((12, 12, 16), (28, 28, 28)), ((20, 24, 28), (56, 56, 56)),
    ((32, 32, 40), (80, 80, 80)), ((48, 48, 56), (108, 108, 108)),
    ((60, 60, 68), (136, 136, 136)), ((76, 76, 84), (164, 164, 164)),
    ((88, 92, 96), (192, 192, 192)), ((108, 108, 112), (220, 220, 220)),
    ((80, 92, 124), (108, 120, 168)), ((56, 76, 120), (88, 100, 156)),
    ((36, 64, 116), (72, 84, 144)), ((16, 56, 108), (60, 68, 132)),
    ((0, 48, 104), (48, 56, 120)), ((0, 84, 32), (0, 160, 20)),
    ((0, 60, 24), (0, 120, 20)), ((0, 40, 16), (0, 80, 20)),
    ((0, 20, 8), (0, 40, 12)), ((88, 108, 0), (80, 208, 0)),
    ((88, 88, 0), (56, 176, 0)), ((72, 64, 0), (36, 144, 0)),
    ((56, 40, 0), (20, 112, 0)), ((40, 24, 0), (8, 80, 0)),
    ((20, 8, 0), (4, 48, 0)), ((4, 0, 0), (0, 16, 0)),
    ((100, 44, 20), (188, 108, 44)), ((80, 28, 12), (152, 76, 32)),
    ((64, 16, 8), (120, 48, 24)), ((44, 8, 4), (88, 32, 16)),
    ((28, 0, 0), (56, 12, 8)), ((12, 0, 0), (24, 4, 4)),
    ((40, 4, 4), (104, 32, 16)), ((56, 8, 8), (144, 52, 20)),
    ((72, 16, 16), (184, 80, 28)), ((88, 28, 24), (224, 120, 32)),
    ((52, 32, 16), (168, 120, 72)), ((40, 20, 8), (136, 76, 44)),
    ((28, 12, 4), (104, 40, 20)), ((16, 4, 0), (72, 24, 12)),
    ((8, 0, 0), (40, 0, 0)), ((52, 4, 4), (108, 8, 8)),
    ((68, 4, 4), (136, 12, 12)), ((80, 8, 8), (164, 20, 20)),
    ((96, 16, 16), (192, 32, 32)), ((84, 72, 0), (176, 128, 64)),
    ((76, 56, 4), (156, 104, 48)), ((68, 44, 8), (140, 84, 36)),
    ((60, 32, 12), (120, 64, 24)), ((84, 108, 124), (108, 120, 168)),
    ((108, 124, 28), (80, 208, 0))]

ROOMS_2 = set()
for lo, hi in paint_rooms.ROOMS:
    ROOMS_2 |= set(range(lo, hi + 1))
SETS = {
    '290': dict(
        wild=(W.WILD - ids((979, 981))) | ids(
            1008, (1010, 1016), 1040, (1045, 1047), 1076, 1077, 1114, 1115),
        rocky=(W.ROCKY - ids(979)) | ids(1009, (1011, 1016)),
        masonry=W.MASONRY,
        built=W.BUILT - ids(292, 293, 295),
        rooms=ROOMS_2 | paint_rooms.SILLS | ids(
            292, 293, 295, (411, 414), (421, 428), (492, 498), 503, 505,
            (664, 679), (685, 688), 702, 703, (713, 719), 783, (789, 793),
            904, 905, 910, (925, 927), 936, 961, 976, 977, (980, 985), 1017,
            1020, (1049, 1057), (1070, 1073)) - ids(504),
        floors=((1, 98), (2, 384), (1, 156), (2, 160)),
        crag=ids((990, 1007), 1021, (1024, 1037), 1041, 1043, 1044, 1058,
                 (1075, 1079), (1081, 1084), (1088, 1089), (1092, 1103),
                 1116),
        snow=ids((1024, 1036), 1088, 1089),
        slate=ids(827, 828, 840, 841, 844, 846, (937, 947), (957, 959),
                  (987, 989), 1022, 1023, 1038, 1039, (1066, 1069)),
        marsh=ids((434, 463), (470, 475))),
    '322': dict(
        wild=ids(41, 42, 44, 45, 61, 62, (69, 72), 75, 76, 147, 149,
                 (151, 155), (178, 182), (184, 195), 207, (210, 232), 235,
                 (238, 239), 242, 243, 248, 264, 265, (302, 315), (317, 344),
                 358, (401, 409), 431, 519, 520,
                 523, 524, (533, 543), 549, 550, (646, 649), (656, 659), 662,
                 (684, 692), (703, 710), (713, 716), 720),
        rocky=ids(214, 219, (221, 225), 238, 239, 248, 264, (302, 315),
                  (317, 344), (402, 409), 549, 550, (646, 649), 662, 720),
        masonry=ids(302, (311, 319)),
        built=ids(167, 168, 171, 183, 628, 629, 631, 632, 637),
        rooms=ids((96, 110), (112, 119), (128, 135), (157, 159), 169,
                  (197, 200), 368, 369, 372, (374, 376), (699, 701), 761),
        floors=((2, 98), (2, 372), (1, 156), (2, 160)),
        crag=ids(136, 244, 246, 267, 273, (286, 299), 377, (387, 398),
                 (410, 430), (713, 716)),
        snow=ids(371, 373, (387, 398)),
        slate=set(),
        marsh=ids((434, 463), (470, 475)))}
# open ground though some of its colours are others': hillsides, flowers
HILLS = ids((558, 627), 661, (693, 696), (1108, 1111))
FLOWERS = ids((24, 29), 544, 545)
BARE = HILLS | FLOWERS | ids(93, 203, (212, 218), 236, 245, 247, (268, 270),
                             272, 354, (434, 463), (470, 475), 653, 911, 969,
                             1042, 1085, 1086, (1104, 1106))
# docks, bridges, porches: of these the planks are painted
DECKS = ids(111, 150, 156, (160, 162), (166, 174), 176, 177, 183,
            (628, 640), 654)
# (in set 322 many of these are grass, earth, and a standing stone)
NO_DECKS = {'290': set(), '322': ids(150, (160, 162), 166, 168, 169, 173, 174,
                                     176, 177)}
# the wooden scales of Rivendell's roofs, and their browns
SCALES = ids((411, 414), (421, 428), (492, 494), (496, 498), 292, 293, 295)
BROWN = np.array([(26, 10, 8), (66, 27, 17), (108, 50, 29), (142, 74, 40),
                  (172, 100, 56)], float)
GRASS, DIRT, LEAVES = 0, 1, 2
HILL_REF = 53
CRAG_RGB = {'290': (122, 120, 124), '322': (92, 96, 112)}
G = {}


def tint(k, tex):
    """Lothlorien's grass, earth and leaves out of the Shire's"""
    r, g, b = tex[..., 0], tex[..., 1], tex[..., 2]
    if k == GRASS:
        return np.stack([r * 0.42, g * 0.80, b * 0.8 + g * 0.30], -1)
    if k == DIRT:
        return tex * (0.80, 0.74, 0.76)
    v = 0.3 * r + 0.62 * g + 0.08 * b
    v = v / v.mean()
    return np.stack([206 * v ** 0.9, 158 * v, 34 * v ** 1.7], -1)


def own_tile(t):
    """as in the game"""
    if t not in G['own']:
        G['own'][t] = rgba(os.path.join(G['dump'], 'tiles', G['set'],
                                        '%d.png' % t))[:, :, :3].astype(int)
    return G['own'][t]


def tile(t):
    """in set 2's colours"""
    if t not in G['as2']:
        a = own_tile(t)
        if G['set'] == '322':
            out = a.copy()
            for old, new in LORIEN:
                out[(a == old).all(2)] = new
            a = out
        G['as2'][t] = a
    return G['as2'][t]


def crag(ax, ay):
    """slabs of rock leaning on each other: long cells of a jittered grid,
    warped, lit from the top left"""
    x = ax + 34 * smooth(ax, ay, 170, 71)
    y = ay + 34 * smooth(ax, ay, 170, 72)
    u, v = (x + 0.62 * y) / 58, (y - 0.35 * x) / 150
    gx, gy = np.floor(u).astype(np.int64), np.floor(v).astype(np.int64)
    d1, d2 = np.full(ax.shape, 1e9), np.full(ax.shape, 1e9)
    px, py = np.zeros(ax.shape), np.zeros(ax.shape)
    who = np.zeros(ax.shape)
    for j in (-1, 0, 1):
        for i in (-1, 0, 1):
            ix, iy = gx + i, gy + j
            dx = u - ix - 0.1 - 0.8 * hf(ix, iy, 74)
            dy = v - iy - 0.1 - 0.8 * hf(ix, iy, 75)
            d = np.hypot(dx, dy)
            m = d < d1
            d2 = np.where(m, d1, np.minimum(d2, d))
            px, py = np.where(m, dx, px), np.where(m, dy, py)
            who = np.where(m, hf(ix, iy, 76), who)
            d1 = np.minimum(d, d1)
    edge = d2 - d1
    # a few flat shades: the lit side, the face, the side away
    lv = 2.0 - 2.6 * px - 0.9 * py + 1.3 * (who - 0.5) + \
        0.35 * smooth(ax, ay, 12, 77)
    lo = np.clip(np.floor(lv), 0, 3)
    s = np.array((0.42, 0.62, 0.82, 1.06))[lo.astype(int)]
    fr = step(np.clip(lv, 0, 3.999) - lo, 0.75, 1.0)
    s = s + fr * 0.17
    s = np.where(edge < 0.045, 0.24, np.where(edge < 0.09, s * 0.8, s))
    # cracks across the slabs, and ridges of the mountain
    crack = abs(smooth(x * 2 + y, y * 2 - x, 74, 79))
    s = np.where((crack < 0.035) & (edge > 0.12), s * 0.72, s)
    ridge = smooth(x + 0.8 * y, 0.45 * (y - 0.4 * x), 230, 78)
    return s * (0.93 + 0.26 * ridge)


def slate(along, down):
    """rows of slates, each row over the next"""
    row = down // 22
    x = along + (row % 2) * 17 + (hf(row, 91) * 9).astype(np.int64)
    col, xin, yin = x // 34, x % 34, down % 22
    s = 0.80 + 0.24 * hf(row, col, 92)
    s = s * (0.95 + 0.06 * smooth(along, down, 9, 93))
    s = np.where(yin < 5, s * 0.72, np.where(yin >= 20, s * 1.2, s))
    s = np.where((xin < 2) | (yin < 2), 0.36, s)
    return s * (1 + 0.10 * smooth(along + down, along - down, 330, 94))


def spread(name, t):
    return W.spread(SETS[G['set']][name], t)


def is_blueish(s):
    """the pale blues of snow and pools"""
    r, g, b = s[..., 0], s[..., 1], s[..., 2]
    return (b > g + 20) & (b > r + 30) & (g > 48)


def floors(t):
    """floor kind per game pixel (0 none, 1 across, 2 along), its shade"""
    kind, shade = np.zeros((T, T), int), np.ones((T, T))
    a = tile(t)
    best = 0
    lum = a.sum(2)
    dark = lum < 24
    for k, i in SETS[G['set']]['floors']:
        ref = tile(i)
        same = (a == ref).all(2)
        if t in (paint_rooms.STRAW | SCALES) and G['set'] == '290' or \
                same.sum() <= max(best, 40):
            continue
        best = same.sum()
        own = {tuple(c) for c in ref.reshape(-1, 3)}
        mine = np.array([[tuple(c) in own for c in row] for row in a])
        sel = (blur(same, 2) >= paint_rooms.SHARE) & (same | mine | dark)
        for _ in range(paint_rooms.SHADOW):
            sel |= (dark | (a == ref.min((0, 1))).all(2) | same) & \
                (paint_rooms.cross(sel) > 0)
        kind = np.where(sel, k, 0)
        shade = np.where(sel, np.clip(blur(lum, 2) / blur(ref.sum(2), 2),
                                      paint_rooms.SHADE_MIN, 1.0), 1.0)
    return kind, shade


def boards(tid, box, ax, ay):
    """a floor's planks in a tile: where, and their colours"""
    if tid not in G['floor']:
        G['floor'][tid] = floors(tid)
    kd, sh = (a.repeat(F, 0).repeat(F, 1) for a in G['floor'][tid])
    rgb = np.zeros(kd.shape + (3,))
    for k, u, v in ((1, ax[box], ay[box]), (2, ay[box], ax[box])):
        wood = (plank(u, v)[0] * sh * G['wood'])[..., None] * \
            np.array(PLANK_RGB)
        rgb = np.where((kd == k)[..., None], wood, rgb)
    return kd > 0, rgb


def natural(t):
    """nothing but grass, earth and leaves in it"""
    if t not in G['bare']:
        G['bare'][t] = t in BARE or all(
            tuple(c) in G['colours'] for c in
            np.unique(tile(t).reshape(-1, 3), axis=0).tolist())
    return G['bare'][t]


def classes(s):
    r, g, b = s[..., 0], s[..., 1], s[..., 2]
    green = (g > r * 1.15) & (g > b * 1.15)
    # (leaves have no blue in them; their shades are dark)
    leaf = green & (b == 0) & (g >= 0x50)
    leaf |= green & (b == 0) & (blur(leaf, 2) > 0.5)
    # and always some of the brightest; grass has single dark ones too
    leaf &= blur((r == 80) & (g == 208), 4) > 0.004
    grey = (abs(r - g) < 12) & (abs(g - b) < 12)
    dirt = (r > g) & ~grey
    return green & ~leaf, dirt & ~leaf, leaf, grey


def flowers(out, s, own, t, ax, ay):
    """on a jittered grid, as many as the original has around there"""
    m = W.spread(FLOWERS, t)
    if not m[MG:MG + 4 * T, MG:MG + 4 * T].any():
        return
    # its flowers: not green, not dark
    dots = m & (own[..., 0] > 44) & (own.sum(2) > 150)
    dens = blur(dots, 5) * 11
    size = 22
    gx, gy = ax // size, ay // size
    for j in (-1, 0, 1):
        for i in (-1, 0, 1):
            ix, iy = gx + i, gy + j
            x = (ix + 0.1 + 0.8 * hf(ix, iy, 61)) * size
            y = (iy + 0.1 + 0.8 * hf(ix, iy, 62)) * size
            qx = np.clip((x / F).astype(int) - ax[0, 0] // F + MG, 0, N - 1)
            qy = np.clip((y / F).astype(int) - ay[0, 0] // F + MG, 0, N - 1)
            on = dens[qy, qx] > 0.12 + 0.9 * hf(ix, iy, 63)
            d = np.hypot(ax - x, ay - y)
            big = 3.4 + 1.6 * hf(ix, iy, 64)
            turn = hf(ix, iy, 65) * 6.283
            petal = big * (0.78 + 0.22 * np.cos(
                5 * np.arctan2(ay - y, ax - x) + turn))
            gold = hf(ix, iy, 66) < (0.4 if G['set'] == '322' else 0.6)
            colour = np.where(gold[..., None], (236, 196, 60),
                              (228, 232, 236))
            fall = on & (np.hypot(ax - x - 2, ay - y - 2.5) < big)
            out[fall] *= 0.72
            hit = on & (d < petal)
            out[hit] = colour[hit]
            heart = on & (d < 1.5)
            out[heart] = np.where(gold[heart][..., None], (190, 120, 30),
                                  (240, 200, 70))


def base(t, s, own, ax, ay):
    """paint_map.py's way with grass, earth and leaves; also without what
    is kept, and the light and shadow of the trees"""
    lum = 0.3 * s[..., 0] + 0.59 * s[..., 1] + 0.11 * s[..., 2]
    kinds = classes(s)
    marsh = spread('marsh', t)
    if marsh.any():
        # its ferns; in Lothlorien they are golden
        if G['set'] == '322':
            fern = (own[..., 0] > 56) & (own[..., 2] < 12) & \
                (own[..., 1] * 10 > own[..., 0] * 6)
        else:
            fern = (s[..., 1] >= 112) & (s[..., 2] == 0) & \
                (s[..., 1] > s[..., 0] * 2)
            fern |= (s[..., 1] >= 80) & (s[..., 2] == 0) & \
                (s[..., 1] > s[..., 0] * 2) & (blur(fern, 1) > 0.3)
            # (their lit side has the grass's greens)
            fern |= kinds[GRASS] & (blur(fern, 2) > 0.2)
        fern &= marsh
        kinds = [k & ~fern for k in kinds]
        kinds[LEAVES] = kinds[LEAVES] | fern
    hill = up(blur(W.spread(HILLS, t), 4))
    ws = np.array([up(blur(m, 3)) for m in kinds])
    tot = np.maximum(ws.sum(0), 1e-3)
    best = ws[:3].argmax(0)
    order = np.sort(ws[:3], 0)
    ref = sum(ws[i] * REF[i] for i in range(4)) / tot
    shade = np.clip((np.maximum(up(blur(lum, 5)), 1) /
                     np.maximum(ref * tot, 1)) ** 0.25,
                    0.8, 1.08)
    # the hillsides, whose shape is all light and dark
    # (their level ground is dithered lighter than other grass)
    slope = np.log(np.maximum(up(blur(blur(lum, 2), 2)), 1) / HILL_REF)
    slope = np.sign(slope) * np.maximum(0, abs(slope) - 0.09)
    slope = np.clip(1.08 * np.exp(0.9 * slope), 0.5, 1.38)
    shade = shade + (slope - shade) * hill * (best == GRASS)
    rim = order[2] - order[1] < 0.10 * tot
    shade = np.where(rim, shade * np.array((0.8, 0.78, 0.7))[best], shade)
    out = np.zeros((C, C, 3))
    for k in range(3):
        m = best == k
        if m.any():
            out[m] = W.texture(k, ax[m], ay[m])
    # the crowns of the trees are round, and stand in their own light
    leaf = kinds[LEAVES].astype(float)
    round_ = up(blur(np.roll(leaf, (3, 3), (0, 1)), 5) -
                blur(np.roll(leaf, (-3, -3), (0, 1)), 5))
    fall = up(blur(np.roll(leaf, (3, 3), (0, 1)), 2))
    crown = np.where(best == LEAVES, 1 - 0.55 * round_,
                     1 - 0.32 * step(fall, 0.15, 0.7))
    out *= (shade * crown * G['tone'])[..., None]
    flowers(out, s, own, t, ax, ay)
    # what is no ground keeps its pixels
    p = np.pad(s, ((1, 1), (1, 1), (0, 0)), mode='edge')
    same = sum((p[1 + j:N + 1 + j, 1 + i:N + 1 + i] == s).all(2)
               for j in (-1, 0, 1) for i in (-1, 0, 1) if i or j) / 8.0
    grass, dirt, leaf, grey = kinds
    pure = blur((dirt & (s[..., 1] * 4 <= s[..., 0])) | (s.sum(2) < 24), 1)
    made = blur(grey | ((pure > 0.97) & dirt), 1)
    keep = (up(blur(same, 2)) > 0.55) | (up(made) > 0.3) | (tot < 0.25)
    bare = np.array([[natural(i) for i in r] for r in t]) \
        .repeat(T, 0).repeat(T, 1)
    keep &= ~cell(bare)
    open_ = out.copy()
    out[keep] = np.array(LUT)[cell(own)][keep]
    return out, open_, crown


def cell(a):
    """the cell's own game pixels, blocky"""
    return a[MG:MG + 4 * T, MG:MG + 4 * T].repeat(F, 0).repeat(F, 1)


def put(out, alpha, m, colour):
    out[...] = out * (1 - m)[..., None] + colour * m[..., None]
    alpha[...] = np.maximum(alpha, m)


def paint(job):
    cx, cy, large = job
    t, s = W.window(cx, cy, tile)
    own = W.window(cx, cy, own_tile)[1]
    if not s[MG:MG + 4 * T, MG:MG + 4 * T].any():
        return None
    ax, ay = np.meshgrid(np.arange(C, dtype=np.int64) + cx * C,
                         np.arange(C, dtype=np.int64) + cy * C)
    out, open_, crown = base(t, s, own, ax, ay)
    path = os.path.join(G['out'], '%d_%d_%d.png' % (cx, cy, large))

    def write(rgb, a):
        q = np.dstack([rgb, a * 255]).clip(0, 255).round().astype(np.uint8)
        write_png(path, C, C, [r.tobytes() for r in q])
        return q

    q = write(out, np.ones((C, C)))
    water = W.paint((cx, cy, large, False))
    if water:
        q = rgba(path)
    out = q[..., :3].astype(float)
    alpha = q[..., 3] / 255.0
    if water:
        # (paint_wilds.py knows no shadows of trees)
        wild = cell(W.country(t, set()))
        out *= np.where(wild, crown, 1)[..., None]
    if G['set'] == '322':
        # dim under the trees, here more, there less
        out *= (0.90 + 0.09 * smooth(ax, ay, 300, 86))[..., None]
    lum = 0.3 * s[..., 0] + 0.59 * s[..., 1] + 0.11 * s[..., 2]
    grass, dirt, leaf, grey = classes(s)
    dark = s.sum(2) < 24
    inner = (slice(MG, MG + 4 * T),) * 2

    rock, snowy = spread('crag', t), spread('snow', t)
    if rock[inner].any() or snowy[inner].any():
        white = blur(snowy & (is_blueish(s) | (lum > 150)), 2) > 0.3
        hard = (grey | dark) & rock & ~white
        # against everything else around, so the edge is where it was
        m = up(blur(hard, 2)) + 0.10 * smooth(ax, ay, 17, 81)
        near = up(blur(rock | snowy, 2)) > 0.02
        m = np.where(near, step(m, 0.44, 0.52), 0)
        out *= (1 - 0.4 * step(up(blur(np.roll(hard, (2, 2), (0, 1)), 2)),
                               0.1, 0.6))[..., None]
        w = up(blur(white, 2)) + 0.06 * smooth(ax, ay, 13, 82)
        w = np.where(near, step(w, 0.42, 0.52), 0)
        slab = crag(ax, ay)
        # caves: the original's plain black
        hole = up(blur(dark & (blur(dark, 2) > 0.8) & rock, 1))
        slab = slab * (1 - 0.95 * step(hole, 0.3, 0.6))
        put(out, alpha, m, slab[..., None] * np.array(CRAG_RGB[G['set']]))
        # the slabs' shadow on the snow
        fall = up(blur(np.roll(hard, (3, 3), (0, 1)) & ~hard, 2))
        fall = 1 - 0.3 * step(fall, 0.1, 0.6)
        put(out, alpha, w, (snow(ax, ay)[0] * fall * 0.92)[..., None]
            * np.array((206, 210, 228)))

    wet = spread('marsh', t) & is_blueish(s)
    if wet[inner].any():
        m = up(blur(wet, 1)) + 0.08 * smooth(ax, ay, 11, 83)
        out *= (1 - 0.35 * step(m, 0.2, 0.4))[..., None]
        put(out, alpha, step(m, 0.38, 0.5), np.array((44, 78, 92.)) *
            (1 + 0.25 * smooth(ax, ay * 2, 30, 84))[..., None])

    roof = spread('slate', t) & (grey | dark)
    if roof[inner].any():
        # rows of slates, the way the original's rows run; its ledges soft
        across = blur(abs(lum - np.roll(lum, 1, 1)), 5) <= \
            blur(abs(lum - np.roll(lum, 1, 0)), 5)
        across = up(across.astype(float)) > 0.5
        put(out, alpha, cell(roof).astype(float),
            (np.where(across, slate(ax, ay), slate(ay, ax)))[..., None]
            * np.array((92, 96, 108)))
    ledge = blur(lum > 150, 1) > 0.3
    ledge = blur(ledge, 2) > 0.15
    flat = roof & ledge
    if flat[inner].any():
        soft = (4 * lum + sum(np.roll(lum, d, x) for d in (1, -1)
                              for x in (0, 1))) / 8
        lv = np.clip(up(soft) / 46 + 0.10 * smooth(ax, ay, 90, 85), 0, 4)
        lo = np.floor(lv).astype(int)
        fr = step(lv - lo, 0.3, 0.7)[..., None]
        ramp = W.RAMP * 0.9
        put(out, alpha, cell(flat).astype(float), ramp[lo] * (1 - fr)
            + ramp[np.minimum(4, lo + 1)] * fr)

    rooms = SETS[G['set']]['rooms']
    n = T * F
    for j in range(4):
        for i in range(4):
            tid = t[j + 1][i + 1]
            box = (slice(j * n, j * n + n), slice(i * n, i * n + n))
            if tid in DECKS - NO_DECKS[G['set']]:
                wooden, wood = boards(tid, box, ax, ay)
                out[box] = np.where(wooden[..., None], wood, out[box])
                alpha[box] = np.maximum(alpha[box], wooden)
            if tid not in rooms:
                continue
            a = own_tile(tid)
            rgb = np.array(LUT)[a].repeat(F, 0).repeat(F, 1).astype(float)
            wooden, wood = boards(tid, box, ax, ay)
            rgb = np.where(wooden[..., None], wood, rgb)
            if G['set'] == '290' and tid in SCALES:
                # smooth, in a few shades
                soft = (3 * lum + sum(np.roll(lum, d, x) for d in (1, -1)
                                      for x in (0, 1))) / 7
                lv = np.clip(up(soft)[box] / 21 - 0.5 + 0.25 * smooth(
                    ax[box], ay[box], 60, 87), 0, 4)
                lo = np.floor(lv).astype(int)
                fr = step(lv - lo, 0.3, 0.7)[..., None]
                wood = BROWN[lo] * (1 - fr) + \
                    BROWN[np.minimum(4, lo + 1)] * fr
                # (the wall beside it is grey, its edge black)
                on = blur(grey & (lum > 24), 1) < 0.12
                on = cell(on)[box][..., None]
                rgb = np.where(on, wood, rgb)
            if G['set'] == '322':
                # the tree around the floor, and its shadow on the boards
                own_leaf = up(blur(leaf, 1))[box]
                rgb *= (1 - 0.45 * step(up(blur(np.roll(
                    leaf, (3, 1), (0, 1)), 2))[box], 0.1, 0.7))[..., None]
                m = step(own_leaf, 0.42, 0.55)[..., None]
                edge = 1 - 0.45 * (1 - step(own_leaf, 0.55, 0.8))
                gold = W.texture(LEAVES, ax[box], ay[box]) * G['tone'] * \
                    edge[..., None]
                rgb = rgb * (1 - m) + gold * m
            # the grass outside a door
            lawn = step(up(blur(grass, 2))[box], 0.5, 0.62)[..., None]
            rgb = rgb * (1 - lawn) + open_[box] * lawn
            out[box] = np.minimum(255, rgb)
            fire = np.array([[tuple(c) in FIRE for c in row]
                             for row in a.tolist()])
            alpha[box] = np.where(fire, 0, 1).repeat(F, 0).repeat(F, 1)
    write(out, alpha)
    return cx, cy, water[2] if water else 0


def init(cfg):
    G.update(cfg, own={}, as2={}, bare={}, floor={}, colours=set())
    lists = SETS[G['set']]
    W.WILD, W.ROCKY = lists['wild'], lists['rocky']
    W.MASONRY, W.BUILT = lists['masonry'], lists['built']
    W.init(dict(dump=cfg['dump'], grid=cfg['grid'], tex=cfg['tex'],
                tone=cfg['tone'], walls=set(), out=cfg['out'],
                tile=tile, own=own_tile))
    W.G['in'] = cfg['out']
    for k in (2, 3, 7, 10, 11, 30, 33, 43, 48, 52, 86, 120):
        G['colours'] |= {tuple(c) for c in
                         np.unique(W.tile(k).reshape(-1, 3), axis=0).tolist()}


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    for n in ('dump', 'out', 'grass', 'dirt', 'leaves'):
        ap.add_argument('--' + n, required=True)
    ap.add_argument('--map', required=True, choices=sorted(SET_OF))
    ap.add_argument('--tone', type=float, default=0.66)
    ap.add_argument('--cells', type=int, nargs=4)
    ap.add_argument('--jobs', type=int, default=os.cpu_count() or 1)
    a = ap.parse_args()
    _, grid = read_layout(os.path.join(a.dump, 'maps', a.map + '.txt'))
    _, large = read_layout(os.path.join(a.dump, 'maps',
                                        a.map + '_cells.txt'))
    tset = SET_OF[a.map]
    out = os.path.join(a.out, 'maps', a.map)
    os.makedirs(out, exist_ok=True)
    tex = [np.array(load(*parse_tex(getattr(a, n))), float)
           for n in ('grass', 'dirt', 'leaves')]
    if tset == '322':
        tex = [tint(k, x) for k, x in enumerate(tex)]
    cfg = {'dump': a.dump, 'set': tset, 'grid': np.array(grid), 'tex': tex,
           'tone': a.tone, 'wood': 0.8 if tset == '290' else 0.7, 'out': out}
    x0, y0, x1, y1 = a.cells or (0, 0, 63, 63)
    jobs = [(x, y, large[y][x]) for y in range(y0, y1 + 1)
            for x in range(x0, x1 + 1)]
    with Pool(max(1, a.jobs), init, (cfg,)) as pool:
        done = [d for d in pool.imap_unordered(paint, jobs, 4) if d]
    with open(os.path.join(out, 'water.txt'), 'w') as f:
        for x, y, m in sorted(done, key=lambda d: (d[1], d[0])):
            if m:
                f.write('%d %d %d\n' % (x, y, m))
    W.water_picture(os.path.join(out, 'water.png'),
                    0.8 if tset == '322' else 1.0)
    print('painted %d cells into %s' % (len(done), out))


if __name__ == '__main__':
    main()
