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
# every instruction the helper really ran: the groups are in the stubs (count, then instruction, states, address each)
s = open('build/stage1/stubs.bin', 'rb').read(); S = struct.unpack('<%dI' % (len(s) // 4), s); G = {}
for i in range(len(S) - 3):
    m = S[i]
    if 0 < m < 64 and i + 3 * m < len(S) and 0x100000 <= S[i + 3] < 0x58d000 and w(S[i + 3]) == S[i + 1] and S[i + 2] < 64 and all(0x100000 <= S[i + 3 * q + 3] < 0x58d000 and w(S[i + 3 * q + 3]) == S[i + 3 * q + 1] for q in range(m)): G[S[i + 3]] = [S[i + 3 * q + 1] for q in range(m)]
NAME = {0: 'special', 1: 'regimm', 0x11: 'cop1', 0x12: 'vu0', 0x1c: 'mmi', 0x1a: 'ldl', 0x1b: 'ldr', 0x2c: 'sdl', 0x2d: 'sdr', 0x1e: 'lq', 0x1f: 'sq', 0x36: 'lqc2', 0x3e: 'sqc2', 0x37: 'ld', 0x3f: 'sd'}
def name(x):
    q = x >> 26; fn = x & 63; r = x >> 21 & 31
    if q == 0x12: return 'vu0 ' + ('rs%d' % r if r < 16 else 'fn%d' % fn if fn < 60 else 'ext%d' % ((x >> 4 & 0x7c) | x & 3))
    return NAME.get(q, 'op%x' % q) + (' fn%d' % fn if q in (0, 0x11) else ' fn%d/%d' % (fn, x >> 6 & 31) if q == 0x1c else ' rt%d' % (x >> 16 & 31) if q == 1 else '')
h = collections.Counter(); miss = 0; top = collections.Counter()
for i, v in enumerate(c):
    if not v: continue
    a = 0x100000 + i * 4
    if a not in G: miss += v; continue
    top[a] += v
    for x in G[a]: h[name(x)] += v
t2 = sum(h.values()); acc = 0; print('instructions per picture', t2 // n, 'groups not found', miss // n)
for k_, v in h.most_common(40): acc += v; print('  %-14s %7d %5.1f%% (sum %.1f%%)' % (k_, v // n, 100 * v / t2, 100 * acc / t2))
print('hottest places:'); [print('  %x %6d  %s' % (a, v // n, ' | '.join(name(x) for x in G[a]))) for a, v in top.most_common(24)]
