#!/usr/bin/env python3
"""Draw the walls of the houses on the outdoor maps anew.

    paint_houses.py --dump <artdump> --hd <hd> --map <id> --out <hd2>
                    [--cells x0,y0,x1,y1] [--jobs 8]

paint_rooms.py and paint_lands.py leave the walls of the houses (tile sets 2
and 290) as the original's pixels. They are all made of one kit of tiles, so
this goes over the cells afterwards and draws them again, exactly where the
original has them:

  - what each of the original's pixels is follows from its colour and tile:
    the wall's top, plaster, timber, brick, step, shutter;
  - those shapes are smoothed (scale2x, three times), then painted: dressed
    stone on top, plaster between oak beams inside, bricks laid one by one
    outside.

Furniture is taken out: a tile with a table is drawn as the wall and floor
under it (BARE). The pieces are put back afterwards, as props or into the
cell (outside the repo, see docs/HANDOVER.md). Tile set 290 has pieces of its
own (Rivendell: rivendell(), its roofs, porch, platform and wall trophies);
only the cells of AREAS_290 are painted there.

Writes the cells that change, and their _clean twins, to <hd2>/maps/<map>/.
Needs numpy.
"""
import argparse
import os
import sys
from multiprocessing import Pool

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pngio import write_png  # noqa: E402
from paint_map import read_layout, LUT  # noqa: E402
from paint_rooms import rgba, is_room, SILLS  # noqa: E402
from paint_indoor import hf, plank, vnoise, PLANK_RGB  # noqa: E402

F, T, Q = 4, 32, 8              # cell px, tile, working px per game pixel
OUTER = {112, 113, 114, 115, 128, 134, 135, 246, 247, 248, 249, 250, 251,
         252, 253, 254, 263, 264, 383, 482, 483, 484, 485, 486, 487, 513,
         514, 526, 528, 794, 795, 949, 950, 951, 421, 427}
# boards with a name on: where the board begins
SIGN = {285: 4.5, 429: .4, 811: .4}
GARDEN = {256, 257, 258, 259, 260, 261, 262, 265, 266, 267, 268, 269, 270, 271,
          286, 287, 296, 298, 299, 300, 301, 345, 346, 347, 348, 349, 350, 351,
          364, 365, 366, 367, 691, 692, 970, 972, 973, 974, 975}
STEPS = {129, 130, 285, 392, 393, 429, 811, 253, 254, 950, 951, 546, 547}
EAST = {112, 113, 134, 246, 248, 249, 263, 264, 486, 487, 513, 528, 949,
        950, 951, 546, 547, 427}          # faces that look east (16 px wide)
CORNER = {114, 250, 485, 795}
WINDOW = {134, 135, 246, 247, 264, 484, 486}
NONE, CAP, PLASTER, BEAM, LINE, MORTAR, STEP, GLASS, FLOOR = range(9)
RAIL, TREAD = 9, 10
ROOF_N, ROOF_E, ROOF_S, ROOF_W, BOARD = range(11, 16)
MARGIN = 12                     # game px drawn round a cell
# the walls of Bree and other thick ones
# the ground along the outside of Bree's wall, in its shade
SHADY = set(range(906, 911)) | set(range(928, 936))
GARDEN |= set(range(822, 832)) | {842, 844, 846, 847, 939}
BRICK = 16                      # and up: one number a brick
# what is under a tile with furniture, a lamp or a picture
BARE = {136: 113, 383: 251, 100: 98, 101: 97, 157: 97, 272: 98, 273: 102, 274: 96, 275: 103,
        276: 99, 277: 98, 289: 97, 290: 99, 369: 98, 370: 98, 371: 98, 372: 97, 373: 98,
        374: 98, 375: 98, 376: 102, 377: 99, 378: 97, 379: 96, 380: 97,
        381: 98, 411: 98, 412: 98, 413: 98, 414: 98, 415: 98, 430: 98,
        495: 97, 504: 99, 505: 99, 548: 96, 556: 97, 557: 96, 640: 97, 643: 102, 644: 98, 645: 98, 646: 98, 647: 97, 648: 97,
        649: 97, 650: 98, 665: 384, 666: 384, 667: 99, 668: 97, 669: 99,
        670: 99, 671: 97, 672: 97, 673: 99, 680: 99, 681: 97, 682: 99, 683: 96,
        684: 97, 699: 97, 700: 97, 701: 98, 767: 98, 768: 96, 769: 97,
        770: 99, 771: 98, 772: 98, 773: 99, 784: 98, 955: 98, 956: 97,
        968: 384}
# stairs going down: where the steps are (y, y, x, x)
STAIR = {641: (0, 32, 8, 32), 697: (8, 32, 0, 32), 775: (0, 24, 0, 32)}
RAILS = {641, 642, 697, 698, 774, 775, 776, 777, 778, 779}
# a wall of its own with something on it: (tile that shows it bare, y, x)
PATCH = {200: (99, 16, 32, 4, 16)}
LAMP = {200: (7.3, 26.6, 'V'), 290: (7.3, 18.6, 'V'), 377: (7.3, 10.6, 'V'),
        667: (7.3, 10.6, 'V'), 378: (9.8, 8, 'H'), 379: (25.8, 8, 'H'),
        548: (25.8, 8, 'H')}
PICTURE = {668: (15.6, 8.4, 'H'), 671: (16.5, 8.4, 'H'), 672: (18, 8.4, 'H'),
           669: (8.6, 17, 'V'), 670: (8.6, 17, 'V'), 673: (8.6, 17, 'V')}
RACE = {292, 293, 295, 492, 493, 494}     # the mill's boards over the water
STRAW = {401, 402, 403, 404, 405, 406, 407, 408, 948}
ALONG = {384, 385, 386, 387, 388, 390, 391, 392, 393, 394, 395, 396, 397, 398,
         409, 410, 292, 293, 295, 492, 493, 494, 666, 951, 952, 953, 954, 964, 968, 1072,
         1073}
# the last homely house: tile set 290 has pieces of its own under numbers that
# are other things in set 2
ROOM_290 = {505, 673, 697, 698, 717, 980, 981, 983, 1017, 1020, 1049, 1050,
            1072, 1073}
BARE_290 = {378: 97, 505: 505, 664: 384, 665: 384, 666: 98, 667: 98, 668: 99,
            669: 98, 670: 98, 671: 99, 672: 96, 675: 99, 702: 97, 713: 99,
            716: 96, 719: 97, 790: 99, 791: 97, 792: 96, 793: 97, 904: 97,
            905: 97, 982: 99, 1057: 384}
