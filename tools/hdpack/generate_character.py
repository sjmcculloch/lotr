#!/usr/bin/env python3
"""Generate a character with PixelLab and download its frames.

COST: "create" and "animate" spend the PixelLab generations of the account
whose token is used (observed: create 2 generations; walk, 4 directions, 12;
attack, 4 directions, 4). "status", "wait" and "download" are free.

    generate_character.py create  (--recipe NAME | --name N --description D)
                                   [--size 60] [--view "high top-down"]
    generate_character.py animate (--recipe NAME [ID] | ID) ANIMATION
                                   [--template T | --action A --frames N]
    generate_character.py status  ID | --recipe NAME
    generate_character.py wait    ID | --recipe NAME [--animations walk attack]
    generate_character.py download ID | --recipe NAME --out DIR
                                   [--animations walk attack]

NAME is an entry of characters.json (source folder, PixelLab name or game
character id): its description, size, view and animation prompts are used,
and its pixellab_id when no ID is given. The usual run for a new character:
create, wait, animate walk, animate attack, wait --animations walk attack,
download --out <sources>/<name>. Then build_character.py.

download writes the layout build_character.py reads:
    DIR/rotations/{south,east,north,west}.png
    DIR/animations/<animation>_<dir>_<i>.png

PixelLab runs at most 8 jobs at once (one per direction); animate waits and
retries while it is refused for lack of job slots.
"""
import argparse
import json
import os
import re
import sys
import time
import urllib.error
import urllib.request

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pixellab  # noqa: E402
import recipes  # noqa: E402

BUSY = re.compile(r'\b(creating|processing|pending|queued|generating|'
                  r'in progress)\b', re.I)


def cost_lines(text):
    return [l for l in text.splitlines()
            if re.search(r'\bcost\b|generations?\b', l, re.I)]


def print_result(text, show_all=False):
    if show_all:
        print(text)
        return
    for l in text.splitlines():
        if re.match(r'(id|name|status|mode|size|view|directions|canvas|'
                    r'cost|eta|error|job_ids|animation|frames):', l):
            print(l)


# ---------------------------------------------------------------------------
# get_character output parsing

def parse_status(text):
    """{'status', 'rotations': {dir: url}, 'animations': [(name, group,
    {dir: (url template, last index)})]} from get_character's text"""
    st = {'status': '', 'rotations': {}, 'animations': []}
    section = None
    cur = None
    for line in text.splitlines():
        if line.startswith('status:'):
            st['status'] = line.split(':', 1)[1].strip()
        elif line.startswith('rotations:'):
            section = 'rot'
        elif line.startswith('animations'):
            section = 'anim'
        elif line and not line.startswith(' '):
            section = None
        elif section == 'rot':
            m = re.match(r'  ([a-z-]+): (\S+)', line)
            if m:
                st['rotations'][m.group(1)] = m.group(2)
        elif section == 'anim':
            m = re.match(r'  (\S+) \u2014 (.*)', line)
            if m:
                g = re.search(r'\[group: ([0-9a-f-]+)\]', m.group(2))
                cur = {}
                st['animations'].append(
                    (m.group(1), g.group(1) if g else '', cur))
                continue
            m = re.match(r'    ([a-z-]+): (\S+)(?: \(i=0\.\.(\d+)\))?', line)
            if m and cur is not None:
                cur[m.group(1)] = (m.group(2),
                                   int(m.group(3)) if m.group(3) else None)
    return st


def busy(text):
    """True while anything of the character is still being generated
    (the description line is left out of the check)"""
    return any(BUSY.search(l) for l in text.splitlines()
               if not l.startswith('description:'))


def get_status(client, cid):
    text, err = client.call('get_character',
                            {'character_id': cid, 'include_preview': False})
    if err:
        raise pixellab.PixelLabError(text[:2000])
    return text


# ---------------------------------------------------------------------------
# commands

def resolve(a, need_id=True):
    r = recipes.find(a.recipe, a.recipes) if a.recipe else None
    cid = getattr(a, 'id', None) or (r or {}).get('pixellab_id')
    if need_id and not cid:
        sys.exit('give a PixelLab character id or --recipe')
    return r, cid


