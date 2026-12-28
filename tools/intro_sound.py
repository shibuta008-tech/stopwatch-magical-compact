# Makes the opening's sound from nothing but sines and noise, in time with src/intro/intro_face.h:
#   uv run --no-project --with numpy python tools/intro_sound.py OUTDIR
# the three as WAV, and one after the other as assets/intro.pcm (A the heart, B the flower, C the winged star)
import pathlib, sys, wave
import numpy as np

SR, SEC = 32000, 3.4
HEART, BURST = 0.8, 1.2
N = int(SR * SEC)
note = lambda m: 440 * 2 ** ((m - 69) / 12)


def put(x, at, y, g=1.0):
    i = int(at * SR)
    n = min(len(y), N - i)
    if n > 0: x[i:i + n] += g * y[:n]


def bell(f, d=0.9, kind='glock'):
    t = np.arange(int(d * 2.2 * SR)) / SR
    parts = {'glock': ((1, 1, 1), (2.76, .35, .35), (5.4, .12, .15)),        # ratio, loudness, how long
             'box': ((1, 1, 1), (2, .28, .6), (3.01, .16, .4), (6.1, .05, .15)),
             'chime': ((1, 1, 1), (2.32, .5, .6), (4.25, .25, .3))}[kind]
    y = sum(a * np.exp(-t / (d * l * .45)) * np.sin(2 * np.pi * f * r * t) for r, a, l in parts if f * r < SR * .45)
    return y * np.minimum(1, t / .002)


def shimmer(rng, x, a, b, n, lo, hi, g, rise=True):  # many tiny bells, higher and higher
    for k in range(n):
        u = (k + rng.random()) / n
        c = lo + (hi - lo) * (u if rise else 1 - u) + rng.normal(0, 2)
        m = min((q for q in range(80, 121) if q % 12 in (0, 2, 4, 7, 9)), key=lambda q: abs(q - c))
        put(x, a + (b - a) * u, bell(note(m), .25 + .3 * rng.random(), 'chime'), g * (.4 + .6 * rng.random()))


def pop(x, g):  # the heart: a quick rising "pon"
    t = np.arange(int(.22 * SR)) / SR
    f = 700 + 900 * (1 - np.exp(-t / .03))
    put(x, HEART, np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-t / .06) * np.minimum(1, t / .003), g)


def swoosh(rng, x, a, b, g):  # air that rises into the heart
    n = int((b - a) * SR)
    u = np.arange(n) / n
    w = np.diff(rng.normal(0, 1, n + 2), 2)  # (no low part)
    put(x, a, w * u ** 3 * .1, g)


def room(rng, x, wet):
    t = np.arange(int(1.1 * SR)) / SR
    h = rng.normal(0, 1, len(t)) * np.exp(-t / .28)
    h[:int(.012 * SR)] = 0
    n = 1 << int(np.ceil(np.log2(N + len(h))))
    y = np.fft.irfft(np.fft.rfft(x, n) * np.fft.rfft(h, n), n)[:N]
    return x + wet * y / np.abs(y).max() * np.abs(x).max()


def finish(x):
    f = np.fft.rfft(x)
    hz = np.fft.rfftfreq(N, 1 / SR)
    f *= 1 / (1 + (600 / np.maximum(hz, 1)) ** 6)  # the speaker has nothing down there
    x = np.fft.irfft(f, N)
    t = np.arange(N) / SR
    x *= np.clip((SEC - t) / .5, 0, 1) ** 1.5
    x = np.tanh(1.5 * x / np.abs(x).max())
    return .85 * x / np.abs(x).max()


def glide(rng):  # A: a glockenspiel run, up and up: "sharararan"
    x = np.zeros(N)
    shimmer(rng, x, .05, .78, 16, 86, 104, .16)
    swoosh(rng, x, .1, .8, .5)
    pop(x, .5)
    for m in (84, 88, 91, 96): put(x, HEART, bell(note(m), 1.0), .3)
    run = [79, 81, 84, 86, 88, 91, 93, 96, 98, 100, 103, 105, 108, 110, 112]
    for k, m in enumerate(run): put(x, BURST + .055 * k, bell(note(m), .8), .3 + .012 * k)
    for m in (96, 100, 103, 108): put(x, 2.12, bell(note(m), 1.5), .33)
    shimmer(rng, x, 2.1, 3.0, 14, 100, 112, .09)
    return room(rng, x, .3)


def box(rng):  # B: a music box: a little tune, then the chord
    x = np.zeros(N)
    shimmer(rng, x, .1, .75, 9, 88, 100, .12)
    pop(x, .35)
    for m in (84, 91): put(x, HEART, bell(note(m), 1.1, 'box'), .45)
    for at, m in ((0, 88), (.15, 91), (.30, 96), (.45, 95), (.60, 91), (.75, 93), (.90, 98), (1.05, 100)):
        put(x, BURST + at, bell(note(m), .9, 'box'), .5)
        put(x, BURST + at, bell(note(m - 5 if m in (96, 91, 88) else m - 7), .6, 'box'), .16)
    for k, m in enumerate((84, 91, 96, 100, 103)): put(x, 2.42 + .03 * k, bell(note(m), 1.5, 'box'), .4)
    return room(rng, x, .24)


def chimes(rng):  # C: wind chimes and light, no tune
    x = np.zeros(N)
    shimmer(rng, x, 0, .8, 30, 84, 108, .2)
    swoosh(rng, x, .05, .8, .9)
    pop(x, .6)
    for m in (91, 96, 103): put(x, HEART, bell(note(m), .9, 'chime'), .3)
    shimmer(rng, x, BURST, 1.95, 40, 82, 114, .26)
    shimmer(rng, x, 1.95, 2.9, 30, 98, 114, .16, rise=False)
    put(x, 1.95, bell(note(108), 1.6, 'chime'), .35)
    return room(rng, x, .4)


out = pathlib.Path(sys.argv[1])
out.mkdir(parents=True, exist_ok=True)
all_ = b''
for name, f in (('A', glide), ('B', box), ('C', chimes)):
    x = (finish(f(np.random.default_rng(7))) * 32767).astype('<i2')
    with wave.open(str(out / f'intro_{name}.wav'), 'wb') as w:
        w.setparams((1, 2, SR, 0, 'NONE', ''))
        w.writeframes(x.tobytes())
    s = np.abs(np.fft.rfft(x / 32768.0)) ** 2
    hz = np.fft.rfftfreq(N, 1 / SR)
    lv = [np.sqrt(np.mean((x[int(a * SR):int((a + .4) * SR)] / 32768.0) ** 2)) for a in (0, .4, .8, 1.2, 1.6, 2, 2.4, 2.8)]
    print(name, len(x) * 2, 'bytes; above 1 kHz %.0f%%, above 8 kHz %.0f%%; loudness' % (100 * s[hz > 1000].sum() / s.sum(), 100 * s[hz > 8000].sum() / s.sum()),
          ' '.join('%.3f' % v for v in lv))
    all_ += x.tobytes()
pathlib.Path(__file__).parent.parent.joinpath('assets/intro.pcm').write_bytes(all_)
