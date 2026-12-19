#!/usr/bin/env python3
"""Fit PixelLab frames of one character to the game: the HD shape frames.

    build_character.py --orig <artdump>/shapes --source <character source>
                       --out <hd>/shapes/<character id>
                       [--slant 0.4] [--shadow 12] [--attack <spec>]

<source> is laid out as generate_character.py downloads it:
    rotations/{north,east,south,west}.png
    animations/walk_<dir>_<0-3>.png, animations/attack_<dir>_<0-4>.png

Output, for the six shapes of the character (6*shape_id .. +5; the hobbits'
shape_id is 0, so shapes 0-5):
    <base+0..3>_<0-3>.png  walk up, right, down, left (4 frames each)
    <base+4>_<dir>.png     attack, frame = direction (0 up .. 3 left)
    <base+5>_<dir>.png     standing, frame = direction
each SCALE (4) times the size of the original frame (24x24 -> 96x96 for
hobbits; the size is taken from the original standing frame).

How a frame is fitted (see README.md for why):
  - PixelLab centres every frame on its canvas. Each one is put centred on a
    work canvas, without any per-frame anchoring.
  - It is slanted like the original art: an oblique projection, not a
    rotation. Each row moves left by SLANT x its height above the feet,
    rounded to whole pixels, so the feet stay level and the art stays crisp.
  - The drop shadow is the original's: the figure's silhouette in black,
    shifted 3 game pixels (SHADOW = 12 HD pixels) up and left, under it.
  - One fixed offset per direction, from the standing frame: its centre and
    feet line are matched to the original standing frame's bounding box
    (which includes the original's shadow). Walk and attack frames of that
    direction use the same offset, so the figure does not jitter.

--attack picks the attack pose per direction; the default is frame
--attack-frame (3) of the same direction. The spec is a comma list of
direction:source direction:frame[:flip], e.g.
    south:south:4,east:west:3:flip
(east uses the west animation's frame 3, mirrored).
"""
import argparse
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pngio import read_png, write_png  # noqa: E402

DIRS = ['north', 'east', 'south', 'west']       # game direction 0..3
SCALE = 4                                        # HD pixels per game pixel
WALK_FRAMES = 4


def parse_attack(spec):
    """'south:south:4,east:west:3:flip' -> {dir: (src dir, frame, flip)}"""
    out = {}
    if not spec:
        return out
    for part in spec.split(','):
        p = part.strip().split(':')
        if len(p) not in (3, 4) or p[0] not in DIRS or p[1] not in DIRS \
                or (len(p) == 4 and p[3] != 'flip'):
            raise ValueError('bad --attack part %r (want '
                             'dir:source dir:frame[:flip])' % part)
        out[p[0]] = (p[1], int(p[2]), len(p) > 3)
    return out


def bbox(img, w, h=None):
    h = w if h is None else h
    pts = [(x, y) for y in range(h) for x in range(w) if img[y][x * 4 + 3]]
    if not pts:
        raise ValueError('empty image')
    xs = [p[0] for p in pts]
    ys = [p[1] for p in pts]
    return min(xs), max(xs) + 1, min(ys), max(ys) + 1


class Fitter:
    def __init__(self, orig, slant=0.4, shadow=12, canvas=160):
        self.orig = orig
        self.slant = slant
        self.shadow = shadow
        self.C = canvas
        self.lost = 0

    def load(self, path, flip=False):
        """image centred on a C x C canvas, as rows of RGBA; alpha is
        thresholded at 128 and made opaque"""
        C = self.C
        w, h, rows = read_png(path)
        if w > C or h > C:
            raise ValueError('%s: %dx%d is larger than the %dx%d work canvas'
                             ' (use --canvas)' % (path, w, h, C, C))
        out = [bytearray(C * 4) for _ in range(C)]
        ox, oy = (C - w) // 2, (C - h) // 2
        for y in range(h):
            for x in range(w):
                p = rows[y][x * 4:x * 4 + 4]
                if p[3] > 127:
                    X = (w - 1 - x) if flip else x
                    out[oy + y][(ox + X) * 4:(ox + X) * 4 + 4] = \
                        p[:3] + b'\xff'
        return out

    def lean(self, img):
        """oblique projection like the original: each row slides left by
        slant x its height above the feet, so feet stay level and the head
        ends up to the left; rows move by whole pixels"""
        C = self.C
        rows = [y for y in range(C) if any(img[y][3::4])]
        out = [bytearray(C * 4) for _ in range(C)]
        if not rows:
            return out
        feet = max(rows)
        for y in rows:
            sh = int(round((feet - y) * self.slant))
            for x in range(C):
                if img[y][x * 4 + 3] and 0 <= x - sh < C:
                    out[y][(x - sh) * 4:(x - sh) * 4 + 4] = \
                        img[y][x * 4:x * 4 + 4]
        return out

    def orig_frame(self, shape, frame):
        return read_png(os.path.join(self.orig, '%d_%d.png' % (shape, frame)))

    def orig_anchor(self, shape, frame):
        """centre x and feet line of an original frame, in HD pixels"""
        w, h, rows = self.orig_frame(shape, frame)
        x0, x1, y0, y1 = bbox(rows, w, h)
        return (x0 + x1) * (SCALE / 2.0), y1 * float(SCALE)

    def emit(self, img, off, size, path):
        C = self.C
        W, H = size
        out = [bytearray(W * 4) for _ in range(H)]
        for shadow in (1, 0):
            for y in range(C):
                for x in range(C):
                    if img[y][x * 4 + 3]:
                        X, Y = x + off[0], y + off[1]
                        if shadow:
                            X -= self.shadow
                            Y -= self.shadow
                        if 0 <= X < W and 0 <= Y < H:
                            out[Y][X * 4:X * 4 + 4] = (
                                b'\0\0\0\xff' if shadow
                                else img[y][x * 4:x * 4 + 4])
                        else:
                            self.lost += 1
        write_png(path, W, H, out)


