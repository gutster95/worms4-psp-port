"""Print memory of the running emulator. usage: mem.py addr[:len][*] ... (original addresses below 2000000 are moved; * follows the pointer stored there)"""
import sys, re, struct, base64; a = sys.argv; sys.argv = [a[0], '49636']; sys.path.insert(0, 'tools/run')
import ppdbg
for x in a[1:]:
    m = re.match(r'([0-9a-f]+)(?::([0-9a-f]+))?((?:\*[0-9a-f]*)*)$', x); p = int(m[1], 16); n = int(m[2] or '40', 16); p += 0x8800000 if p < 0x2000000 else 0
    rd = lambda p, n: base64.b64decode(ppdbg.ask('memory.read', address=p, size=n)['base64'])
    for s in re.findall(r'\*([0-9a-f]*)', m[3]): p = struct.unpack('<I', rd(p, 4))[0] + int(s or '0', 16)
    b = rd(p, n); print('%s = %x:' % (x, p))
    for i in range(0, len(b) - 15, 16): print('  %08x ' % (p + i), ' '.join('%08x' % v for v in struct.unpack_from('<4I', b, i)), ''.join(chr(c) if 32 <= c < 127 else '.' for c in b[i:i + 16]))
