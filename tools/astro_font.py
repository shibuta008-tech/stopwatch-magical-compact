"""Makes src/astro/fill_font.h: the few letters of the astrology that the Japanese fonts of M5GFX lack, taken from its
efontJA_24 (744 KB whole), and checks that every other letter is there.  python3 tools/astro_font.py  (after a build)"""
import glob, pathlib, re, sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
FONTS = ROOT / ".pio/libdeps/stopwatch/M5GFX/src/lgfx/Fonts"
USED = ["gothic_p_20", "gothic_24", "gothic_p_28", "gothic_p_40"]


def data(src, name):
    i = re.search(r"\b" + name + r"\s*\[[^\]]*\]\s*=\s*", src).end()
    out = bytearray()
    for m in pieces(src, i):
        for e in re.finditer(r"\\([0-7]{1,3})|\\x([0-9a-fA-F]+)|\\(.)|([^\\])", m, re.S):
            o, x, c, p = e.groups()
            out.append(int(o, 8) if o else int(x, 16) if x else ord({"n": "\n", "r": "\r", "t": "\t", "a": "\a", "b": "\b", "f": "\f", "v": "\v"}.get(c, c)) if c else ord(p))
    return bytes(out) + bytes(3)  # (the end of the string)


def pieces(src, i):
    p = re.compile(r'\s*"((?:[^"\\]|\\.)*)"', re.S)
    while m := p.match(src, i):
        yield m.group(1)
        i = m.end()


def glyphs(f):  # code -> its record in the font
    at = 23 + (f[21] << 8 | f[22])
    at += f[at] << 8 | f[at + 1]  # the first jump leads to the first letter
    out = {}
    while (e := f[at] << 8 | f[at + 1]):
        out[e] = f[at:at + f[at + 2]]
        at += f[at + 2]
    return out


japan = (FONTS / "IPA/lgfx_font_japan.c").read_text("latin-1")
efont = data(next(t for p in glob.glob(str(FONTS / "efont/*.c")) if "lgfx_efont_ja_24" in (t := pathlib.Path(p).read_text("latin-1"))), "lgfx_efont_ja_24")
text = set()
for p in [*ROOT.glob("lib/astro/*"), *ROOT.glob("lib/reading/*"), *ROOT.glob("src/astro/*")]:
    if p.name == "fill_font.h":
        continue
    code = re.sub(r"//.*", "", p.read_text("utf-8"))
    text |= {c for s in re.findall(r'"((?:[^"\\]|\\.)*)"', code) for c in s if ord(c) > 255 and c != "♥"}  # (♥ is drawn)
lack = set()
for n in USED:
    have = glyphs(data(japan, "lgfx_font_japan_" + n))
    assert len(have) > 3000, n
    lack |= {c for c in text if ord(c) not in have}
whole = glyphs(efont)
none = [c for c in lack if ord(c) not in whole]
if none:
    sys.exit(f"no font has {none}")
small = bytearray(efont[:23])
small[17:21] = bytes(4)
small[21:23] = bytes([0, 2])  # after the end of the (empty) list of Latin letters
small += bytes([0, 0]) + bytes([0, 4, 255, 255]) + b"".join(whole[ord(c)] for c in sorted(lack)) + bytes(3)
rows = "\n".join("    " + ", ".join(map(str, small[i:i + 20])) + "," for i in range(0, len(small), 20))
(ROOT / "src/astro/fill_font.h").write_text(
    f"// {''.join(sorted(lack))} of efontJA_24 (licenses/efont.txt), made by tools/astro_font.py\n#pragma once\n#include <stdint.h>\n\n"
    f"static constexpr uint8_t FILL_FONT[] = {{\n{rows}\n}};\n", "utf-8")
print(f"{len(text)} letters, taken from efont: {''.join(sorted(lack))} ({len(small)} bytes)")
