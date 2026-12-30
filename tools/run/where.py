"""PSP address -> original address (for code inside the stubs: the image sites that jump there)"""
import struct, sys, bisect
D = 0x08800000; img = open('build/stage1/image.bin', 'rb').read(); T = struct.unpack_from('<1218040I', img, 0)
sites = sorted((((w & 0x3ffffff) << 2) - D, 0x100000 + i * 4) for i, w in enumerate(T) if w >> 26 == 2 and ((w & 0x3ffffff) << 2) - D >= 0x2000000)
for a in sys.argv[1:]:
    v = int(a, 16) - D
    if v >= 0x2000000: k = bisect.bisect_right(sites, (v, 1 << 40)) - 1; print(a, '-> stub', hex(sites[k][0]), 'of', hex(sites[k][1]))
    else: print(a, '->', hex(v))
