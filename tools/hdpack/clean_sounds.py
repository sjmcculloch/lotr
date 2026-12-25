#!/usr/bin/env python3
"""Clean up the CD's sound effects: hd/sounds/<name>.wav from <CD data>/<NAME>.ADL

    clean_sounds.py CDDIR OUTDIR [name ...]

The recordings are 8 bit, 22 kHz, mono. For each: the steady hiss is turned
down, a little body and a new top (made from the sound itself) are added, and
a short room around it in stereo; as loud as it was, and everything at the
same place in time (sound.c plays parts of some). Needs numpy. The results
come from the game's data: they belong in the pack, never in the repo.
"""
import os
import re
import sys
import wave

import numpy as np

RATE = 44100
# length of the room in seconds, how much of it, how much new top
WEAPON, VOICE, OUTSIDE, DRY = (.5, .26, .32), (.9, .26, .16), \
    (1.7, .34, .14), (.12, .06, .1)
KIND = {'magics': (1.8, .32, .25), 'magicf': (1.8, .32, .25),
        'howl': OUTSIDE, 'crow': OUTSIDE, 'shriek': OUTSIDE,
        'screech': OUTSIDE, 'gallop': (.5, .22, .25), 'beep': DRY,
        'buzz': DRY}
VOICES = 'moan cry grunt yell hiss growl snarl ahiss tgrunt'.split()


def names():
    here = os.path.dirname(os.path.abspath(__file__))
    text = open(os.path.join(here, '../../liblotr/sounds_cd.h')).read()
    return re.findall(r'"(\w+)\.adl"', text)


def load(path):
    b = open(path, 'rb').read()
    if b[:20] == b'Creative Voice File\x1a':        # as sample_find()
        p = b[20] | b[21] << 8
        while p + 6 < len(b) and b[p]:
            n = b[p + 1] | b[p + 2] << 8 | b[p + 3] << 16
            if b[p] == 1 and n > 2:
                b = b[p + 6:p + 4 + n]
                break
            p += 4 + n
    a = (np.frombuffer(b, np.uint8) - 128.) / 128
    return a


def band(x, lo, hi):
    n = len(x)
    F = np.fft.rfft(x, 2 * n)
    f = np.fft.rfftfreq(2 * n, 1 / RATE) + 1e-9
    g = 1 / (1 + np.exp(np.clip(-np.log2(f / lo) * 8, -60, 60))) if lo else 1
    if hi:
        g = g / (1 + np.exp(np.clip(np.log2(f / hi) * 8, -60, 60)))
    return np.fft.irfft(F * g)[:n]


def follow(x, ms):
    k = min(int(RATE * ms / 1000), len(x))
    return np.sqrt(np.convolve(x * x, np.ones(k) / k, 'same') + 1e-12)


def double(a):
    n = len(a)
    F = np.fft.rfft(a)
    return np.fft.irfft(np.r_[F, np.zeros(n + 1 - len(F))], 2 * n) * 2


def dehiss(a):
    N, H = 1024, 256
    w = np.hanning(N + 1)[:N]
    p = np.r_[np.zeros(N), a, np.zeros(N + H)]
    at = range(0, len(p) - N, H)
    S = np.array([np.fft.rfft(p[i:i + N] * w) for i in at])
    P = abs(S)
    full = np.array([i >= N and i + N <= N + len(a) for i in at])
    if full.sum() < 8:
        return a                # too short to tell what is hiss
    q = P[full]
    q = q[np.argsort(q.sum(1))[:max(3, len(q) // 12)]]
    # the quietest moments, but no more than the hiss of 8 bits can be
    hiss = np.minimum(np.median(q, 0) * 1.3, 0.02 * np.sqrt((w ** 2).sum()))
    G = np.sqrt(np.clip((P ** 2 - (1.8 * hiss) ** 2) / (P ** 2 + 1e-12),
                        .03, 1))
    G = (np.roll(G, 1, 0) + 2 * G + np.roll(G, -1, 0)) / 4
    y = np.zeros(len(p))
    d = np.zeros(len(p))
    for i, s in zip(at, S * G):
        y[i:i + N] += np.fft.irfft(s) * w
        d[i:i + N] += w * w
    return (y / np.maximum(d, .1))[N:N + len(a)]


def loud(m):
    e = follow(m, 60)
    return np.sqrt((m[e > e.max() * .2] ** 2).mean())


def clean(a, room, wet, air, rng):
    x = band(double(dehiss(a)), 40, None)
    rms = np.sqrt((x ** 2).mean())
    x = x + .5 * band(x, 70, 350)
    e = follow(x, 8)
    top = band(np.tanh(3 * x / (e + .02)) * e, 5000, 15000)
    x = x + air * top * rms / (np.sqrt((top ** 2).mean()) + 1e-12)
    n = int(room * RATE)
    out = []
    for _ in range(2):
        r = band(rng.standard_normal(n), 180, 6500)
        r *= np.exp(-6.9 * np.arange(n) / n)
        r = np.r_[np.zeros(RATE // 90), r / np.sqrt((r ** 2).sum())]
        m = len(x) + len(r)
        y = wet * np.fft.irfft(np.fft.rfft(x, m) * np.fft.rfft(r, m), m)
        y[:len(x)] += x
        out.append(y)
    s = np.stack(out, 1)
    s *= loud(double(a)) / loud(s.mean(1))
    s = np.where(abs(s) > .7,
                 np.sign(s) * (.7 + .28 * np.tanh((abs(s) - .7) / .28)), s)
    end = np.nonzero(abs(s).max(1) > .002)[0][-1] + 1
    end = max(end, len(x))
    s = s[:end]
    k = min(1500, end // 8)
    s[-k:] *= np.linspace(1, 0, k)[:, None]
    return s


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    cd, out = sys.argv[1:3]
    os.makedirs(out, exist_ok=True)
    files = {f.lower(): f for f in os.listdir(cd)}
    for i, n in enumerate(names()):
        if sys.argv[3:] and n not in sys.argv[3:]:
            continue
        a = load(os.path.join(cd, files[n + '.adl']))
        kind = KIND.get(n, VOICE if n in VOICES else WEAPON)
        s = clean(a, *kind, np.random.default_rng(100 + i))
        w = wave.open(os.path.join(out, n + '.wav'), 'wb')
        w.setnchannels(2)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes((s * 32767).astype('<i2').tobytes())
        w.close()
        print('%-8s %5.2f s -> %5.2f s, peak %.2f' % (
            n, len(a) / 22050, len(s) / RATE, abs(s).max()))


if __name__ == '__main__':
    main()
