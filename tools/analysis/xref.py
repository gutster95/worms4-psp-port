"""xref.py addr...: code that forms the address with lui+addiu/ori/load/store, calls to it, and data words holding it"""
import struct, sys, json, bisect
b = open('build/stage1/original.elf', 'rb').read()[0x1000:]; B = 0x100000; W = struct.unpack_from('<1218040I', b, 0)
F = json.load(open('build/stage1/stage1.json'))['functions']; fn = lambda a: F[bisect.bisect_right(F, a) - 1]
want = {int(a, 16) for a in sys.argv[1:]}; up = {}; out = {a: [] for a in want}
for i, w in enumerate(W):
    a = B + i * 4; o, rs, rt, im = w >> 26, w >> 21 & 31, w >> 16 & 31, w & 0xffff
    if o == 15: up[rt] = (im << 16, i)
    elif (o in (9, 13) or o >= 32) and rs in up and i - up[rs][1] < 60:
        v = up[rs][0] + (im if o == 13 else (im ^ 0x8000) - 0x8000)
        if v in want: out[v].append('%s %x in %x' % ('addr' if o in (9, 13) else 'load/store', a, fn(a)))
    elif o in (2, 3) and (w & 0x3ffffff) << 2 in want: out[(w & 0x3ffffff) << 2].append('call %x in %x' % (a, fn(a)))
for o in range(0x4a8000, len(b) - 3, 4):
    v = struct.unpack_from('<I', b, o)[0]
    if v in want: out[v].append('data %x' % (B + o))
for a in sorted(want): print('%x: %d refs' % (a, len(out[a])), '; '.join(out[a][:14]))
