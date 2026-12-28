# Makes assets/pen.pcm from three recordings, in place of tools/pen_sound.py (macOS or anywhere with ffmpeg):
#   uv run --no-project --with numpy python tools/pen_files.py CAP.wav BELT.wav HALL.wav OUTDIR
# The cap starts just before it snaps in; the belt is as long as the pens move; the hall goes round without a seam.
# OUTDIR: each as WAV, and work.wav, half a minute as it sounds.
import pathlib, struct, subprocess, sys, wave
import numpy as np

SR = 24000
MOVE = 277 / 850  # s: a pen comes, or goes (pen_game.h)


def load(f):
    r = subprocess.run(['ffmpeg', '-v', 'error', '-i', f, '-ac', '1', '-ar', str(SR), '-f', 'f32le', '-'], check=True, capture_output=True)
    return np.frombuffer(r.stdout, '<f4').astype(float)


def high(x, hz=450):  # the speaker has nothing below: that would only take the room of the rest
    n = len(x)
    pad = SR // 2
    y = np.concatenate([np.zeros(pad), x, np.zeros(pad)])
    f = np.fft.rfftfreq(len(y), 1 / SR)
    return np.fft.irfft(np.fft.rfft(y) / (1 + (hz / np.maximum(f, 1)) ** 4), len(y))[pad:pad + n]


def level(x, rms, peak):  # as loud as told, the highest peaks rounded off
    x = x * rms / np.sqrt(np.mean(x ** 2))
    return peak * np.tanh(x / peak)


def cut(x, sec, fade):
    x = x[:int(sec * SR)].copy()
    n = int(fade * SR)
    x[-n:] *= .5 + .5 * np.cos(np.pi * np.arange(1, n + 1) / n)
    return x


def loop(x):
    """The end runs into the beginning: a beat of the machines long, if they have one."""
    e = np.sqrt(np.convolve(x ** 2, np.ones(240) / 240, 'same'))[::120]  # 200 a second
    e = e - e.mean()
    c = np.correlate(e, e, 'full')[len(e) - 1:]
    c /= c[0]
    k = 60 + int(np.argmax(c[60:400]))
    n = int(k * 120)
    print('hall: beat %.3f s (%.2f alike)' % (n / SR, c[k]))
    # the exact length: where the sound itself fits best, around whole beats
    L = (len(x) - n) // n * n
    best = max(range(L - 400, min(L + 400, len(x) - n)), key=lambda q: np.dot(x[:n], x[q:q + n]))
    w = np.sin(np.pi / 2 * np.arange(n) / n) ** 2
    a, b = x[:n], x[best:best + n]
    r = max(0, np.dot(a, b) / np.sqrt(np.dot(a, a) * np.dot(b, b)))
    g = 1 / np.sqrt(w ** 2 + (1 - w) ** 2 + 2 * r * w * (1 - w))  # as loud on the way over
    y = x[:best].copy()
    y[:n] = g * (a * w + b * (1 - w))
    return y


def save(name, x):
    with wave.open(str(out / name), 'wb') as w:
        w.setparams((1, 2, SR, 0, 'NONE', ''))
        w.writeframes((np.clip(x, -1, 1) * 32767).astype('<i2').tobytes())


def put(x, at, y):
    i = int(at * SR)
    n = min(len(y), len(x) - i)
    x[i:i + n] += y[:n]


cap, belt, hall = (load(f) for f in sys.argv[1:4])
out = pathlib.Path(sys.argv[4])
out.mkdir(parents=True, exist_ok=True)
snap = int(np.argmax(np.abs(cap)))
first = max(0, snap - int(.012 * SR))
print('cap: snaps at %.3f s, taken from %.3f s' % (snap / SR, first / SR))
cap = high(cap)[first:]
cap[:48] *= np.arange(48) / 48
end = np.nonzero(np.abs(cap) > .002)[0][-1]
cap = cut(cap, min(len(cap), end + 240) / SR, .01)
belt = level(high(belt), 1, 99)
S = {'cap': .85 * cap / np.abs(cap).max(),
     'belt': level(cut(belt, 2 * MOVE + .15, .2), .085, .5), 'come': level(cut(belt, MOVE + .12, .15), .085, .5),
     'hall': level(loop(high(hall)), .045, .35)}
for k, x in S.items():
    print(k, '%.2f s; peak %.2f, rms %.3f' % (len(x) / SR, np.abs(x).max(), np.sqrt(np.mean(x ** 2))))
    save(k + '.wav', x)
h = S['hall']
print('hall: the step at the seam %.4f, elsewhere up to %.4f' % (abs(h[0] - h[-1]), np.abs(np.diff(h)).max()))
save('seam.wav', np.concatenate([h[-3 * SR:], h[:3 * SR]]))
pcm = [(x * 32767).astype('<i2').tobytes() for x in S.values()]
pathlib.Path(__file__).parent.parent.joinpath('assets/pen.pcm').write_bytes(struct.pack('<4I', *(len(p) // 2 for p in pcm)) + b''.join(pcm))

x = np.tile(h, 3)[:24 * SR].copy()
put(x, 2.0, S['come'])
rng = np.random.default_rng(5)
at = 3.4
while at < 22:
    put(x, at, S['cap'])
    put(x, at, S['belt'])
    at += 1.0 + .9 * rng.random()
save('work.wav', x)
