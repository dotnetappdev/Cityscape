#!/usr/bin/env python3
"""Turns MakeHuman's public-domain (CC0) core assets into people/people.bin.

  bake.py MAKEHUMAN_DATA PACKED_DATA FULL_SIZE_TEXTURES OUT

MAKEHUMAN_DATA is makehuman/data from github.com/makehumancommunity/makehuman
(base mesh, targets, skeleton). PACKED_DATA is public/data from the npm package
makehuman-data (the core clothes, hair, eyes and skins). FULL_SIZE_TEXTURES is
assets/textures from the npm package ara3d-data, the same core skins, hair and
eyes at 2048 pixels, for close up. Only core items, made by
the MakeHuman team and released as CC0, are listed here: see people/LICENCE.md.
None of MakeHuman's program code is used.
"""
import glob, json, os, struct, sys
import numpy as np
from PIL import Image, ImageFilter
import meshoptimizer as mo
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components

MH, PK, FULL, OUT = sys.argv[1:5]
f32, u16, i16, u8 = np.float32, np.uint16, np.int16, np.uint8

# --- the base mesh ------------------------------------------------------------
V, T, groups, g = [], [], {}, ''
for l in open(MH + '/3dobjs/base.obj'):
    p = l.split()
    if not p: continue
    if p[0] == 'v': V.append([float(x) for x in p[1:4]])
    elif p[0] == 'vt': T.append([float(x) for x in p[1:3]])
    elif p[0] == 'g': g = p[1]
    elif p[0] == 'f': groups.setdefault(g, []).append([[int(x) - 1 for x in q.split('/')[:2]] for q in p[1:]])
V, T = np.array(V, f32), np.array(T, f32)
print('base', V.shape, {k: len(v) for k, v in groups.items() if not k.startswith('joint')})

def target(path):
    d = np.zeros_like(V)
    for l in open(path):
        if l[0] == '#': continue
        p = l.split()
        if len(p) == 4: d[int(p[0])] = [float(x) for x in p[1:]]
    return d

TG = MH + '/targets/'
targets = []                                            # (name, deltas)
ages = ['baby', 'child', 'young', 'old']
for sex in ['female', 'male']:
    for age in ages:
        for race in ['caucasian', 'african', 'asian']:
            targets.append((f'race-{race}-{sex}-{age}', target(TG + f'macrodetails/{race}-{sex}-{age}.target')))
        for w in ['min', 'average', 'max']:
            targets.append((f'weight-{w}-{sex}-{age}', target(TG + f'macrodetails/universal-{sex}-{age}-averagemuscle-{w}weight.target')))
        targets.append((f'muscle-{sex}-{age}', target(TG + f'macrodetails/universal-{sex}-{age}-maxmuscle-averageweight.target')))
