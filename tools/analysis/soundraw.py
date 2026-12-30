"""Looks at sound.raw (written with snddump.txt next to the program: 44.1 kHz, stereo, 16 bit): level per second, jumps, full scale.
   soundraw.py <sound.raw> [out.wav]"""
import array, sys, wave
a = array.array('h'); a.frombytes(open(sys.argv[1], 'rb').read()); n = 44100 * 2
print('seconds', round(len(a) / n, 1)); row = []
for s in range(0, len(a) - n + 1, n):
    x = a[s:s + n:2]; y = a[s + 1:s + n:2]; lev = sum(map(abs, x)) // len(x); r = sum(map(abs, y)) // len(y); step = sum(abs(p - q) for p, q in zip(x, x[1:])) // len(x)
    zero = sum(1 for p in x if p == 0) * 100 // len(x); row.append('%d:%d/%d step %d zero %d%% max %d' % (s // n, lev, r, step, zero, max(max(x), -min(x))))
print('\n'.join(row))
if len(sys.argv) > 2:
    w = wave.open(sys.argv[2], 'wb'); w.setnchannels(2); w.setsampwidth(2); w.setframerate(44100); w.writeframes(a.tobytes()); w.close()
