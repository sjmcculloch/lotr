#!/usr/bin/env python3
"""Draw the floors in the trees of Lothlorien (map 10, tile set 322) anew.

    paint_talans.py --dump <artdump> --hd <hd> --out <hd2> [--jobs 4]

The houses there are wooden floors with leaves for walls. paint_lands.py left
specks of the original on the boards and drew the leaves like cobbles. Here
the boards are laid again, and the leaves are the crowns of the trees that
stand on this map (<hd>/props/10, tree_* and bush_*), put together so that
they cover what the original's leaves cover and little more: what one can
walk on stays as it looks.

Furniture is taken out (BARE); it is put back afterwards as props or into the
cells (outside the repo, see docs/HANDOVER.md). Run it over paint_lands.py's
cells. Writes the cells that change to <hd2>/maps/10/. Every random choice
comes from the place on the map. Needs numpy.
"""
import argparse
import os
import sys
from multiprocessing import Pool

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pngio import write_png  # noqa: E402
from paint_map import read_layout  # noqa: E402
from paint_rooms import rgba  # noqa: E402
from paint_indoor import plank, PLANK_RGB  # noqa: E402

F, T, C = 4, 32, 512
WOOD = .84
ROOMS = set(range(96, 111)) | set(range(112, 120)) | set(range(128, 136)) | \
    {157, 158, 159, 169, 197, 198, 199, 200, 368, 369, 372, 374, 375, 376,
     699, 700, 701, 761}
# what is under a tile with furniture
BARE = {t: 98 for t in (100, 101, 106, 107, 117, 119, 129, 131, 132, 157, 158,
                        159, 197, 198, 199, 200, 368, 369, 372, 374, 375)}
BARE.update({110: 99, 116: 99, 118: 108, 130: 113, 169: 113, 701: 113,
             133: 97, 134: 97, 699: 97, 376: 97, 761: 97, 135: 112, 700: 112})
LEAF = {(88, 108, 0), (88, 88, 0), (72, 64, 0), (56, 40, 0), (40, 24, 0)}
OVER = 3                        # game px the crowns may reach over the edge
G = {}


def box(a, r):
    """sum over a square of side 2r + 1"""
    p = np.pad(a.astype(np.int64), ((r + 1, r), (r + 1, r))).cumsum(0) \
        .cumsum(1)
    n = 2 * r + 1
    return p[n:, n:] - p[:-n, n:] - p[n:, :-n] + p[:-n, :-n]


def grow(m, r):
    return box(m, r) > 0


def disc(m, r):
    o = m.copy()
    for d in range(-r, r + 1):
        w = int((r * r - d * d) ** .5)
        p = by(m, d, 0)
        c = np.pad(p.astype(int), ((0, 0), (w + 1, w))).cumsum(1)
        o |= (c[:, 2 * w + 1:] - c[:, :-2 * w - 1]) > 0
    return o


def by(a, y, x):
    """a moved, nothing coming in"""
    o = np.zeros_like(a)
    h, w = a.shape[:2]
    o[max(y, 0):h + min(y, 0), max(x, 0):w + min(x, 0)] = \
        a[max(-y, 0):h + min(-y, 0), max(-x, 0):w + min(-x, 0)]
    return o


def soft(a, r):
    n = (2 * r + 1) ** 2
    p = np.pad(a.astype(float), r, mode='edge')
    q = np.pad(p, ((1, 0), (1, 0))).cumsum(0).cumsum(1)
    k = 2 * r + 1
    return (q[k:, k:] - q[:-k, k:] - q[k:, :-k] + q[:-k, :-k]) / n


def leaves(t):
    """where a tile has leaves"""
    if t not in G['leaf']:
        a = rgba(os.path.join(G['dump'], 'tiles', '322', '%d.png' %
                              BARE.get(t, t)))[:, :, :3]
        G['leaf'][t] = np.array([[tuple(int(v) for v in c) in LEAF
                                  for c in row] for row in a])
    return G['leaf'][t]


