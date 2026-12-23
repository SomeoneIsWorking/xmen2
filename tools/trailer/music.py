"""The trailer's own music, made of nothing but arithmetic (E minor, 128 a minute): music.py OUT.wav

uv run --no-project --with numpy --with scipy python tools/trailer/music.py OUT.wav
"""

import sys
import wave
import numpy as np
from scipy.signal import butter, sosfilt

SR = 48000
BPM = 128
BEAT = 60 / BPM
BARS = 21
N = int(BARS * 4 * BEAT * SR) + 3 * SR
rng = np.random.default_rng(7)
mix = np.zeros((N, 2))
duck = np.ones(N)


def lp(x, f, o=2):
    return sosfilt(butter(o, f, "low", fs=SR, output="sos"), x)


def hp(x, f, o=2):
    return sosfilt(butter(o, f, "high", fs=SR, output="sos"), x)


def bp(x, a, b):
    return sosfilt(butter(2, (a, b), "band", fs=SR, output="sos"), x)


def hz(n):
    return 440 * 2 ** ((n - 69) / 12)


def t_of(s):
    return np.arange(int(s * SR)) / SR


def saw(f, t, ph=0.0):
    x = (f * t + ph) % 1
    d = f / SR
    y = 2 * x - 1  # polyblep
    a = x < d
    y[a] -= -((x[a] / d - 1) ** 2)
    b = x > 1 - d
    y[b] -= ((x[b] - 1) / d + 1) ** 2
    return y


def env(t, a, d, s, r, hold):
    e = np.minimum(t / a, 1) * (s + (1 - s) * np.exp(-t / d))
    return e * np.clip((hold + r - t) / r, 0, 1)


def add(bus, beat, x, gain=1.0, pan=0.0):
    i = int(beat * BEAT * SR)
    j = min(N, i + len(x))
    x = x[: j - i] * gain
    bus[i:j, 0] += x * np.cos((pan + 1) * np.pi / 4) * 1.414
    bus[i:j, 1] += x * np.sin((pan + 1) * np.pi / 4) * 1.414


drums, bass, chords, lead, fx = (np.zeros((N, 2)) for _ in range(5))
t = t_of(0.42)
KICK = np.tanh(2.2 * np.sin(2 * np.pi * (48 * t + 9.5 * (1 - np.exp(-t / 0.028)))) * np.exp(-t / 0.15)) + 0.35 * hp(
    rng.normal(size=len(t)), 3000
) * np.exp(-t / 0.004)
t = t_of(0.35)
SNARE = 0.55 * np.sin(2 * np.pi * (185 * t + 2 * (1 - np.exp(-t / 0.02)))) * np.exp(-t / 0.07) + 0.75 * bp(
    rng.normal(size=len(t)), 900, 9000
) * np.exp(-t / 0.085)
CLAP = sum(
    np.concatenate(
        [
            np.zeros(int(k * 0.011 * SR)),
            bp(rng.normal(size=len(t)), 900, 4500) * np.exp(-t / (0.012 if k < 2 else 0.09)),
        ]
    )[: len(t)]
    for k in range(3)
)
SNARE = np.tanh(1.5 * (SNARE + 0.5 * CLAP))
t = t_of(0.06)
HAT = hp(rng.normal(size=len(t)), 8000) * np.exp(-t / 0.016)
t = t_of(0.3)
OPEN = hp(rng.normal(size=len(t)), 7000) * np.exp(-t / 0.09)
t = t_of(2.6)
CRASH = hp(rng.normal(size=len(t)), 3500) * np.exp(-t / 0.7)
t = t_of(3)
BOOM = np.sin(2 * np.pi * (34 * t + 7 * (1 - np.exp(-t / 0.12)))) * np.exp(-t / 0.9)


