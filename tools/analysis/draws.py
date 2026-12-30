"""draws.py: what of the drawing stays the same from picture to picture, from build/draws.raw (DRAWLOG=1 build).
The model matrix contains the camera. Things at rest all move by the same matrix T: now = before * T; T is the most frequent one."""
import struct, numpy as np, collections
b = open('build/draws.raw', 'rb').read(); at = 0; pics = []
while at + 4 <= len(b):
    n, = struct.unpack_from('<I', b, at); at += 4
    if at + 96 * n > len(b): break
    pics.append((np.frombuffer(b, '<u4', n * 24, at).reshape(n, 24), np.frombuffer(b, '<f4', n * 24, at).reshape(n, 24)[:, 8:].reshape(n, 4, 4).astype(float))); at += 96 * n
def keyed(p):
    seen = collections.Counter(); out = {}
    for i, r in enumerate(p[0]): k = tuple(r[:4]); out[k + (seen[k],)] = i; seen[k] += 1
    return out
tot = collections.Counter(); runs = []; K = [keyed(p) for p in pics]
for a, c, ka, kc in zip(pics, pics[1:], K, K[1:]):
    cand = []
    for k, j in kc.items():
        i = ka.get(k)
        if i is None: tot['new geometry'] += 1; continue
        A, C = a[1][i].copy(), c[1][j].copy(); A[:3, 3] = C[:3, 3] = 0; A[3, 3] = C[3, 3] = 1
        if abs(np.linalg.det(A)) < 1e-12: tot['flat matrix'] += 1; continue
        cand.append((j, i, A, C, np.linalg.inv(A) @ C))
    if not cand: continue
    best = None
    for t in cand[::max(1, len(cand) // 40)]:
        ok = sum(np.abs(q[2] @ t[4] - q[3]).max() < 2e-3 * max(1, np.abs(q[3]).max()) for q in cand)
        if best is None or ok > best[0]: best = ok, t[4]
    still = {}
    for j, i, A, C, _ in cand:
        rest = np.abs(A @ best[1] - C).max() < 2e-3 * max(1, np.abs(C).max()); st = a[0][i][5] == c[0][j][5]
        kind = ('at rest' if rest else 'moves') + (', same state' if st else ', other state') + (' (skinned)' if c[0][j][3] >= 5 else ''); tot[kind] += 1; still[j] = rest and st and c[0][j][3] < 5
    run = 0
    for j in range(len(c[0])):
        if still.get(j): run += 1
        elif run: runs.append(run); run = 0
    if run: runs.append(run)
    tot['camera at rest' if np.abs(best[1] - np.eye(4)).max() < 1e-5 else 'camera moves'] += 0; tot['pictures'] += 1
n = tot['pictures']; print(n, 'pairs of pictures,', ' to '.join(str(f(len(p[0]) for p in pics)) for f in (min, max)), 'draws')
for k, v in tot.most_common(): print('%7.1f per picture  %s' % (v / n, k))
print('runs of draws at rest, one after the other: %.1f per picture, longest %d, mean %.1f' % (len(runs) / n, max(runs), sum(runs) / len(runs)))