def crown(path):
    """a tree's picture without its trunk"""
    a = rgba(path).astype(float)
    r, g, b, al = (a[..., i] for i in range(4))
    trunk = (al > 200) & (r > 60) & (b > r * .27) & (g < r * .66)
    trunk &= box(trunk, 2) > 18
    h = a.shape[0]
    first = np.where(trunk.any(0), trunk.argmax(0), h)
    p = np.pad(first, 9, constant_values=h)
    cut = np.min([p[i:i + len(first)] for i in range(19)], 0)
    a[np.arange(h)[:, None] >= cut[None]] = 0
    solid = a[..., 3] > 100
    r = max(3, h // 40)                     # threads of the roots' outline
    a[~grow(~grow(~solid, r), r + 2)] = 0
    y, x = np.nonzero(a[..., 3] > 100)
    return a[y.min():y.max() + 1, x.min():x.max() + 1]


def sized(a, s):
    """a picture at s times the size (s <= 1), its colours by their alpha"""
    n = 4
    h, w = max(3, int(a.shape[0] * s)), max(3, int(a.shape[1] * s))
    y = np.minimum(((np.arange(h * n) + .5) / n / s).astype(int),
                   a.shape[0] - 1)
    x = np.minimum(((np.arange(w * n) + .5) / n / s).astype(int),
                   a.shape[1] - 1)
    b = a[y][:, x]
    al = b[..., 3:] / 255.
    c = (b[..., :3] * al).reshape(h, n, w, n, 3).mean((1, 3))
    al = al.reshape(h, n, w, n, 1).mean((1, 3))
    return np.dstack([np.divide(c, al, out=np.zeros_like(c), where=al > 0),
                      al])


def cover(leaf, seed):
    """[(foot y, y, x, picture, tone)]: crowns over the leaves (game px)"""
    r = np.random.RandomState(seed)
    room = disc(leaf, OVER)
    h, w = leaf.shape
    done = np.zeros(leaf.shape, bool)
    where = np.argwhere(leaf)
    out = []

    def put(i, s, y, x, least, wide):
        pic, foot = G['crowns'][i][s]
        fh, fw = foot.shape
        y, x = int(y - fh / 2), int(x - fw / 2)
        if y < 0 or x < 0 or y + fh > h or x + fw > w:
            return False
        b = np.s_[y:y + fh, x:x + fw]
        n = foot.sum()
        if (foot & ~room[b]).sum() > wide * n or \
                (foot & leaf[b] & ~done[b]).sum() < least * n:
            return False
        done[b] |= foot
        out.append((y + fh, y, x, pic, r.randint(0, 5), r.uniform(.86, 1.06)))
        return True
    big, small = G['big'], G['small']
    for group, step, tries, least in (
            (big, 0, 260, .62), (big, 1, 500, .50), (big, 2, 900, .42),
            (small, 0, 1500, .38), (small, 1, 2500, .34)):
        for y, x in where[r.randint(0, len(where), int(
                tries * len(where) / 30000.))]:
            put(group[r.randint(len(group))], step, y, x, least, 0)
    for step, wide in ((1, .02), (2, .04), (2, .12), (3, .2), (3, .45)):
        for y, x in r.permutation(np.argwhere(leaf & ~done)):
            if not done[y, x]:
                put(small[r.randint(len(small))], step, y, x, .1, wide)
    G['left'] = int((leaf & ~done).sum())
    return sorted(out, key=lambda q: q[0])


TONES = np.array([(1, 1, 1), (.86, .90, .95), (.94, .84, .86), (1.04, 1.02, 1),
                  (.78, .86, .9)])


def paint(job):
    """one house: its cells, all at once"""
    cx0, cy0, cx1, cy1 = job
    g, big = G['grid'], G['large']
    H, W = (cy1 - cy0) * 128, (cx1 - cx0) * 128
    a = np.zeros((H * F, W * F, 4), np.uint8)
    for cy in range(cy0, cy1):
        for cx in range(cx0, cx1):
            a[(cy - cy0) * C:(cy - cy0) * C + C,
              (cx - cx0) * C:(cx - cx0) * C + C] = rgba(os.path.join(
                  G['hd'], 'maps', '10', '%d_%d_%d.png' %
                  (cx, cy, big[cy][cx])))
    was = a.copy()
    ids = g[cy0 * 4:cy1 * 4, cx0 * 4:cx1 * 4]
    leaf, room = np.zeros((H, W), bool), np.zeros((H, W), bool)
    for j, i in np.ndindex(*ids.shape):
        b = np.s_[j * T:j * T + T, i * T:i * T + T]
        leaf[b] = leaves(int(ids[j, i]))
        room[b] = int(ids[j, i]) in ROOMS
    leaf = box(leaf, 2) >= 10               # the gaps between its colours
    leaf = box(leaf, 1) >= 5
    floor = room & ~leaf
    rgb = a[..., :3].astype(float)
    # the ground beside it has the old leaves' shade and edge: from further
    full = (leaf | floor).repeat(F, 0).repeat(F, 1)
    rim = grow(leaf | floor, 9).repeat(F, 0).repeat(F, 1) & ~full
    good = ~(full | rim)
    todo = rim.copy()
    for d in (60, 90, 130, 180):
        for y, x in ((d, 0), (-d, 0), (0, d), (0, -d), (d, d), (-d, -d),
                     (d, -d), (-d, d)):
            ok = todo & by(good, y, x)
            rgb[ok] = by(rgb, y, x)[ok]
            todo &= ~ok
    w = soft(full | rim, 6)[..., None]
    w = np.where(full[..., None], 1, np.clip(w * 2 - 1, 0, 1))
    rgb = was[..., :3] * (1 - w) + rgb * w
    # boards
    hy, hx = np.mgrid[0:H * F, 0:W * F]
    hy, hx = hy + cy0 * C, hx + cx0 * C
    fl = grow(floor, 4) & (floor | leaf)    # under the leaves' edge too
    fl = fl.repeat(F, 0).repeat(F, 1)
    s = plank(hy, hx)[0] * WOOD
    rgb[fl] = (s[..., None] * np.array(PLANK_RGB))[fl]
    a[fl, 3] = 255                          # (open where a fire flickered)
    lf = leaf.repeat(F, 0).repeat(F, 1)
    # the light comes from the lower right: shade on what lies up and left,
    # and a little all round
    sh = np.zeros(lf.shape)
    for d, k in ((4, .5), (12, .5), (20, .45), (28, .4), (34, .32)):
        sh = np.maximum(sh, by(lf, -d, -d // 2) * k)
    sh = np.maximum(sh, grow(lf, 5) * .34)
    sh = soft(sh, 4)
    rgb *= (1 - sh)[..., None]
    rgb[lf] = (58, 42, 14)
    for foot, y, x, pic, tone, light in cover(leaf, cx0 * 97 + cy0):
        h, w = pic.shape[:2]
        # its shade on the one behind it
        for k, dy, dx in ((.30, -7, -3), (.22, -3, -1)):
            b = np.s_[max(0, y * F + dy):y * F + dy + h,
                      max(0, x * F + dx):x * F + dx + w]
            q = pic[max(0, -(y * F + dy)):, max(0, -(x * F + dx)):, 3:]
            in_ = lf[b][..., None]
            rgb[b] *= 1 - k * q[:rgb[b].shape[0], :rgb[b].shape[1]] * in_
        b = np.s_[y * F:y * F + h, x * F:x * F + w]
        q = pic[:rgb[b].shape[0], :rgb[b].shape[1]]
        rgb[b] = rgb[b] * (1 - q[..., 3:]) + \
            q[..., :3] * TONES[tone] * light * q[..., 3:]
    a[..., :3] = np.clip(rgb + .5, 0, 255).astype(np.uint8)
    n = 0
    for cy in range(cy0, cy1):
        for cx in range(cx0, cx1):
            b = np.s_[(cy - cy0) * C:(cy - cy0) * C + C,
                      (cx - cx0) * C:(cx - cx0) * C + C]
            if np.array_equal(a[b], was[b]):
                continue
            write_png(os.path.join(G['out'], '%d_%d_%d.png' %
                                   (cx, cy, big[cy][cx])), C, C,
                      [bytearray(q.tobytes()) for q in a[b]])
            n += 1
    return job, n, G['left']


def houses(grid):
    """cells (x0, y0, x1, y1) of each, with one round it"""
    m = np.isin(grid, list(ROOMS)) & \
        (np.arange(grid.shape[1])[None] > 200)      # elsewhere: boulders
    left, out = {tuple(p) for p in np.argwhere(m)}, []
    while left:
        st = [left.pop()]
        got = []
        while st:
            y, x = st.pop()
            got.append((y, x))
            for d in np.ndindex(7, 7):
                q = (y + d[0] - 3, x + d[1] - 3)
                if q in left:
                    left.remove(q)
                    st.append(q)
        y0, x0 = np.min(got, 0) - 1
        y1, x1 = np.max(got, 0) + 1
        out.append((int(x0) // 4, int(y0) // 4, int(x1) // 4 + 1,
                    int(y1) // 4 + 1))
    return sorted(out)


def init(cfg):
    G.update(cfg, leaf={}, crowns={})
    d = os.path.join(cfg['hd'], 'props', '10')
    G['big'], G['small'] = [], []
    for f in sorted(os.listdir(d)):
        kind = f.split('_')[0]
        if not f.endswith('.png') or kind not in ('tree', 'tree2', 'tree3',
                                                  'bush'):
            continue
        a = crown(os.path.join(d, f))
        if kind == 'bush':
            wide = (92, 72, 50, 34)     # cell px
            G['small'].append(f)
        else:
            wide = (190, 150, 118)
            G['big'].append(f)
        G['crowns'][f] = []
        for w in wide:
            p = sized(a, min(1, w / max(a.shape[:2])))
            h, w = (v // F + 1 for v in p.shape[:2])
            q = np.zeros((h * F, w * F))
            q[:p.shape[0], :p.shape[1]] = p[..., 3]
            G['crowns'][f].append(
                (p, q.reshape(h, F, w, F).mean((1, 3)) > .5))


def main():
    p = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    for n in ('dump', 'hd', 'out'):
        p.add_argument('--' + n, required=True)
    p.add_argument('--jobs', type=int, default=4)
    p.add_argument('--only', type=int, help='only that house')
    o = p.parse_args()
    m = os.path.join(o.dump, 'maps', '10')
    grid = np.array(read_layout(m + '.txt')[1])
    out = os.path.join(o.out, 'maps', '10')
    os.makedirs(out, exist_ok=True)
    cfg = {'dump': o.dump, 'hd': o.hd, 'out': out, 'grid': grid,
           'large': read_layout(m + '_cells.txt')[1]}
    todo = houses(grid)
    if o.only is not None:
        todo = todo[o.only:o.only + 1]
    with Pool(min(o.jobs, len(todo)), init, (cfg,)) as pool:
        for job, n, left in pool.imap(paint, todo):
            print('cells %s: %d pictures, %d px uncovered' % (job, n, left))


if __name__ == '__main__':
    main()
