#!/usr/bin/env python3
"""Makes people/fine.bin: close-up cloth and hair for the bodies in people.bin.

  fine.py FULL_SIZE_TEXTURES PACKED_DATA OUT

The arguments are as in bake.py, and so is the licence (CC0). For each outfit
there is how light the cloth is against its own surroundings, so that it can be
dyed any colour without steps showing, and the way its creases face. For hair,
how light each strand is and where it is thin. Blocks of BC4 and BC5, eight
levels each, read directly by any graphics card.
"""
import glob, os, struct, sys
import numpy as np, cv2
FULL, PK, OUT = sys.argv[1:4]; S = 1024; f32 = np.float32
suits = ['female_casualsuit01', 'female_casualsuit02', 'female_elegantsuit01', 'female_sportsuit01', 'male_casualsuit01', 'male_casualsuit02', 'male_casualsuit03', 'male_casualsuit04', 'male_casualsuit05', 'male_casualsuit06', 'male_elegantsuit01', 'male_worksuit01']
shoes = ['shoes01', 'shoes02', 'shoes03', 'shoes04', 'shoes06']; hairs = ['afro01', 'bob01', 'bob02', 'braid01', 'long01', 'ponytail01', 'short01', 'short02', 'short03', 'short04']
badge = {'female_casualsuit01': [(362, 78, 448, 160, -92, 0)], 'female_casualsuit02': [(362, 78, 448, 160, -92, 0)], 'male_casualsuit02': [(249, 48, 322, 122, 0, 72)], 'male_casualsuit04': [(249, 52, 322, 120, 0, 68)], 'male_casualsuit06': [(226, 58, 320, 106, 0, 50), (100, 56, 150, 88, 0, 40), (372, 76, 388, 92, 0, 24)]}
def read(p, flag=cv2.IMREAD_COLOR): im = cv2.imread(p, flag); assert im is not None, p; return cv2.resize(im, (S, S), interpolation=cv2.INTER_AREA) if im.shape[0] != S else im
def light(bgr): l = np.power(bgr.astype(f32) / 255, 2.2); return l[..., 2] * 0.30 + l[..., 1] * 0.59 + l[..., 0] * 0.11
def blur(a, r): return cv2.resize(cv2.GaussianBlur(cv2.resize(a, (S // 4, S // 4), interpolation=cv2.INTER_AREA), (0, 0), r / 4), (S, S), interpolation=cv2.INTER_LINEAR)
def store(r): return np.clip(np.power(np.clip(r, 0, 2.5) / 2.5, 1 / 2.2) * 255, 0, 255)       # what the shader undoes
def clean(a, name):
    for x0, y0, x1, y1, dx, dy in badge.get(name, []): a[y0 * 2:y1 * 2, x0 * 2:x1 * 2] = a[(y0 + dy) * 2:(y1 + dy) * 2, (x0 + dx) * 2:(x1 + dx) * 2].copy()
    return a
def noise(rng, w, h): return cv2.resize(rng.standard_normal((h, w)).astype(f32), (S, S), interpolation=cv2.INTER_CUBIC)
def folds(rng):
    """Creases as a height: soft ridges that wander and fade, in two sizes."""
    y, x = np.mgrid[0:S, 0:S].astype(f32); wx, wy = noise(rng, 7, 7) * 46, noise(rng, 7, 7) * 46; out = np.zeros((S, S), f32)
    for angle, step, much in ((0.35, 84, 1.0), (-0.55, 58, 0.7), (1.2, 118, 0.8), (0.05, 36, 0.32)):
        u = (x + wx) * np.sin(angle) + (y + wy) * np.cos(angle) + noise(rng, 5, 5) * 60; ridge = np.power(0.5 + 0.5 * np.cos(u * 2 * np.pi / step), 2.6); out += much * ridge * np.clip(noise(rng, 6, 6) * 0.75 + 0.10, 0, 1.1)
    return cv2.GaussianBlur(out, (0, 0), 2.2)
def bc4(a):
    b = a.reshape(a.shape[0] // 4, 4, a.shape[1] // 4, 4).transpose(0, 2, 1, 3).reshape(-1, 16).astype(f32); hi, lo = np.ceil(b.max(1)), np.floor(b.min(1)); flat = hi <= lo; hi = np.where(flat, np.minimum(lo + 1, 255), hi); lo = np.where(flat & (lo >= 255), 254, lo)
    k = np.clip(np.round((hi[:, None] - b) / (hi - lo)[:, None] * 7), 0, 7).astype(np.uint64); ix = np.where(k == 0, 0, np.where(k == 7, 1, k + 1)).astype(np.uint64); bits = (ix << (3 * np.arange(16, dtype=np.uint64))).sum(1)
    return (hi.astype(np.uint64) | lo.astype(np.uint64) << np.uint64(8) | bits << np.uint64(16)).astype('<u8')
def chain(planes, thin=False, normal=False):
    out = b''; s = S; at = [p.astype(f32) for p in planes]
    while s >= 4:
        now = [np.clip(p, 0, 255) for p in at]
        if thin and s < S: now[1] = np.clip(now[1] * 1.35, 0, 255)
        z = [bc4(p) for p in now]; out += z[0].tobytes() if len(z) == 1 else np.stack(z, 1).tobytes(); s //= 2; at = [cv2.resize(p, (s, s), interpolation=cv2.INTER_AREA) for p in at] if s >= 4 else at
    return out
L, N, H = [], [], []
for i, n in enumerate(suits + shoes):
    img = clean(read(f'{FULL}/outfit_{n}.jpg'), n); a = light(img); near = blur(a, 70); r = a / np.maximum(near, 0.004) * np.power(np.maximum(near, 0.004) / max(0.004, float(np.median(a[a > 0.002]))), 0.12)
    folder = f'{PK}/proxies/clothes/{n}/textures'; ao = glob.glob(folder + '/*_ao.png')
    if ao: r *= np.power(read(ao[0], cv2.IMREAD_GRAYSCALE).astype(f32) / 255, 0.8)
    if n in shoes: L.append(chain([store(r)])); continue
    p = f'{FULL}/outfit_{n}_normal.jpg'; v = clean(read(p), n)[..., ::-1].astype(f32) / 127.5 - 1 if os.path.exists(p) else np.dstack([np.zeros((S, S), f32), np.zeros((S, S), f32), np.ones((S, S), f32)]); nx, ny = v[..., 0], v[..., 1]
    # Where the artist left cloth flat, give it folds.
    rng = np.random.default_rng(50 + i); h = folds(rng); busy = blur(np.hypot(nx - nx.mean() * 0, ny), 26); bare = np.clip(1.0 - busy / 0.075, 0, 1); gx, gy = cv2.Sobel(h, cv2.CV_32F, 1, 0, ksize=3) / 8, cv2.Sobel(h, cv2.CV_32F, 0, 1, ksize=3) / 8; amount = 7.5 if 'elegant' not in n else 4.0
    nx = nx - gx * amount * bare; ny = ny + gy * amount * bare; r *= 1 - 0.20 * bare * np.clip(0.42 - h, 0, 0.42) / 0.42
    size = np.maximum(1, np.hypot(nx, ny) / 0.85); L.append(chain([store(r)])); N.append(chain([(nx / size + 1) * 127.5, (ny / size + 1) * 127.5]))
for n in hairs:
    im = cv2.cvtColor(np.asarray(__import__('PIL.Image', fromlist=['x']).open(f'{FULL}/hair_{n}.png').convert('RGBA')), cv2.COLOR_RGBA2BGRA); im = cv2.resize(im, (S, S), interpolation=cv2.INTER_AREA); al = im[..., 3].astype(f32); a = light(im[..., :3]); m = (al > 60).astype(f32); near = blur(a * m, 60) / np.maximum(blur(m, 60), 0.02); r = a / np.maximum(near, 0.002); r = 1 + (r - 1) * 0.72; r = np.where(m > 0, r, 1.0); H.append(chain([store(r), al], thin=True))
with open(OUT, 'wb') as o:
    o.write(b'FINE0001')
    for first, lot in ((16, L), (16, N), (34, H)): o.write(struct.pack('<III', first, len(lot), len(lot[0]))); [o.write(x) for x in lot]
print(OUT, os.path.getsize(OUT) / 1e6, 'MB')
