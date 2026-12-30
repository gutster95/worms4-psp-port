"""Complete list of function starts. Calls and data pointers do not name every function: some are only reached through
addresses built in code (lui/addiu) or never. Every piece of code that no known way reaches becomes an entry of its own."""
from width import branch, sx, B
import relocs
def reach(W, seeds, seen):
    wl = list(seeds)
    while wl:
        i = wl.pop()
        while 0 <= i < len(W) and not seen[i]:
            seen[i] = 1; w = W[i]; k = branch(w)
            if not k: i += 1; continue
            if i + 1 < len(W) and not branch(W[i + 1]): seen[i + 1] = 1
            if k == 'b':
                wl.append(i + 1 + sx(w))
                if w >> 26 == 4 and w >> 21 & 31 == w >> 16 & 31: break
            elif k == 'j': wl.append(((w & 0x3ffffff) * 4 - B) // 4); break
            elif k == 'jr': break
            i += 2
def complete(W, img, starts, pointers):
    """-> (function starts, other entries: switch targets and loose pieces)"""
    import struct
    N = len(W); F = set(starts); seen = bytearray(N); extra = set()
    for t, n in relocs.switch_tables(W).items(): extra.update(struct.unpack_from('<%dI' % n, img, t - B))
    ok = lambda p: B <= p < B + N * 4 and p & 3 == 0
    extra = {p for p in extra if ok(p)}
    reach(W, [(p - B) // 4 for p in F | extra], seen)
    ends = lambda i: i >= 2 and (branch(W[i - 2]) in ('jr', 'j') or W[i - 2] >> 26 == 4 and W[i - 2] >> 21 & 31 == W[i - 2] >> 16 & 31)
    # addresses in data that lead to unreached code are real entries
    for p in pointers:
        if ok(p) and not seen[(p - B) // 4]:
            i = (p - B) // 4; k = i
            while k > 0 and not W[k - 1]: k -= 1
            (F if p & 7 == 0 and (ends(k) or ends(i)) else extra).add(p); reach(W, [i], seen)
    for i in range(N):
        if seen[i] or not W[i]: continue
        k = i
        while k > 0 and not W[k - 1]: k -= 1
        p = B + i * 4; (F if p & 7 == 0 and i >= 2 and (branch(W[k - 2]) in ('jr', 'j') or branch(W[i - 2]) in ('jr', 'j') or k != i) else extra).add(p); reach(W, [i], seen)
    return F, extra
