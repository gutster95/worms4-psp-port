"""dis.py addr...: compact listing of whole functions of the original program, disassembled through tools/run/ranges.sh (WSL)"""
import bisect, json, os, re, subprocess, sys
F = json.load(open('build/stage1/stage1.json'))['functions']
root = os.getcwd().replace('\\', '/'); wsl = '/mnt/' + root[0].lower() + root[2:]
want = []
for a in sys.argv[1:]:
    s = F[bisect.bisect_right(F, int(a, 16)) - 1]; want.append((s, F[bisect.bisect_right(F, s)]))
out = subprocess.run(['wsl', '-d', 'GT2PSPDev', '--', 'bash', wsl + '/tools/run/ranges.sh'] + ['%x:%x' % (s, e - s) for s, e in want],
                     capture_output=True, text=True, timeout=60).stdout
code = {}
for line in out.splitlines():
    m = re.match(r'\s+([0-9a-f]+):\t([0-9a-f]{8}) \t?(.*)', line)
    if m: code[int(m[1], 16)] = m[3].strip().replace('\t', ' ')
for s, e in want:
    print('== %x..%x' % (s, e)); row = []
    for a in range(s, e, 4):
        row.append('%x %s' % (a & 0xffff, code.get(a, '?')))
        if len(row) == 4: print(' | '.join(row)); row = []
    if row: print(' | '.join(row))