def build(orig, source, out, slant=0.4, shadow=12, attack=None,
          attack_frame=3, base=0, canvas=160, verbose=True):
    """Build the 24 frames of one character; returns the number of figure
    or shadow pixels that fell outside the frames (0 is good)."""
    attack = attack or {}
    fit = Fitter(orig, slant, shadow, canvas)
    rot = os.path.join(source, 'rotations')
    anim = os.path.join(source, 'animations')
    os.makedirs(out, exist_ok=True)
    stand_shape = base + 5
    for d, name in enumerate(DIRS):
        ow, oh, _ = fit.orig_frame(stand_shape, d)
        size = (ow * SCALE, oh * SCALE)
        stand = fit.lean(fit.load(os.path.join(rot, name + '.png')))
        x0, x1, y0, y1 = bbox(stand, fit.C)
        cx, bot = fit.orig_anchor(stand_shape, d)
        off = (int(round(cx - (x0 + x1) / 2.0)), int(round(bot - y1)))

        fit.emit(stand, off, size,
                 os.path.join(out, '%d_%d.png' % (stand_shape, d)))
        for f in range(WALK_FRAMES):
            img = fit.lean(fit.load(os.path.join(
                anim, 'walk_%s_%d.png' % (name, f))))
            fit.emit(img, off, size,
                     os.path.join(out, '%d_%d.png' % (base + d, f)))
        src_dir, src_frame, flip = attack.get(name,
                                              (name, attack_frame, False))
        img = fit.load(os.path.join(anim, 'attack_%s_%d.png'
                                    % (src_dir, src_frame)), flip=flip)
        fit.emit(fit.lean(img), off, size,
                 os.path.join(out, '%d_%d.png' % (base + 4, d)))
        if verbose:
            print('%-5s offset %s, frame %dx%d, attack from %s %d%s'
                  % (name, off, size[0], size[1], src_dir, src_frame,
                     ' mirrored' if flip else ''))
    if verbose:
        print('pixels outside the frame:', fit.lost)
    return fit.lost


def main():
    ap = argparse.ArgumentParser(
        description='Fit a PixelLab character (rotations + walk/attack '
                    'frames) to the game: writes the 24 HD shape frames of '
                    'one character.',
        epilog='See tools/hdpack/README.md.')
    ap.add_argument('--orig', required=True,
                    help="dumpart's shapes folder (<shape>_<frame>.png)")
    ap.add_argument('--source', required=True,
                    help='character source folder (rotations/, animations/)')
    ap.add_argument('--out', required=True,
                    help='output folder, normally <hd>/shapes/<character id>')
    ap.add_argument('--slant', type=float, default=0.4,
                    help='rows move left by this x height above the feet '
                         '(default 0.4)')
    ap.add_argument('--shadow', type=int, default=12,
                    help='shadow offset up-left in HD pixels (default 12 = 3 '
                         'game pixels)')
    ap.add_argument('--attack', default='',
                    help='attack pose per direction, e.g. '
                         '"south:south:4,east:west:3:flip"')
    ap.add_argument('--attack-frame', type=int, default=3,
                    help='attack frame used where --attack says nothing '
                         '(default 3)')
    ap.add_argument('--shape-id', type=int, default=0,
                    help="the character's shape_id from the census; shapes "
                         "6*shape_id .. +5 are written (default 0, hobbits)")
    ap.add_argument('--canvas', type=int, default=160,
                    help='work canvas size in source pixels (default 160)')
    a = ap.parse_args()
    try:
        attack = parse_attack(a.attack)
    except ValueError as e:
        ap.error(str(e))
    build(a.orig, a.source, a.out, a.slant, a.shadow, attack,
          a.attack_frame, 6 * a.shape_id, a.canvas)


if __name__ == '__main__':
    main()
