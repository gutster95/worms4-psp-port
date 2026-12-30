"""Shows translated code: dist.py start length (hex, original addresses), following jumps into the stub area."""
import struct, sys
D = 0x08800000; img = open('build/stage1/image.bin', 'rb').read(); st = open('build/stage1/stubs.bin', 'rb').read()
rd = lambda a: struct.unpack_from('<I', st, a - 0x2000000)[0] if a >= 0x2000000 else struct.unpack_from('<I', img, a - 0x100000)[0]
def show(a, ind=''):
    n = 0
    while n < 70:
        w = rd(a); o = w >> 26; t = ''
        if o in (2, 3): t = ' -> %x' % (((w & 0x3ffffff) << 2) - D)
        elif o in (1, 4, 5, 6, 7, 20, 21, 22, 23): t = ' br %x' % (a + 4 + ((w & 0xffff ^ 0x8000) - 0x8000) * 4)
        print('%s%x: %08x op %02x fn %02x rs %d rt %d rd %d imm %04x%s' % (ind, a, w, o, w & 63, w >> 21 & 31, w >> 16 & 31, w >> 11 & 31, w & 0xffff, t))
        if o == 0 and w & 63 == 9:                                     # helper call: data words follow
            k = rd(a + 8); print(ind + '   helper', ['%08x/%x@%x' % (rd(a + 12 + q * 12), rd(a + 16 + q * 12), rd(a + 20 + q * 12)) for q in range(k)]); a += 12 + k * 12; n += 1; continue
        a += 4; n += 1
        if o == 2 and rd(a) == 0 and ind: 
            if rd(a + 4) >> 26 in (2,) or n > 40: return
a, l = int(sys.argv[1], 16), int(sys.argv[2], 16)
for p in range(a, a + l, 4):
    w = rd(p); t = ((w & 0x3ffffff) << 2) - D
    print('%x: %08x%s' % (p, w, ' -> stub %x' % t if w >> 26 == 2 and t >= 0x2000000 else ''))
if len(sys.argv) > 3:
    for s in sys.argv[3:]: print('--', s); show(((rd(int(s, 16)) & 0x3ffffff) << 2) - D, '  ')
