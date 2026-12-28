# Draws the finished compact, closed and open, from the picture's data in the design (project/preview.mesh.txt of the
# 3D Builds artifact, copied to model/partdown: the parts in their colours, put together, the lid open by 110 degrees):
#   uv run --no-project --with numpy --with pillow python tools/model_picture.py model/partdown/preview.mesh.txt tools/preview/out/menu.png docs
import base64, gzip, json, pathlib, sys
import numpy as np
from PIL import Image, ImageFilter

OPEN = 110
SCREEN, MIRROR = 0x3A2D6B, 0xCFE3EE
mesh = json.loads(gzip.decompress(base64.b64decode(open(sys.argv[1]).read().split(',', 1)[1])))
menu = np.asarray(Image.open(sys.argv[2]).convert('RGB')).astype(float)
out = pathlib.Path(sys.argv[3])

parts = []
for m in mesh:
    p = np.cumsum(np.array(m['points'], float).reshape(-1, 3), 0)
    t = np.cumsum(m['corners']).reshape(-1, 3)
    for c in m['copies']:
        M = np.array(c['matrix'], float).reshape(4, 4)  # row vectors
        R = M[:3, :3] / np.linalg.norm(M[:3, :3], axis=1, keepdims=True)
        lid = abs(abs(M[1, 1]) - .342) < .001
        parts.append(dict(p=p @ R + M[3, :3], t=t, color=c['color'], lid=lid))
watch = [q for q in parts if q['color'] == 0x26272B][0]['p']
pin = [q for q in parts if not q['lid'] and np.ptp(q['p'][:, 0]) > 8 * np.ptp(q['p'][:, 1])][0]['p']
axis = (pin.min(0) + pin.max(0)) / 2
print('parts', len(parts), 'lid', sum(q['lid'] for q in parts), 'pin at', axis.round(), 'pin size', np.ptp(pin, axis=0), 'watch', np.ptp(watch, axis=0))


def turned(deg):  # the lid, closed by so much
    a = np.radians(deg)
    R = np.array([[1, 0, 0], [0, np.cos(a), np.sin(a)], [0, -np.sin(a), np.cos(a)]])  # row vectors
    return [dict(q, p=(q['p'] - axis) @ R + axis) if q['lid'] else q for q in parts]


