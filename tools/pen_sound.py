# Makes the pen factory's sounds from nothing but sines and noise:
#   uv run --no-project --with numpy python tools/pen_sound.py OUTDIR
# assets/pen.pcm: CAP, BELT (a pen leaves, the next one comes), COME (the first pen) and ROOM (the factory, a loop), one
# after the other, their lengths first. OUTDIR: each as WAV, and half a minute of work as it sounds.
import pathlib, struct, sys, wave
import numpy as np

SR = 24000
CAP, BELT, COME, ROOM = .36, .74, .42, 12.0  # seconds
MOVE = 277 / 850                             # a pen comes, or goes: pen_game.h
rng = np.random.default_rng(5)
T = lambda s: np.arange(int(round(s * SR))) / SR


def band(n, lo, hi, soft=.25):
    """Noise between lo and hi Hz, without an end: it can be a loop."""
    f = np.fft.rfft(rng.normal(0, 1, n))
    hz = np.maximum(np.fft.rfftfreq(n, 1 / SR), 1)
    f *= np.exp(-(np.maximum(0, np.log2(lo / hz)) / soft) ** 2 - (np.maximum(0, np.log2(hz / hi)) / soft) ** 2)
    y = np.fft.irfft(f, n)
    return y / np.sqrt(np.mean(y ** 2))


def put(x, at, y, g=1.0, around=False):
    i = int(at * SR)
    if around: x[(i + np.arange(len(y))) % len(x)] += g * y
    else:
        n = min(len(y), len(x) - i)
        x[i:i + n] += g * y[:n]


def struck(modes, sec):  # (Hz, loudness, s to a third)
    t = T(sec)
    return sum(a * np.exp(-t / d) * np.sin(2 * np.pi * f * t + k) for k, (f, a, d) in enumerate(modes)) * np.minimum(1, t / .0004)


def click(sec=.004, lo=2500, hi=8000):
    t = T(.03)
    return band(len(t), lo, hi) * np.exp(-t / sec) / 3


def cap():  # "ka-chin": the cap slides on, snaps in; then the press lets its air go
    x = np.zeros(len(T(CAP)))
    put(x, 0, click(.003), .5)
    put(x, 0, struck([(1250, .5, .012), (2300, .3, .008)], .1), .6)
    put(x, .032, click(.0025, 3000, 10000), 1.0)
    put(x, .032, struck([(1720, .8, .03), (2950, .7, .022), (4380, .5, .016), (6100, .25, .01)], .25), .75)
    t = T(.22)
    put(x, .1, band(len(t), 3000, 8000) * np.minimum(1, t / .02) * np.exp(-t / .05), .07)
    return x


def belt(sec, stops):  # the motor, and the pens' rollers: 25 lines of the belt a second pass
    x = np.zeros(len(T(sec)))
    t = T(sec)
    on = np.clip(t / .05, 0, 1) * np.clip((stops + .03 - t) / .06, 0, 1)
    f = 520 + 380 * np.clip(t / .09, 0, 1) - 300 * np.clip((t - stops + .05) / .08, 0, 1)
    p = 2 * np.pi * np.cumsum(f) / SR
    x += on * (.30 * np.sin(p) + .22 * np.sin(2 * p + 1) + .12 * np.sin(3 * p) + .05 * np.sin(5 * p))
    x += on * band(len(t), 900, 3500) * .10
    for k in range(int(stops * 25)):
        put(x, k / 25 + rng.normal(0, .002) + .01, struck([(1500 + rng.normal(0, 60), .5, .006), (2700, .4, .005)], .04), .55 + .2 * (k % 3 == 0))
    put(x, stops, struck([(980, .6, .02), (1650, .5, .014), (2600, .3, .01)], .08), .6)  # it stops
    return x


def wet(x, y, sec, g, lo, hi):  # y in a great hall, round the loop
    t = np.arange(len(x)) / SR
    h = band(len(x), lo, hi) * np.exp(-t / sec)
    r = np.fft.irfft(np.fft.rfft(y) * np.fft.rfft(h), len(x))
    return x + g * r / np.abs(r).max()


