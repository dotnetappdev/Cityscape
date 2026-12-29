#!/usr/bin/env python3
"""Makes people/cast.bin: whole photographed people, ready to be bent and dressed as they are.

  cast.py ROCKETBOX OUT [FILE NUMBER ...]

ROCKETBOX is a checkout of https://github.com/microsoft/Microsoft-Rocketbox (MIT
licence, see people/LICENCE.md). Needs `bpy`, `meshoptimizer`, `numpy`, `opencv`.
Each person keeps their own proportions: their joints are written out under the
names of the skeleton in people.bin, so every pose and recording fits them.
"""
import os, struct, sys
import bpy, cv2, meshoptimizer, numpy as np
from PIL import Image
f32 = np.float32; ROOT, OUT = sys.argv[1:3]; only = sys.argv[3:]
# name: woman, stage (0 toddler, 1 child, 2 teen, 3 adult, 4 elder), skin (0 fair, 1 olive, 2 dark), role
CAST = {
    'Adults/Female_Adult_01': (1, 3, 0, 'any'),
    'Adults/Female_Adult_02': (1, 3, 0, 'any'),
    'Adults/Female_Adult_04': (1, 3, 0, 'any'),
    'Adults/Female_Adult_07': (1, 3, 0, 'any'),
    'Adults/Female_Adult_08': (1, 3, 0, 'any'),
    'Adults/Female_Adult_13': (1, 3, 0, 'any'),
    'Adults/Female_Adult_15': (1, 3, 0, 'any'),
    'Adults/Female_Adult_17': (1, 3, 0, 'any'),
    'Adults/Female_Adult_03': (1, 3, 1, 'any'),
    'Adults/Female_Adult_05': (1, 3, 0, 'any'),
    'Adults/Female_Party_02': (1, 3, 1, 'any'),
    'Professions/Business_Female_01': (1, 3, 2, 'any'),
    'Professions/Business_Female_02': (1, 4, 0, 'any'),
    'Adults/Male_Adult_01': (0, 3, 0, 'any'),
    'Adults/Male_Adult_02': (0, 3, 0, 'any'),
    'Adults/Male_Adult_06': (0, 3, 0, 'any'),
    'Adults/Male_Adult_08': (0, 3, 0, 'any'),
    'Adults/Male_Adult_11': (0, 3, 0, 'any'),
    'Adults/Male_Adult_16': (0, 3, 0, 'any'),
    'Professions/Business_Male_02': (0, 3, 1, 'any'),
    'Professions/Business_Male_03': (0, 3, 0, 'any'),
    'Adults/Male_Adult_03': (0, 4, 0, 'any'),
    'Adults/Male_Adult_05': (0, 4, 0, 'any'),
    'Adults/Male_Adult_10': (0, 3, 1, 'any'),
    'Adults/Male_Adult_17': (0, 3, 1, 'any'),
    'Adults/Male_Adult_12': (0, 3, 2, 'any'),
    'Adults/Male_Adult_04': (0, 3, 2, 'any'),
    'Children/Female_Child_01': (1, 1, 0, 'any'),
    'Children/Male_Child_01': (0, 1, 0, 'any'),
    'Children/Male_Child_02': (0, 1, 2, 'any'),
    'Professions/Police_Male_03': (0, 3, 0, 'officer'),
    'Professions/Police_Male_07': (0, 3, 0, 'officer'),
    'Professions/Fire_Male_01': (0, 3, 0, 'firefighter'),
    'Professions/Fire_Male_03': (0, 3, 0, 'firefighter'),
    'Professions/Fire_Female_01': (1, 3, 0, 'firefighter'),
    'Professions/Medical_Female_03': (1, 3, 0, 'medic'),
    'Professions/Medical_Male_02': (0, 3, 0, 'medic'),
    'Professions/Construction_Male_05': (0, 3, 0, 'worker'),
    'Professions/Construction_Male_07': (0, 3, 0, 'worker'),
    'Professions/Construction_Female_01': (1, 3, 0, 'worker'),
    'Professions/Military_Male_02': (0, 3, 0, 'soldier'),
    'Professions/Military_Male_05': (0, 3, 0, 'soldier'),
    'Professions/Military_Female_01': (1, 3, 0, 'soldier'),
    'Professions/Police_Male_05': (0, 3, 0, 'sailor'),
    'Professions/Wood_Male_01': (0, 3, 1, 'farmer'),
    'Professions/Security_Female_01': (1, 3, 0, 'officer'), 'Professions/Sports_Male_02': (0, 3, 0, 'football'), 'Professions/Sports_Male_03': (0, 3, 2, 'football'), 'Professions/Sports_Male_04': (0, 3, 0, 'sport'), 'Professions/Sports_Female_02': (1, 3, 0, 'sport'),
    'Adults/Male_Adult_20': (0, 3, 0, 'any'), 'Adults/Female_Adult_14': (1, 3, 0, 'any'), 'Professions/Business_Female_03': (1, 4, 0, 'any'),
}
BONES = ['hips', 'waist', 'chest', 'neck', 'head'] + [b + s for s in ('.R', '.L') for b in ('clavicle', 'arm', 'forearm', 'hand', 'fingers', 'tips', 'thumb', 'thigh', 'shin', 'foot', 'toes')]
AT = {b: i for i, b in enumerate(BONES)}
def ours(name):
    """Which of our bones, and in what shares, follows one of theirs."""
    n = name.replace('Bip01 ', '')
    if n in ('Pelvis', 'Bip01'): return [('hips', 1)]
    if n == 'Spine': return [('waist', 1)]
    if n in ('Spine1', 'Spine2'): return [('chest', 1)]
    if n == 'Neck': return [('neck', 1)]
    if n[:2] in ('L ', 'R '):
        s, b = '.' + n[0], n[2:]
        if b.startswith('Finger0'): return [('thumb' + s, 1)]
        if b.startswith('Finger'): return [(('tips' if len(b) > 7 else 'fingers') + s, 1)]
        return [({'Clavicle': 'clavicle', 'UpperArm': 'arm', 'Forearm': 'forearm', 'Hand': 'hand', 'Thigh': 'thigh', 'Calf': 'shin', 'Foot': 'foot', 'Toe0': 'toes'}[b] + s, 1)]
    return [('head', 1)]
