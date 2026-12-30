"""Compact listing of functions: show.py file.s start end ; prologue/epilogue saves and nops left out"""
import sys, re
L = open(sys.argv[1]).read().split('\n'); a, b = int(sys.argv[2], 16), int(sys.argv[3], 16); o = []
for l in L:
    m = re.match(r'\s*([0-9a-f]+):\s+[0-9a-f]{8}\s+(\S+)\s*(.*)', l)
    if not m or not a <= int(m[1], 16) < b: continue
    i, x = m[2], m[3].strip()
    if i == 'nop' or i in ('sq', 'lq', 'sd', 'ld') and re.match(r'(s\d|ra),\d+\(sp\)', x): continue
    o.append('%s %s %s' % (m[1][-4:], i, x))
print('\n'.join(' | '.join(o[k:k + 4]) for k in range(0, len(o), 4)))
