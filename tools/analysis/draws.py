"""draws.py [tree.raw]: node visits and draws of pairs of pictures (DRAWLOG=1 build): what is at rest, which subtrees cost the time.
The model matrix contains the camera. Things at rest all move by the same matrix T: now = before * T; T is the most frequent one."""
import struct, sys, numpy as np, collections
f = sys.argv[1] if len(sys.argv) > 1 else 'build/tree.raw'; b = open(f, 'rb').read(); at = 0; pics = []
while at + 8 <= len(b):
    nv, = struct.unpack_from('<I', b, at); at += 4; v = np.frombuffer(b, '<u4', nv * 8, at).reshape(nv, 8).astype(np.int64) if at + nv * 32 <= len(b) else None
    if v is None: break
    at += nv * 32; n, = struct.unpack_from('<I', b, at); at += 4
    if at + 96 * n > len(b): break
    pics.append((v, np.frombuffer(b, '<u4', n * 24, at).reshape(n, 24), np.frombuffer(b, '<f4', n * 24, at).reshape(n, 24)[:, 8:].reshape(n, 4, 4).astype(float))); at += 96 * n
def keyed(d):
    seen = collections.Counter(); out = {}
    for i, r in enumerate(d): k = tuple(r[:4]); out[k + (seen[k],)] = i; seen[k] += 1
    return out
print(f, len(pics), 'pictures; visits', [len(p[0]) for p in pics], 'draws', [len(p[1]) for p in pics]); tot = collections.Counter(); fn = collections.defaultdict(lambda: [0, 0, 0]); top = collections.Counter(); M = 0
for (va, da, ma), (v, d, m) in zip(pics[::2], pics[1::2]):
    M += 1; ka, kc = keyed(da), keyed(d); cand = []; still = np.zeros(len(d), bool)
    for k, j in kc.items():
        i = ka.get(k)
        if i is None: tot['new geometry'] += 1; continue
        A, C = ma[i].copy(), m[j].copy(); A[:3, 3] = C[:3, 3] = 0; A[3, 3] = C[3, 3] = 1
        if abs(np.linalg.det(A)) > 1e-12: cand.append((j, i, A, C, np.linalg.inv(A) @ C))
        else: tot['flat matrix'] += 1
    best = max(((sum(np.abs(q[2] @ t[4] - q[3]).max() < 2e-3 * max(1, np.abs(q[3]).max()) for q in cand), n) for n, t in enumerate(cand[::max(1, len(cand) // 30)])), default=None)
    if not best: continue
    T = cand[::max(1, len(cand) // 30)][best[1]][4]
    for j, i, A, C, _ in cand:
        r = np.abs(A @ T - C).max() < 2e-3 * max(1, np.abs(C).max()); s = da[i][5] == d[j][5] and d[j][3] < 5; still[j] = r and s; tot['at rest' if r and s else 'moves or changes'] += 1
    n = len(v); kids = np.zeros(n); dt = (v[:, 6] - v[:, 5]) & 0xffffffff; own = dt.astype(float).copy()
    for i in range(n):
        if v[i, 3]: own[v[i, 3] - 1] -= dt[i]
    dn = np.zeros(n + 1, int); dq = np.zeros(n + 1, int)
    for j in range(len(d)): dn[d[j][7]] += 1; dq[d[j][7]] += still[j]
    tot['draws outside the logged tree'] += dn[0]; cn = np.concatenate([[0], np.cumsum(dn[1:])]); cq = np.concatenate([[0], np.cumsum(dq[1:])])
    for i in range(n): e = fn[v[i, 2]]; e[0] += 1; e[1] += own[i]; e[2] += dn[i + 1]
    # largest subtrees in which every draw is at rest
    i = 0; covered = 0
    while i < n:
        e = v[i, 7]; a, q = cn[e] - cn[i], cq[e] - cq[i]
        if a and a == q: tot['quiet subtrees'] += 1; tot['quiet subtrees: us'] += dt[i]; tot['quiet subtrees: draws'] += a; tot['quiet subtrees: visits'] += e - i; top[(hex(v[i, 1]), hex(v[i, 2]), e - i, a)] += dt[i]; i = e
        elif not a: tot['subtrees without draws: us'] += dt[i]; tot['subtrees without draws: visits'] += e - i; tot['subtrees without draws'] += 1; i = e
        else: tot['mixed nodes, own us'] += own[i]; i += 1
    tot['all roots: us'] += dt[v[:, 3] == 0].sum(); tot['visits'] += n
for k, x in tot.most_common(): print('%9.1f per picture  %s' % (x / M, k))
print('node functions: calls, own us, draws per picture')
for k, e in sorted(fn.items(), key=lambda x: -x[1][1])[:22]: print('  %06x %7.1f %8.0f %7.1f' % (k, e[0] / M, e[1] / M, e[2] / M))
print('dearest quiet subtrees: node, function, visits, draws, us per picture')
for k, x in top.most_common(14): print('  ', *k, round(x / M))