FLOOR_290 = {499, 500, 501, 502, 503, 674, 676, 677, 678, 679, 685, 686, 687,
             688, 703, 714, 715, 718, 783, 789, 910, 925, 926, 927, 936, 961,
             984, 985, 1051, 1052, 1053, 1054, 1056, 1070, 1071}
PORCH = {976, 977, 974, 975}
# roofs: the slope a tile shows, or the two on either side of a ridge
SLOPE = {292: ROOF_W, 496: ROOF_W, 492: ROOF_W, 493: ROOF_N, 411: ROOF_N,
         413: ROOF_N, 498: ROOF_N, 423: ROOF_E, 426: ROOF_E, 414: ROOF_E,
         422: ROOF_S, 425: ROOF_S, 421: ROOF_S}
RIDGE = {293: ('/', ROOF_E, ROOF_N), 497: ('/', ROOF_N, ROOF_E),
         428: ('/', ROOF_W, ROOF_S), 412: ('\\', ROOF_W, ROOF_N),
         424: ('\\', ROOF_S, ROOF_E), 295: ('\\', ROOF_S, ROOF_E),
         494: ('/', ROOF_W, ROOF_S), 427: ('/', ROOF_N, ROOF_E)}
# the board where a wall meets the roof: x or y from .. to
EAVES = {421: 'S', 414: 'E', 295: 'SE', 494: 'S', 427: 'E'}
AREAS_290 = ((34, 5, 36, 7), (36, 2, 38, 4), (39, 2, 46, 7), (51, 0, 60, 4))
DAIS_290 = (5074.5, 562, 5229.5, 749)   # the council's platform, map pixels
# what hangs on the wall of the hall: (x, y, 'H' or 'V')
SHIELDS_290 = ((5352.5, 297.5, 'H'), (5399.5, 297.5, 'H'))
SWORDS_290 = ((5373, 298, 'H'), (5320.5, 309.5, 'V'))
CAPS = (220, 192, 164, 136)
TRIM = {(152, 76, 32), (88, 32, 16), (24, 4, 4)}
G = {}
WOOD = .8


def rivendell():
    """the tables for tile set 290"""
    for t in [*range(411, 415), 504, 505, 673]:
        BARE.pop(t, None)
    BARE.update(BARE_290)
    BARE.update({t: 98 for t in FLOOR_290})
    RACE.clear()
    for t in (668, 669, 670, 671, 672, 673):
        PICTURE.pop(t, None)
    LAMP.pop(667, None)
    LAMP.update({671: (7.3, 26.6, 'V'), 702: (9.8, 8, 'H'),
                 982: (7.3, 10.6, 'V')})
    PATCH.clear()
    for a in (GARDEN, STEPS):
        a -= {974, 975}
    GARDEN.update({504, 978} | PORCH)
    OUTER.update({414, 421, 427, 295, 494})
    EAST.update({414, 427})
    CORNER.add(295)
    SHADY.add(653)
    STAIR.update({505: (8, 32, 0, 32), 1020: (8, 32, 0, 32),
                  981: (8, 32, 0, 24)})
    RAILS.update({980, 1017, 1049})
    ALONG.update({1057, 664, 665, 697, 698})


def near(a, r):
    """within r pixels (a square) of a"""
    for ax in (0, 1):
        s = a.copy()
        for d in range(1, r + 1):
            for q in (d, -d):
                b = np.roll(a, q, ax)
                e = [slice(None)] * 2
                e[ax] = slice(0, d) if q > 0 else slice(-d, None)
                b[tuple(e)] = False
                s |= b
        a = s
    return a


def scale2x(a):
    p = np.pad(a, 1, mode='edge')
    n, s, w, e = p[:-2, 1:-1], p[2:, 1:-1], p[1:-1, :-2], p[1:-1, 2:]
    o = np.empty((a.shape[0] * 2, a.shape[1] * 2), a.dtype)
    ok = (n != s) & (w != e)
    o[::2, ::2] = np.where(ok & (w == n), w, a)
    o[::2, 1::2] = np.where(ok & (n == e), e, a)
    o[1::2, ::2] = np.where(ok & (w == s), w, a)
    o[1::2, 1::2] = np.where(ok & (s == e), e, a)
    return o


def smooth_up(v, m):
    """v (game pixels) at Q times the size, only from where m is set"""
    def up(a):
        h, w = a.shape
        y = np.clip((np.arange(h * Q) + .5) / Q - .5, 0, h - 1)
        x = np.clip((np.arange(w * Q) + .5) / Q - .5, 0, w - 1)
        y0, x0 = y.astype(int), x.astype(int)
        y1, x1 = np.minimum(y0 + 1, h - 1), np.minimum(x0 + 1, w - 1)
        fy, fx = (y - y0)[:, None], (x - x0)[None]
        return (a[y0][:, x0] * (1 - fx) + a[y0][:, x1] * fx) * (1 - fy) + \
            (a[y1][:, x0] * (1 - fx) + a[y1][:, x1] * fx) * fy
    k = up(m.astype(float))
    near_ = v.repeat(Q, 0).repeat(Q, 1)
    return np.where(k > .02, up(np.where(m, v, 0.)) / np.maximum(k, .02),
                    near_)


def art(tid):
    if tid not in G['art']:
        G['art'][tid] = rgba(os.path.join(
            G['dump'], 'tiles', G['set'], '%d.png' % tid))[:, :, :3].astype(int)
    return G['art'][tid]


def alternates(v, g):
    """the dither of the worn doorsteps: every other pixel, five in a row"""
    o = np.zeros(v.shape, bool)
    for w, h in ((v, g), (v.T, g.T)):
        a = np.pad(w, ((0, 0), (2, 2)), constant_values=-1)
        q = [a[:, i:i + T] for i in range(5)]
        m = h & (q[0] == q[2]) & (q[2] == q[4]) & (q[1] != q[2]) & \
            (q[1] == q[3]) & (np.minimum(q[1], q[2]) >= 16)
        # bricks are three wide: never alternate
        o |= m if w is v else m.T
    return o


