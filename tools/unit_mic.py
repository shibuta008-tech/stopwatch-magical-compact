"""Records the Unit Mic at the StopWatch's Grove port (menu on the screen) and tells its level and noise.
uv run --no-project --with numpy --with pyserial python tools/unit_mic.py PORT OUT.wav [w|W|y|d|e]    d, e: silence and voice recorded without the cable (after u); w: white wire, G11 (default; W at 20 kHz, to tell what is folded down); y: yellow, G10"""
import sys, time, wave
import numpy as np, serial

p = serial.Serial(); p.port, p.baudrate, p.timeout = sys.argv[1], 115200, 0.2
p.open(); time.sleep(0.3); p.reset_input_buffer()
p.write((sys.argv[3] if len(sys.argv) > 3 else "w").encode())
x, buf, end, done = [], b"", time.time() + 25, False
while time.time() < end and not done:
    buf += p.read(4096)
    *lines, buf = buf.split(b"\n")
    for l in lines:
        l = l.decode("ascii", "replace").strip()
        if l == "MIC END": done = True
        elif len(l) == 256: x += [int(l[i:i + 4], 16) for i in range(0, 256, 4)]
        elif l: print(l, flush=True)
if not done or len(x) != 48000: sys.exit(f"incomplete: {len(x)} samples")
R = 20000 if sys.argv[3:] == ["W"] else 16000
x = np.array(x, float)
print(f"rest at {x.mean():.0f} of 4095 (half: about 2048), lowest {x.min():.0f}, highest {x.max():.0f}")
y = (x - x.mean()) / 2048
f = np.fft.rfftfreq(len(y), 1 / R); P = np.abs(np.fft.rfft(y * np.hanning(len(y)))) ** 2
P *= (y ** 2).mean() / P.sum()
db = lambda v: 10 * np.log10(v + 1e-12)
for a, b in ((20, 100), (100, 300), (300, 1000), (1000, 3000), (3000, 8000)): print(f"{a:5d}-{b:<5d} Hz {db(P[(f >= a) & (f < b)].sum()):6.1f} dB")
P[f < 100] = 0
Y = np.fft.rfft(y); Y[f < 100] = 0; z = np.fft.irfft(Y, len(y))
s = np.sort([db((b ** 2).mean()) for b in z.reshape(-1, 800)])
print(f"above 100 Hz: quietest parts {s[:6].mean():.1f} dB, loudest {s[-6:].mean():.1f} dB")
with wave.open(sys.argv[2], "wb") as w:
    w.setnchannels(1); w.setsampwidth(2); w.setframerate(R)
    w.writeframes((z / max(abs(z).max(), 1e-6) * 30000).astype("<i2").tobytes())
