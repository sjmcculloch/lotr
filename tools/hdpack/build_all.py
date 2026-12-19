#!/usr/bin/env python3
"""Rebuild the HD shape frames of every character in characters.json.

    build_all.py --orig <artdump>/shapes --sources <source root> --hd <hd dir>
                 [names...]

For each character: build_character.py --source <sources>/<source>
--out <hd>/shapes/<character> with the recipe's slant, shadow and attack.
Names (source folder, PixelLab name or character id) limit the run.
"""
import argparse
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_character  # noqa: E402
import recipes  # noqa: E402


def main():
    ap = argparse.ArgumentParser(
        description='Rebuild every character of characters.json into an HD '
                    'pack.')
    ap.add_argument('--orig', required=True,
                    help="dumpart's shapes folder")
    ap.add_argument('--sources', required=True,
                    help='folder with one source folder per character '
                         '(<source>/rotations, <source>/animations)')
    ap.add_argument('--hd', required=True,
                    help='HD pack folder; writes <hd>/shapes/<character>/')
    ap.add_argument('--recipes', default=None,
                    help='recipe file (default: characters.json here)')
    ap.add_argument('names', nargs='*',
                    help='only these characters (source, name or id)')
    a = ap.parse_args()
    todo = recipes.load(a.recipes)
    if a.names:
        todo = [r for r in todo if a.names and
                set(a.names) & {r['source'], r.get('name'),
                                str(r['character'])}]
        if not todo:
            ap.error('no character matches %s' % ' '.join(a.names))
    lost = 0
    for r in todo:
        out = os.path.join(a.hd, 'shapes', str(r['character']))
        print('== %s (%d) -> %s' % (r['source'], r['character'], out))
        lost += build_character.build(
            a.orig, os.path.join(a.sources, r['source']), out,
            slant=r['slant'], shadow=r['shadow'],
            attack=build_character.parse_attack(r['attack']),
            attack_frame=r['attack_frame'], base=6 * r['shape_id'])
    if lost:
        print('warning: %d pixels fell outside the frames' % lost)


if __name__ == '__main__':
    main()
