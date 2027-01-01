"""Changes to the original program before it is translated.
16:9: the game gives its cameras the edges of the picture as numbers, always 4:3 (0.64 x 0.48, zoomed 0.7 x 0.525, 0.3889 x 0.2917). Here the width becomes that of the PSP's screen; the game
computes the projection and what lies outside of the picture from it, so nothing is missing at the sides. The camera of
texts and displays gets wider too: they keep their shape, and the converter moves those of a match to the new edges (wide_displays); gfx.c does the rest (shades, menus, what waits outside).
W4_43=1 (tests) leaves the 4:3 picture, stretched."""
import os, struct
WIDE = (480 / 272) / (4 / 3)
# address of the lui, whose ori comes next; value it must have
WIDTHS = ((0x12947c, -0.64), (0x129488, 0.64), (0x129508, 0.3888889), (0x129514, -0.3888889), (0x129e84, 0.7), (0x129e94, 0.64), (0x14301c, 0.7), (0x14302c, 0.64))

# out to the sides like the displays (single lui: whole steps): the weapon panel, its middle and the limits of its pointer, to the right; the box that explains a weapon, frame and title
# (menus count in steps of two units), to the left. The text of the box: converter, wide_help
PANEL = ((0x29f134, 140, 244), (0x29f0fc, 286, 390), (0x29f108, -6, 98), (0x29c9d0, -95, -147), (0x29ce58, -99, -151),
         (0x17af1c, 330, 440))      # half the width of the black bars above and below a scene


def read(path):
    b = bytearray(open(path, 'rb').read())
    if os.environ.get('W4_43'): return bytes(b)
    for a, old in WIDTHS:
        at = a - 0x100000 + 0x1000; hi, lo = struct.unpack_from('<2I', b, at); have = struct.unpack('<f', struct.pack('<I', (hi & 0xffff) << 16 | lo & 0xffff))[0]
        if hi >> 16 != 0x3c01 or lo >> 16 != 0x3421 or abs(have - old) > 1e-5: raise SystemExit('16:9: other code than expected at %x' % a)
        v = struct.unpack('<I', struct.pack('<f', old * WIDE))[0]; struct.pack_into('<2I', b, at, hi & 0xffff0000 | v >> 16, lo & 0xffff0000 | v & 0xffff)
    for a, old, new in PANEL:
        at = a - 0x100000 + 0x1000; w, = struct.unpack_from('<I', b, at); o, n = (struct.unpack('<I', struct.pack('<f', x))[0] for x in (old, new))
        if w != 0x3c010000 | o >> 16 or o & 0xffff or n & 0xffff: raise SystemExit('16:9: other code than expected at %x' % a)
        struct.pack_into('<I', b, at, 0x3c010000 | n >> 16)
    return bytes(b)
