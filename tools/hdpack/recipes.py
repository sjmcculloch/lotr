"""Read characters.json: each character's recipe with the defaults filled in."""
import copy
import json
import os

DEFAULT_PATH = os.path.join(os.path.dirname(os.path.abspath(__file__)),
                            'characters.json')


def load(path=None):
    with open(path or DEFAULT_PATH) as f:
        data = json.load(f)
    defaults = data.get('defaults', {})
    out = []
    for c in data['characters']:
        r = copy.deepcopy(defaults)
        r.update(copy.deepcopy(c))
        out.append(r)
    return out


def find(key, path=None):
    """a recipe by source folder name, PixelLab name or character id"""
    for r in load(path):
        if key in (r['source'], r.get('name'), str(r['character'])):
            return r
    raise KeyError('no character %r in %s' % (key, path or DEFAULT_PATH))
