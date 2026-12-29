#!/usr/bin/env python3
"""Recorded movement for the people.

Reads recordings from the Carnegie Mellon motion capture library (mocap.cs.cmu.edu,
in Bruce Hahne's BVH conversion) and writes people/motion.bin: strides cut to one
clean cycle, and stretches of standing about and talking that run round in a loop.

    motion.py FOLDER_OF_BVH OUT [--list]

Every bone is kept as how far it has turned, in the world, from standing with the
arms straight out. The game fits that to whoever is moving.
"""
import os, struct, sys
import numpy as np

BONES = ['hips', 'waist', 'chest', 'neck', 'head', 'clavicle.R', 'arm.R', 'forearm.R', 'hand.R', 'thigh.R', 'shin.R', 'foot.R', 'toes.R',
         'clavicle.L', 'arm.L', 'forearm.L', 'hand.L', 'thigh.L', 'shin.L', 'foot.L', 'toes.L']
FROM = dict(hips='Hips', waist='Spine', chest='Spine1', neck='Neck1', head='Head', clavicle='Shoulder', arm='Arm', forearm='ForeArm', hand='Hand', thigh='UpLeg', shin='Leg', foot='Foot', toes='ToeBase')
def source(b):
    n, _, s = b.partition('.'); return ({'R': 'Right', 'L': 'Left'}[s] if s else '') + FROM[n]

def rot(axis, deg):
    a = np.radians(deg); c, s = np.cos(a), np.sin(a); o, z = np.ones_like(a), np.zeros_like(a)
    m = {'X': [[o, z, z], [z, c, -s], [z, s, c]], 'Y': [[c, z, s], [z, o, z], [-s, z, c]], 'Z': [[c, -s, z], [s, c, z], [z, z, o]]}[axis]
    return np.stack([np.stack(r, -1) for r in m], -2)

def read(path):
    names, parent, off, chan = [], [], [], []; stack = []; lines = iter(open(path, errors='ignore')); end = False
    for l in lines:
        w = l.split()
        if not w: continue
        if w[0] in ('ROOT', 'JOINT'): names.append(w[1]); parent.append(stack[-1] if stack else -1); off.append(None); chan.append([]); cur = len(names) - 1
        elif w[0] == 'End': end = True
        elif w[0] == '{': stack.append(-9 if end else cur)
        elif w[0] == '}':
            if stack.pop() == -9: end = False
        elif w[0] == 'OFFSET' and not end: off[cur] = [float(x) for x in w[1:4]]
        elif w[0] == 'CHANNELS': chan[cur] = w[2:]
        elif w[0] == 'MOTION': break
    n = int(next(lines).split()[1]); dt = float(next(lines).split()[2]); data = np.array([[float(x) for x in l.split()] for l in lines if l.strip()]); at = 0; G, P = {}, {}
    for j, name in enumerate(names):
        R = np.broadcast_to(np.eye(3), (len(data), 3, 3)); T = np.broadcast_to(np.array(off[j]), (len(data), 3)).copy()
        for c in chan[j]:
            v = data[:, at]; at += 1
            if c.endswith('position'): T[:, 'XYZ'.index(c[0])] = v
            else: R = R @ rot(c[0], v)
        if parent[j] < 0: G[name], P[name] = R, T
        else: q = names[parent[j]]; G[name] = G[q] @ R; P[name] = P[q] + np.einsum('nij,nj->ni', G[q], T)
    return G, P, 1.0 / dt