def kinds(tid):
    """what each pixel of a tile is (not yet which brick), and its light"""
    if tid in G['kinds']:
        return G['kinds'][tid]
    tid0, tid = tid, BARE.get(tid, tid)
    a = art(tid)
    if tid in PATCH:                    # a lamp on the wall: the wall there
        t, y0, y1, x0, x1 = PATCH[tid]
        a = a.copy()
        a[y0:y1, x0:x1] = art(t)[y0:y1, x0:x1]
    k = np.zeros((T, T), int)
    roofs = SLOPE if G['set'] == '290' else ()
    grey = (a[..., 0] == a[..., 1]) & (a[..., 1] == a[..., 2])
    v = a[..., 0]
    yy, xx = np.mgrid[0:T, 0:T]
    if tid in RACE:
        g = grey & (v >= 16)
        top = (yy < 9) if tid == 493 else (yy < 16) & \
            ((xx < 8) if tid == 492 else (xx > 20)) | (yy < 9) if \
            tid in (492, 494) else np.zeros((T, T), bool)
        low = (xx >= 16) & (xx < 25) & ((yy >= 9) | (tid < 400))
        k[g & (top | low)] = MORTAR
        k[g & (top | low) & (v >= 72)] = BRICK
        k[top & (yy < 4)] = CAP
        if tid not in (293, 493):
            k[(xx > 8) & (xx < 16) & g & ((yy > 8) | (tid < 400)) &
              ((yy < 27) | (tid > 400))] = CAP
            k[(k == 0) & (xx >= 8) & (xx < 25) & (a.max(2) < 8) &
              near(g & (xx > 7) & (xx < 25), 1) &
              ((yy > 8) | (tid < 400))] = MORTAR
        red = (a[..., 0] > a[..., 1] + 14) & (k == 0)
        red |= (a.max(2) < 32) & (k == 0)
        if tid < 400:
            red &= yy < 16
        red &= {292: xx > 16, 295: xx < 9, 492: xx > 16,
                494: xx < 9}.get(tid, xx >= 0)
        k[red & ~top] = FLOOR
    elif tid in roofs and tid not in OUTER or tid == 293 and roofs or \
            tid in RIDGE and roofs and tid not in OUTER:
        roof(k, tid)
    elif tid in OUTER or tid in GARDEN or tid in STEPS:
        g = grey & (v >= 16)
        span = np.ones((T, T), bool)
        if tid not in GARDEN:           # cobbles and grass lie beyond 16
            span = xx < 16 if tid in EAST else yy < 16
            if tid in CORNER:
                span = (xx < 16) & (yy < 16)
            g &= span
        c = g & np.isin(v, CAPS)
        cap = c & (box(c, 1) >= 6)
        cap |= g & (v == 220) & near(cap, 1)
        cap |= c & near(cap & (v < 220), 1) & near(cap & (v == 220), 3) & \
            (box(c, 1) >= 5)
        if tid in SIGN:                 # the board's lettering is grey too
            red = (a[..., 0] > 100) & (a[..., 1] < 34)
            sg = (yy > 4) & (yy < 13) & near(red, 2)
            g |= sg
            cap &= ~sg
        k[g] = MORTAR
        k[g & (v >= 72)] = BRICK
        k[cap] = CAP
        for _ in range(2):              # lone specks of the ground
            k[(k > 0) & (box(k > 0, 1) < 4)] = NONE
        if tid in STEPS:
            st = alternates(v, g)
            if tid not in EAST:
                x = np.nonzero(st[9:12].any(0))[0]
                st[:] = False
                st[8:13, max(0, x.min() - 2):x.max() + 3] = True
            else:
                y = np.nonzero(st[:, 9:12].any(1))[0]
                st[:] = False
                st[max(0, y.min() - 2):y.max() + 3, 8:13] = True
            st &= ~cap
            k[st] = STEP
            k[(k == 0) & span & (a.max(2) < 8) & near(g, 1)] = MORTAR
            red = (a[..., 0] > a[..., 1] + 14) & (a[..., 0] > 34)
            k[(k == 0) & span & (red | (a.max(2) < 8))] = FLOOR
            k[(k == 0) & span & (a[..., 0] >= a[..., 1])] = MORTAR
        elif tid not in GARDEN:         # a window: the floor shows in it
            red = ~g & (a[..., 0] >= a[..., 1])
            edge_ = yy < 4 if tid not in EAST else xx < 6
            k[span & red & edge_ & near(cap, 3) & (tid in WINDOW)] = GLASS
        if roofs and (tid in roofs or tid in RIDGE):
            k[k == GLASS] = NONE
            roof(k, tid)
        if roofs and tid in PORCH:
            v = porch(k, tid, v)
    elif is_room(tid) or tid in (ROOM_290 if roofs else ()):
        cap = grey & np.isin(v, CAPS)
        pl = grey & np.isin(v, (56, 80, 108))
        body = cap | pl
        trim = np.isin(a[..., 0] * 65536 + a[..., 1] * 256 + a[..., 2],
                       [r * 65536 + g_ * 256 + b_ for r, g_, b_ in TRIM])
        trim &= near(body, 3)
        k[:] = FLOOR if tid not in STRAW else NONE
        k[pl] = PLASTER
        k[cap] = CAP
        k[trim] = BEAM
        k[trim & (a[..., 0] == 24)] = LINE
        k[grey & (v == 0) & near(body, 1)] = LINE
        green = a[..., 1] > a[..., 0]
        rim = (yy < 4) if green[:4].sum() > green[:, :4].sum() else (xx < 4)
        if green.sum() > 3:
            k[rim & ~np.isin(v, CAPS + (108, 80, 56)) & near(green, 3)] = GLASS
            k[rim & ~grey] = GLASS
            k[rim & grey & (v == 0)] = GLASS
        if tid in STAIR:
            y0, y1, x0, x1 = STAIR[tid]
            st = grey & (v >= 16) & (yy >= y0) & (yy < y1) & (xx >= x0)
            k[(yy >= y0) & (yy < y1) & (xx >= x0) & (xx < x1)] = TREAD
        if roofs and tid in (980, 1017):
            k[(yy >= 8) & (xx >= 14.5 + (yy - 8) * .2)] = TREAD
        if roofs and (k == TREAD).any() and tid != 641:
            v = v.copy()                # each step one shade, end to end
            m = k == TREAD
            for y in np.nonzero(m.any(1))[0]:
                v[y][m[y]] = np.median(v[y][m[y]])
        if tid in RAILS:
            gold = (a[..., 0] > 90) & (a[..., 0] - a[..., 2] > 60) & \
                (a[..., 1] * 1. > a[..., 0] * (.6 if roofs else .52))
            k[gold] = RAIL
            dark = (a.max(2) < 30) & near(gold, 1) & ~near(cap | pl, 1)
            k[dark & (k != CAP)] = LINE
        # trim that belongs to nothing: specks of the floor
        k[(k >= BEAM) & (k <= LINE) & (box((k > 0) & (k <= LINE), 1) < 4)] = \
            FLOOR if tid not in STRAW else NONE
    G['kinds'][tid0] = (k, v.astype(float))
    return G['kinds'][tid0]


