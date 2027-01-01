"""Stage 2: out-of-line code for everything that does not fit in one slot. Writes image.bin (image + stubs).
Thread context (pointer in word 0 of the k0 area): hi[32] +0, tag[32] +0x80, q[32][2] +0x100, cond +0x200."""
import sys, struct, runpy, json, bisect, os, io, contextlib
from collections import Counter
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from width import *
import patches
with contextlib.redirect_stdout(io.StringIO()):
    g = runpy.run_path(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'translate.py'))
W, O, img, F, DELTA, out = g['W'], g['O'], g['img'], g['F'], g['DELTA'], g['out']
N = len(W); raw = patches.read(sys.argv[1])[0x1000:]
ptrs = {p for at in g['good'] for p in struct.unpack_from('<I', raw, at - B) if B <= p < B + TEXT and p & 3 == 0}      # only words known to be addresses: 0x240000 is also a number
ptrs |= set(g['extra'])
x = Width(W, F, ptrs).run()
OOL = 0x2000000; code = []                      # original-space address of the stub area; word 0 = helper address
code += [0, 0, 0, 0]
R = lambda o, s, t, i: o << 26 | s << 21 | t << 16 | i & 0xffff
sw = lambda t, o, b: R(43, b, t, o); lw = lambda t, o, b: R(35, b, t, o)
lwl = lambda t, o, b: R(34, b, t, o); lwr = lambda t, o, b: R(38, b, t, o); swl = lambda t, o, b: R(42, b, t, o); swr = lambda t, o, b: R(46, b, t, o)
sra31 = lambda d, t: t << 16 | d << 11 | 31 << 6 | 3
J = lambda a: 2 << 26 | (a + DELTA) >> 2 & 0x3ffffff
HI, TAG = lambda r: r * 4, lambda r: 0x80 + r * 4
owner = [0] * N; k = 0
for i in range(N):
    while k + 1 < len(F) and F[k + 1] <= B + i * 4: k += 1
    owner[i] = F[k]
def state(i, r):
    a = x.res.get(owner[i])
    # a function saving a register for its caller cannot know its width: let the run-time tag decide
    if r and W[i] >> 26 in (0x3f, 0x1f) and W[i] >> 16 & 31 == r and r in SAVED and a and i in a and a[i][r] == S and x.is_save(i): return M
    return S if r == 0 or not a or i not in a else a[i][r]
widecs = {}
for f, at in x.res.items():
    wide = {r for st in at.values() for r in SAVED if st[r] > 1}
    if wide: widecs[f] = wide