def quat(m):
    # Largest-term form, for safety.
    t = np.stack([1 + m[:, 0, 0] + m[:, 1, 1] + m[:, 2, 2], 1 + m[:, 0, 0] - m[:, 1, 1] - m[:, 2, 2], 1 - m[:, 0, 0] + m[:, 1, 1] - m[:, 2, 2], 1 - m[:, 0, 0] - m[:, 1, 1] + m[:, 2, 2]], 1)
    k = t.argmax(1); a, b, c = m[:, 2, 1], m[:, 0, 2], m[:, 1, 0]; d, e, f = m[:, 1, 2], m[:, 2, 0], m[:, 0, 1]
    q = np.stack([np.stack([t[:, 0], a - d, b - e, c - f], 1), np.stack([a - d, t[:, 1], c + f, b + e], 1), np.stack([b - e, c + f, t[:, 2], a + d], 1), np.stack([c - f, b + e, a + d, t[:, 3]], 1)], 1)[np.arange(len(m)), k]
    q /= np.linalg.norm(q, axis=1, keepdims=True)
    for i in range(1, len(q)):
        if (q[i] * q[i - 1]).sum() < 0: q[i] = -q[i]
    return q
def mul(a, b):
    w, x, y, z = np.moveaxis(a, -1, 0); W, X, Y, Z = np.moveaxis(b, -1, 0)
    return np.stack([w * W - x * X - y * Y - z * Z, w * X + x * W + y * Z - z * Y, w * Y - x * Z + y * W + z * X, w * Z + x * Y - y * X + z * W], -1)
def inv(q): return q * np.array([1, -1, -1, -1])
def mix(a, b, u):
    u = np.asarray(u)[..., None]; s = np.sign((a * b).sum(-1, keepdims=True)); s[s == 0] = 1; q = a * (1 - u) + b * s * u; return q / np.linalg.norm(q, axis=-1, keepdims=True)
def yawed(q, a):
    h = np.array([np.cos(a / 2), 0, np.sin(a / 2), 0]); return mul(np.broadcast_to(h, q.shape), q)

class Take:
    def __init__(s, path):
        G, P, s.fps = read(path); s.leg = np.linalg.norm(P['RightLeg'][0] - P['RightUpLeg'][0]) + np.linalg.norm(P['RightFoot'][0] - P['RightLeg'][0])
        # The conversion turned the neck and head to look level in its first frame; that is where we measure from too.
        s.q = np.stack([quat(G[source(b)][1:] @ G[source(b)][0].T) for b in BONES], 1); s.hip = P['Hips'][1:]; s.mid = (P['RightUpLeg'][1:] + P['LeftUpLeg'][1:]) / 2
        s.foot = [P['RightFoot'][1:], P['LeftFoot'][1:]]; s.toe = [P['RightToeBase'][1:], P['LeftToeBase'][1:]]; low = np.minimum(np.minimum(s.foot[0][:, 1] - 0.09 * s.leg, s.foot[1][:, 1] - 0.09 * s.leg), np.minimum(s.toe[0][:, 1], s.toe[1][:, 1]) - 0.0 * s.leg); s.low = low - np.percentile(low, 3); s.n = len(s.hip)
    def at(s, t):
        i = np.clip(np.floor(t).astype(int), 0, s.n - 2); u = np.clip(t - i, 0, 1); lin = lambda a: a[i] * (1 - u)[:, None] + a[i + 1] * u[:, None]
        return mix(s.q[i], s.q[i + 1], np.repeat(u[:, None], len(BONES), 1)), lin(s.mid), s.low[i] * (1 - u) + s.low[i + 1] * u

def level(q):
    """Markers on the head were not all put on straight: on average, a head looks ahead and is upright."""
    q = q.copy()
    for b, keep in ((BONES.index('head'), 0.0), (BONES.index('neck'), 0.35)):
        m = q[:, b] * np.sign((q[:, b] * q[:1, b]).sum(1, keepdims=True)); m = m.mean(0); m /= np.linalg.norm(m); m = mix(np.array([[1.0, 0, 0, 0]]), m[None], np.array([1 - keep])); q[:, b] = mul(q[:, b], np.broadcast_to(inv(m), q[:, b].shape))
    return q