def many(names): return sum(target(TG + n + '.target') for n in names)
def both(n): return [n.replace('?', 'l'), n.replace('?', 'r')]
faces = [   # each is a pair: more, and less
    ('nose width', ['nose/nose-scale-horiz-incr'], ['nose/nose-scale-horiz-decr']),
    ('nose length', ['nose/nose-scale-vert-incr'], ['nose/nose-scale-vert-decr']),
    ('nose hump', ['nose/nose-hump-incr'], ['nose/nose-hump-decr']),
    ('nose point', ['nose/nose-point-up'], ['nose/nose-point-down']),
    ('nose size', ['nose/nose-volume-incr'], ['nose/nose-volume-decr']),
    ('mouth width', ['mouth/mouth-scale-horiz-incr'], ['mouth/mouth-scale-horiz-decr']),
    ('lips', ['mouth/mouth-upperlip-volume-incr', 'mouth/mouth-lowerlip-volume-incr'], ['mouth/mouth-upperlip-volume-decr', 'mouth/mouth-lowerlip-volume-decr']),
    ('cheekbones', both('cheek/?-cheek-bones-incr'), both('cheek/?-cheek-bones-decr')),
    ('cheeks', both('cheek/?-cheek-volume-incr'), both('cheek/?-cheek-volume-decr')),
    ('jaw', ['chin/chin-bones-incr', 'chin/chin-width-incr'], ['chin/chin-bones-decr', 'chin/chin-width-decr']),
    ('chin', ['chin/chin-height-incr', 'chin/chin-prominent-incr'], ['chin/chin-height-decr', 'chin/chin-prominent-decr']),
    ('eye size', both('eyes/?-eye-scale-incr'), both('eyes/?-eye-scale-decr')),
    ('eye tilt', both('eyes/?-eye-corner2-up'), both('eyes/?-eye-corner2-down')),
    ('eye spacing', both('eyes/?-eye-trans-out'), both('eyes/?-eye-trans-in')),
    ('face shape', ['head/head-round'], ['head/head-rectangular']),
    ('face shape 2', ['head/head-oval'], ['head/head-square']),
    ('head width', ['head/head-scale-horiz-incr'], ['head/head-scale-horiz-decr']),
    ('forehead', ['forehead/forehead-scale-vert-incr'], ['forehead/forehead-scale-vert-decr']),
    ('ears', both('ears/?-ear-scale-incr'), both('ears/?-ear-scale-decr')),
    ('neck', ['neck/neck-scale-horiz-incr'], ['neck/neck-scale-horiz-decr']),
]
for n, a, b in faces: targets.append((n + ' +', many(a))); targets.append((n + ' -', many(b)))
EX = 'expression/units/caucasian/'
targets.append(('smile', many([EX + 'mouth-corner-puller'])))
targets.append(('blink', many([EX + 'eye-left-closure', EX + 'eye-right-closure'])))
targets.append(('talk', many([EX + 'mouth-open']) * 0.55))
def of(*parts): return sum(target(TG + EX + n + '.target') * k for n, k in parts)
def sides(n, k): return [(n.replace('?', 'left'), k), (n.replace('?', 'right'), k)]
targets.append(('purse', of(('mouth-pursing', 0.8), ('mouth-open', 0.12))))
targets.append(('grin', of(('mouth-corner-puller', 1.45), ('mouth-parling', 0.45), ('mouth-open', 0.10), *sides('eye-?-slit', 0.30), *sides('nose-?-elevation', 0.12))))
targets.append(('cross', of(('mouth-depression', 0.7), *sides('eyebrows-?-down', 0.85), *sides('eye-?-slit', 0.18))))
targets.append(('brows', of(*sides('eyebrows-?-up', 0.9), *sides('eye-?-opened-up', 0.35))))
belly = [f for f in glob.glob(TG + 'stomach/*.target') if 'pregnant' in f and 'incr' in f]
print('pregnant', belly)
targets.append(('expecting', sum((target(f) for f in belly), np.zeros_like(V))))

# --- the skeleton, boiled down to what a walk needs ---------------------------
sk = json.load(open(MH + '/rigs/default.mhskel')); mw = json.load(open(MH + '/rigs/default_weights.mhw'))['weights']
def side(names): return [[n + s for n in names] for s in ('.L', '.R')]
bones = [('hips', 'spine05', -1, ['root', 'spine05', 'pelvis.L', 'pelvis.R']), ('waist', 'spine03', 0, ['spine04', 'spine03']), ('chest', 'spine02', 1, ['spine02', 'spine01', 'breast.L', 'breast.R']),
         ('neck', 'neck01', 2, ['neck01', 'neck02', 'neck03']), ('head', 'head', 3, ['head'])]