def cmd_create(a):
    r, _ = resolve(a, need_id=False)
    r = r or {}
    args = {
        'name': a.name or r.get('name'),
        'description': a.description or r.get('description'),
        'body_type': a.body_type or r.get('body_type', 'humanoid'),
        'view': a.view or r.get('view', 'high top-down'),
        'size': a.size or r.get('size', 60),
    }
    if not args['name'] or not args['description']:
        sys.exit('create needs --recipe or --name and --description')
    if a.dry_run:
        print('would call create_character ' + json.dumps(args, indent=1))
        return
    print('create_character (spends generations): %s, %s, size %d'
          % (args['name'], args['view'], args['size']))
    text, err = pixellab.Client().call('create_character', args)
    print_result(text, a.verbose)
    if err:
        sys.exit(1)
    m = re.search(r'^id: (\S+)', text, re.M)
    if m:
        print('\nnext: generate_character.py wait %s' % m.group(1))


def cmd_animate(a):
    r, cid = resolve(a)
    args = {}
    if r and a.animation in r.get('animations', {}):
        args.update(r['animations'][a.animation])
    if a.template:
        args = {'template_animation_id': a.template}
    elif a.action:
        args = {'mode': 'v3', 'action_description': a.action,
                'frame_count': a.frames or 4}
    elif a.frames:
        args['frame_count'] = a.frames
    if not args:
        sys.exit('no recipe for animation %r: give --template or --action'
                 % a.animation)
    args['character_id'] = cid
    args['animation_name'] = a.animation
    args['directions'] = (a.directions or (r or {}).get('directions') or
                          ['south', 'east', 'north', 'west'])
    if a.dry_run:
        print('would call animate_character ' + json.dumps(args, indent=1))
        return
    print('animate_character (spends generations): %s %s, %s'
          % (cid, a.animation, ', '.join(args['directions'])))
    client = pixellab.Client()
    deadline = time.time() + a.timeout
    while True:
        text, err = client.call('animate_character', args)
        if 'job slots' in text and time.time() < deadline:
            print('  %s; retrying in %ds' % (text.strip().splitlines()[-1],
                                             a.interval))
            time.sleep(a.interval)
            continue
        break
    print_result(text, a.verbose)
    if err or text.startswith('error'):
        sys.exit(1)


def cmd_status(a):
    _, cid = resolve(a)
    print(get_status(pixellab.Client(), cid))


def wait_for(client, cid, animations, interval, timeout):
    deadline = time.time() + timeout
    while True:
        text = get_status(client, cid)
        st = parse_status(text)
        have = {n for n, _, _ in st['animations']}
        missing = [n for n in animations if n not in have]
        if re.search(r'fail|error', st['status'], re.I):
            sys.exit('character status: %s' % st['status'])
        done = (st['status'].startswith('completed') and not missing
                and not busy(text))
        print('%s status: %s%s%s' % (
            time.strftime('%H:%M:%S'), st['status'] or '?',
            ', animations: ' + ', '.join(sorted(have)) if have else '',
            ', waiting for: ' + ', '.join(missing) if missing else ''))
        if done:
            return text
        if time.time() >= deadline:
            sys.exit('timed out')
        time.sleep(interval)


def cmd_wait(a):
    _, cid = resolve(a)
    wait_for(pixellab.Client(), cid, a.animations or [], a.interval,
             a.timeout)


def fetch(url, path):
    # plain GET: the file host needs no token, so none is sent. It refuses
    # Python's default User-Agent (403), so send a curl-like one.
    req = urllib.request.Request(url, headers={'User-Agent': 'curl/8'})
    try:
        with urllib.request.urlopen(req, timeout=120) as resp:
            data = resp.read()
    except urllib.error.URLError as e:
        raise pixellab.PixelLabError('%s: %s' % (url.split('?')[0], e))
    if data[:8] != b'\x89PNG\r\n\x1a\n':
        raise pixellab.PixelLabError('%s: not a PNG' % url.split('?')[0])
    with open(path, 'wb') as f:
        f.write(data)