def roof(k, tid):
    """slopes, ridges and eaves where a tile has no wall"""
    yy, xx = np.mgrid[0:T, 0:T]
    if tid in RIDGE:
        d, a, b = RIDGE[tid]
        s = np.where(xx + yy < T - .5, a, b) if d == '/' else \
            np.where(yy > xx, a, b)
    else:
        s = np.full((T, T), SLOPE[tid])
    e = EAVES.get(tid, '')
    m = np.zeros((T, T), bool)
    if 'S' in e:
        m |= (yy >= 14) & (yy < 20) & ((xx < 20) | ('E' not in e))
    if 'E' in e:
        m |= (xx >= 14) & (xx < 20) & ((yy < 20) | ('S' not in e))
    if tid == 494:
        m &= xx >= 8
    if tid == 427:
        m &= yy >= 8
    s = np.where(m, BOARD, s)
    k[k == NONE] = s[k == NONE]


def porch(k, tid, v):
    """the steps before the door: treads between the walls"""
    yy, xx = np.mgrid[0:T, 0:T]
    v = v.copy()
    if tid in (976, 977):
        in_ = (xx >= 12) | (yy < 15) & (xx > yy + 6) if tid == 976 else \
            (xx < 24)
        k[in_ & (yy < 8)] = FLOOR
        k[in_ & (yy >= 8)] = TREAD
        m = in_ & (yy >= 8) & (yy < 15)
        v[m] = np.array([60, 70, 82, 94, 106, 40, 80])[yy[m] - 8]
    else:
        k[((xx >= 16) if tid == 974 else (xx < 24)) & (yy < 8)] = TREAD
    m = k == TREAD
    for y in np.nonzero(m.any(1))[0]:
        v[y][m[y]] = np.median(v[y][m[y]])
    return v


def shingles(hx, hy, up):
    """slates of fired clay, the lips pointing down the slope"""
    rgb = np.zeros(up.shape + (3,))
    x, y = hx / Q, hy / Q
    fine = hf(hx >> 1, hy >> 1, 81)
    for kind, u, w, light in ((ROOF_N, -y, x, .93), (ROOF_E, x, y, .80),
                              (ROOF_S, y, x, .88), (ROOF_W, -x, y, 1.05)):
        m = up == kind
        if not m.any():
            continue
        u, w = u[m], w[m]
        pitch, wide = 5.6, 8.
        n = np.floor(u / pitch)

        def lip(row):
            q = (w / wide + .5 * (row % 2)) % 1 - .5
            return 3.4 * np.sqrt(np.maximum(0, 1 - (q / .5) ** 2)), q
        b, q0 = lip(n - 1)
        f = u - n * pitch
        over = f < b                    # still the slate from above
        row = np.where(over, n - 1, n)
        b2, q1 = lip(n)
        q = np.where(over, q0, q1)
        end = np.where(over, b - f, pitch + b2 - f)     # to its lip
        i = np.floor(w / wide + .5 * (row % 2)).astype(int)
        tone = .86 + .28 * hf(i, row.astype(int), 82 + kind)
        warm = hf(i, row.astype(int), 92 + kind)
        s = tone * light * (.94 + .10 * fine[m]) * (1.04 - .012 * end)
        s = np.where(end < .5, s * .62, np.where(end < 1.3, s * 1.22, s))
        s = np.where(~over & (f - b < 1.8), s * (.55 + .25 * (f - b)), s)
        s = np.where(abs(q) > .47, s * .7, s)
        rgb[m] = s[:, None] * (np.array([116, 66, 44.]) * (1 - warm[:, None]) +
                               np.array([102, 66, 49.]) * warm[:, None])
    m = up == BOARD
    if m.any():
        s = (.9 + .16 * vnoise(hx, hy, 18, 83) + .06 * fine)
        s = np.where(edge(up, -2, 0) | edge(up, 0, -2), s * 1.25, s)
        s = np.where(edge(up, 3, 0) | edge(up, 0, 3), s * .6, s)
        rgb[m] = (s[..., None] * np.array([98, 58, 37.]))[m]
    # shade below boards and walls
    dark = np.ones(up.shape)
    wall = (up == BOARD) | (up == CAP) | (up == MORTAR) | (up >= BRICK)
    slope = (up >= ROOF_N) & (up <= ROOF_W)
    for d in range(1, 4 * Q, 2):
        z = 1 - .4 * (1 - d / (4. * Q))
        dark = np.where(by((d, 0), wall) | by((0, d), wall),
                        np.minimum(dark, z), dark)
        a = by((0, d), up == ROOF_E) & (up == ROOF_W) | \
            by((0, -d), up == ROOF_W) & (up == ROOF_E)
        dark = np.where(a, np.minimum(dark, z), dark)
    rgb[slope] *= dark[slope][:, None]
    return rgb


def dais(o, up, x0, y0):
    """the platform of the council: an oak rim, a riser to the south and east"""
    h, w = up.shape
    yy, xx = np.mgrid[0:h, 0:w]
    gx, gy = (xx + .5) / Q + x0, (yy + .5) / Q + y0
    a, b, c, d = DAIS_290
    fl = up == FLOOR

    def inside(q):
        return (gx > a + q) & (gx < c - q) & (gy > b + q) & (gy < d - q)
    f = np.minimum(1, np.maximum.reduce([gx - c, gy - d - 3, 0 * gx]) / 5)
    low = (gx > a + 4) & (gy > b + 4) & (gx < c + 8) & (gy < d + 8)
    o[fl & low & ~inside(0)] *= (.55 + .45 * f)[fl & low & ~inside(0), None]
    grain = (.9 + .2 * vnoise(xx * 3 + int(x0) * Q, yy + int(y0) * Q, 20, 84))
    rise = (gx > a) & (gx < c + 2.2) & (gy > b) & (gy < d + 3) & \
        (gx - c < (gy - b) * 1.) & (gy - d < (gx - a) * 1.4) & ~inside(0)
    o[fl & rise] = (grain[..., None] * np.array([74, 45, 25.]))[fl & rise]
    o[fl & rise & ((abs(gy - d - 2.8) < .25) | (abs(gx - c - 2) < .25))] = \
        (30, 18, 10)
    o[fl & inside(0)] *= 1.08
    rim = inside(0) & ~inside(2.6)
    o[fl & rim] = (grain[..., None] * np.array([150, 98, 52.]))[fl & rim]
    for q, e, z in ((0, .3, .4), (.3, .8, 1.25), (2.2, 2.6, .5)):
        m = fl & inside(q) & ~inside(e)
        o[m] *= z
    m = fl & inside(2.6) & ~inside(4.4)
    o[m] *= .86


