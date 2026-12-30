"""Where single long pictures spend their time: spikes.py <name> [n] [least ms]; needs build/samples_<name>.raw and build/psp_<name>.log of psp_prof.sh (the LONG lines carry the time)."""
import sys, re, io, contextlib, collections, struct
run, ntop, least = sys.argv[1], int(sys.argv[2]) if len(sys.argv) > 2 else 12, int(sys.argv[3]) if len(sys.argv) > 3 else 60
sys.argv = ['samp.py', 'build/samples_%s.raw' % run, '1']
with contextlib.redirect_stdout(io.StringIO()): exec(open('tools/analysis/samp.py').read())
for l in open('build/psp_%s.log' % run, errors='replace'):
    m = re.match(r'LONG (\d+): (\d+) ms, (\d+) draws, until (\d+)', l)
    if not m or int(m[2]) < least: continue
    pic, ms, draws, upto = map(int, m.groups()); first = upto - ms * 1000
    s = [name(p) for p, _, t in S if 0 <= ((t - first) & 0xffffffff) < ms * 1000]
    if s: print('%d: %d ms, %d samples: %s' % (pic, ms, len(s), ', '.join('%s %d' % x for x in collections.Counter(s).most_common(ntop))))
