"""layout_prep.py used | in | out: the steps of tools/run/layout_all.sh around the search (layout.c)"""
import sys, json, struct
mode = sys.argv[1]; sys.argv = ['x']; exec(open('tools/analysis/icache.py').read().split("if __name__")[0]); L = 'tools/recomp/layout.json'
fs = sorted({k[0] for k in n if not isinstance(k[0], str)})
if mode == 'used':
    json.dump({'used': ' '.join('%x' % a for a in sorted({ids[t] for t in set(T) if t < 0x8000})), 'order': ' '.join('%x' % f for f in fs)}, open(L, 'w'))
OWN = 'runtime/boot/own_order.txt'; B2 = 0x8804000
def units():                                   # our functions that ran and can be moved (each has its own section), in their present order: name -> (address, size)
    import subprocess, os
    t = open('build/w4boot.map.txt').read().split(); own_ = {t[i]: (int(t[i + 1], 16), int(t[i + 2], 16)) for i in range(0, len(t), 3)}
    ran = {k[0][4:] for k in n if isinstance(k[0], str)}; return {k: v for k, v in sorted(own_.items(), key=lambda q: q[1]) if k in ran}
if mode == 'in':
    U = units(); us = list(U); u = {f: i for i, f in enumerate(fs)}; u.update({'our ' + f: len(fs) + i for i, f in enumerate(us)}); start = {'our ' + f: B2 + v[0] for f, v in U.items()}
    base = min(place[k] for k in n if not isinstance(k[0], str)); assert base % 8192 == 0, hex(base); used = {int(a, 16) for a in json.load(open(L))['used'].split()}
    al = sorted((k for k in place if isinstance(k[0], str) and k in n or k[0] in u and k[1] in used), key=place.get); num = {k: i for i, k in enumerate(al)}; z = [0] * len(u); P_ = []
    for k in al:
        if k[0] in start: P_.append((u[k[0]], size[k], place[k] - start[k[0]]))
        elif not isinstance(k[0], str): P_.append((u[k[0]], size[k], z[u[k[0]]])); z[u[k[0]]] += size[k]
        else: P_.append((-1, size[k], place[k]))
    for f, v in U.items(): z[u['our ' + f]] = v[1] + 3 & ~3
    tr = [num[k] for k in S]; open('build/layout.in', 'wb').write(struct.pack('<6i', base, B2, len(u), len(fs), len(P_), len(tr)) + struct.pack('<%di' % len(z), *z) + b''.join(struct.pack('<3i', *p) for p in P_) + struct.pack('<%dI' % len(tr), *tr)); json.dump(us, open('build/layout_own.json', 'w'))
    print('now %.0f misses per picture, %d functions of the game, %d of ours' % (sim(place), len(fs), len(us)))
elif mode == 'out':
    us = json.load(open('build/layout_own.json')); o = struct.unpack('<%dI' % (len(fs) + len(us)), open('build/layout.out', 'rb').read()); j = json.load(open(L)); j['order'] = ' '.join('%x' % fs[i] for i in o[:len(fs)]); json.dump(j, open(L, 'w'))
    open(OWN, 'w', newline='\n').write(''.join(us[i - len(fs)] + '\n' for i in o[len(fs):]))