for s in ('.L', '.R'):
    b = len(bones)
    bones += [('clavicle' + s, 'clavicle' + s, 2, ['clavicle' + s, 'shoulder01' + s]), ('arm' + s, 'upperarm01' + s, b, ['upperarm01' + s, 'upperarm02' + s]), ('forearm' + s, 'lowerarm01' + s, b + 1, ['lowerarm01' + s, 'lowerarm02' + s]),
              ('hand' + s, 'wrist' + s, b + 2, ['wrist' + s] + [f'metacarpal{i}{s}' for i in range(1, 5)]), ('fingers' + s, 'finger3-1' + s, b + 3, [f'finger{i}-1{s}' for i in range(2, 6)]),
              ('tips' + s, 'finger3-2' + s, b + 4, [f'finger{i}-{k}{s}' for i in range(2, 6) for k in (2, 3)]), ('thumb' + s, 'finger1-1' + s, b + 3, [f'finger1-{k}{s}' for k in (1, 2, 3)]),
              ('thigh' + s, 'upperleg01' + s, 0, ['upperleg01' + s, 'upperleg02' + s]), ('shin' + s, 'lowerleg01' + s, b + 7, ['lowerleg01' + s, 'lowerleg02' + s]), ('foot' + s, 'foot' + s, b + 8, ['foot' + s]),
              ('toes' + s, 'toe1-1' + s, b + 9, [f'toe{i}-{k}{s}' for i in range(1, 6) for k in (1, 2, 3)])]
own = {m: i for i, b in enumerate(bones) for m in b[3]}
def owner(n):
    while n and n not in own: n = sk['bones'][n]['parent']
    return own.get(n, 0)
W = np.zeros((len(V), len(bones)), f32)
for n, l in mw.items():
    k = owner(n)
    for vi, w in l: W[int(vi), k] += w
print('unweighted', int((W.sum(1) == 0).sum()))
# Helpers (the shapes clothes hang from) borrow from the nearest bit of the body.
from scipy.spatial import cKDTree
bodyv = np.unique([q[0] for f in groups['body'] for q in f]); tree = cKDTree(V[bodyv])
none = np.where(W.sum(1) == 0)[0]
if len(none): W[none] = W[bodyv[tree.query(V[none])[1]]]
# A skirt hangs from the hips and is only nudged by the legs.
H = {b[0]: i for i, b in enumerate(bones)}
skirt = np.unique([q[0] for f in groups['helper-skirt'] for q in f])
hipY, kneeY = [np.mean(V[sk['joints'][sk['bones'][n]['head']], 1]) for n in ('upperleg01.L', 'lowerleg01.L')]
for v in skirt:
    t = np.clip((hipY - V[v, 1]) / (hipY - kneeY), 0, 1.6); r = np.clip(V[v, 0] / 0.9 * 0.5 + 0.5, 0, 1); leg = min(0.80, 0.70 * t)
    W[v] = 0; W[v, H['hips']] = 1 - leg; W[v, H['thigh.L']] = leg * r; W[v, H['thigh.R']] = leg * (1 - r)
W /= W.sum(1, keepdims=True)
def top4(w):
    i = np.argsort(-w, axis=1)[:, :4]; x = np.take_along_axis(w, i, 1); x /= x.sum(1, keepdims=True); q = np.round(x * 255).astype(int); q[:, 0] += 255 - q.sum(1); return i.astype(u8), q.astype(u8)
joints = []
for b in bones:
    names = [b[1]] if not b[1].startswith(('finger3', 'toe1')) else ([f'finger{i}{b[1][7:]}' for i in range(2, 6)] if 'finger' in b[1] else [f'toe{i}{b[1][4:]}' for i in range(1, 6)])
    joints.append(sorted({v for n in names for v in sk['joints'][sk['bones'][n]['head']]}))
crown = int(bodyv[np.argmax(V[bodyv, 1])]); sole = [int(bodyv[np.argmin(V[bodyv, 1])])]

# --- textures ----------------------------------------------------------------
layers, layer_names, lum = [], [], []
def linear(a): return np.power(a / 255.0, 2.2)
def add_layer(img, name, used=None):
    a = np.asarray(img.convert('RGBA')).copy(); layers.append(a); layer_names.append(name)
    m = a[..., 3] > 128
    if used is not None: m &= used
    c = a[m][:, :3] if m.any() else a.reshape(-1, 4)[:, :3]; lum.append(np.median(linear(c), axis=0)); return len(layers) - 1