todo = {(a - B) // 4: kd for a, w, kd in g['todo']}
slow = {}; native = list(O); st = Counter()
BIG = (0x37, 0x3f, 0x1e, 0x1f)
for i, w in enumerate(W):                      # 1. which instructions are slow, now that the widths are known
    o, rs, rt = w >> 26, w >> 21 & 31, w >> 16 & 31; kd = todo.get(i)
    if o in BIG and rs == 29 and (owner[i], rt, w & 0xffff) in x.saves and rt not in widecs.get(owner[i], ()):
        native[i] = (0x23 if o in (0x37, 0x1e) else 0x2b) << 26 | w & 0x3ffffff; continue
    if o in BIG: slow[i] = 'mem' if o in (0x37, 0x3f) else 'gen'; continue
    if kd: slow[i] = {'ldl/sdl': 'mem', 'mult3': 'mult3', 'madd3': 'madd3', 'fpu22': 'rsqrt'}.get(kd, 'gen'); continue
    if owner[i] in x.res:
        r, d, kk = info(w)
        if isinstance(kk, tuple) and kk[0] == 'copy' and state(i, kk[1]) > 1: slow[i] = 'move'
        elif r and r[0] in ('logic', 'cmp') and any(state(i, q) > 1 for q in r[1:]) and o != 12: slow[i] = 'gen'
        elif o == 0x27: slow[i] = 'gen'
        elif isinstance(kk, tuple) and kk[0] == 'cmov' and (state(i, kk[1]) > 1 or state(i, d) > 1): slow[i] = 'gen'
mixed = set()                                  # (function, register) read while it may be narrow or wide
for f, at in x.res.items():
    for i, sts in at.items():
        rd, d, kk = info(W[i]); q = [r for r in rd if isinstance(r, int)] + ([kk[1]] if isinstance(kk, tuple) else [])
        if branch(W[i]) == 'b' and W[i] >> 26 not in (17, 18): q += [W[i] >> 21 & 31, W[i] >> 16 & 31 if W[i] >> 26 in (4, 5, 20, 21) else 0]
        mixed |= {(f, r) for r in q if r and sts[r] == M}
for i, w in enumerate(W):                      # their narrow definitions must refresh the upper half
    if i in slow or owner[i] not in x.res or branch(w): continue
    d, kk = info(w)[1:]
    if d and (owner[i], d) in mixed and d not in (1, 25) and i in x.res[owner[i]] and (kk in ('S', 'logic') or isinstance(kk, tuple) and kk[0] == 'copy'): slow[i] = 'sdef'
def writes(w):
    o, f = w >> 26, w & 63
    if o == 0: return {w >> 11 & 31}
    if o < 8 or o in (17, 18, 20, 21, 22, 23) or o >= 0x28 and o != 0x37: return set()
    return {w >> 16 & 31}
def uses(w):
    o = w >> 26; return {w >> 21 & 31, w >> 16 & 31} | ({w >> 11 & 31} if o in (0, 28) else set())
def first_half(n):
    """n: one of ldl/ldr/sdl/sdr. The other half of the same unaligned access if it always follows (at most 4 instructions on, also in the
    delay slot of a branch) and nothing between them can tell whether the access is done at once"""
    w = W[n]; o, b, r = w >> 26, w >> 21 & 31, w >> 16 & 31; pair = {0x1a: 0x1b, 0x1b: 0x1a, 0x2c: 0x2d, 0x2d: 0x2c}.get(o)
    if pair is None or slow.get(n) != 'mem' or n and br[n - 1] or 31 in (b, r) or o < 32 and r == b: return None
    want = sx(w) + (-7 if o in (0x1a, 0x2c) else 7)
    for m in range(n + 1, min(n + 5, N)):
        v = W[m]; q = v >> 26
        if B + m * 4 in tg: return None
        if q == pair and v >> 16 & 1023 == w >> 16 & 1023 and sx(v) == want: return m if slow.get(m) == 'mem' else None
        if br[m]:                              # only as the last instruction before the delay slot, and not a 'likely' one
            if q in (20, 21, 22, 23) or q == 1 and v >> 17 & 1 or q in (17, 18) and v >> 17 & 1: return None
            v2 = W[m + 1]
            return m + 1 if v2 >> 26 == pair and v2 >> 16 & 1023 == w >> 16 & 1023 and sx(v2) == want and slow.get(m + 1) == 'mem' and B + m * 4 + 4 not in tg and not (o < 32 and r in uses(v)) else None
        if q >= 0x20 or 0x1a <= q <= 0x1f or q in (16, 17, 18) or q == 0 and v & 63 in (12, 13, 15) or {b, r} & writes(v) or o < 32 and r in uses(v): return None
    return None
def ops(seq):
    """code for a list of instruction indices (no branches)"""
    c = []; p = 0
    while p < len(seq):
        i = seq[p]; kd = slow.get(i); w = W[i]
        if kd is None: c.append(native[i]); p += 1; continue
        if kd == 'sdef': c.append(native[i]); c += sync([info(w)[1]]); p += 1; continue
        if kd == 'mult3':
            c += [w & ~0xf800, (w >> 11 & 31) << 11 | 18]; p += 1; continue
        if kd == 'madd3':
            c += [w & 0x3ff0000 | 0x1c | w & 1, (w >> 11 & 31) << 11 | 18]; p += 1; continue
        if kd == 'rsqrt':
            fd, fs, ft = w >> 6 & 31, w >> 11 & 31, w >> 16 & 31; t = fd
            if fd == fs: slow[i] = 'gen'; continue
            c += [17 << 26 | 16 << 21 | ft << 11 | fd << 6 | 4, 17 << 26 | 16 << 21 | fd << 16 | fs << 11 | fd << 6 | 3]; p += 1; continue
        if kd in ('mem', 'move'):
            q = p
            while q < len(seq) and slow.get(seq[q]) in ('mem', 'move'): q += 1
            grp = seq[p:q]; p = q; used = set().union(*(uses(W[n]) for n in grp)) | {29, 26, 27, 0}
            s1, s2 = [r for r in (1, 25, 24, 15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2) if r not in used][:2]
            c += [sw(s1, -8, 29), sw(s2, -12, 29), lw(s1, 0, 26)]
            def hi(n, r):
                z = state(n, r)
                if z == S: return [sra31(s2, r)]
                if z == WD: return [lw(s2, HI(r), s1)]
                return [lw(s2, TAG(r), s1), R(20, s2, r, 2), lw(s2, HI(r), s1), sra31(s2, r)]
            m = 0
            while m < len(grp):
                n = grp[m]; w = W[n]; o, b, r, off = w >> 26, w >> 21 & 31, w >> 16 & 31, sx(w)
                if slow[n] == 'move':
                    r = info(w)[2][1]; d = w >> 11 & 31
                    c += hi(n, r) + [sw(s2, HI(d), s1), sw(r, TAG(d), s1), native_move(d, r)]; m += 1; continue
                nx = W[grp[m + 1]] if m + 1 < len(grp) and slow[grp[m + 1]] == 'mem' else 0
                pair = {0x1a: 0x1b, 0x1b: 0x1a, 0x2c: 0x2d, 0x2d: 0x2c}.get(o)
                lo = off - 7 if o in (0x1a, 0x2c) else off
                if pair:
                    want = lo if o in (0x1a, 0x2c) else lo + 7
                    if nx >> 26 != pair or nx >> 16 & 1023 != w >> 16 & 1023 or sx(nx) != want or (o < 32 and r == b):
                        if any(first_half(k) == n for k in range(max(0, n - 4), n)): st['split pairs'] += 1; m += 1; continue     # the other half did it all
                        if first_half(n) is None: c += [lw(s1, -8, 29), lw(s2, -12, 29)] + helper([n]) + [sw(s1, -8, 29), sw(s2, -12, 29), lw(s1, 0, 26)]; m += 1; continue
                        m += 1
                    else: m += 2
                else: m += 1
                if o == 0x37: c += [lw(s2, lo + 4, b), sw(s2, HI(r), s1), lw(r, lo, b), sw(r, TAG(r), s1)] if r else []
                elif o == 0x3f: c += [sw(r, lo, b)] + (hi(n, r) + [sw(s2, lo + 4, b)] if r else [sw(0, lo + 4, b)])
                elif o in (0x1a, 0x1b): c += [lwr(s2, lo + 4, b), lwl(s2, lo + 7, b), sw(s2, HI(r), s1), lwr(r, lo, b), lwl(r, lo + 3, b), sw(r, TAG(r), s1)]
                else:
                    z = hi(n, r) if r else []; t = s2 if r else 0
                    c += [swr(r, lo, b), swl(r, lo + 3, b)] + z + [swr(t, lo + 4, b), swl(t, lo + 7, b)]
            c += [lw(s1, -8, 29), lw(s2, -12, 29)]; continue
        q = p
        while q < len(seq) and slow.get(seq[q]) == 'gen': q += 1
        c += slow_run(seq[p:q]); p = q
    return c
def native_move(d, r): return r << 21 | d << 11 | 0x21
def helper(idx):
    """call of the C helper; data words after the call: count, then (instruction, states, address) each"""
    H = OOL + DELTA; c = [R(9, 29, 29, -16), sw(31, 0, 29), sw(1, 4, 29), R(15, 0, 1, H >> 16), lw(1, H & 0xffff, 1), 1 << 21 | 31 << 11 | 9, 0, len(idx)]
    for n in idx:
        w = W[n]; c += [w, state(n, w >> 21 & 31) | state(n, w >> 16 & 31) << 2 | state(n, w >> 11 & 31) << 4, B + n * 4]
    st['helper calls'] += 1; st['helper ops'] += len(idx)
    return c + [lw(31, 0, 29), lw(1, 4, 29), R(9, 29, 29, 16)]
# ---- slow instructions as native code (the C helper costs hundreds of cycles) ----
SCR = (1, 25, 24, 15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2)
SPILL = lambda k: -8 - 4 * k
Q2, Q3, VF = lambda r: 0x100 + r * 8, lambda r: 0x104 + r * 8, lambda r: 0x228 + r * 16      # upper 64 bits of a register, vector register
A3 = lambda f, d, s, t: s << 21 | t << 16 | d << 11 | f
SH = lambda f, d, t, a: t << 16 | d << 11 | a << 6 | f
LOGIC = {0x24, 0x25, 0x26, 0x27}
MMIW = {(8, 0): 0x21, (8, 1): 0x23, (9, 18): 0x24, (9, 19): 0x26, (41, 18): 0x25, (41, 19): 0x27}            # paddw psubw pand pxor por pnor
MMIP = {(9, 14): ('t0', 't1', 's0', 's1'), (41, 14): ('s2', 's3', 't2', 't3'), (8, 18): ('t0', 's0', 't1', 's1'),   # pcpyld pcpyud pextlw
        (40, 18): ('t2', 's2', 't3', 's3'), (8, 19): ('t0', 't2', 's0', 's2')}                                    # pextuw ppacw
def vu(w):
    """VU0 macro instruction as (operation, component of the second operand or None, to the accumulator?)"""
    if w >> 25 & 1 == 0: return None
    f = w & 63
    if f < 60:
        if f < 16 or 24 <= f < 28: return ('add', 'sub', 'madd', 'msub', '', '', 'mul')[f >> 2], f & 3, False
        return {40: ('add', None, False), 41: ('madd', None, False), 42: ('mul', None, False), 44: ('sub', None, False), 45: ('msub', None, False)}.get(f)
    e = w >> 4 & 0x7c | w & 3
    if e < 16 or 24 <= e < 28: return ('add', 'sub', 'madd', 'msub', '', '', 'mul')[e >> 2], e & 3, True
    return {40: ('add', None, True), 41: ('madd', None, True), 42: ('mul', None, True), 44: ('sub', None, True), 45: ('msub', None, True), 47: ('nop', None, False), 48: ('move', None, False)}.get(e)
def can_inline(n):
    """can instruction n (slow kind 'gen') be written as native code?"""
    w = W[n]; o, f, sa = w >> 26, w & 63, w >> 6 & 31; rs, rt, rd = w >> 21 & 31, w >> 16 & 31, w >> 11 & 31
    if o == 0: return rd not in (0, 29) and f in (0x24, 0x25, 0x26, 0x27, 0x38, 0x3a, 0x3b, 0x3c, 0x3e, 0x3f, 0x14, 0x16, 0x17, 0x2a, 0x2b, 0x2c, 0x2d, 0x2e, 0x2f, 10, 11)
    if o in (10, 11, 13, 14, 0x18, 0x19, 0x27, 0x1e): return rt not in (0, 29)
    if o == 0x1f: return True
    if o == 0x36: return rt != 0
    if o == 0x3e: return rt != 0
    if o == 0x12 and vu(w): return True
    if o == 0x12: return rs == 5 and rd != 0 or rs == 1 and rt not in (0, 29) and rd != 0
    if o == 0x1c: return rd not in (0, 29) and ((f, sa) in MMIW or (f, sa) in MMIP)
    if o == 0x11: return f == 22
    return False
def cond_inline(n):
    o = W[n] >> 26; return o in (4, 5, 6, 7, 20, 21, 22, 23) or o == 1 and (W[n] >> 16 & 31) in (0, 1, 2, 3, 16, 17, 18, 19)
def native_group(grp, cond=False):
    """native code for the instructions grp; cond: grp is one branch, its condition goes to word 0x200 of the context"""
    used = {29, 26, 27, 28, 0}
    for n in grp: used |= uses(W[n])
    free = [r for r in SCR if r not in used]; c = []; top = 0; dead = ()
    if hot_now: dead = set(dead_regs(grp[0], grp[-1])); free.sort(key=lambda r: r not in dead)
    if len(free) < 7: return None
    C, a, b, e, f2, g2, h2 = free[:7]
    fused = {q for n in grp if W[n] >> 26 == 0x11 for q in (W[n] >> 6 & 31, W[n] >> 11 & 31, W[n] >> 16 & 31)}
    FS = [q for q in range(20) if q not in fused][-3:]; fpu = any(W[n] >> 26 == 0x12 and vu(W[n]) and vu(W[n])[0] not in ('nop', 'move') for n in grp)
    def hi(n, r, to):                          # upper half of r -> (code, register that holds it)
        if r == 0: return [], 0
        z = state(n, r)
        if z == S: return [sra31(to, r)], to
        if z == WD: return [lw(to, HI(r), C)], to
        return [lw(to, TAG(r), C), R(20, to, r, 2), lw(to, HI(r), C), sra31(to, r)], to
    def setd(d, lo, h): return [sw(h, HI(d), C), sw(lo, TAG(d), C)] + ([native_move(d, lo)] if lo != d else [])
    def word(n, r, k, to):                     # word k of the 128-bit register r
        if r == 0: return [], 0
        if k == 0: return [], r
        if k == 1: return hi(n, r, to)
        return [lw(to, Q2(r) if k == 2 else Q3(r), C)], to
    if fpu: c += [R(57, 29, q, -48 - 4 * k) for k, q in enumerate(FS)]
    for n in grp:
        w = W[n]; o, f, sa = w >> 26, w & 63, w >> 6 & 31; rs, rt, rd = w >> 21 & 31, w >> 16 & 31, w >> 11 & 31; im = sx(w)
        if cond:
            if o in (4, 5, 20, 21):
                c1, x1 = hi(n, rs, a); c2, x2 = hi(n, rt, b)
                c += c1 + c2 + [A3(0x26, a, x1, x2), A3(0x26, b, rs, rt), A3(0x25, a, a, b), R(11, a, a, 1) if o in (4, 20) else A3(0x2b, a, 0, a)]
            else:
                c1, x1 = hi(n, rs, a); c += c1
                if o == 1: c += [SH(2, a, x1, 31)] + ([R(14, a, a, 1)] if rt & 1 else [])
                else: c += [A3(0x25, b, x1, rs), R(11, b, b, 1), SH(2, a, x1, 31), A3(0x25, a, a, b)] + ([R(14, a, a, 1)] if o in (7, 23) else [])
            c.append(sw(a, 0x200, C)); continue
        if o == 0 and f in LOGIC:
            c1, x1 = hi(n, rs, a); c2, x2 = hi(n, rt, b); c += c1 + c2 + [A3(f, a, x1, x2), sw(a, HI(rd), C), A3(f, rd, rs, rt), sw(rd, TAG(rd), C)]
        elif o == 0 and f in (0x38, 0x3a, 0x3b):
            c1, x1 = hi(n, rt, a); c += c1
            if sa == 0: c += setd(rd, rt, x1)
            elif f == 0x38: c += [SH(0, a, x1, sa), SH(2, b, rt, 32 - sa), A3(0x25, a, a, b), SH(0, b, rt, sa)] + setd(rd, b, a)
            else: c += [SH(0, b, x1, 32 - sa), SH(2, e, rt, sa), A3(0x25, b, b, e), SH(2 if f == 0x3a else 3, a, x1, sa)] + setd(rd, b, a)
        elif o == 0 and f == 0x3c: c += [SH(0, a, rt, sa)] + setd(rd, 0, a)
        elif o == 0 and f == 0x3e: c1, x1 = hi(n, rt, a); c += c1 + [SH(2, a, x1, sa)] + setd(rd, a, 0)
        elif o == 0 and f == 0x3f: c1, x1 = hi(n, rt, a); c += c1 + [SH(3, a, x1, sa), SH(3, b, x1, 31)] + setd(rd, a, b)
        elif o == 0 and f == 0x14:             # sllv: d = t << s
            c1, x1 = hi(n, rt, a)
            c += c1 + [A3(4, a, rs, x1), SH(2, b, rt, 1), A3(0x27, e, rs, 0), A3(6, b, e, b), A3(0x25, a, a, b), A3(4, b, rs, rt), R(12, rs, e, 32), A3(11, a, b, e), A3(11, b, 0, e)] + setd(rd, b, a)
        elif o == 0 and f in (0x16, 0x17):
            c1, x1 = hi(n, rt, a); v = 6 if f == 0x16 else 7
            c += c1 + [A3(6, b, rs, rt), SH(0, e, x1, 1), A3(0x27, f2, rs, 0), A3(4, e, f2, e), A3(0x25, b, b, e), A3(v, a, rs, x1), R(12, rs, e, 32), A3(11, b, a, e)]
            c += ([A3(11, a, 0, e)] if f == 0x16 else [SH(3, f2, a, 31), A3(11, a, f2, e)]) + setd(rd, b, a)
        elif o == 0 and f in (0x2a, 0x2b):
            c1, x1 = hi(n, rs, a); c2, x2 = hi(n, rt, b); c += c1 + c2 + [A3(0x26, e, x1, x2), A3(f, b, x1, x2), A3(0x2b, a, rs, rt), A3(10, b, a, e)] + setd(rd, b, 0)
        elif o == 0 and f in (0x2c, 0x2d):
            c1, x1 = hi(n, rs, a); c2, x2 = hi(n, rt, b); c += c1 + c2 + [A3(0x21, a, x1, x2), A3(0x21, b, rs, rt), A3(0x2b, e, b, rt), A3(0x21, a, a, e)] + setd(rd, b, a)
        elif o == 0 and f in (0x2e, 0x2f):
            c1, x1 = hi(n, rs, a); c2, x2 = hi(n, rt, b); c += c1 + c2 + [A3(0x23, a, x1, x2), A3(0x2b, e, rs, rt), A3(0x23, a, a, e), A3(0x23, b, rs, rt)] + setd(rd, b, a)
        elif o == 0:                           # movz / movn with a 64-bit test
            c1, x1 = hi(n, rs, a); c2, x2 = hi(n, rd, b); c3, x3 = hi(n, rt, e); assert x2 == b
            c += c1 + c2 + c3 + [A3(0x25, e, x3, rt), A3(f, b, x1, e), sw(b, HI(rd), C), A3(f, rd, rs, e), sw(rd, TAG(rd), C)]
        elif o in (10, 11):
            c1, x1 = hi(n, rs, a); c += c1
            if im >= 0: c += [native_move(e, x1), SH(2, b, x1, 31) if o == 10 else native_move(b, 0)]
            else: c += [A3(0x27, e, x1, 0), R(o, x1, b, 0xffff)]
            c += [R(11, rs, a, w), A3(10, b, a, e)] + setd(rt, b, 0)
        elif o in (13, 14): c1, x1 = hi(n, rs, a); c += c1 + [sw(x1, HI(rt), C), w, sw(rt, TAG(rt), C)]
        elif o in (0x18, 0x19):
            c1, x1 = hi(n, rs, a); c += c1 + [R(9, rs, b, w), A3(0x2b, e, b, rs), A3(0x21, a, x1, e)] + ([R(9, a, a, 0xffff)] if im < 0 else []) + setd(rt, b, a)
        elif o == 0x27: c += [R(35, rs, rt, w), sw(0, HI(rt), C), sw(rt, TAG(rt), C)]
        elif o in (0x1e, 0x1f, 0x36, 0x3e):
            c += [R(9, rs, a, w), 0x1f << 26 | a << 16 | 3 << 11 | 4]                   # address, lowest four bits cleared (ins)
            if o == 0x1e: c += [lw(b, 4, a), lw(e, 8, a), lw(f2, 12, a), lw(rt, 0, a), sw(b, HI(rt), C), sw(e, Q2(rt), C), sw(f2, Q3(rt), C), sw(rt, TAG(rt), C)]
            elif o == 0x1f:
                if rt == 0: c += [sw(0, k, a) for k in (0, 4, 8, 12)]
                else: c1, x1 = hi(n, rt, b); c += c1 + [lw(e, Q2(rt), C), lw(f2, Q3(rt), C), sw(rt, 0, a), sw(x1, 4, a), sw(e, 8, a), sw(f2, 12, a)]
            elif o == 0x36: c += [lw(b, 0, a), lw(e, 4, a), lw(f2, 8, a), lw(g2, 12, a), sw(b, VF(rt), C), sw(e, VF(rt) + 4, C), sw(f2, VF(rt) + 8, C), sw(g2, VF(rt) + 12, C)]
            else: c += [lw(b, VF(rt), C), lw(e, VF(rt) + 4, C), lw(f2, VF(rt) + 8, C), lw(g2, VF(rt) + 12, C), sw(b, 0, a), sw(e, 4, a), sw(f2, 8, a), sw(g2, 12, a)]
        elif o == 0x12 and vu(w):              # each component with the FPU; ACC is at 0x428
            kind, bc, toacc = vu(w); X, Y, Z = FS; lc = lambda r, at: R(49, C, r, at); fp = lambda fn, d, s_, t: 17 << 26 | 16 << 21 | t << 16 | s_ << 11 | d << 6 | fn
            dest = 0x428 if toacc else VF(rt if kind == 'move' else sa)
            if kind == 'nop' or not toacc and (rt if kind == 'move' else sa) == 0: continue
            if kind == 'move':
                for k in range(4):
                    if rs >> 3 - k & 1: c += [lw(b, VF(rd) + 4 * k, C), sw(b, dest + 4 * k, C)]
                continue
            if bc is not None: c.append(lc(Y, VF(rt) + 4 * bc))
            for k in range(4):
                if not rs >> 3 - k & 1: continue
                c.append(lc(X, VF(rd) + 4 * k))
                if bc is None and (rt != rd): c.append(lc(Y, VF(rt) + 4 * k))
                y_ = X if bc is None and rt == rd else Y
                if kind in ('madd', 'msub'): c += [lc(Z, 0x428 + 4 * k), fp(2, X, X, y_), fp(0 if kind == 'madd' else 1, X, Z, X)]
                else: c.append(fp({'add': 0, 'sub': 1, 'mul': 2}[kind], X, X, y_))
                c.append(R(57, C, X, dest + 4 * k))
        elif o == 0x12 and rs == 1: c += [lw(b, VF(rd) + 4, C), lw(e, VF(rd) + 8, C), lw(f2, VF(rd) + 12, C), lw(rt, VF(rd), C), sw(b, HI(rt), C), sw(e, Q2(rt), C), sw(f2, Q3(rt), C), sw(rt, TAG(rt), C)]
        elif o == 0x12:
            if rt == 0: c += [sw(0, VF(rd) + k, C) for k in (0, 4, 8, 12)]
            else: c1, x1 = hi(n, rt, b); c += c1 + [lw(e, Q2(rt), C), lw(f2, Q3(rt), C), sw(rt, VF(rd), C), sw(x1, VF(rd) + 4, C), sw(e, VF(rd) + 8, C), sw(f2, VF(rd) + 12, C)]
        elif o == 0x11:                        # rsqrt: fd = fs / sqrt(ft), through a saved float register
            fd, fs, ft = sa, rd, rt; t = next(q for q in range(20) if q not in (fd, fs, ft))
            c += [R(57, 29, t, -64), 17 << 26 | 16 << 21 | ft << 11 | t << 6 | 4, 17 << 26 | 16 << 21 | t << 16 | fs << 11 | fd << 6 | 3, R(49, 29, t, -64)]
        elif (f, sa) in MMIW:
            v = MMIW[f, sa]; tmp = (e, f2, g2, h2)
            for k in range(4): c1, x1 = word(n, rs, k, a); c2, x2 = word(n, rt, k, b); c += c1 + c2 + [A3(v, tmp[k], x1, x2)]
            c += [sw(tmp[2], Q2(rd), C), sw(tmp[3], Q3(rd), C)] + setd(rd, tmp[0], tmp[1])
        else:
            tmp = (a, b, e, f2); got = []
            for k, q in enumerate(MMIP[f, sa]): c1, x1 = word(n, rs if q[0] == 's' else rt, int(q[1]), tmp[k]); c += c1; got.append(x1)
            c += [sw(got[2], Q2(rd), C), sw(got[3], Q3(rd), C)] + setd(rd, got[0], got[1])
    if fpu: c += [R(49, 29, q, -48 - 4 * k) for k, q in enumerate(FS)]
    regs = {k for i_ in c for k in (i_ >> 21 & 31, i_ >> 16 & 31, i_ >> 11 & 31)}
    keep = [r for r in free[:7] if (r in regs or r == C) and r not in dead]; st['native ops'] += len(grp)
    return [sw(r, SPILL(k), 29) for k, r in enumerate(keep)] + [lw(C, 0, 26)] + c + [lw(r, SPILL(k), 29) for k, r in enumerate(keep)]
def slow_run(idx):
    """a run of 'gen' instructions: native where possible, the rest through the C helper"""
    c = []; p = 0
    while p < len(idx):
        q = p; ok = can_inline(idx[p])
        while q < len(idx) and can_inline(idx[q]) == ok and (not ok or q - p < 6): q += 1
        grp = idx[p:q]; k = native_group(grp) if ok else None
        if ok and k is None: k = []; [k.extend(native_group([n]) or helper([n])) for n in grp]
        c += k if k is not None else helper(grp); p = q
    return c
def sync(regs):
    if not regs: return []
    c = [sw(1, -8, 29), sw(25, -12, 29), lw(1, 0, 26)]
    for r in regs: c += [sra31(25, r), sw(25, HI(r), 1), sw(r, TAG(r), 1)]
    return c + [lw(1, -8, 29), lw(25, -12, 29)]
br = [branch(w) for w in W]; hot_now = False    # hot_now: live.py knows which registers are dead
def widebranch(i):
    w = W[i]; o = w >> 26
    return br[i] == 'b' and o in (1, 4, 5, 6, 7, 20, 21, 22, 23) and any(state(i, r) > 1 for r in (w >> 21 & 31, w >> 16 & 31 if o in (4, 5, 20, 21) else 0))
def after(i, r):                               # state of r after the delay slot of the branch at i
    n = i + 1; d, kk = info(W[n])[1:]
    if d != r or not kk: return state(n, r)
    return S if kk == 'S' else state(n, kk[1]) if kk[0] == 'copy' else WD
def need_sync(i):
    w = W[i]
    if br[i] in ('jal', 'j'):
        t = (w & 0x3ffffff) << 2; return [r for r in sorted(x.arg.get(t, ())) if after(i, r) == S]
    if br[i] == 'jr' and w >> 21 & 31 == 31 and owner[i] in x.ret and after(i, 2) == S: return [2]
    return []
def bstub(i):
    """branch at i with its delay slot, as out-of-line code"""
    w = W[i]; o = w >> 26; k = br[i]; D = ops([i + 1]); A = B + i * 4; link = []
    if k in ('b', 'bal'):
        T = A + 4 + sx(w) * 4; likely = o in (20,21,22,23) or o == 1 and w >> 17 & 1 or o in (17, 18) and w >> 17 & 1
        nt = ([] if likely else D) + [J(A + 8), 0]
        if k == 'bal': link = [R(15, 0, 31, (A + 8 + DELTA) >> 16), R(13, 31, 31, A + 8 + DELTA)]
        if widebranch(i):
            return (cond_inline(i) and native_group([i], True) or helper([i])) + [sw(1, -8, 29), lw(1, 0, 26), lw(1, 0x200, 1), R(5, 1, 0, len(nt) + 1), lw(1, -8, 29)] + nt + D + [J(T), 0]
        base = w & 0xffff0000 & ~((0x40000000 if o >= 20 and o < 24 else 0) | (0x20000 if o in (1, 17) else 0))
        return [base | len(nt) + 1, 0] + nt + link + D + [J(T), 0]
    s = sync(need_sync(i))
    if k in ('j', 'jal'):
        if k == 'jal': link = [R(15, 0, 31, (A + 8 + DELTA) >> 16), R(13, 31, 31, A + 8 + DELTA)]
        return link + D + s + [J((w & 0x3ffffff) << 2), 0]
    rs = w >> 21 & 31
    if rs in writes(W[i + 1]): return None
    if k == 'jalr': link = [R(15, 0, 31, (A + 8 + DELTA) >> 16), R(13, 31, 31, A + 8 + DELTA)]
    if k == 'jalr' and rs == 31: return None
    return link + D + s + [rs << 21 | 8, 0]
tg = set(ptrs) | set(F)
for i, w in enumerate(W):
    if br[i] in ('b', 'bal'): tg.add(B + (i + 1 + sx(w)) * 4)
    elif br[i] in ('j', 'jal'): tg.add((w & 0x3ffffff) << 2)
target = lambda i: B + i * 4 in tg
final = native; done = bytearray(N); hard = []
done_sites = []; sites = {}; more_sites = {}
def put(i, c, nop=True):
    a = OOL + len(code) * 4; code.extend(c); sites[i] = sites[i + 1] = (len(code) - len(c), len(code)); final[i] = J(a); done[i] = 1
    if nop: final[i + 1] = 0; done[i + 1] = 1
snap = list(native); i = 0
into = {}
for n, w in enumerate(W):
    if br[n] in ('b', 'bal'): into.setdefault(n + 1 + sx(w), []).append(n)
    elif br[n] == 'j': into.setdefault(((w & 0x3ffffff) * 4 - B) // 4, []).append(n)
redirect = {}                                  # branch index -> address of the copy it has to enter
def fix_entry(i, e):
    if B + e * 4 in ptrs or B + e * 4 in set_F or br[e] and br[e + 1]: return False
    src = into.get(e, [])
    if any(br[n] == 'bal' for n in src): return False
    rest = bstub(e) if br[e] else ops([e]) + [J(B + e * 4 + 4), 0]
    if rest is None: return False
    a = OOL + len(code) * 4; code.extend(rest); more_sites.setdefault(e, []).append((len(code) - len(rest), len(code)))
    for n in src: redirect[n] = a
    put(i, ops([i]) + [J(a), 0]); return True
set_F = set(F)
while i < N - 1:
    if br[i]:
        if i + 1 in slow or widebranch(i) or need_sync(i):
            c = bstub(i) if not br[i + 1] else None
            if c is None: hard.append((i, 'branch'))
            else:
                put(i, c, not target(i + 1)); st['branch sites'] += 1
                if target(i + 1): hard.append((i + 1, 'targeted delay slot'))
        i += 2; continue
    if i not in slow: i += 1; continue
    e = i + 1
    while e in slow and not target(e) and not br[e]: e += 1
    if e - i > 1:
        put(i, ops(list(range(i, e))) + [J(B + e * 4), 0])
        for n in range(i + 2, e): final[n] = 0
        st['groups'] += 1; i = e; continue
    if br[e] and not target(e):
        c = None if br[e + 1] else bstub(e)
        if c is None: hard.append((i, 'before branch')); i = e; continue
        put(i, ops([i]) + c); st['with branch'] += 1
        if target(e + 1) and e + 1 in slow: hard.append((e + 1, 'targeted delay slot'))
        i = e + 2; continue
    if not target(e): put(i, ops([i, e]) + [J(B + e * 4 + 4), 0]); st['single'] += 1; i = e + 1; continue
    if not target(i) and i and not done[i - 1] and not br[i - 1] and not (i > 1 and br[i - 2]):
        native = snap; c = ops([i - 1, i]); put(i - 1, c + [J(B + e * 4), 0]); st['with previous'] += 1; i = e; continue
    if e not in slow and not br[e] and not (writes(W[e]) - {0}) & uses(W[i]) and not (writes(W[i]) - {0}) & uses(W[e]):
        put(i, ops([i]) + [J(B + e * 4 + 4), 0], False); st['early next'] += 1; i = e + 1; continue
    # e is a jump target and depends on i: the stub runs i and e, and every branch to e is sent to a copy of e
    if fix_entry(i, e):
        st['entry copies'] += 1
        if br[e] and target(e + 1) and e + 1 in slow: hard.append((e + 1, 'targeted delay slot'))
        i = e + (2 if br[e] else 1); continue
    hard.append((i, slow[i])); i = e
for n, a in sorted(redirect.items()):          # second pass over the branches that enter a copy
    c = bstub(n) if n + 1 < N and not br[n + 1] else None
    if c is None: hard.append((n, 'redirect')); continue
    w = W[n]; T = B + (n + 1 + sx(w)) * 4 if br[n] == 'b' else (w & 0x3ffffff) * 4
    k = [q for q in range(len(c)) if c[q] == J(T)]
    if not k: hard.append((n, 'redirect')); continue
    c[k[-1]] = J(a); at_ = OOL + len(code) * 4; code.extend(c)
    if done[n]:                                # already in a stub: patch the jump inside it
        done_sites.append((n, T, a)); continue
    final[n] = J(at_)
    if not target(n + 1): final[n + 1] = 0
    done[n] = done[n + 1] = 1
print('branches redirected', len(redirect), 'already in stubs', len(done_sites))
for n, T, a in done_sites:                     # stubs containing branch n: found through the site map
    found = 0                                  # every copy of the branch, also the ones entered from elsewhere
    for lo, hi_ in ([sites[n]] if n in sites else []) + more_sites.get(n, []):
        k = [q for q in range(lo, hi_) if code[q] == J(T)]
        if k: code[k[-1]] = J(a); found = 1
    if not found: hard.append((n, 'redirect in stub'))
print(dict(st)); print('stub area %.2f MB, ends at %x (PSP %x)' % (len(code) * 4 / 1048576, OOL + len(code) * 4, OOL + len(code) * 4 + DELTA))
print('slow', len(slow), Counter(slow.values()).most_common()); print('unsolved', len(hard), Counter(k for _, k in hard).most_common())
print([(hex(B + n * 4), k) for n, k in hard[:30]])
kz = Counter(hex(owner[n]) for n, w in enumerate(W) if w >> 26 not in (0, 1, 2, 3, 16, 17, 18, 28) and (w >> 21 & 31 == 26 or w >> 16 & 31 == 26)); print('k0 users', kz.most_common(8))
struct.pack_into('<%dI' % N, img, 0, *final)
open(out + '/image.bin', 'wb').write(img); open(out + '/stubs.bin', 'wb').write(struct.pack('<%dI' % len(code), *code))
json.dump(hard, open(out + '/hard.json', 'w'))
if os.environ.get('NOLIVE'): analyse = lambda f: None          # for comparisons: hot code without live.py (hot_now stays off)
for part in (('relayout.py',) if os.environ.get('NOLIVE') else ('live.py', 'relayout.py')): exec(compile(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), part)).read(), part, 'exec'))
