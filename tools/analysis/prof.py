"""Helper calls per function and per instruction kind, from profile.raw (gfx.c)"""
import struct, sys, collections
b = open('emu/ppsspp/memstick/PSP/GAME/W4_boot/profile.raw', 'rb').read(); n = max(1, struct.unpack_from('<I', b)[0]); c = struct.unpack_from('<%dI' % (len(b) // 4 - 1), b, 4)
o = open('build/stage1/original.elf', 'rb').read()[0x1000:]; w = lambda a: struct.unpack_from('<I', o, a - 0x100000)[0]
import subprocess; import io, contextlib, runpy, os
F = sorted({a for a in range(0x100000, 0x58d000, 4) if False})
import json; F = json.load(open('build/stage1/stage1.json'))['functions']
f = collections.Counter(); k = collections.Counter(); tot = 0; import bisect
for i, v in enumerate(c):
    if not v: continue
    a = 0x100000 + i * 4; tot += v
    if F: j = bisect.bisect_right(F, a) - 1; f[F[j]] += v
    x = w(a); k[(x >> 26, x & 63 if x >> 26 in (0, 28, 17) else x >> 21 & 31 if x >> 26 == 18 and x >> 25 & 1 == 0 else x & 63 if x >> 26 == 18 else -1)] += v
print(n, 'pictures,', tot // n, 'calls per picture'); acc = 0
for a, v in f.most_common(int(sys.argv[1]) if len(sys.argv) > 1 else 45): acc += v; print('%x %8d %5.1f%% (sum %.1f%%)' % (a, v // n, 100 * v / tot, 100 * acc / tot))
print('kinds of the first instruction:', [(hex(a), hex(b), v // n) for (a, b), v in k.most_common(30)])