def size(img, n=512): return img if img.size == (n, n) else img.resize((n, n), Image.LANCZOS)
def relief(folder, img):
    """Works the folds from the ambient and normal maps into the colour."""
    a = np.asarray(size(img).convert('RGBA')).astype(f32); k = np.ones((512, 512), f32)
    ao = glob.glob(folder + '/*_ao.png'); nm = glob.glob(folder + '/*_normal.png')
    if ao: k *= np.power(np.asarray(size(Image.open(ao[0])).convert('L')) / 255.0, 0.7)
    if nm: n = np.asarray(size(Image.open(nm[0])).convert('RGB')).astype(f32) / 127.5 - 1; k *= np.clip(0.80 + 0.20 * n[..., 2] + 0.22 * n[..., 1], 0.55, 1.25)
    a[..., :3] = np.clip(a[..., :3] * k[..., None], 0, 255); return Image.fromarray(a.astype(u8))
def patch(img, boxes, near):
    """Covers a badge with cloth copied from beside it."""
    a = np.asarray(img).copy()
    for (x0, y0, x1, y1), (dx, dy) in zip(boxes, near): a[y0:y1, x0:x1] = a[y0 + dy:y1 + dy, x0 + dx:x1 + dx]
    return Image.fromarray(a)

# --- parts -------------------------------------------------------------------
parts = []
def mesh_of(d):
    F, U = [], []; f = d['faces']; i = 0
    while i < len(f):
        t = f[i]; i += 1; n = 4 if t & 1 else 3; vs = f[i:i + n]; i += n
        if t & 2: i += 1
        uv = f[i:i + n] if t & 8 else [0] * n
        if t & 8: i += n
        if t & 16: i += 1
        if t & 32: i += n
        if t & 64: i += 1
        if t & 128: i += n
        for a in range(1, n - 1): F.append([vs[0], vs[a], vs[a + 1]]); U.append([uv[0], uv[a], uv[a + 1]])
    return np.array(F), np.array(U)
def simplify(pos, tri, count):
    idx = tri.reshape(-1).astype(np.uint32)
    if count * 3 >= len(idx): return idx
    dst = np.zeros_like(idx); n = mo.simplify(dst, idx, pos.astype(f32), target_index_count=count * 3, target_error=0.9); n = n[0] if isinstance(n, tuple) else n
    if n > count * 3 * 1.5:                       # torn into too many pieces to do nicely
        d2 = np.zeros_like(idx); m = mo.simplify_sloppy(d2, idx, pos.astype(f32), target_index_count=count * 3, target_error=1.0); m = m[0] if isinstance(m, tuple) else m
        if m > count: return d2[:m]
    return dst[:n]