def riser(beats):
    s = beats * BEAT
    t = t_of(s)
    x = rng.normal(size=len(t))
    out = np.zeros(len(t))
    k = 24
    for i in range(k):
        a, b = i * len(t) // k, (i + 1) * len(t) // k
        f = 500 * 2 ** (i / k * 4)
        out[a:b] = bp(x, f, min(f * 2, 20000))[a:b]
    return out * (t / s) ** 2


ROOTS = [40, 36, 43, 38]  # Em C G D
CHORD = {40: (52, 59, 64, 67), 36: (48, 55, 60, 64), 43: (55, 59, 62, 67), 38: (50, 57, 62, 66)}
THEME = [
    (0, 76, 1.5),
    (1.5, 79, 0.5),
    (2, 83, 1),
    (3, 81, 1),
    (4, 79, 1.5),
    (5.5, 76, 0.5),
    (6, 72, 1),
    (7, 74, 1),
    (8, 74, 1.5),
    (9.5, 79, 0.5),
    (10, 83, 1),
    (11, 86, 1),
    (12, 81, 2.5),
    (14.5, 78, 0.5),
    (15, 74, 1),
]
END = 18  # the card: a last hit, held
for bar in range(BARS):
    b = bar * 4
    root = ROOTS[bar % 4]
    last = bar >= END
    full = bar >= 2 and not last
    peak = 12 <= bar < END
    half = bar in (10, 11)
    if last:
        if bar == END:
            for x, g in ((KICK, 1), (CRASH, 0.5), (BOOM, 0.9)):
                add(drums, b, x, g)
        continue
    if full and not half:
        for q in range(4):
            add(drums, b + q, KICK, 0.95)
        for q in (2.75,) if bar % 2 else (1.5, 3.5):
            add(drums, b + q, KICK, 0.6)
        for q in (1, 3):
            add(drums, b + q, SNARE, 0.62)
        for s in range(16):
            add(drums, b + s / 4, HAT, 0.2 if s % 4 else 0.1, 0.25 if s % 2 else -0.2)
        for q in range(4):
            add(drums, b + q + 0.5, OPEN, 0.17, 0.15)
        if bar % 4 == 3:
            for s in range(8):
                add(drums, b + 3 + s / 8, SNARE, 0.14 + 0.05 * s)
    elif half:
        add(drums, b, KICK, 0.9)
        add(drums, b + 2, SNARE, 0.6)
        if bar == 11:
            for s in range(16):
                add(drums, b + 2 + s / 8, SNARE, 0.08 + 0.03 * s)
    else:
        for q in (0,) if bar == 0 else (0, 1, 2, 3):
            add(drums, b + q, KICK, 0.85)
        if bar == 1:
            for s in range(16):
                add(drums, b + 2 + s / 8, SNARE, 0.06 + 0.03 * s)
    if bar in (0, 2, 6, 12, 16):
        add(drums, b, CRASH, 0.3)
        add(drums, b, BOOM, 0.5)
    pat = [0, 0.5, 0.75, 1.25, 1.5, 2, 2.5, 2.75, 3.25, 3.5] if not half else [0, 2]
    for i, q in enumerate(pat if bar else [0]):  # a growling bass under a clean one
        d = (0.22 if not half else 1.7) if bar else 3.6
        t = t_of(d + 0.05)
        n = root + (12 if i % 5 == 3 else 0)
        f = hz(n - 12)
        e = env(t, 0.003, 0.12, 0.6, 0.04, d)
        x = saw(f, t) + saw(f * 1.006, t, 0.3) + saw(f * 2, t, 0.1) * 0.6
        x = np.tanh(2.6 * lp(x, 420 + (1500 if peak else 800) * 0.7)) * e * 0.5 + np.sin(2 * np.pi * f * t) * e * 0.7
        add(bass, b + q, x, 0.5)
    hits = [(0, 1.4), (1.5, 1.4), (3, 0.95)] if full and not half else [(0, 3.9)]
    for q, d in hits:  # wide power chords
        t = t_of(d * BEAT)
        e = env(t, 0.004, 0.5, 0.55, 0.05, d * BEAT - 0.05)
        for side in (-1, 1):
            x = sum(saw(hz(n) * (1 + side * dt), t, rng.random()) for n in CHORD[root][:3] for dt in (0.002, 0.006))
            x = np.tanh(1.6 * lp(hp(x, 160), 5200 if peak else 3200) * 0.5)
            add(chords, b + q, x * e, 0.2, side * 0.85)
    if full:  # sixteenths climbing the chord
        notes = CHORD[root]
        for s in range(16):
            t = t_of(0.16)
            n = notes[(s * 3) % 4] + 12 * (1 + (s // 4) % 2)
            x = lp(saw(hz(n), t), 2600 + 2200 * np.sin(b + s / 8) ** 2) * np.exp(-t / 0.06)
            add(lead, b + s / 4, x, 0.13 if not half else 0.2, 0.6 * (-1) ** s)
for start in (4 * 4, 12 * 4, 16 * 4):  # the tune
    for q, n, d in THEME:
        if start + q >= END * 4:
            continue
        t = t_of(d * BEAT + 0.15)
        vib = 1 + 0.004 * np.sin(2 * np.pi * 5.5 * t) * np.clip(t * 4 - 0.6, 0, 1)
        f = np.cumsum(hz(n) * vib) / SR
        e = env(t, 0.008, 0.5, 0.7, 0.15, d * BEAT)
        x = sum(2 * ((f * k + p) % 1) - 1 for k, p in ((1, 0), (1.005, 0.3), (0.995, 0.6))) + (
            0.5 if start >= 48 else 0
        ) * (2 * ((f * 2) % 1) - 1)
        add(lead, start + q, lp(x, 4200) * e, 0.13)
t = t_of(4.2)  # the last chord
for n in (28, 40, 52, 59, 64, 71, 76):
    for side in (-1, 1):
        add(
            chords,
            END * 4,
            lp(saw(hz(n) * (1 + side * 0.003), t, rng.random()), 3500) * np.exp(-t / 1.6) * np.minimum(t / 0.004, 1),
            0.16,
            side * 0.7,
        )
for at, beats in ((4, 4), (44, 4), (76, 4)):
    add(fx, at, riser(beats), 0.35)
for q in np.arange(8, END * 4, 1):  # everything else ducks under the kick
    if 40 <= q < 48:
        continue
    i = int(q * BEAT * SR)
    n = int(0.26 * SR)
    duck[i : i + n] = np.minimum(duck[i : i + n], 0.35 + 0.65 * (np.arange(n) / n) ** 0.7)


def echo(x, s, g):
    y = x.copy()
    d = int(s * SR)
    for _ in range(4):
        x = np.concatenate([np.zeros((d, 2)), x[:-d, ::-1]]) * g
        y += x
    return y


def room(x, wet):
    n = int(1.6 * SR)
    out = x.copy()
    for c in range(2):
        ir = rng.normal(size=n) * np.exp(-np.arange(n) / SR / 0.38)
        ir = lp(hp(ir, 300), 6000)
        size = len(x) + n
        out[:, c] += (
            wet
            * np.fft.irfft(np.fft.rfft(x[:, c], size) * np.fft.rfft(ir, size), size)[: len(x)]
            / np.sqrt((ir**2).sum())
        )
    return out


mix = (
    drums * 0.85
    + room(drums, 0.05) * 0.1
    + (bass * 0.55 + room(chords, 0.22) * 1.15 + room(echo(lead, 0.75 * BEAT, 0.38), 0.25) * 1.5) * duck[:, None]
    + room(fx, 0.3)
)
mix = np.tanh(1.25 * mix / np.percentile(np.abs(mix), 99.7) * 0.8)
mix *= 0.89 / np.abs(mix).max()
with wave.open(sys.argv[1], "wb") as w:
    w.setnchannels(2)
    w.setsampwidth(2)
    w.setframerate(SR)
    w.writeframes((mix * 32767).astype("<i2").tobytes())
