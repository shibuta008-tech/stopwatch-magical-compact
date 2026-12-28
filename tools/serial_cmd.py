"""Send commands to the voice changer and print what comes back.  python serial_cmd.py PORT SECONDS [command ...]
"wait N" pauses N seconds. "echo FILE" saves as a WAV the left microphone and what was sent to the speaker. "shot FILE" saves the screen as a PNG."""
import struct, sys, time, wave, zlib
import serial

def png(path, w, h, rows):
    raw = b"".join(b"\0" + b"".join(bytes(((c >> 11) * 255 // 31, (c >> 5 & 63) * 255 // 63, (c & 31) * 255 // 31)) for c in r) for r in rows)
    ch = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
    open(path, "wb").write(b"\x89PNG\r\n\x1a\n" + ch(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) + ch(b"IDAT", zlib.compress(raw)) + ch(b"IEND", b""))

port = serial.Serial()
port.port, port.baudrate, port.timeout = sys.argv[1], 115200, 0.1
port.open()
def pump(sec, stop=None, n=1280):
    end, rows, buf = time.time() + sec, [], b""
    while time.time() < end:
        buf += port.read(4096)
        *lines, buf = buf.split(b"\n")
        for l in lines:
            l = l.decode("utf-8", "replace").strip()
            if stop and l == stop: return rows
            if stop and len(l) == n: rows.append([int(l[i:i + 4], 16) for i in range(0, n, 4)])
            elif l: print(l, flush=True)
    return rows
port.write(b"\n")
pump(0.3)
for c in sys.argv[3:]:
    if c.startswith("wait "): pump(float(c[5:])); continue
    if c.startswith("shot "):
        port.write(b"shot\n")
        rows = pump(10, "SHOT END", 1864)
        if len(rows) == 466: png(c[5:], 466, 466, rows)
        print(f"shot: {len(rows)} rows -> {c[5:]}")
        continue
    if c.startswith(("capture ", "echo ")):
        what, path = c.split(" ", 1)
        port.write(what.encode() + b"\n")
        x = [v for r in pump(30, "CAP END", 1024) for v in r]
        with wave.open(path, "wb") as f:
            f.setnchannels(2); f.setsampwidth(2); f.setframerate(44643); f.writeframes(struct.pack(f"<{len(x)}H", *x))
        print(f"{what}: {len(x) // 2} frames -> {path}")
        continue
    port.write(c.encode() + b"\n")
    pump(0.4)
pump(float(sys.argv[2]))