def shield(o, x, y, kind):
    """a gilt shield on the wall"""
    h, w = o.shape[:2]
    yy, xx = np.mgrid[0:h, 0:w]
    gx, gy = (xx + .5) / Q - x, (yy + .5) / Q - y
    gx = gx - gy * .5
    d = np.sqrt((gx / 4.2) ** 2 + (gy / 3.1) ** 2)
    s = np.clip(1.05 - .28 * (gx / 4 + gy / 3), .6, 1.5)
    for r_, c in ((1.1, (26, 16, 8)), (1, (176, 126, 38)), (.8, (232, 186, 82)),
                  (.72, (46, 74, 112)), (.34, (120, 84, 26)),
                  (.28, (240, 200, 100))):
        m = d < r_
        o[m] = np.minimum(255, s[m, None] * np.array(c))
    star = (d < .7) & (d > .3) & (np.cos(6 * np.arctan2(gy / 3.1, gx / 4.2)) >
                                  .8)
    o[star] = (206, 214, 222)


def sword(o, x, y, kind):
    """a blade hung slantwise"""
    h, w = o.shape[:2]
    yy, xx = np.mgrid[0:h, 0:w]
    gx, gy = (xx + .5) / Q - x, (yy + .5) / Q - y
    ux, uy = ((.86, .51) if kind == 'H' else (.42, .91))
    a, b = gx * ux + gy * uy, gy * ux - gx * uy
    t = 6.6 if kind == 'H' else 6.2

    def draw(m, c):
        o[m] = c
    for e, on in ((.35, 0), (0, 1)):
        ink = (22, 18, 18)
        blade = (a > -t + 3.2) & (a < t + e) & \
            (abs(b) < np.minimum(.62, (t - a) * .5) + e)
        draw(blade, (196, 204, 214) if on else ink)
        if on:
            draw(blade & (b > .1), (132, 142, 156))
        draw((abs(a + t - 2.9) < .42 + e) & (abs(b) < 1.9 + e),
             (214, 164, 60) if on else ink)
        draw((a > -t + .8) & (a < -t + 2.6) & (abs(b) < .42 + e),
             (92, 50, 28) if on else ink)
        draw((a + t - .4) ** 2 + b ** 2 < (.75 + e) ** 2,
             (226, 180, 76) if on else ink)


def box(a, r):
    p = np.pad(a.astype(int), r, mode='edge')
    n = 2 * r + 1
    return sum(p[y:y + a.shape[0], x:x + a.shape[1]]
               for y in range(n) for x in range(n))


