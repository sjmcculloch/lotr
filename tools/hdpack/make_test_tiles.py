#!/usr/bin/env python3
"""Make labelled 4x test tiles for one tile set of an HD pack.

Each tile from dumpart's tiles/<set>/<id>.png is scaled 4x (nearest), given
a one-HD-pixel white line on its top and left edge and its id in yellow on
black, and written to <hd>/tiles/<set>/<id>.png. Loading that pack shows
where every tile is drawn and that the HD renderer lines them up. Tiles the
census marks as palette-cycling are left out (the engine animates those from
the original pixels unless <id>_<n>.png frames exist).

    make_test_tiles.py --dump <artdump dir> --hd <hd dir> --set 2

The output is generated from Interplay's art: keep it outside the repo.
"""
import argparse
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pngio import read_png, write_png  # noqa: E402

FONT = {  # 3x5 digits
    '0': "111101101101111", '1': "010110010010111", '2': "111001111100111",
    '3': "111001111001111", '4': "101101111001001", '5': "111100111001111",
    '6': "111100111101111", '7': "111001010010010", '8': "111101111101111",
    '9': "111101111001111",
}
K = 4   # HD pixels per game pixel


def cycling_tiles(dump, tset):
    cycling = set()
    with open(os.path.join(dump, 'census.csv')) as f:
        for line in f:
            p = line.strip().split(',')
            if (len(p) > 2 and p[0] == 'tile' and p[2] == 'cycle'
                    and p[1].startswith(tset + '/')):
                cycling.add(int(p[1].split('/')[1]))
    return cycling


def label_tile(rows, w, h, tid):
    W, H = w * K, h * K
    big = []
    for y in range(H):
        s = rows[y // K]
        line = bytearray(W * 4)
        for x in range(W):
            line[x * 4:x * 4 + 4] = s[(x // K) * 4:(x // K) * 4 + 4]
        big.append(line)

    def put(x, y, rgb):
        big[y][x * 4:x * 4 + 4] = bytes(rgb) + b'\xff'

    # thin border, one HD pixel wide (a quarter of a game pixel)
    for i in range(W):
        put(i, 0, (255, 255, 255))
        put(0, i, (255, 255, 255))
    # the tile id, 2 HD pixels per font dot, yellow on black
    text = str(tid)
    x0, y0, S = 4, 4, 2
    tw = len(text) * 4 * S + S
    for y in range(y0 - S, y0 + 6 * S):
        for x in range(x0 - S, x0 + tw - S):
            put(x, y, (0, 0, 0))
    for ci, ch in enumerate(text):
        g = FONT[ch]
        for gy in range(5):
            for gx in range(3):
                if g[gy * 3 + gx] == '1':
                    for dy in range(S):
                        for dx in range(S):
                            put(x0 + (ci * 4 + gx) * S + dx,
                                y0 + gy * S + dy, (255, 230, 0))
    return W, H, big


def main():
    ap = argparse.ArgumentParser(
        description='Write labelled 4x test tiles for one tile set into an '
                    'HD pack (hd/tiles/<set>/<id>.png).')
    ap.add_argument('--dump', required=True,
                    help='dumpart output folder (tiles/, census.csv)')
    ap.add_argument('--hd', required=True, help='HD pack folder to write to')
    ap.add_argument('--set', required=True,
                    help='tile set id (Vol. I: 2, 10, 290, 314, 322)')
    a = ap.parse_args()
    tset = str(int(a.set))
    cycling = cycling_tiles(a.dump, tset)
    src = os.path.join(a.dump, 'tiles', tset)
    dst = os.path.join(a.hd, 'tiles', tset)
    os.makedirs(dst, exist_ok=True)
    n = 0
    for name in sorted(os.listdir(src)):
        if not name.endswith('.png'):
            continue
        tid = int(name[:-4])
        if tid in cycling:
            continue
        w, h, rows = read_png(os.path.join(src, name))
        W, H, big = label_tile(rows, w, h, tid)
        write_png(os.path.join(dst, '%d.png' % tid), W, H, big)
        n += 1
    print('wrote %d tiles to %s (%d animated tiles left out)' %
          (n, dst, len(cycling)))


if __name__ == '__main__':
    main()
