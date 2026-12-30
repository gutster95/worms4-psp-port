"""Work of the CPU per picture, second by second, from logs of plain runs: work.py <log> ..."""
import re, sys
for f in sys.argv[1:]:
    s = open(f, errors='replace').read(); L = [tuple(map(int, m)) for m in re.findall(r'work (\d+) us a picture, most (\d+), (\d+) of (\d+)[^\n]*\nfps (\d+)[^\n]*?draws (\d+)', s)]
    a = [i for i, r in enumerate(L) if r[1] > 5000000]; L = L[a[-1] + 1:] if a else L; n = sum(r[3] for r in L) or 1
    print('%s: %d pictures, %.1f ms on average, %d over 33 ms, %d fps lost' % (f, n, sum(r[0] * r[3] for r in L) / n / 1000, sum(r[2] for r in L), sum(max(0, 30 - r[4]) for r in L)))
    print('  ' + ' '.join('%.0f/%.0f' % (r[0] / 1000, r[1] / 1000) for r in L))