def add(name, kind, F, U, uvs, ref, wt, off, layer, lods, slots=None, deletes=None, double=False):
    # Split where the texture is cut, so each corner has one place on it.
    key = F.reshape(-1).astype(np.int64) * 100000 + U.reshape(-1); uq, first, inv = np.unique(key, return_index=True, return_inverse=True)
    vi = F.reshape(-1)[first]; uv = uvs[U.reshape(-1)[first]].copy(); tri = inv.reshape(-1, 3)
    pos = (V[ref[vi]] * wt[vi][..., None]).sum(1) + off[vi]; L = []
    for c in lods:
        t = simplify(pos, tri, c) if c else np.zeros(0, np.uint32); L.append(t.astype(u16))
    used = np.unique(np.concatenate(L)); remap = np.zeros(len(vi), int); remap[used] = np.arange(len(used))
    # Points used by the coarsest first would help the cache; keep it simple.
    vi, uv = vi[used], uv[used]; L = [remap[t].astype(u16) for t in L]
    bw = (W[ref[vi]] * np.clip(wt[vi], 0, 1)[..., None]).sum(1); bw /= np.maximum(bw.sum(1, keepdims=True), 1e-6); bi, bq = top4(bw)
    parts.append(dict(name=name, kind=kind, layer=layer, ref=ref[vi].astype(u16), wt=np.round(np.clip(wt[vi], -3.9, 3.9) * 8000).astype(i16), off=np.round(np.clip(off[vi], -3.2, 3.2) * 10000).astype(i16),
                      uv=np.round(np.clip(np.stack([uv[:, 0], 1 - uv[:, 1]], 1), 0, 1) * 65535).astype(u16), bi=bi, bq=bq, slot=(slots[vi] if slots is not None else np.zeros(len(vi), u8)).astype(u8), lods=L, deletes=deletes if deletes is not None else np.zeros(0, u16), double=double))
    print(f'{name:22s} {kind} verts {len(vi):5d} tris', [len(t) // 3 for t in L], 'layer', layer)

ident = np.repeat(np.arange(len(V))[:, None], 3, 1); one = np.tile(np.array([1, 0, 0], f32), (len(V), 1)); zero = np.zeros_like(V)
def from_group(name):
    F, U = [], []
    for f in groups[name]:
        for a in range(1, len(f) - 1): F.append([f[0][0], f[a][0], f[a + 1][0]]); U.append([f[0][1], f[a][1], f[a + 1][1]])
    return np.array(F), np.array(U)
BODY, EYES, BROWS, LASHES, SUIT, SHOES, HAIR, HAT, SKIRT = range(9)
F, U = from_group('body')
add('body', BODY, F, U, T, ident, one, zero, 0, [11000, 3000, 520])

def smooth(img, name):
    """Keeps the head, hands and feet of a skin. Everywhere clothes go is made plain."""
    a = np.asarray(size(img).convert('RGB')).astype(f32); h = 512; keep = np.zeros((h, h), f32)
    keep[60:350, 385:512] = 1; keep[60:330, 318:512] = 1; keep[425:512, 0:425] = 1
    keep = np.asarray(Image.fromarray((keep * 255).astype(u8)).filter(ImageFilter.GaussianBlur(5))).astype(f32)[..., None] / 255
    tone = np.median(a[20:200, 90:300].reshape(-1, 3), axis=0); plain = np.asarray(Image.fromarray(np.clip(a, 0, 255).astype(u8)).filter(ImageFilter.GaussianBlur(26))).astype(f32); plain = tone * 0.75 + plain * 0.25
    return Image.fromarray(np.clip(a * keep + plain * (1 - keep), 0, 255).astype(u8))
skins = [(s, k, a, glob.glob(PK + f'/skins/*/textures/{a}_{k}_{s}_diffuse.png')[0]) for s in ('female', 'male') for k in ('lightskinned', 'darkskinned') for a in ('young', 'middleage', 'old')]
skins += [('female', 'light3', 'young', glob.glob(PK + '/skins/*/textures/young_lightskinned_female_diffuse3.png')[0]), ('male', 'light3', 'young', glob.glob(PK + '/skins/*/textures/young_lightskinned_male_diffuse3.png')[0])]
head_only = np.zeros((512, 512), bool); head_only[200:290, 430:480] = True
race = {'lightskinned': 'caucasian', 'darkskinned': 'african', 'light3': 'caucasian'}
for s, k, a, p in skins: p = f"{FULL}/skin_{a}_{race[k]}_{s}{'2' if k == 'light3' else ''}.jpg"; add_layer(smooth(Image.open(p), p), f'skin {s} {k} {a}', head_only)

def proxy(kind, folder, name, layer, lods, **kw):
    d = json.load(open(f'{PK}/proxies/{folder}/{name}/{name}.json')); F, U = mesh_of(d); ref = np.array(d['ref_vIdxs']); wt = np.array(d['weights'], f32); off = np.array(d['offsets'], f32); uvs = np.array(d['uvs'][0], f32).reshape(-1, 2)
    dels = np.array([i for i, x in enumerate(d['metadata']['deleteVerts'] or []) if x], u16)
    n = len(ref); pos = (V[ref] * wt[..., None]).sum(1) + off; slots = None
    if kind == SUIT:
        e = np.concatenate([F[:, [0, 1]], F[:, [1, 2]]]); nc, c = connected_components(coo_matrix((np.ones(len(e)), (e[:, 0], e[:, 1])), (n, n)), directed=False); slots = np.ones(n, u8)
        for k in range(nc):
            y = pos[c == k, 1]
            if y.min() < hipY - 1.3 and y.max() < hipY + 1.9: slots[c == k] = 2                     # trousers, shorts and skirts
        if nc == 1: slots[pos[:, 1] < hipY + 0.75] = 2                                                # one piece, belted in the middle
        if 'worksuit' in name: slots[:] = 2; slots[c == int(np.argmax([(c == k).sum() * (pos[c == k, 1].min() > hipY + 1) for k in range(nc)]))] = 1      # dungarees over a shirt
        print('   ', name, nc, 'pieces', [(int((c == k).sum()), round(float(pos[c == k, 1].min() - hipY), 1), round(float(pos[c == k, 1].max() - hipY), 1), int(slots[c == k][0])) for k in range(nc)][:10])
    add(name, kind, F, U, uvs, ref, wt, off, layer, lods, slots, dels, **kw)

def tex(folder, name, pick='diffuse'): return [x for x in sorted(glob.glob(f'{PK}/proxies/{folder}/{name}/textures/*')) if pick in x][0]
# Eyes: four colours on one sheet.
eye = Image.new('RGBA', (512, 512)); 
for i, n in enumerate(['brown', 'brownlight', 'green', 'blue']): eye.paste(Image.open(f'{PK}/proxies/eyes/Low-Poly/textures/{n}_eye.png').convert('RGBA').resize((256, 256), Image.LANCZOS), (i % 2 * 256, i // 2 * 256))
eyes = add_layer(eye, 'eyes'); proxy(EYES, 'eyes', 'Low-Poly', eyes, [600, 160, 0])
hairy = Image.new('RGBA', (512, 512)); brows = ['eyebrow001', 'eyebrow006', 'eyebrow010']
for i, n in enumerate(brows): hairy.paste(Image.open(tex('eyebrows', n, n)).convert('RGBA').resize((256, 256), Image.LANCZOS), (i % 2 * 256, i // 2 * 256))
hairy.paste(Image.open(tex('eyelashes', 'eyelashes02', 'eyelashes02')).convert('RGBA').resize((256, 256), Image.LANCZOS), (256, 256))
small = add_layer(hairy, 'brows and lashes')
for n in brows: proxy(BROWS, 'eyebrows', n, small, [400, 160, 0])
proxy(LASHES, 'eyelashes', 'eyelashes02', small, [400, 0, 0])

suits = {'female_casualsuit01': 1, 'female_casualsuit02': 1, 'female_elegantsuit01': 0, 'female_sportsuit01': 1, 'male_casualsuit01': 0, 'male_casualsuit02': 1, 'male_casualsuit03': 0, 'male_casualsuit04': 1, 'male_casualsuit05': 0, 'male_casualsuit06': 1, 'male_elegantsuit01': 0, 'male_worksuit01': 0}
badge = {'female_casualsuit01': [(385, 85, 455, 155)], 'female_casualsuit02': [(385, 85, 455, 155)], 'male_casualsuit02': [(272, 45, 345, 125)], 'male_casualsuit04': [(265, 50, 340, 130)], 'male_casualsuit06': [(195, 70, 330, 125), (90, 45, 140, 85)]}
copy = {'female_casualsuit01': [(-72, 0)], 'female_casualsuit02': [(-72, 0)], 'male_casualsuit02': [(0, 78)], 'male_casualsuit04': [(0, 82)], 'male_casualsuit06': [(0, 60), (0, 45)]}
for n in suits:
    img = size(Image.open(tex('clothes', n))).convert('RGBA')
    if n in badge: img = patch(img, badge[n], copy[n])
    k = add_layer(relief(f'{PK}/proxies/clothes/{n}/textures', img), n); proxy(SUIT, 'clothes', n, k, [5200, 1500, 330])
for n in ['shoes01', 'shoes02', 'shoes03', 'shoes04', 'shoes06']:
    k = add_layer(relief(f'{PK}/proxies/clothes/{n}/textures', Image.open(tex('clothes', n))), n); proxy(SHOES, 'clothes', n, k, [1500, 420, 90])
k = add_layer(size(Image.open(tex('clothes', 'fedora', 'texture_grey'))), 'fedora'); proxy(HAT, 'clothes', 'fedora', k, [900, 300, 60])
for n in ['afro01', 'bob01', 'bob02', 'Braid01', 'long01', 'ponytail01', 'short01', 'short02', 'short03', 'short04']:
    k = add_layer(size(Image.open(tex('hair', n))), n); proxy(HAIR, 'hair', n, k, [5200, 1800, 260], double=True)
# The skirt shape from the base mesh, for skirts, dresses and tunics.
F, U = from_group('helper-skirt'); cloth = np.asarray(layers[layer_names.index('male_casualsuit06')]); 
add('skirt', SKIRT, F, U, T, ident, one, zero, 255, [1200, 420, 90])

# --- squeeze the textures into blocks a graphics card reads directly ----------
def bc1(a):
    h, w = a.shape[:2]; b = a.reshape(h // 4, 4, w // 4, 4, 4).transpose(0, 2, 1, 3, 4).reshape(-1, 16, 4).astype(f32); c, op = b[..., :3], b[..., 3] > 110; n = len(b)
    any_clear = ~op.all(1); wgt = np.where(op, 1.0, 0.0)[..., None]; cnt = np.maximum(wgt.sum(1), 1); mean = (c * wgt).sum(1) / cnt; d = (c - mean[:, None]) * wgt
    cov = np.einsum('nij,nik->njk', d, d); ax = np.ones((n, 3), f32)
    for _ in range(6): ax = np.einsum('njk,nk->nj', cov, ax); ax /= np.maximum(np.linalg.norm(ax, axis=1, keepdims=True), 1e-6)
    pr = np.einsum('nij,nj->ni', d, ax); lo = np.where(op, pr, 1e9).min(1); hi = np.where(op, pr, -1e9).max(1); bad = ~op.any(1); lo[bad] = hi[bad] = 0; inset = (hi - lo) / 32
    def pack(x): x = np.clip(np.round(x / 255 * [31, 63, 31]), 0, [31, 63, 31]).astype(np.int64); return (x[:, 0] << 11) | (x[:, 1] << 5) | x[:, 2]
    def unpack(v): return np.stack([(v >> 11) * 255 / 31, ((v >> 5) & 63) * 255 / 63, (v & 31) * 255 / 31], 1)
    A, B = pack(mean + ax * (hi - inset)[:, None]), pack(mean + ax * (lo + inset)[:, None]); mx, mn = np.maximum(A, B), np.minimum(A, B); c0, c1 = np.where(any_clear, mn, mx), np.where(any_clear, mx, mn); p0, p1 = unpack(c0), unpack(c1)
    four = (c0 > c1); pal = np.stack([p0, p1, np.where(four[:, None], (2 * p0 + p1) / 3, (p0 + p1) / 2), np.where(four[:, None], (p0 + 2 * p1) / 3, 0)], 1); dist = ((c[:, :, None] - pal[:, None]) ** 2).sum(3); dist[~four, :, 3] = 1e12
    ix = dist.argmin(2); ix[~op] = 3; bits = (ix.astype(np.uint64) << (2 * np.arange(16, dtype=np.uint64))).sum(1).astype(np.uint32)
    o = np.zeros(n, dtype=[('a', '<u2'), ('b', '<u2'), ('i', '<u4')]); o['a'], o['b'], o['i'] = c0, c1, bits; return o.tobytes()
def spread(a):
    """Colour carries on past the edge of hair and cloth, so no halo shows in the distance."""
    a = a.astype(f32).copy(); m = (a[..., 3:] > 100).astype(f32); im = Image.fromarray((a[..., :3] * m).astype(u8)); mk = Image.fromarray((m[..., 0] * 255).astype(u8)); fill = np.zeros_like(a[..., :3]); left = np.ones(a.shape[:2], bool)
    for r in (2, 6, 18, 60):
        x = np.asarray(im.filter(ImageFilter.GaussianBlur(r))).astype(f32); y = np.asarray(mk.filter(ImageFilter.GaussianBlur(r))).astype(f32)[..., None] / 255; ok = (y[..., 0] > 0.02) & left; fill[ok] = (x / np.maximum(y, 1e-3))[ok]; left &= ~ok
    a[..., :3] = np.where(m > 0, a[..., :3], np.clip(fill, 0, 255)); return a.astype(u8)
blob = []
for a, n in zip(layers, layer_names):
    a = spread(a) if (a[..., 3] < 100).any() else a; img = Image.fromarray(a); out = b''; s = 512
    while s >= 4:
        m = np.asarray(img.resize((s, s), Image.BOX if s < 512 else Image.NEAREST)).copy()
        if s < 512 and (a[..., 3] < 100).any(): m[..., 3] = np.clip(m[..., 3].astype(int) * 1.5, 0, 255)      # or thin hair melts away
        out += bc1(m); s //= 2
    blob.append(out)

# --- the same faces, eyes and hair again, sharp enough to look someone in the eye --
HEAD = (0.630, 0.171, 1.0, 0.859)                      # the part of a skin that is the head
def full(n): return Image.open(f'{FULL}/{n}').convert('RGBA')
hi = []
race = {'lightskinned': 'caucasian', 'darkskinned': 'african', 'light3': 'caucasian'}
for s, k, a, p in skins: im = full(f"skin_{a}_{race[k]}_{s}{'2' if k == 'light3' else ''}.jpg"); hi.append(im.crop([int(v * 2048) for v in HEAD]).resize((1024, 1024), Image.LANCZOS))
sheet = Image.new('RGBA', (1024, 1024))
for i, n in enumerate(['brown', 'brownlight', 'green', 'blue']): sheet.paste(full(f'eyes_{n}.png').resize((512, 512), Image.LANCZOS), (i % 2 * 512, i // 2 * 512))
hi.append(sheet)
for n in ['afro01', 'bob01', 'bob02', 'braid01', 'long01', 'ponytail01', 'short01', 'short02', 'short03', 'short04']: hi.append(full(f'hair_{n}.png').resize((1024, 1024), Image.LANCZOS))
sharp = []
for i, im in enumerate(hi):
    a = np.asarray(im).copy(); thin = i > 14
    if thin: a = spread(a)
    img = Image.fromarray(a); out = b''; s = 1024
    while s >= 4:
        m = np.asarray(img if s == 1024 else img.resize((s, s), Image.BOX)).copy()
        if thin and s < 1024: m[..., 3] = np.clip(m[..., 3].astype(int) * 1.5, 0, 255)
        if not thin: m[..., 3] = 255
        out += bc1(m); s //= 2
    sharp.append(out)

# --- write it out ----------------------------------------------------------------
with open(OUT, 'wb') as o:
    w = lambda f, *x: o.write(struct.pack('<' + f, *x)); name = lambda s: (w('B', len(s)), o.write(s.encode()))
    o.write(b'PEOPLE02'); w('IIIII', len(V), len(targets), len(bones), len(parts), len(layers)); o.write(V.astype('<f4').tobytes())
    for n, d in targets:
        i = np.where(np.abs(d).max(1) > 0.0009)[0]; s = max(float(np.abs(d).max()), 1e-6) / 32000; name(n); w('If', len(i), s); o.write(i.astype('<u2').tobytes()); o.write(np.round(d[i] / s).astype('<i2').tobytes())
    for b, j in zip(bones, joints): name(b[0]); w('bB', b[2], len(j)); o.write(np.array(j, '<u2').tobytes())
    for p in parts:
        name(p['name']); w('BBBIIIII', p['kind'], p['layer'], int(p['double']), len(p['ref']), len(p['deletes']), *[len(t) for t in p['lods']])
        for k in ('ref', 'wt', 'off', 'uv', 'bi', 'bq', 'slot'): o.write(np.ascontiguousarray(p[k]).tobytes())
        for t in p['lods']: o.write(t.tobytes())
        o.write(p['deletes'].tobytes())
    for n, l in zip(layer_names, lum): name(n); w('fff', *[float(x) for x in l])
    w('I', len(blob[0])); [o.write(b) for b in blob]
    w('IIffff', len(sharp), len(sharp[0]), *HEAD); [o.write(b) for b in sharp]
print('wrote', OUT, os.path.getsize(OUT) / 1e6, 'MB,', len(layers), 'layers'); print(list(enumerate(layer_names)))