def bricks(k, x0, y0):
    """a number of its own for every brick"""
    y, x = np.mgrid[0:k.shape[0], 0:k.shape[1]]
    y, x = y + y0 + T, x + x0 + T
    lab = np.where(k == BRICK, y * 16384 + x + BRICK, 0)
    while True:
        p = np.pad(lab, 1)
        m = np.maximum.reduce([p[1:-1, 1:-1], p[:-2, 1:-1], p[2:, 1:-1],
                               p[1:-1, :-2], p[1:-1, 2:]])
        m = np.where(lab > 0, m, 0)
        if (m == lab).all():
            break
        lab = m
    # the long course at the foot: stones of a dozen pixels
    _, back, n = np.unique(lab, return_inverse=True, return_counts=True)
    big = (lab > 0) & (n[back.reshape(lab.shape)] > 40)
    long_ = (box(big, 3) > 12)
    lab = np.where(big & long_, 10 ** 9 + (x // 11) * 1000 + y // 11, lab)
    return np.where(lab > 0, lab, k)


def edge(lab, dy, dx):
    """where the neighbour that way is another thing"""
    p = np.roll(lab, (-dy, -dx), (0, 1))
    return p != lab


def by(d, a):
    """a moved by d = (y, x), nothing coming in"""
    o = np.zeros_like(a)
    y, x = d
    h, w = a.shape[:2]
    o[max(y, 0):h + min(y, 0), max(x, 0):w + min(x, 0)] = \
        a[max(-y, 0):h + min(-y, 0), max(-x, 0):w + min(-x, 0)]
    return o


def walls(k, v, x0, y0, along):
    """k, v in game pixels from (x0, y0) on the map; colours at Q times"""
    lab = bricks(k, x0, y0)
    up = scale2x(scale2x(scale2x(lab)))
    h, w = up.shape
    hy, hx = np.mgrid[0:h, 0:w]
    hy, hx = hy + y0 * Q, hx + x0 * Q
    fine = hf(hx >> 1, hy >> 1, 62)
    grain = .93 + .09 * vnoise(hx, hy, 15, 61) + .06 * fine
    out = np.zeros((h, w, 3))
    # the top: dressed stone, lit from the original's own light, with joints
    cap = up == CAP
    c = k == CAP
    s = smooth_up(v, c) / 220.
    level = box2(c, 0, 6) >= box2(c, 6, 0)
    level = level.repeat(Q, 0).repeat(Q, 1)
    q = np.where(level, hx, hy) + np.where(level, 0, 40)
    n, f = q // 104, q % 104
    s = (s * .74 + .15) * grain * (.90 + .16 * hf(n, level * 1, 63))
    s = np.where(f < 4, s * .66, np.where(f < 8, s * 1.06, s))
    out[cap] = s[cap, None] * np.array([214, 210, 201.])
    # plaster
    m = up == PLASTER
    s = .90 + .16 * vnoise(hx, hy, 70, 64) + .06 * fine
    out[m] = s[m, None] * np.array([148, 141, 130.])
    for d, z in (((8, 0), .72), ((5, 0), .72), ((0, 6), .8)):  # under a beam
        t = m & by(d, (up == BEAM) | (up == LINE))
        out[t] *= z ** .5
    # beams
    m = up == BEAM
    s = smooth_up(v, k == BEAM) / 152.
    s = (.42 + .58 * s) * (.88 + .16 * vnoise(hx * 3, hy, 20, 66) + .07 * fine)
    out[m] = s[m, None] * np.array([142, 88, 44.])
    out[up == LINE] = (26, 15, 9)
    m = up == RAIL
    out[m] = ((.82 + .3 * smooth_up(v, k == RAIL) / 180.) *
              (.9 + .16 * vnoise(hx, hy, 11, 74)))[m, None] * \
        np.array([168, 116, 56.])
    # stairs: each step as light as the original's
    m = up == TREAD
    if m.any():
        z = np.where(k == TREAD, v, 0)
        s = scale2x(scale2x(scale2x(z))) / 220.
        e_ = edge(s, 0, 2) | edge(s, 2, 0) | edge(s, 0, 1) | edge(s, 1, 0)
        s = (.10 + .80 * s) * grain * (.88 + .22 * vnoise(hx, hy, 30, 75))
        s = np.where(e_, s * .55, s)
        out[m] = s[m, None] * np.array([206, 200, 190.])
    # windows: leaded glass in the gap of the wall
    m = up == GLASS
    if m.any():
        g = .86 + .3 * vnoise(hx + hy, hy, 40, 72)
        out[m] = g[m, None] * np.array([96, 128, 138.])
        lead = ((hx + hy) % 20 < 3) | ((hx - hy) % 20 < 3)
        out[m & lead] = (44, 48, 50)
        out[m & near(~m, 3)] = (58, 36, 20)
    # worn doorsteps
    m = up == STEP
    if m.any():
        s = smooth_up(box(np.where(k == STEP, v, 0), 1) /
                      np.maximum(box(k == STEP, 1), 1), k == STEP) / 100.
        s = (.50 + .45 * s) * grain * (.9 + .2 * vnoise(hx, hy, 40, 73))
        out[m] = s[m, None] * np.array([150, 146, 140.])
    # bricks
    m = up == MORTAR
    out[m] = (grain * .9)[m, None] * np.array([50, 48, 47.])
    m = up >= BRICK
    tone = .82 + .32 * hf(up, up * 0 + 5, 68)
    warm = hf(up, up * 0 + 9, 69)[..., None]
    s = smooth_up(v, k == BRICK)
    s = (.58 + .42 * np.minimum(s, 190) / 136.) * tone * \
        (.92 + .10 * vnoise(hx, hy, 9, 70) + .08 * fine)
    lit = edge(up, -1, 0) | edge(up, 0, -1) | edge(up, -2, 0) | edge(up, 0, -2)
    low = edge(up, 1, 0) | edge(up, 0, 1) | edge(up, 2, 0) | edge(up, 0, 2)
    s = np.where(lit, s * 1.13, np.where(low, s * .74, s))
    rgb = np.array([126, 123, 118.]) * (1 - warm * .35) + \
        np.array([140, 119, 99.]) * warm * .35
    out[m] = (s[..., None] * rgb)[m]
    # the floor, in the shade of the walls to its south and east
    m = up == FLOOR
    if m.any():
        ay, ax = hy >> 1, hx >> 1
        a = along.repeat(Q, 0).repeat(Q, 1)
        s = np.where(a, plank(ay, ax)[0], plank(ax, ay)[0]) * WOOD
        dark = np.ones(s.shape)
        body = (up == CAP) | (up == GLASS) | (up == MORTAR) | (up >= BRICK)
        foot = (up == BEAM) | (up == LINE)
        for d in range(2, 6 * Q, 2):
            z = 1 - .5 * (1 - d / (6. * Q)) ** 1.2
            r = by((-d, 0), body) | by((0, -d), body)
            dark = np.where(r, np.minimum(dark, z), dark)
            if d < 3 * Q:
                z = 1 - .45 * (1 - d / (3. * Q))
                r = by((d, 0), foot) | by((0, d), foot)
                dark = np.where(r, np.minimum(dark, z), dark)
        out[m] = (np.minimum(1.25, s) * dark)[m, None] * np.array(PLANK_RGB)
    if ((up >= ROOF_N) & (up <= BOARD)).any():
        m = (up >= ROOF_N) & (up <= BOARD)
        out[m] = shingles(hx, hy, up)[m]
    return out, up


def lamp(o, hole, x, y):
    """a brass oil lamp; the flame is left open for the game's own flicker"""
    h, w = hole.shape
    yy, xx = np.mgrid[0:h, 0:w]
    gx, gy = (xx + .5) / Q - x, (yy + .5) / Q - y
    g = np.exp(-(gx ** 2 + (gy + 1) ** 2) / 26.)[..., None]
    o[:] = np.minimum(255, o * (1 + .9 * g * np.array([1, .86, .5])) +
                      g * np.array([46, 32, 8]))
    ink = (30, 20, 12)

    def oval(cx, cy, rx, ry):
        return ((gx - cx) / rx) ** 2 + ((gy - cy) / ry) ** 2
    o[(abs(gx - .3) < .55) & (gy > 2) & (gy < 5.2)] = ink
    o[(abs(gx - .3) < .28) & (gy > 2) & (gy < 5)] = (150, 104, 36)
    o[oval(.2, 2.6, 2.5, 1.5) < 1] = ink
    o[oval(.2, 2.5, 2.1, 1.15) < 1] = (190, 134, 44)
    o[oval(-.5, 2.1, .9, .4) < 1] = (244, 206, 112)
    glass = oval(0, -.7, 1.75, 2.5)
    o[glass < 1] = ink
    o[glass < .72] = (255, 226, 150)
    o[oval(0, -.4, .95, 1.75) < 1] = (255, 244, 200)
    hole |= abs(gx) < .5 * np.clip((gy + 2) / 1.3, 0, 1) * \
        np.clip((.55 - gy) / .5, 0, 1)


def picture(o, x, y, kind, seed):
    """a landscape in a gilt frame, leaning as the wall does"""
    h, w = o.shape[:2]
    yy, xx = np.mgrid[0:h, 0:w]
    gx, gy = (xx + .5) / Q - x, (yy + .5) / Q - y
    if kind == 'H':
        a, b, p, q = gx - gy * .95, gy, 5.2, 2.6
    else:
        a, b, p, q = gy - gx * .95, gx, 5.0, 2.4

    def inside(d):
        return (abs(a) < p - d) & (abs(b) < q - d)
    for d, c in ((-.35, (30, 20, 10)), (0, (196, 146, 46)),
                 (.35, (232, 190, 84)), (.6, (52, 34, 16))):
        o[inside(d)] = c
    t, i = b / q, inside(.75)
    hill = t - .15 * np.sin(a * 1.3 + seed) - .08 * np.sin(a * 2.9 + 1)
    sky = np.stack([120 + 30 * (t + 1), 164 + 20 * (t + 1), 206 + 0 * t], -1)
    o[i] = sky[i]
    o[i & (hill > .05)] = (92, 138, 70)
    o[i & (hill > .4)] = (62, 104, 46)
    o[i & (abs(a + 1.4) < .55) & (abs(hill - .1) < .32)] = (44, 78, 38)


def sign(o, x, y):
    """the board by the door of a shop or an inn"""
    h, w = o.shape[:2]
    yy, xx = np.mgrid[0:h, 0:w]
    gy = (yy + .5) / Q - y
    gx = (xx + .5) / Q - x - gy * .72

    def inside(d, wide=14.2):
        return (gx > d) & (gx < wide - d) & (gy > d) & (gy < 6.2 - d)
    for d, c in ((-.35, (24, 12, 8)), (0, (150, 26, 22)), (.35, (186, 42, 32)),
                 (.9, (92, 14, 12)), (1.15, (214, 204, 176))):
        o[inside(d)] = c
    u = (gx - 2) / 1.45             # letters nobody can read from up here
    n = np.floor(u).astype(int)
    f = u - n
    ink = (abs(gy - 3.1) < .85) & (n >= 0) & (n < 7) & (n != 3)
    k = hf(n, n * 0 + int(x) + 3, 77)
    bar = (f > .12) & (f < .34) | (abs(gy - 2.4 - 1.4 * k) < .22) & (f < .8) & \
        (f > .1) | (k > .5) & (f > .58) & (f < .8)
    o[ink & bar] = (64, 34, 24)


def heal(a, up, home):
    """the ground next to a wall still has the original's dark specks: it is
    taken from a little further out, then shaded by the wall. a: cell px"""
    wall = (up > 0) & (up != FLOOR)
    out_ = ~wall & ~home
    rim = out_ & near(wall, 3 * F)
    todo = rim.copy()
    b = a.copy()
    far = out_ & ~near(wall, 3 * F)
    s = 5 * F
    for r in (s, s + 2 * F, s + 5 * F):
        for d in ((r, 0), (0, r), (-r, 0), (0, -r), (r, r), (-r, -r), (r, -r),
                  (-r, r)):
            ok = todo & by(d, far)
            b[ok] = by(d, a)[ok]
            todo &= ~ok
    shade = np.ones(wall.shape)
    for d in range(1, 5 * F):
        z = 1 - .42 * (1 - d / (5. * F)) ** 1.3
        r = by((d, 0), wall) | by((0, d), wall)
        shade = np.where(r, np.minimum(shade, z), shade)
        if d < 2 * F:
            z = 1 - .4 * (1 - d / (2. * F))
            r = by((-d, 0), wall) | by((0, -d), wall)
            shade = np.where(r, np.minimum(shade, z), shade)
    return b, np.where(out_, shade, 1), rim


def soft(a):
    """blurred, a few cell pixels"""
    for ax in (0, 1):
        c = np.cumsum(np.pad(a, [(9, 8) if i == ax else (0, 0)
                                 for i in (0, 1)], mode='edge'), ax)
        i = np.arange(a.shape[ax])
        a = (np.take(c, i + 16, ax) - np.take(c, i, ax)) / 16
    return a


def soft3(m):
    return box(m, 1) / 9.


def fresh(a, house, ids):
    """ground that is still the original's pixels, from a tile beside it"""
    n = T * F
    src = np.zeros(house.shape + (3,), int)
    for j in range(6):
        for i in range(6):
            if ids[j, i] >= 0:
                src[j * T:j * T + T, i * T:i * T + T] = art(int(ids[j, i]))
    big = np.array(LUT)[src].repeat(F, 0).repeat(F, 1)
    old = (abs(a[..., :3].astype(int) - big).max(2) <= 2)
    old = old.reshape(6 * T, F, 6 * T, F).all((1, 3)) & ~house & \
        (src.sum(2) > 0)
    # only beside the walls: elsewhere what was kept was kept on purpose
    for j in range(6):
        for i in range(6):
            if ids[j, i] not in OUTER | GARDEN | RACE | STEPS | SHADY | {136}:
                old[j * T:j * T + T, i * T:i * T + T] = False
    old = near(old, 1) & ~house
    if not old.any():
        return a
    b = a.copy()
    old = old.repeat(F, 0).repeat(F, 1)
    good = ~old & ~house.repeat(F, 0).repeat(F, 1) & (a[..., 3] > 0)
    for j in range(6):
        for i in range(6):
            t = np.s_[j * n:j * n + n, i * n:i * n + n]
            for d in ((0, -n), (0, n), (0, 2 * n), (0, -2 * n), (n, 0),
                      (-n, 0), (0, n // 2), (0, -n // 2), (n // 2, 0),
                      (-n // 2, 0)):
                if not old[t].any():
                    break
                y, x = j * n + d[0], i * n + d[1]
                if min(y, x) < 0 or max(y, x) + n > 6 * n:
                    continue
                s = np.s_[y:y + n, x:x + n]
                m = old[t] & good[s]
                b[t][m] = a[s][m]
                old[t][m] = False
    return b


def box2(a, ry, rx):
    p = np.pad(a.astype(int), ((ry, ry), (rx, rx)))
    return sum(p[y:y + a.shape[0], x:x + a.shape[1]]
               for y in range(2 * ry + 1) for x in range(2 * rx + 1))


def read(cx, cy, clean):
    """a cell of the pack as it is, clear if there is none"""
    if not (0 <= cx < 64 and 0 <= cy < 64):
        return None
    n = os.path.join(G['hd'], 'maps', G['map'], '%d_%d_%d' %
                     (cx, cy, G['large'][cy][cx]))
    for e in ('_clean.png', '.png') if clean else ('.png',):
        if os.path.exists(n + e):
            return rgba(n + e)
    return None


def around(cx, cy, clean):
    """the cell with a tile's width of its neighbours"""
    n, m = 128 * F, T * F
    o = np.zeros((n + 2 * m, n + 2 * m, 4), np.uint8)
    for j in (-1, 0, 1):
        for i in (-1, 0, 1):
            a = read(cx + i, cy + j, clean)
            if a is None:
                continue
            y, x = m + j * n, m + i * n
            y0, x0 = max(y, 0), max(x, 0)
            y1, x1 = min(y + n, n + 2 * m), min(x + n, n + 2 * m)
            o[y0:y1, x0:x1] = a[y0 - y:y1 - y, x0 - x:x1 - x]
    return o


def paint(job):
    cx, cy = job
    g = G['grid']
    ids = np.full((6, 6), -1)
    for j in range(6):
        for i in range(6):
            y, x = cy * 4 + j - 1, cx * 4 + i - 1
            if 0 <= y < g.shape[0] and 0 <= x < g.shape[1]:
                ids[j, i] = g[y, x]
    size = 6 * T
    k = np.zeros((size, size), int)
    v = np.zeros((size, size))
    along = np.zeros((size, size), bool)
    home = np.zeros((size, size), bool)
    for j in range(6):
        for i in range(6):
            t = int(ids[j, i])
            if t >= 0:
                b = np.s_[j * T:j * T + T, i * T:i * T + T]
                k[b], v[b] = kinds(t)
                along[b] = BARE.get(t, t) in ALONG
                home[b] = (k[b] == FLOOR) | (t in STRAW)
    if not k[T - 6:6 - T, T - 6:6 - T].any():
        return []
    if G['set'] == '290':
        yy, xx = np.mgrid[0:size, 0:size] + .5
        for j in range(6):              # the ridges, a board on each
            for i in range(6):
                if int(ids[j, i]) in RIDGE:
                    x, y = xx - i * T, yy - j * T
                    if RIDGE[int(ids[j, i])][0] == '/':
                        x = T - x
                    m = (abs(x - y) < 3.2) & (x + y > -4) & (x + y < 2 * T + 4)
                    k[m & (k >= ROOF_N) & (k <= ROOF_W)] = BOARD
        gx, gy = xx + cx * 128 - T, yy + cy * 128 - T
        a, b, c, d = DAIS_290
        along |= (gx > a) & (gx < c) & (gy > b) & (gy < d)
    e = MARGIN
    kf = k
    k, v, along, home = (z[T - e:e - T, T - e:e - T]
                         for z in (k, v, along, home))
    rgb, up = walls(k, v, cx * 128 - e, cy * 128 - e, along)
    hole = np.zeros(up.shape, bool)
    if G['set'] == '290':
        x, y = cx * 128 - e, cy * 128 - e
        dais(rgb, up, x, y)
        for f, l in ((shield, SHIELDS_290), (sword, SWORDS_290)):
            for q in l:
                if x < q[0] < x + 128 + 2 * e and y < q[1] < y + 128 + 2 * e:
                    f(rgb, q[0] - x, q[1] - y, q[2])
    for j in range(6):
        for i in range(6):
            t, x, y = int(ids[j, i]), i * T - T + e, j * T - T + e
            if t in SIGN:
                sign(rgb, x + SIGN[t], y + 6)
            if t in PICTURE:
                p = PICTURE[t]
                picture(rgb, x + p[0], y + p[1], p[2], cx * 7 + i + cy + j)
            if t in LAMP:
                lamp(rgb, hole, x + LAMP[t][0], y + LAMP[t][1])
    n = 128 * F
    half = up[::2, ::2]
    part = (up > 0).astype(float)

    def down(a):
        s = a.shape
        return a.reshape(s[0] // 2, 2, s[1] // 2, 2, -1).mean((1, 3))
    m = down(part)
    rgb = down(rgb * part[..., None])
    hole = down(hole.astype(float))[..., 0] >= .5
    cut = np.s_[e * F:-e * F, e * F:-e * F]
    done = []
    house = (k == FLOOR).any() or (k == PLASTER).any()
    name = '%d_%d_%d' % (cx, cy, G['large'][cy][cx])
    plain = around(cx, cy, False)
    for clean in (False, True):
        a = around(cx, cy, clean)
        if clean and np.array_equal(a, plain) and not house:
            continue
        a = fresh(a, kf > 0, ids)[(T - e) * F:(e - T) * F,
                                  (T - e) * F:(e - T) * F]
        light = np.ones(a.shape[:2])
        if clean:                       # the shade of trees over the house
            z = plain[(T - e) * F:(e - T) * F, (T - e) * F:(e - T) * F]
            p, q = (soft(u[..., :3].astype(float).sum(2) + 1) for u in (a, z))
            light = np.where(p / q < .93, np.clip(p / q, .5, 1), 1)
        b, shade, rim = heal(a, half, (home.repeat(F, 0).repeat(F, 1)))
        cover = m
        if G['set'] == '290' and (ids == 136).any():    # a bush by the wall
            bush = np.zeros(m.shape[:2], bool)
            for j, i in np.argwhere(ids == 136):
                y, x = (j * T - T + e) * F, (i * T - T + e) * F
                bush[max(y, 0):max(y + T * F, 0),
                     max(x, 0):max(x + T * F, 0)] = True
            bush &= near(a[..., 1] > a[..., 0] + 10., 1) & (m[..., 0] > 0)
            bush = soft3(bush)[..., None]
            cover = m * (1 - bush)
            b[..., :3] = np.where(bush > 0, a[..., :3], b[..., :3])
        else:
            bush = 0
        c = b[..., :3] * shade[..., None] * (1 - cover) + \
            rgb * light[..., None] * (1 - bush)
        al = np.where(m[..., 0] > .5, 255, b[..., 3])
        al = np.where(hole, 0, al)
        o = np.dstack([np.clip(c + .5, 0, 255), al]).astype(np.uint8)[cut]
        if np.array_equal(o, a[cut]):
            continue
        f = name + ('_clean.png' if clean else '.png')
        write_png(os.path.join(G['out'], f), n, n,
                  [bytearray(r.tobytes()) for r in o])
        done.append(f)
    return done


def init(cfg):
    G.update(cfg, kinds={}, art={})
    if G['set'] == '290':
        rivendell()


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    for n in ('dump', 'hd', 'map', 'out'):
        ap.add_argument('--' + n, required=True)
    ap.add_argument('--cells')
    ap.add_argument('--jobs', type=int, default=8)
    a = ap.parse_args()
    head, grid = read_layout(os.path.join(a.dump, 'maps', a.map + '.txt'))
    if head[1] not in ('2', '290'):
        ap.error('map %s has tile set %s; the houses are of sets 2 and 290'
                 % (a.map, head[1]))
    large = read_layout(os.path.join(a.dump, 'maps',
                                     a.map + '_cells.txt'))[1]
    out = os.path.join(a.out, 'maps', a.map)
    os.makedirs(out, exist_ok=True)
    cfg = {'dump': a.dump, 'set': head[1], 'grid': np.array(grid),
           'large': large, 'hd': a.hd, 'map': a.map, 'out': out}
    box_ = [int(q) for q in a.cells.split(',')] if a.cells else [0, 0, 64, 64]
    jobs = set()
    for f in os.listdir(os.path.join(a.hd, 'maps', a.map)):
        n = f[:-4].split('_')
        if len(n) >= 3 and n[0].isdigit():
            x, y = int(n[0]), int(n[1])
            if head[1] == '290' and not any(
                    p <= x < r and q <= y < s for p, q, r, s in AREAS_290):
                continue
            if box_[0] <= x < box_[2] and box_[1] <= y < box_[3]:
                jobs.add((x, y))
    init(cfg)
    total = 0
    with Pool(a.jobs, init, (cfg,)) as pool:
        for d in pool.imap_unordered(paint, sorted(jobs), 4):
            total += len(d)
    print('map %s: %d files' % (a.map, total))


if __name__ == '__main__':
    main()
