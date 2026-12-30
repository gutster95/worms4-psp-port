"""Difference of two directories with screenshots (shot<n>.raw, 512x272, 16 bits): shotdiff.py <old> <new>"""
import glob, os, struct, sys
num = lambda f: int(''.join(c for c in os.path.basename(f) if c.isdigit()))
for f in sorted(glob.glob(sys.argv[2] + '/shot*.raw'), key=num):
    g = os.path.join(sys.argv[1], os.path.basename(f))
    if not os.path.exists(g): print(os.path.basename(f), 'only in the new ones'); continue
    a, b = open(f, 'rb').read(), open(g, 'rb').read(); n = big = m = 0
    for y in range(272):
        p = struct.unpack_from('<480H', a, y * 1024); q = struct.unpack_from('<480H', b, y * 1024)
        if p == q: continue
        for x in range(480):
            if p[x] == q[x] or (y < 16 and x > 455): continue          # FPS counter
            d = max(abs((p[x] & 31) - (q[x] & 31)), abs((p[x] >> 5 & 63) - (q[x] >> 5 & 63)) // 2, abs((p[x] >> 11) - (q[x] >> 11)))
            n += 1; big += d > 2; m = max(m, d)
    print(os.path.basename(f), n, 'pixels differ,', big, 'by more than 2, at most', m, 'of 31')