def smooth(x, n): k = np.hanning(n + 2)[1:-1]; k /= k.sum(); return np.convolve(np.pad(x, n // 2, mode='edge'), k, 'same')[n // 2:len(x) + n // 2]

def cycle(take, frames=32):
    """The best single stride: right heel to right heel, straight, and ending as it began."""
    v = np.gradient(np.stack([smooth(take.mid[:, k], int(take.fps * 0.5)) for k in (0, 2)], 1), axis=0) * take.fps; way = np.arctan2(v[:, 0], v[:, 1]); d = take.foot[0] - take.foot[1]; f = d[:, 0] * np.sin(way) + d[:, 2] * np.cos(way); f = smooth(f, 9)
    peak = [i for i in range(3, take.n - 3) if f[i] == f[max(0, i - 25):i + 26].max() and f[i] > 0.25 * take.leg]; best = None
    for a, b in zip(peak, peak[1:]):
        t = (b - a) / take.fps
        if not 0.45 < t < 1.9: continue
        go = take.mid[b] - take.mid[a]; go[1] = 0; far = np.linalg.norm(go) / take.leg
        if far < 0.7: continue
        yaw = np.arctan2(go[0], go[2]); bend = np.abs(np.angle(np.exp(1j * (way[a:b] - yaw)))).max(); shut = np.arccos(np.clip(np.abs((take.q[a] * take.q[b]).sum(1)), 0, 1)).sum() * 2; other = np.argmin(f[a:b]) / (b - a)
        score = shut + bend * 2 + abs(other - 0.5) * 6
        if best is None or score < best[0]: best = (score, a, b, yaw, far, t, shut, bend, other)
    if not best: return None
    score, a, b, yaw, far, t, shut, bend, other = best; u = np.arange(frames) / frames; q, mid, low = take.at(a + u * (b - a)); end = take.q[b]; start = take.q[a]
    gap = mul(inv(end), start); one = np.zeros_like(gap); one[:, 0] = 1
    q = np.stack([mul(q[i], mix(one, gap, np.full(len(BONES), u[i]))) for i in range(frames)]); q = level(yawed(q, -yaw))
    go = (take.mid[b] - take.mid[a]); m = mid - take.mid[a] - go[None] * u[:, None]; m[:, 1] = mid[:, 1] - go[1] * u; c, s = np.cos(-yaw), np.sin(-yaw); hip = np.stack([m[:, 0] * c + m[:, 2] * s, m[:, 1], -m[:, 0] * s + m[:, 2] * c], 1); hip -= hip.mean(0)
    return dict(q=q, hip=hip / take.leg, air=np.maximum(0, low - low.min()) / take.leg, rate=frames / t, stride=far, note=f'{t:.2f}s stride {far:.2f} legs, gap {np.degrees(shut) / len(BONES):.1f} deg a bone, bend {np.degrees(bend):.0f}, half {other:.2f}, air {(low.max() - low.min()) / take.leg:.3f}')

def loop(take, seconds, rate=20, start=None, fade=1.2):
    """The stillest stretch of standing, brought round to meet itself."""
    W, F = int(seconds * take.fps), int(fade * take.fps); W = min(W, take.n - F - 2)
    if W < 2.5 * take.fps: return None
    step = int(take.fps / 4); best = None; feet = [np.stack([smooth(x[:, k], 25) for k in (0, 2)], 1) for x in take.foot]
    for a in ([F + int(start * take.fps)] if start is not None else range(F, take.n - W, step)):
        move = sum(np.linalg.norm(np.ptp(x[a - F:a + W], axis=0)) for x in feet) / take.leg; turn = np.arccos(np.clip(np.abs((take.q[a] * take.q[a + W - 1]).sum(1)), 0, 1)).mean()
        if best is None or move + turn * 0.3 < best[0]: best = (move + turn * 0.3, a, move)
    _, a, move = best; n = int(W / take.fps * rate); t = a + np.arange(n) * take.fps / rate; q, mid, low = take.at(t); q0, mid0, _ = take.at(t - W); u = np.clip((np.arange(n) - (n - fade * rate)) / (fade * rate), 0, 1); u = u * u * (3 - 2 * u)
    q = mix(q, q0, np.repeat(u[:, None], len(BONES), 1)); mid = mid * (1 - u[:, None]) + mid0 * u[:, None]
    # Facing: the way the feet and hips point, on average.
    h = q[:, 0]; ahead = np.stack([2 * (h[:, 1] * h[:, 3] + h[:, 0] * h[:, 2]), 1 - 2 * (h[:, 1] ** 2 + h[:, 2] ** 2)], 1).mean(0); yaw = np.arctan2(ahead[0], ahead[1]); q = level(yawed(q, -yaw)); m = mid - mid.mean(0)
    for b in (BONES.index('head'), BONES.index('neck')): q[:, b] = mix(np.array([[1.0, 0, 0, 0]] * n), q[:, b], np.full(n, 0.6))      # a head that lolls about looks odd on somebody waiting
    c, s = np.cos(-yaw), np.sin(-yaw)
    return dict(q=q, hip=np.stack([m[:, 0] * c + m[:, 2] * s, m[:, 1], -m[:, 0] * s + m[:, 2] * c], 1) / take.leg, air=np.zeros(n), rate=rate, stride=0.0, note=f'{n / rate:.1f}s from {a / take.fps:.1f}s of {take.n / take.fps:.0f}, feet move {move:.2f} legs')

if __name__ == '__main__':
    folder = sys.argv[1]
    if '--list' in sys.argv:
        for f in sorted(os.listdir(folder)):
            try:
                t = Take(os.path.join(folder, f)); c = cycle(t); l = loop(t, 8); print(f[:-4].ljust(8), f'{t.n / t.fps:5.1f}s |', c['note'] if c else 'no stride', '|', l['note'] if l else 'no loop')
            except Exception as e: print(f, 'failed', repr(e))
        sys.exit()

    WALKS = '16_15 12_01 10_04 37_01 55_04 35_01 07_01 104_19 104_02 69_01 49_01 05_01 43_01 113_25 82_11 82_09 82_12 81_04 91_29 91_22 91_23 91_33 91_10 91_20 91_14 91_21 104_35 29_01 17_08 111_34'.split()
    RUNS = '09_01 02_03 16_35 35_17'.split()
    # A stretch of a recording: how long, and from when, or wherever they stand stillest.
    STANDS = [('111_28', 11, None), ('113_21', 9, None), ('77_02', 6, None), ('82_08', 6, 0.0)]
    TALKS = [('19_08', 7.5, 1.0), ('19_08', 7.0, 8.4), ('18_08', 7.5, 8.5)]
    out = []; take = lambda n: Take(os.path.join(folder, n + '.bvh'))
    for kind, names in (('walk', WALKS), ('run', RUNS)):
        for n in names: out.append((f'{kind}:{n}', cycle(take(n))))
    for kind, names in (('stand', STANDS), ('talk', TALKS)):
        for n, long, start in names: out.append((f'{kind}:{n}', loop(take(n), long, start=start)))
    with open(sys.argv[2], 'wb') as f:
        f.write(b'MOTION01' + struct.pack('<II', len(out), len(BONES)))
        for name, c in out:
            f.write(struct.pack('<B', len(name)) + name.encode() + struct.pack('<Iff', len(c['q']), c['rate'], c['stride']))
            body = np.concatenate([np.round(c['q'] * 32767).astype('<i2').reshape(len(c['q']), -1), np.round(np.clip(np.concatenate([c['hip'], c['air'][:, None]], 1), -3.9, 3.9) * 8192).astype('<i2')], 1); f.write(body.astype('<i2').tobytes()); print(name, c['note'])
    print(os.path.getsize(sys.argv[2]), 'bytes')
