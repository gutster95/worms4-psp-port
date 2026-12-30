"""phases.py log: the stop watches of a run (timed.txt, kids.txt) as a table: ms (calls) per picture for light, middle and heavy pictures"""
import re, sys
T = open(sys.argv[1], encoding='latin1').read().splitlines(); C = ('light <300', 'middle 300-550', 'heavy >550'); n = [0] * 3; ms = [0] * 3; tab = {}; draws = fps = 0
if not any(l.startswith('done') for l in T): print('the run did not end cleanly')
for l in T:
    if l.startswith('fps'):
        draws = int(re.search(r'draws (\d+)', l)[1]); fps = int(l.split()[1].strip(','))
    elif l.startswith('times:') and draws >= 150 and fps >= 5:
        k = 0 if draws < 300 else 1 if draws <= 550 else 2; n[k] += 1; ms[k] += 1000 / fps
        for a, t, c in re.findall(r'([0-9a-f]{6}) (\d+\.\d+) ms \((\d+)\)', l):
            e = tab.setdefault(a, [[0, 0] for _ in C]); e[k][0] += float(t); e[k][1] += int(c)
print('%-10s' % 'function' + ''.join('%20s' % c for c in C)); print('%-10s' % 'seconds' + ''.join('%20d' % x for x in n)); print('%-10s' % 'picture' + ''.join('%17.1f ms' % (m / x if x else 0) for m, x in zip(ms, n)))
i = 2 if n[2] else 1
for a, e in sorted(tab.items(), key=lambda q: -q[1][i][0])[:45]: print('%-10s' % a + ''.join('%11.2f (%5.1f) ' % (v[0] / max(1, x), v[1] / max(1, x)) for v, x in zip(e, n)))