def cmd_download(a):
    _, cid = resolve(a)
    client = pixellab.Client()
    text = get_status(client, cid)
    if busy(text):
        sys.exit('still generating; run wait first')
    st = parse_status(text)
    rot = os.path.join(a.out, 'rotations')
    anim = os.path.join(a.out, 'animations')
    os.makedirs(rot, exist_ok=True)
    n = 0
    for d in a.directions:
        if d not in st['rotations']:
            sys.exit('no %s rotation' % d)
        fetch(st['rotations'][d], os.path.join(rot, d + '.png'))
        n += 1
    wanted = a.animations if a.animations is not None else \
        sorted({name for name, _, _ in st['animations']})
    if wanted:
        os.makedirs(anim, exist_ok=True)
    for name in wanted:
        groups = [(g, dirs) for n2, g, dirs in st['animations']
                  if n2 == name and (not a.group or g == a.group)]
        if not groups:
            sys.exit('no animation %r%s' % (name, ' in group ' + a.group
                                             if a.group else ''))
        if len(groups) > 1:
            print('warning: %d %r groups (%s); using %s, pick another with '
                  '--group' % (len(groups), name,
                               ', '.join(g for g, _ in groups), groups[0][0]))
        dirs = groups[0][1]
        for d in a.directions:
            if d not in dirs:
                sys.exit('animation %r has no %s direction' % (name, d))
            url, last = dirs[d]
            if last is None:
                sys.exit('animation %r %s: unknown frame count' % (name, d))
            for i in range(last + 1):
                fetch(url.replace('{i}', str(i)),
                      os.path.join(anim, '%s_%s_%d.png' % (name, d, i)))
                n += 1
    print('downloaded %d files to %s' % (n, a.out))


def main():
    ap = argparse.ArgumentParser(
        description='Create a PixelLab character, animate it, wait for it '
                    'and download its frames. COST: create and animate '
                    "spend your PixelLab generations (create about 2, a "
                    "4-direction walk 12, a 4-direction v3 attack 4); "
                    'status, wait and download are free.',
        epilog='The token comes from $PIXELLAB_TOKEN or the pixellab MCP '
               'server in ~/.claude.json. See tools/hdpack/README.md.')
    ap.add_argument('--recipes', default=None,
                    help='recipe file (default: characters.json here)')
    ap.add_argument('-v', '--verbose', action='store_true',
                    help='print the full tool result')
    sub = ap.add_subparsers(dest='cmd', required=True)

    p = sub.add_parser('create', help='create a character (COSTS '
                       'generations)')
    p.add_argument('--recipe', help='take the settings from characters.json')
    p.add_argument('--name')
    p.add_argument('--description')
    p.add_argument('--size', type=int, help='character size in px (60 makes '
                   'a hobbit body ~14 game px)')
    p.add_argument('--view', help='"high top-down" (default), '
                   '"low top-down", "side"')
    p.add_argument('--body-type', help='default humanoid')
    p.add_argument('-n', '--dry-run', action='store_true',
                   help='print the request, spend nothing')
    p.set_defaults(func=cmd_create)

    p = sub.add_parser('animate', help='request an animation in 4 '
                       'directions (COSTS generations)')
    p.add_argument('id', nargs='?', help='PixelLab character id')
    p.add_argument('animation', help='animation name, e.g. walk, attack')
    p.add_argument('--recipe')
    p.add_argument('--template', help='template animation id, e.g. '
                   'walking-4-frames')
    p.add_argument('--action', help='v3 custom action description')
    p.add_argument('--frames', type=int, help='v3 frame count')
    p.add_argument('--directions', nargs='+')
    p.add_argument('--interval', type=int, default=60,
                   help='seconds between retries when no job slots are free')
    p.add_argument('--timeout', type=int, default=3600)
    p.add_argument('-n', '--dry-run', action='store_true',
                   help='print the request, spend nothing')
    p.set_defaults(func=cmd_animate)

    p = sub.add_parser('status', help='print get_character (free)')
    p.add_argument('id', nargs='?')
    p.add_argument('--recipe')
    p.set_defaults(func=cmd_status)

    p = sub.add_parser('wait', help='poll until the character and the named '
                       'animations are done (free)')
    p.add_argument('id', nargs='?')
    p.add_argument('--recipe')
    p.add_argument('--animations', nargs='*')
    p.add_argument('--interval', type=int, default=30)
    p.add_argument('--timeout', type=int, default=3600)
    p.set_defaults(func=cmd_wait)

    p = sub.add_parser('download', help='download rotations and animation '
                       'frames (free)')
    p.add_argument('id', nargs='?')
    p.add_argument('--recipe')
    p.add_argument('--out', required=True)
    p.add_argument('--animations', nargs='*', default=None,
                   help='default: every animation of the character')
    p.add_argument('--group', help='animation group id, when an animation '
                   'name has several groups')
    p.add_argument('--directions', nargs='+',
                   default=['north', 'east', 'south', 'west'])
    p.set_defaults(func=cmd_download)

    a = ap.parse_args()
    try:
        a.func(a)
    except pixellab.PixelLabError as e:
        sys.exit('pixellab: %s' % e)


if __name__ == '__main__':
    main()
