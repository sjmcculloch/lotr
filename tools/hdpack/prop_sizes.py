#!/usr/bin/env python3
"""List the sizes of a map's props, so the game need not open every picture
when the map is entered.

    python3 prop_sizes.py HD/props/12 [...]

Writes sizes.txt ("<file> <width> <height>") beside props.txt. Run it again
whenever props.txt or its pictures change; a picture that is missing or wrong
in it is only slower, never wrong on screen for long (hdprops.c).
"""
import os
import struct
import sys


def png_size(path):
    with open(path, 'rb') as f:
        head = f.read(24)
    if head[:8] != b'\x89PNG\r\n\x1a\n' or head[12:16] != b'IHDR':
        raise ValueError('not a PNG: ' + path)
    return struct.unpack('>II', head[16:24])


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    for folder in sys.argv[1:]:
        files = []
        with open(os.path.join(folder, 'props.txt')) as f:
            for line in f:
                word = line.split()
                if len(word) > 2 and word[0] == 'image':
                    files.append(word[2])
        lines = []
        for name in dict.fromkeys(files):
            path = os.path.join(folder, name)
            if os.path.exists(path):
                lines.append('%s %d %d\n' % ((name,) + png_size(path)))
        out = os.path.join(folder, 'sizes.txt')
        with open(out + '.tmp', 'w', newline='\n') as f:
            f.writelines(lines)
        os.replace(out + '.tmp', out)
        print('%s: %d sizes, %d images listed' % (folder, len(lines), len(files)))


if __name__ == '__main__':
    main()
