"""Joins the pictures the program wrote (512x272, 5650) into one sheet: shots.py out.png [folder]"""
import sys, glob, struct, zlib, os
d = sys.argv[2] if len(sys.argv) > 2 else 'emu/ppsspp/memstick/PSP/GAME/W4_boot'
fs = sorted(glob.glob(d + '/shot*.raw'), key=lambda f: int(''.join(c for c in os.path.basename(f) if c.isdigit())))[:12]
W, H, C = 480, 272, 3; R = (len(fs) + C - 1) // C; img = bytearray(W * C * R * H * 3)
for k, f in enumerate(fs):
    b = open(f, 'rb').read()
    if len(b) < 512 * H * 2: continue
    for y in range(H):
        px = struct.unpack_from('<480H', b, y * 1024); o = ((k // C * H + y) * W * C + k % C * W) * 3
        img[o:o + W * 3] = bytes(v for p in px for v in ((p & 31) * 255 // 31, (p >> 5 & 63) * 255 // 63, (p >> 11) * 255 // 31))
def ch(t, b): return struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t + b))
st = W * C * 3; raw = b''.join(b'\0' + img[y * st:(y + 1) * st] for y in range(R * H))
open(sys.argv[1], 'wb').write(b'\x89PNG\r\n\x1a\n' + ch(b'IHDR', struct.pack('>IIBBBBB', W * C, R * H, 8, 2, 0, 0, 0)) + ch(b'IDAT', zlib.compress(raw, 6)) + ch(b'IEND', b'')); print(len(fs), 'pictures')
