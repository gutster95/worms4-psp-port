"""layout_prep.py used | in | out: the steps of tools/run/layout_all.sh around the search (layout.c)"""
import sys, json, struct
mode = sys.argv[1]; sys.argv = ['x']; exec(open('tools/analysis/icache.py').read().split("if __name__")[0]); L = 'tools/recomp/layout.json'
fs = sorted({k[0] for k in n if not isinstance(k[0], str)})
if mode == 'used':
    json.dump({'used': ' '.join('%x' % a for a in sorted({ids[t] for t in set(T) if t < 0x8000})), 'order': ' '.join('%x' % f for f in fs)}, open(L, 'w'))
elif mode == 'in':
    u = {f: i for i, f in enumerate(fs)}; base = min(place[k] for k in n if not isinstance(k[0], str)); assert base % 8192 == 0, hex(base)
    used = {int(a, 16) for a in json.load(open(L))['used'].split()}
    al = sorted((k for k in place if isinstance(k[0], str) and k in n or k[0] in u and k[1] in used), key=place.get); num = {k: i for i, k in enumerate(al)}
    P_ = [(u[k[0]] if not isinstance(k[0], str) else -1, size[k], place[k]) for k in al]; tr = [num[k] for k in S]
    open('build/layout.in', 'wb').write(struct.pack('<4i', base, len(fs), len(P_), len(tr)) + b''.join(struct.pack('<3i', *p) for p in P_) + struct.pack('<%dI' % len(tr), *tr))
    print('now %.0f misses per picture' % sim(place))
else:
    o = struct.unpack('<%dI' % len(fs), open('build/layout.out', 'rb').read()); j = json.load(open(L)); j['order'] = ' '.join('%x' % fs[i] for i in o); json.dump(j, open(L, 'w'))
