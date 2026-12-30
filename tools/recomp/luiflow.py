"""For every lui whose value lies in the image: follow all paths until the register is used or overwritten.
Result: 'address' (base of a load/store or addiu), 'constant' (logic/shift/compare/float), 'dead', 'both', 'escape'."""
from width import branch, sx, info, B
def classify(W, i, ptr_calls=True, limit=4000, spill=True):
    reg = W[i] >> 16 & 31; seen = set(); work = [(i + 1, frozenset([reg]))]; res = set(); n = 0; slots = set()
    p = W[i - 1]; b = branch(p) if i else None                       # in a delay slot: the way goes on at the branch target
    if b == 'b':
        o = p >> 26; likely = o in (20, 21, 22, 23) or o == 1 and p >> 17 & 1 or o in (17, 18) and p >> 17 & 1; always = o == 4 and (p >> 21 & 31) == (p >> 16 & 31)
        work = [(i + sx(p), frozenset([reg]))] + ([] if likely or always else work)
    elif b == 'j': work = [(((p & 0x3ffffff) * 4 - B) // 4, frozenset([reg]))]
    elif b == 'jr': return {'returned'} if reg == 2 else set()
    elif b in ('jal', 'jalr') and reg in range(4, 12): return {'argument'}
    def use(j, regs):
        """-> new register set after instruction j"""
        w = W[j]; o, rs, rt, rd, f = w >> 26, w >> 21 & 31, w >> 16 & 31, w >> 11 & 31, w & 63
        b = branch(w)
        if b:
            if b in ('jr', 'jalr') and rs in regs: res.add('address')
            elif b == 'b' and o in (4, 5, 20, 21) and (rs in regs and rt or rt in regs and rs): res.add('compare')
            return regs
        if o == 0:
            if f in (0x21, 0x2d, 0x25) and (rs in regs and rt == 0 or rt in regs and rs == 0): return (regs | {rd}) if rd else regs
            if f in (0x21, 0x2d) and (rs in regs or rt in regs):          # address + index: follow the result, a load or store decides
                res.add('sum'); return (regs - {rd}) | ({rd} if rd else set())
            if f in (0x23, 0x2f) and (rs in regs or rt in regs): res.add('difference')
            elif f in (0x2a, 0x2b) and (rs in regs or rt in regs): res.add('compare')
            elif f in (10, 11) and rs in regs: return regs | {rd}
            elif (rs in regs or rt in regs) and f not in (8, 9, 12, 13, 15): res.add('constant')
            return regs - {rd}
        if o in (8, 9, 0x18, 0x19) and rs in regs: res.add('address'); return regs - {rt}
        if o in (0x0d,) and rs in regs: res.add('ori'); return regs - {rt}
        if o in (10, 11, 12, 14) and rs in regs: res.add('constant'); return regs - {rt}
        if o >= 0x20 or o in (0x1a, 0x1b, 0x1e, 0x1f):
            if rs in regs: res.add('address')
            store = o in (0x28, 0x29, 0x2a, 0x2b, 0x2c, 0x2d, 0x2e, 0x3f, 0x1f)
            if store and rt in regs:
                res.add('stored')
                if rs == 29 and spill and o in (0x2b, 0x3f, 0x1f): slots.add(w & 0xffff)      # saved on the stack: see what happens after loading it again
            return regs if store or o in (0x31, 0x39, 0x36, 0x3e, 0x33, 0x2f) else regs - {rt}
        if o == 0x11 and rs == 4 and rt in regs: res.add('float'); return regs
        if o == 0x12 and rs in (5, 6) and rt in regs: res.add('float'); return regs
        if o == 0x1c and (rs in regs or rt in regs): res.add('constant')
        d = info(w)[1]; return regs - {d} if d else regs
    while work and n < limit:
        j, regs = work.pop()
        while regs and 0 <= j < len(W) and n < limit:
            if (j, regs) in seen: break
            seen.add((j, regs)); n += 1; b = branch(W[j])
            if not b: regs = use(j, regs); j += 1; continue
            use(j, regs); w = W[j]; after = use(j + 1, regs) if j + 1 < len(W) else regs
            if b == 'b':
                o = w >> 26; likely = o in (20, 21, 22, 23) or o == 1 and w >> 17 & 1 or o in (17, 18) and w >> 17 & 1
                always = o == 4 and (w >> 21 & 31) == (w >> 16 & 31)
                work.append((j + 1 + sx(w), after))
                if always: break
                regs = regs if likely else after; j += 2; continue
            if b == 'j': work.append((((w & 0x3ffffff) * 4 - B) // 4, after)) if abs(((w & 0x3ffffff) * 4 - B) // 4 - j) < 4096 else res.add('argument') if after & set(range(4, 12)) else None; break
            if b == 'jr': 
                if 2 in after: res.add('returned')
                break
            if after & set(range(4, 12)): res.add('argument')
            regs = after - ({2, 3, 31, 24, 25, 1} | set(range(4, 16))); j += 2
    if slots and 'address' not in res:
        start = i
        while start > 0 and i - start < 4000 and not (W[start] >> 16 == 0x27bd and W[start] & 0x8000): start -= 1
        j = start + 1
        while j < len(W) and j - start < 6000 and not (W[j] >> 16 == 0x27bd and W[j] & 0x8000):
            w = W[j]; j += 1
            if w >> 26 in (0x23, 0x37, 0x1e) and w >> 21 & 31 == 29 and w & 0xffff in slots and 'address' in classify(W, j - 1, spill=False): res.add('address'); break
    return res
MIRROR = {0x3cf980, 0x3cfc5c, 0x3d00e0, 0x2d6220, 0x2d626c, 0x2d6c94, 0x5221ec, 0x543818, 0x543848}   # and 0x0fffffff, then or: read by hand
def uncached(W, i):
    """lui 0x2000/0x3000 that turns a pointer into its uncached mirror (the PSP uses the cached address instead)"""
    r = W[i] >> 16 & 31; a = B + i * 4; lib = 0x520c00 <= a < 0x545000 and W[i] & 0xffff == 0x2000
    if a in MIRROR: return True
    for j in range(i + 1, min(i + 40, len(W))):
        v = W[j]; o, s, t, d, f = v >> 26, v >> 21 & 31, v >> 16 & 31, v >> 11 & 31, v & 63
        if o == 0 and r in (s, t) and f in (0x25, 0x21, 0x2d) and s and t:
            if lib: return True
            for q in range(j + 1, min(j + 30, len(W))):
                x = W[q]; xo = x >> 26
                if (xo >= 0x20 or xo in (0x1e, 0x1f)) and x >> 21 & 31 == d: return True
                if xo in (0x2b, 0x3f) and x >> 16 & 31 == d: return False
            return False
        if o == 0 and r in (s, t) and f == 0x24 or o in (0x2b, 0x3f) and t == r or o in (13, 9) and s == r: return False
    return False
if __name__ == '__main__':
    import json, struct, sys, time
    from collections import Counter, defaultdict
    t = time.time(); b = open('build/stage1/original.elf', 'rb').read()[0x1000:]; W = struct.unpack_from('<1218040I', b, 0); T = struct.unpack_from('<1218040I', open('build/stage1/image.bin', 'rb').read(), 0)
    c = Counter(); ex = defaultdict(list)
    for i, w in enumerate(W):
        if w >> 26 == 15 and 0x10 <= w & 0xffff <= 0x99:
            r = ' '.join(sorted(classify(W, i))) or 'dead'; k = ('moved' if T[i] != w else 'NOT moved', r); c[k] += 1; ex[k].append(('%x' % (B + i * 4), '%x' % (w & 0xffff)))
    print('%.1f s' % (time.time() - t))
    for k, n in c.most_common(45): print('%6d %-10s %-34s' % (n, *k), ' '.join(':'.join(e) for e in ex[k][::max(1, n // 5)][:5]))
