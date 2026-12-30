"""lui constants between the end of the image and the end of PS2 memory: fixed addresses the program may compute with."""
import json, struct, bisect
from collections import defaultdict
b = open('build/stage1/original.elf', 'rb').read()[0x1000:]; B = 0x100000; W = struct.unpack_from('<1218040I', b, 0)
F = json.load(open('build/stage1/stage1.json'))['functions']; d = defaultdict(list)
for i, w in enumerate(W):
    if w >> 26 == 15 and (0x9a <= w & 0xffff <= 0x200 or w & 0xffff in (0x2000, 0x2010, 0x3000, 0x3010, 0x1100, 0x1101)): d[w & 0xffff].append(B + i * 4)
for k, v in sorted(d.items()): print('%04x x%d' % (k, len(v)), ' '.join('%x' % a for a in v[:10]))