def room():
    n = len(T(ROOM))
    t = np.arange(n) / SR
    x = np.zeros(n)
    turn = lambda k, a=0: np.sin(2 * np.pi * k * t / ROOM + a)  # goes round k times in the loop
    x += band(n, 700, 2200) * .013 * (1 + .25 * turn(3) + .15 * turn(7, 1))
    x += band(n, 2500, 6000) * .005 * (1 + .4 * turn(2, 2))
    for k, (f, g) in enumerate(((720, .016), (840, .013), (960, .010), (1200, .008), (1440, .006), (1920, .004))):  # machines hum
        x += g * np.sin(2 * np.pi * round(f * ROOM) * t / ROOM + k) * (1 + .3 * turn(4 + k, k))
    far = np.zeros(n)
    for k in range(8):  # a stamping press, every second and a half: "ga-shan"
        put(far, 1.5 * k + .2, struck([(760, 1, .05), (1130, .8, .04), (1870, .5, .03)], .3), .55, True)
        put(far, 1.5 * k + .47, click(.02, 1500, 5000), .5, True)
        put(far, 1.5 * k + .47, struck([(1420, .6, .05), (2210, .5, .04)], .3), .35, True)
    for at, f, g in ((1.1, 1510, .9), (1.42, 1510, .6), (4.3, 2140, .7), (6.55, 1270, .8), (6.9, 1270, .9), (7.25, 1270, .5), (10.2, 1830, .7)):
        put(far, at, struck([(f, 1, .16), (f * 1.52, .7, .12), (f * 2.41, .5, .08), (f * 3.3, .25, .05)], .9), .5 * g, True)  # iron on iron
    x = wet(x + .060 * far, far, .45, .085, 700, 3500)
    for at, d in ((2.9, .5), (8.6, .8)):  # steam
        s = T(d + .4)
        put(x, at, band(len(s), 2500, 8000) * np.minimum(1, s / .04) * np.exp(-np.maximum(0, s - d * .5) / .14), .022, True)
    for at, a, b in ((5.2, 900, 1500), (9.6, 1500, 1000)):  # a robot arm turns
        s = T(.7)
        f = a + (b - a) * (.5 - .5 * np.cos(np.pi * np.clip(s / .6, 0, 1)))
        p = 2 * np.pi * np.cumsum(f) / SR
        put(x, at, (np.sin(p) + .5 * np.sin(2 * p) + .3 * np.sin(3 * p)) * np.clip(s / .05, 0, 1) * np.clip((.7 - s) / .08, 0, 1), .010, True)
    return x


def fit(x, peak, loop=False):
    n = len(x)
    f = np.fft.rfft(x if loop else np.concatenate([x, np.zeros(n)]))
    hz = np.fft.rfftfreq(n if loop else 2 * n, 1 / SR)
    x = np.fft.irfft(f / (1 + (550 / np.maximum(hz, 1)) ** 6))[:n]  # the speaker has nothing down there
    if not loop: x *= np.clip((n - 1 - np.arange(n)) / (.02 * SR), 0, 1)
    return peak * x / np.abs(x).max()


def save(name, x):
    with wave.open(str(out / name), 'wb') as w:
        w.setparams((1, 2, SR, 0, 'NONE', ''))
        w.writeframes((np.clip(x, -1, 1) * 32767).astype('<i2').tobytes())


out = pathlib.Path(sys.argv[1])
out.mkdir(parents=True, exist_ok=True)
S = {'cap': fit(cap(), .85), 'belt': fit(belt(BELT, 2 * MOVE), .36), 'come': fit(belt(COME, MOVE), .36), 'room': fit(room(), .22, True)}
for k, x in S.items():
    s = np.abs(np.fft.rfft(x)) ** 2
    hz = np.fft.rfftfreq(len(x), 1 / SR)
    print(k, len(x), 'samples; peak %.2f, rms %.3f, above 1 kHz %.0f%%' % (np.abs(x).max(), np.sqrt(np.mean(x ** 2)), 100 * s[hz > 1000].sum() / s.sum()))
    save(f'pen_{k}.wav', x)
r = S['room']
print('room: the step at the seam %.4f, the largest elsewhere %.4f' % (abs(r[0] - r[-1]), np.abs(np.diff(r)).max()))
pathlib.Path(__file__).parent.parent.joinpath('assets/pen.pcm').write_bytes(struct.pack('<4I', *map(len, S.values())) + b''.join((x * 32767).astype('<i2').tobytes() for x in S.values()))

x = np.tile(r, 3)[:24 * SR].copy()  # work: the first pen comes, then caps at a person's pace
put(x, 2.0, S['come'])
at = 3.4
while at < 22:
    put(x, at, S['cap'])
    put(x, at, S['belt'])
    at += 1.0 + .9 * rng.random()
save('pen_work.wav', x)
