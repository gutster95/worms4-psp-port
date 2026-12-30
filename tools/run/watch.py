"""Who writes to an address? The program must log 'WAITPOINT addr' (hex) and pause. usage: watch.py [seconds]"""
import sys, time, re, json; lim = float(sys.argv[1]) if len(sys.argv) > 1 else 25; sys.argv = [sys.argv[0], '49636']; sys.path.insert(0, 'tools/run')
import os; t0 = time.time(); a = None; R = 'emu/ppsspp/memstick/PSP/GAME/W4_boot/results.txt'
while not a:
    if time.time() - t0 > lim: sys.exit('no WAITPOINT')
    try: m = re.search(r'WAITPOINT ([0-9a-f]+)', open(R, errors='replace').read() if os.path.getmtime(R) > t0 else ''); a = m and int(m[1], 16)
    except OSError: pass
    time.sleep(.05)
import ppdbg; ppdbg.s.settimeout(lim)
print(ppdbg.ask('memory.breakpoint.add', address=a, size=4, enabled=True, log=True, read=False, write=True))
while time.time() - t0 < lim:
    r = json.loads(ppdbg.recv())
    if r.get('event') in ('cpu.stepping', 'log'):
        print(str(r)[:300])
        if r['event'] == 'cpu.stepping':
            g = ppdbg.ask('cpu.getAllRegs')['categories'][0]; v = dict(zip(g['registerNames'], g['uintValues'])); D = ppdbg.D
            print('pc %x ra %x (original)' % (v['pc'] - D, v['ra'] - D), ' '.join('%s=%x' % q for q in v.items())); print('calls:', ppdbg.chain(0, v['sp'])); break
