"""Decide which data words are addresses. Short strings ("abc\\0") look like addresses in 0x100000..0x9935a4."""
import struct
from collections import Counter
B, TEXT_END, END = 0x100000, 0x5a57e0, 0x9935a4
SECTIONS = [('c_class_sect', 0x5a8e80, 49472), ('.data', 0x5b5000, 1437952), ('.rodata', 0x714100, 964728),
            ('typeinfo', 0x7ff978, 24224), ('.gcc_except_table', 0x805880, 92), ('.sdata', 0x805900, 220)]
# unaligned words checked by hand to be addresses: character class table of the C library
VERIFIED = {0x7803ec, 0x7803f4,
            0x800ed8, 0x800918, 0x8007f8, 0x800798, 0x7e1a50, 0x7fb200, 0x7fb268,      # type descriptions
            0x7136fc, 0x705cd8, 0x70f728}                                              # single virtual functions
NOT_ADDRESS = {0x5c4d6c, 0x75a948, 0x7d9970, 0x7d99b8, 0x7b1784}                                 # the text "P32", bit fields, a colour
# blocks of numbers: kernel patch code and memory map, Shift-JIS table, video tables, bits of 2/pi
NUMBERS = [(0x6fe24c, 0x6ff8b8), (0x5c9d6c, 0x5c9e08), (0x7ec518, 0x7ee290), (0x7fcde0, 0x7fcee8)]
FIELDS = (0x5b5f00, 0x5d0000)  # descriptions of object fields: flags << 16 | offset, e.g. 0x210058
# Words xxxx0000: sizes << 16 in the table of classes (0x7ff97c..0x8057bc) and offsets << 16 in member tables;
# only these four are addresses (checked one by one, tools/analysis/structs.py)
REAL_0000 = {0x5b5790, 0x5c1cb4, 0x7081ac, 0x7ff520}
def number(at, p, starts): return not p & 0xffff and at not in REAL_0000 or at in NOT_ADDRESS or any(l <= at < h for l, h in NUMBERS) or FIELDS[0] <= at < FIELDS[1] and p < TEXT_END and p not in starts
def switch_tables(W):
    """address -> number of entries, from the code: sltiu index, count / lui+addiu table / lw / jr"""
    out = {}
    for i, w in enumerate(W):
        if w >> 26 or w & 63 != 8 or w >> 21 & 31 == 31: continue
        r = w >> 21 & 31
        for j in range(i - 1, max(i - 14, 0), -1):
            if W[j] >> 26 != 0x23 or W[j] >> 16 & 31 != r: continue
            hi = lo = cnt = None; off = ((W[j] & 0xffff) ^ 0x8000) - 0x8000
            for k in range(j - 1, max(j - 14, 0), -1):
                x = W[k]; o = x >> 26
                if o == 9 and lo is None and x >> 21 & 31 == x >> 16 & 31: lo = ((x & 0xffff) ^ 0x8000) - 0x8000
                if o == 15 and hi is None: hi = (x & 0xffff) << 16
                if o == 11 and cnt is None: cnt = x & 0xffff
            if hi and lo is not None and cnt and cnt <= 600 and TEXT_END <= hi + lo + off < 0x800000: out[hi + lo + off] = cnt
            break
    return out
def find(img, W, starts):
    """-> (addresses of words to relocate, doubtful ones, statistics)"""
    good, doubt, st = [], [], Counter(); table = {t + k * 4 for t, n in switch_tables(W).items() for k in range(n)}
    for name, a, size in SECTIONS:
        v = struct.unpack_from('<%dI' % (size // 4), img, a - B)
        inside = lambda p: B <= p <= END and p & 3 == 0
        pr = lambda c: 32 <= c < 127
        texty = lambda p: all(pr(p >> s & 255) for s in (0, 8, 16)) and p >> 24 == 0
        for i, p in enumerate(v):
            if not (B <= p < END or p in (END, 0x993600)): continue        # _end itself: start of the heap
            at = a + i * 4
            if at in VERIFIED: good.append(at); st[name, 'verified by hand'] += 1; continue
            if at in table and p < TEXT_END: good.append(at); st[name, 'switch table'] += 1; continue
            if number(at, p, starts): st[name, 'number'] += 1; continue
            if p & 3: st[name, 'unaligned, not an address'] += 1; continue
            before = v[i - 1] if i else 0
            if (before == 0xffff0000 and p < TEXT_END or p in starts and not all(pr(before >> s & 255) for s in (0, 8, 16, 24))):
                good.append(at); st[name, 'pointer to method' if before == 0xffff0000 else 'function start'] += 1; continue
            nb = [v[j] for j in (i - 2, i - 1, i + 1, i + 2) if 0 <= j < len(v)]
            strong = sum(1 for x in nb if inside(x) and not texty(x))
            if texty(p):
                prev = v[i - 1] if i else 0
                tail = i and all(pr(prev >> s & 255) for s in (0, 8, 16, 24))
                if tail or not strong: st[name, 'text'] += 1; continue
                if p >= TEXT_END or p not in starts: doubt.append((at, p))
            if p < TEXT_END:
                w = W[(p - B) // 4]
                if p not in starts and not strong and w >> 16 != 0x27bd: st[name, 'isolated, not a function'] += 1; doubt.append((at, p)); continue
                st[name, 'code'] += 1
            else: st[name, 'data'] += 1
            good.append(at)
    # Second pass: words that look like short strings but sit in a table (switch, string list, class table):
    # a pointer close by leads to nearly the same place, or several pointers surround a function address.
    A = struct.unpack_from('<%dI' % (len(img) // 4), img, 0); G = set(good); open_ = []
    for name, a, size in SECTIONS:
        for at in range(a, a + size // 4 * 4, 4):
            i = (at - B) // 4; p = A[i]; q = A[i - 1]
            if not B <= p < END or p & 3 or at in G or number(at, p, starts) or all(32 <= q >> s & 255 < 127 for s in (0, 8, 16, 24)): continue
            open_.append((at, i, p, name))
    # A word of .data that leads exactly to the start of a text is an address, also without a safe neighbour
    # (names of the crate types at 5b7d6c: "8:s"). Short texts themselves live in .rodata ("Hit", "pow").
    def text_start(p):
        if not 0x5b5000 <= p < B + len(img) - 8 or p % 8 or img[p - B - 1]: return False
        s = img[p - B:img.find(b'\0', p - B)]
        return len(s) >= 2 and all(32 <= c < 127 or c in (9, 10) for c in s)
    for at, i, p, name in open_:
        if name == '.data' and text_start(p): G.add(at); st[name, 'start of a text'] += 1
    more = True
    while more:
        more = False
        for c in open_:
            at, i, p, name = c
            if at in G: continue
            nb = [A[j] for j in range(i - 4, i + 5) if j != i and B + j * 4 in G]
            if any(abs(p - x) < 0x4000 for x in nb) or p in starts and len(nb) > 1: G.add(at); st[name, 'in a table'] += 1; more = True
    good = sorted(G); doubt = [(at, p) for at, i, p, name in open_ if at not in G]
    return good, doubt, st