def picture(ps, yaw, pitch, W, H, name, SS=3):
    w, h = W * SS, H * SS
    A, B = np.radians(yaw), np.radians(pitch)
    R1 = np.array([[np.cos(A), -np.sin(A), 0], [np.sin(A), np.cos(A), 0], [0, 0, 1]])
    R2 = np.array([[1, 0, 0], [0, np.sin(B), np.cos(B)], [0, -np.cos(B), np.sin(B)]])
    V = R2 @ R1
    every = np.concatenate([q['p'] for q in ps]) @ V.T
    lo, hi = every.min(0), every.max(0)
    s = min(w * .84 / (hi[0] - lo[0]), h * .84 / (hi[1] - lo[1]))
    mid = (lo + hi) / 2
    back = np.array([253, 234, 243.])
    img = np.tile(back, (h, w, 1))
    Z = np.full((h, w), -1e12)
    key = np.array([-.45, .5, .75]); key /= np.linalg.norm(key)
    half = key + [0, 0, 1]; half /= np.linalg.norm(half)
    ground = np.concatenate([q['p'] for q in ps])[:, 2].min()
    shade = np.zeros((h, w))

    def cover(x, y):
        x0, x1 = max(0, int(x.min())), min(w - 1, int(x.max()) + 1)
        y0, y1 = max(0, int(y.min())), min(h - 1, int(y.max()) + 1)
        d = (y[1] - y[2]) * (x[0] - x[2]) + (x[2] - x[1]) * (y[0] - y[2])
        if abs(d) < 1e-9 or x0 > x1 or y0 > y1: return None
        X, Y = np.meshgrid(np.arange(x0, x1 + 1), np.arange(y0, y1 + 1))
        a = ((y[1] - y[2]) * (X - x[2]) + (x[2] - x[1]) * (Y - y[2])) / d
        b = ((y[2] - y[0]) * (X - x[2]) + (x[0] - x[2]) * (Y - y[2])) / d
        g = 1 - a - b
        return (slice(y0, y1 + 1), slice(x0, x1 + 1)), a, b, g, (a >= -1e-6) & (b >= -1e-6) & (g >= -1e-6)

    for q in ps:
        f = q['p'].copy(); f[:, 2] = ground
        e = f @ V.T
        ex, ey = (e[:, 0] - mid[0]) * s + w / 2, h / 2 - (e[:, 1] - mid[1]) * s
        for t in q['t']:
            c = cover(ex[t], ey[t])
            if c: shade[c[0]][c[4]] = 1
    small = Image.fromarray((shade * 255).astype('uint8')).resize((W, H)).filter(ImageFilter.GaussianBlur(9)).resize((w, h))
    img -= (np.asarray(small) / 255.)[..., None] * np.array([70, 90, 75.])

    for q in ps:
        p, t = q['p'], q['t']
        base = np.array([q['color'] >> 16, q['color'] >> 8 & 255, q['color'] & 255], float)
        n = np.cross(p[t[:, 1]] - p[t[:, 0]], p[t[:, 2]] - p[t[:, 0]])
        area = np.linalg.norm(n, axis=1)
        unit_n = n / np.maximum(area, 1e-9)[:, None]
        # round where the faces meet at less than 35 degrees, sharp elsewhere
        ids = {}
        weld = np.array([ids.setdefault(tuple(k), len(ids)) for k in p.round(0)])
        around = [[] for _ in ids]
        for i, tri in enumerate(t):
            for k in tri: around[weld[k]].append(i)
        e = p @ V.T
        x, y = (e[:, 0] - mid[0]) * s + w / 2, h / 2 - (e[:, 1] - mid[1]) * s
        if q['color'] == SCREEN: c0, c1 = p.min(0), p.max(0)
        for i, tri in enumerate(t):
            fn = unit_n[i]
            if area[i] < 1e-9 or (V @ fn)[2] <= 0: continue
            c = cover(x[tri], y[tri])
            if not c: continue
            where, a, b, g, inside = c
            z = a * e[tri[0], 2] + b * e[tri[1], 2] + g * e[tri[2], 2]
            m = inside & (z > Z[where])
            if not m.any(): continue
            Z[where][m] = z[m]
            vn = []
            for k in tri:
                near = [j for j in around[weld[k]] if unit_n[j] @ fn > .82]
                v = n[near].sum(0)
                vn.append(V @ (v / np.linalg.norm(v)))
            N = a[m, None] * vn[0] + b[m, None] * vn[1] + g[m, None] * vn[2]
            N /= np.linalg.norm(N, axis=1, keepdims=True)
            col = np.tile(base, (len(N), 1))
            light = .60 + .44 * np.clip(N @ key, 0, 1) + .08 * N[:, 1:2].ravel()
            gloss = .28 * np.clip(N @ half, 0, 1) ** 40
            if q['color'] == SCREEN:  # what it shows
                P = a[m, None] * p[tri[0]] + b[m, None] * p[tri[1]] + g[m, None] * p[tri[2]]
                u = (P - c0) / np.maximum(c1 - c0, 1e-9)
                S = menu.shape[0] - 1
                col = menu[np.clip((1 - u[:, 1]) * S, 0, S).astype(int), np.clip(u[:, 0] * S, 0, S).astype(int)]
                light, gloss = 1.0 * np.ones(len(N)), 0 * gloss
            elif q['color'] == MIRROR:
                P = a[m] * x[tri[0]] + b[m] * x[tri[1]] + g[m] * x[tri[2]] + .8 * (a[m] * y[tri[0]] + b[m] * y[tri[1]] + g[m] * y[tri[2]])
                light = .92 + .13 * np.sin(P / (w * .05)) ** 8
            img[where][m] = np.clip(col * light[:, None] + 255 * gloss[:, None], 0, 255)
    Image.fromarray(np.clip(img, 0, 255).astype('uint8')).resize((W, H), Image.LANCZOS).save(out / name, optimize=True)


picture(turned(OPEN), -18, 52, 800, 760, 'compact-closed.png')
picture(parts, -18, 40, 800, 760, 'compact-open.png')