MOODS = [{'AK_09_EyeBlinkLeft': 1, 'AK_10_EyeBlinkRight': 1}, {'AA_VI_10_aa': 1}, {'AK_38_MouthPucker': 0.8}, {'AK_44_MouthSmileLeft': 0.75, 'AK_45_MouthSmileRight': 0.75, 'AK_07_CheekSquintLeft': 0.6, 'AK_08_CheekSquintRight': 0.6},
         {'AK_01_BrowDownLeft': 1, 'AK_02_BrowDownRight': 1, 'AK_30_MouthFrownLeft': 0.6, 'AK_31_MouthFrownRight': 0.6}, {'AK_03_BrowInnerUp': 1, 'AK_04_BrowOuterUpLeft': 0.8, 'AK_05_BrowOuterUpRight': 0.8}]

# --- squeeze pictures into blocks a graphics card reads directly --------------
def blocks(a): h, w = a.shape[:2]; return a.reshape(h // 4, 4, w // 4, 4, -1).transpose(0, 2, 1, 3, 4).reshape(-1, 16, a.shape[2] if a.ndim > 2 else 1).astype(f32)
def bc1(a):
    b = blocks(a); c, op = b[..., :3], b[..., 3] > 110; n = len(b); any_clear = ~op.all(1); wgt = np.where(op, 1.0, 0.0)[..., None]; cnt = np.maximum(wgt.sum(1), 1); mean = (c * wgt).sum(1) / cnt; d = (c - mean[:, None]) * wgt
    cov = np.einsum('nij,nik->njk', d, d); ax = np.ones((n, 3), f32)
    for _ in range(6): ax = np.einsum('njk,nk->nj', cov, ax); ax /= np.maximum(np.linalg.norm(ax, axis=1, keepdims=True), 1e-6)
    pr = np.einsum('nij,nj->ni', d, ax); lo = np.where(op, pr, 1e9).min(1); hi = np.where(op, pr, -1e9).max(1); bad = ~op.any(1); lo[bad] = hi[bad] = 0; inset = (hi - lo) / 32
    def pack(x): x = np.clip(np.round(x / 255 * [31, 63, 31]), 0, [31, 63, 31]).astype(np.int64); return (x[:, 0] << 11) | (x[:, 1] << 5) | x[:, 2]
    def unpack(v): return np.stack([(v >> 11) * 255 / 31, ((v >> 5) & 63) * 255 / 63, (v & 31) * 255 / 31], 1)
    A, B = pack(mean + ax * (hi - inset)[:, None]), pack(mean + ax * (lo + inset)[:, None]); mx, mn = np.maximum(A, B), np.minimum(A, B); c0, c1 = np.where(any_clear, mn, mx), np.where(any_clear, mx, mn); p0, p1 = unpack(c0), unpack(c1)
    four = (c0 > c1); pal = np.stack([p0, p1, np.where(four[:, None], (2 * p0 + p1) / 3, (p0 + p1) / 2), np.where(four[:, None], (p0 + 2 * p1) / 3, 0)], 1); dist = ((c[:, :, None] - pal[:, None]) ** 2).sum(3); dist[~four, :, 3] = 1e12
    ix = dist.argmin(2); ix[~op] = 3; bits = (ix.astype(np.uint64) << (2 * np.arange(16, dtype=np.uint64))).sum(1).astype(np.uint32); o = np.zeros(n, dtype=[('a', '<u2'), ('b', '<u2'), ('i', '<u4')]); o['a'], o['b'], o['i'] = c0, c1, bits; return o.tobytes()
def bc4(a):
    b = blocks(a)[..., 0]; hi, lo = np.ceil(b.max(1)), np.floor(b.min(1)); flat = hi <= lo; hi = np.where(flat, np.minimum(lo + 1, 255), hi); lo = np.where(flat & (lo >= 255), 254, lo)
    k = np.clip(np.round((hi[:, None] - b) / (hi - lo)[:, None] * 7), 0, 7).astype(np.uint64); ix = np.where(k == 0, 0, np.where(k == 7, 1, k + 1)).astype(np.uint64); bits = (ix << (3 * np.arange(16, dtype=np.uint64))).sum(1)
    return (hi.astype(np.uint64) | lo.astype(np.uint64) << np.uint64(8) | bits << np.uint64(16)).astype('<u8')
def colour(a, size=1024):
    out = b''; s = size; a = a if a.shape[:2] == (s, s) else cv2.resize(a, (s, s), interpolation=cv2.INTER_AREA); thin = (a[..., 3] < 100).any(); at = a.astype(f32)
    while s >= 4:
        m = np.clip(at, 0, 255).copy()
        if thin and s < size: m[..., 3] = np.clip(m[..., 3] * 1.5, 0, 255)          # or thin hair melts away
        out += bc1(m); s //= 2; at = cv2.resize(at, (s, s), interpolation=cv2.INTER_AREA) if s >= 4 else at
    return out
def normals(a):
    out = b''; s = 1024; at = a.astype(f32)
    while s >= 4: out += np.stack([bc4(at[..., 0]), bc4(at[..., 1])], 1).tobytes(); s //= 2; at = cv2.resize(at, (s, s), interpolation=cv2.INTER_AREA) if s >= 4 else at
    return out
def picture(path): return np.asarray(Image.open(path).convert('RGBA'))
def spread(a):
    """Colour carries on past the edge of hair, so no halo shows."""
    a = a.astype(f32); m = (a[..., 3:] > 100).astype(f32); fill = np.zeros_like(a[..., :3]); left = np.ones(a.shape[:2], bool)
    for r in (3, 9, 30): x, y = cv2.GaussianBlur(a[..., :3] * m, (0, 0), r), cv2.GaussianBlur(m, (0, 0), r)[..., None]; ok = (y[..., 0] > 0.02) & left; fill[ok] = (x / np.maximum(y, 1e-3))[ok]; left &= ~ok
    a[..., :3] = np.where(m > 0, a[..., :3], fill); return a
def police(a, corners, down=False):
    """Changes the word in a printed badge. `corners` go round it from the top left as it is read."""
    a = a.astype(np.uint8).copy(); q = np.array(corners, f32); hole = np.zeros(a.shape[:2], np.uint8); mid = q.mean(0); cv2.fillConvexPoly(hole, np.round(mid + (q - mid) * 1.06).astype(np.int32), 255)
    a[..., :3] = cv2.inpaint(a[..., :3].copy(), hole, 5, cv2.INPAINT_TELEA); W, H = 600, 160; tag = np.zeros((H, W), np.uint8); cv2.rectangle(tag, (6, 6), (W - 7, H - 7), 255, 7)
    size, _ = cv2.getTextSize('POLICE', cv2.FONT_HERSHEY_DUPLEX, 4, 18); word = np.zeros((size[1] + 40, size[0] + 40), np.uint8); cv2.putText(word, 'POLICE', (20, size[1] + 18), cv2.FONT_HERSHEY_DUPLEX, 4, 255, 18, cv2.LINE_AA); tag[24:H - 24, 40:W - 40] = np.maximum(tag[24:H - 24, 40:W - 40], cv2.resize(word, (W - 80, H - 48), interpolation=cv2.INTER_AREA))
    turn = cv2.getPerspectiveTransform(np.array([[0, 0], [W, 0], [W, H], [0, H]], f32), q); on = cv2.warpPerspective(tag, turn, (a.shape[1], a.shape[0]), flags=cv2.INTER_AREA)[..., None].astype(f32) / 255; a[..., :3] = (a[..., :3] * (1 - on) + 225 * on).astype(np.uint8); return a
def linear(c): return np.power(np.asarray(c, f32) / 255, 2.2)

def person(name):
    folder = f'{ROOT}/Assets/Avatars/{name}'; base = name.split('/')[1]; tex = f'{folder}/Textures'; bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=f'{folder}/Export/{base}_facial.fbx'); arm = next(o for o in bpy.data.objects if o.type == 'ARMATURE'); obj = max((o for o in bpy.data.objects if o.type == 'MESH'), key=lambda o: len(o.data.vertices)); me = obj.data
    turn = lambda p: np.stack([p[:, 0], p[:, 2], -p[:, 1]], 1) * 10                      # metres, up is z -> tenths of a metre, up is y, facing +z
    M = np.array(obj.matrix_world, f32); N = len(me.vertices); buf = np.empty(N * 3, f32); me.vertices.foreach_get('co', buf); P = turn(buf.reshape(-1, 3) @ M[:3, :3].T + M[:3, 3])
    J = np.zeros((len(BONES), 3), f32); heads = {b.name.replace('Bip01 ', ''): turn(np.array([arm.matrix_world @ b.head_local], f32))[0] for b in arm.data.bones}
    for o, t in {'hips': 'Pelvis', 'waist': 'Spine', 'chest': 'Spine1', 'neck': 'Neck', 'head': 'Head'}.items(): J[AT[o]] = heads[t]
    for s in 'RL':
        for o, t in {'clavicle': 'Clavicle', 'arm': 'UpperArm', 'forearm': 'Forearm', 'hand': 'Hand', 'thigh': 'Thigh', 'shin': 'Calf', 'foot': 'Foot', 'toes': 'Toe0'}.items(): J[AT[f'{o}.{s}']] = heads[f'{s} {t}']
        J[AT[f'fingers.{s}']] = np.mean([heads[f'{s} Finger{k}'] for k in (1, 2, 3, 4) if f'{s} Finger{k}' in heads], 0); J[AT[f'tips.{s}']] = np.mean([heads[f'{s} Finger{k}1'] for k in (1, 2, 3, 4) if f'{s} Finger{k}1' in heads], 0); J[AT[f'thumb.{s}']] = heads[f'{s} Finger01']
    W = np.zeros((N, len(BONES)), f32); eye = np.zeros(N, np.uint8); groups = [g.name for g in obj.vertex_groups]
    for v in me.vertices:
        for g in v.groups:
            n = groups[g.group]
            if n.endswith('REye'): eye[v.index] = 1 if g.weight > 0.5 else eye[v.index]
            if n.endswith('LEye'): eye[v.index] = 2 if g.weight > 0.5 else eye[v.index]
            if n.startswith('Bip01'):
                for o, k in ours(n): W[v.index, AT[o]] += g.weight * k
    top = np.argsort(-W, 1)[:, :4]; share = np.take_along_axis(W, top, 1); share /= np.maximum(share.sum(1, keepdims=True), 1e-6); q = np.round(share * 255).astype(int); q[:, 0] += 255 - q.sum(1)
    keys = {k.name: k for k in me.shape_keys.key_blocks}; rest = np.empty(N * 3, f32); keys['Basis'].data.foreach_get('co', rest); moods = []
    for mix in MOODS:
        d = np.zeros(N * 3, f32)
        for k, w in mix.items():
            if k not in keys: print('  no', k); continue
            b = np.empty(N * 3, f32); keys[k].data.foreach_get('co', b); d += (b - rest) * w
        moods.append(turn(d.reshape(-1, 3) @ M[:3, :3].T))
    # One corner for each point, normal and place in a picture.
    me.calc_loop_triangles(); T = np.array([t.loops for t in me.loop_triangles]); mat = np.array([t.material_index for t in me.loop_triangles]); L = len(me.loops); lv = np.empty(L, np.int32); me.loops.foreach_get('vertex_index', lv)
    uv = np.empty(L * 2, f32); me.uv_layers[0].data.foreach_get('uv', uv); uv = uv.reshape(-1, 2); uv[:, 1] = 1 - uv[:, 1]
    names = [m.name.split('.')[0] for m in me.materials]; print(name, names, N, len(T)); files = sorted(os.listdir(tex)); file = lambda n, what: next((picture(f'{tex}/{f}') for f in files if f.lower().startswith(f'{n.lower().replace("equpiment", "equipment")}_{what}') and f.lower().endswith('.tga')), None)
    sort = lambda n: 0 if 'head' in n.lower() else 1 if 'body' in n.lower() else 2; use = sorted({int(m) for m in mat}); extra = [m for m in use if sort(names[m]) == 2 and 'pistol' not in names[m].lower() and 'gun' not in names[m].lower()]
    for m in extra: print('  also', names[m]) if file(names[m], 'color') is not None else print('  no picture for', names[m], [f for f in files if 'color' in f.lower()])
    extra = [m for m in extra if file(names[m], 'color') is not None]
    keep = np.isin(mat, extra + [m for m in use if sort(names[m]) < 2]); T, mat = T[keep], mat[keep]; tile = np.floor(uv[T].mean(1)); shift = np.zeros_like(uv); shift[T.reshape(-1)] = np.repeat(tile, 3, 0); uv = uv - shift; uv = np.clip(uv, 0, 1);
    spare = [spread(file(names[m], 'color')) for m in extra]
    if base == 'Security_Female_01': spare = [police(s, [(1093, 779), (1368, 779), (1368, 845), (1093, 845)]) if names[m].lower().endswith('hat') else s for s, m in zip(spare, extra)]
    # Hair, helmets and belts share a sheet, in quarters if there is more than one of them.
    if len(spare) > 1:
        sheet = np.zeros((2048, 2048, 4), f32)
        for at4, m in enumerate(extra[:4]): sheet[at4 // 2 * 1024:at4 // 2 * 1024 + 1024, at4 % 2 * 1024:at4 % 2 * 1024 + 1024] = cv2.resize(spare[at4], (1024, 1024), interpolation=cv2.INTER_AREA); l = np.unique(T[mat == m]); uv[l] = uv[l] * 0.499 + [at4 % 2 * 0.5 + 0.0005, at4 // 2 * 0.5 + 0.0005]
        spare = [sheet]
    head, body, hn, bn = [file(next(names[m] for m in use if sort(names[m]) == k), w) for k, w in ((0, 'color'), (1, 'color'), (0, 'normal'), (1, 'normal'))]
    # Smooth across the cuts in the pictures; the lie of the cloth is in the normal pictures.
    A = P[lv[T]]; fn = np.cross(A[:, 1] - A[:, 0], A[:, 2] - A[:, 0]); key = np.round(P * 200).astype(np.int64); _, weld = np.unique(key, axis=0, return_inverse=True); weld = weld.ravel(); acc = np.zeros((weld.max() + 1, 3), f32)
    for k in range(3): np.add.at(acc, weld[lv[T[:, k]]], fn)
    vn = acc[weld]; vn /= np.maximum(np.linalg.norm(vn, axis=1, keepdims=True), 1e-9)
    kind = np.array([sort(n) for n in names])[mat]; corner = np.column_stack([lv[T].reshape(-1), np.repeat(kind, 3), np.round(uv[T.reshape(-1)] * 8192).astype(int)]); uniq, first, back = np.unique(corner, axis=0, return_index=True, return_inverse=True); tris = back.reshape(-1, 3); at = uniq[:, 0]
    U = np.clip(np.round((uv[T.reshape(-1)[first]] % 1.0000001) * 65535), 0, 65535).astype('<u2'); K = uniq[:, 1].astype(np.uint8)
    if base == 'Security_Female_01':                                      # a plain black uniform; the back of it is upside down
        body = police(body, [(1159, 550), (886, 545), (886, 480), (1159, 486)]); body = police(body, [(790, 969), (877, 989), (875, 1010), (785, 987)])
    # Bare arms and legs shine as skin does, not as cloth: those as near as anything to the colour of the face.
    h, w = head.shape[:2]; tone = np.median(linear(head[int(h * .30):int(h * .40), int(w * .36):int(w * .42), :3]).reshape(-1, 3), 0); print('  skin', np.round(tone, 3)); head, body = head.astype(f32), body.astype(f32)
    # Some were photographed under yellow lamps. Real skin has a little over half as much blue in it as green, whoever it is.
    gain = np.clip(tone[1] / 1.75 / max(tone[2], 1e-3), 1.0, 1.6); lift = gain ** (1 / 2.2); near = body[..., :3]; near = cv2.resize(near, (512, 512), interpolation=cv2.INTER_AREA); near = linear(near); chroma = near / np.maximum(near.sum(2, keepdims=True), 1e-4); own = tone / tone.sum(); lum = near.sum(2) / tone.sum(); isskin = (np.abs(chroma - own).max(2) < 0.055) & (lum > 0.45) & (lum < 2.0)
    soft = cv2.resize(cv2.GaussianBlur(isskin.astype(f32), (0, 0), 1.5), (body.shape[1], body.shape[0])); body[..., 2] *= 1 + (lift - 1) * soft; head[..., 2] *= lift; np.clip(body, 0, 255, body); np.clip(head, 0, 255, head)
    limb = np.isin(top[:, 0], [AT[b + s] for s in ('.R', '.L') for b in ('arm', 'forearm', 'hand', 'fingers', 'tips', 'thumb', 'thigh', 'shin', 'foot', 'toes')]) | (top[:, 0] == AT['neck']); pick = isskin[np.clip(U[:, 1].astype(int) * 512 // 65536, 0, 511), np.clip(U[:, 0].astype(int) * 512 // 65536, 0, 511)]; K[(K == 1) & pick & limb[at]] = 3
    V = P[at]; order = tris.astype(np.uint32); lods = [order]
    for keep in (0.42, 0.13):
        out = np.zeros(order.size, np.uint32); n = meshoptimizer.simplify(out, order.reshape(-1), V.astype(f32), target_index_count=int(order.size * keep) // 3 * 3, target_error=0.08); lods.append(out[:n].reshape(-1, 3)); print('  cut to', n // 3)
    woman, stage, skin, role = CAST[name]; o = struct.pack('<B', len(base)) + base.encode() + struct.pack('<3B', woman, stage, skin) + struct.pack('<B', len(role)) + role.encode()
    eyes = [heads.get('REye', J[AT['head']]), heads.get('LEye', J[AT['head']])]; o += J.astype('<f4').tobytes() + np.array(eyes, '<f4').tobytes() + struct.pack('<2f', P[:, 1].min(), P[:, 1].max()) + struct.pack('<4I', len(at), *[l.size for l in lods])
    o += V.astype('<f4').tobytes() + np.round(vn[at] * 127).astype('i1').tobytes() + U.tobytes() + K.tobytes() + eye[at].tobytes() + top[at].astype(np.uint8).tobytes() + q[at].astype(np.uint8).tobytes(); assert len(at) < 65536
    for l in lods: o += l.astype('<u2').tobytes()
    for d in moods: d = d[at]; hit = np.nonzero(np.abs(d).max(1) > 0.002)[0]; o += struct.pack('<I', len(hit)) + hit.astype('<u2').tobytes() + d[hit].astype('<f4').tobytes()
    face = head[int(h * .05):int(h * .55), int(w * .25):int(w * .75)]; none = np.zeros((1024, 1024, 4), np.uint8); fit = lambda a, x, y: cv2.resize(a, (x, y), interpolation=cv2.INTER_AREA)
    pics = [colour(p) for p in (head, body, spare[0] if spare else none, face)]; flat = np.full((1024, 512, 2), 127.5, f32); two = [fit(x[..., :2], 512, 1024) if x is not None else flat for x in (hn, bn)]; return o, pics, normals(np.concatenate(two, 1))

names = list(CAST); STARTS = [0, 16, 32, 45, len(names)]              # who is in which file: none may pass 100 MB, and a file already sent out is best left alone
for part, (a, b) in enumerate(zip(STARTS, STARTS[1:])):
    if only and str(part + 1) not in only: continue                      # `cast.py ROCKETBOX OUT 4` makes the fourth alone
    made = [person(n) for n in names[a:b]]; out = OUT if not part else OUT.replace('.bin', f'{part + 1}.bin'); assert all(len(q) == 699048 for _, p, _ in made for q in p)
    with open(out, 'wb') as f:
        f.write(b'CAST0001' + struct.pack('<4I', len(made), len(BONES), len(made[0][1][0]), len(made[0][2])))
        for b in BONES: f.write(struct.pack('<B', len(b)) + b.encode())
        for o, _, _ in made: f.write(o)
        for _, p, _ in made: f.write(b''.join(p))
        for _, _, n in made: f.write(n)
    print(out, os.path.getsize(out) >> 20, 'MB', flush=True)
