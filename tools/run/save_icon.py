"""Draws the icon of the savegame (own drawing, nothing of the game) -> runtime/boot/save_icon.h"""
import io, os
from PIL import Image, ImageDraw
S = 4; im = Image.new('RGB', (144 * S, 80 * S)); d = ImageDraw.Draw(im)
for y in range(80 * S): t = y / (80 * S); d.line([(0, y), (144 * S, y)], (int(60 + 110 * t), int(140 + 80 * t), int(225 + 20 * t)))
d.ellipse([-30 * S, 52 * S, 174 * S, 150 * S], (92, 170, 60)); d.ellipse([-30 * S, 57 * S, 174 * S, 155 * S], (150, 105, 60))
d.ellipse([50 * S, 14 * S, 94 * S, 58 * S], (38, 38, 44)); d.ellipse([58 * S, 20 * S, 70 * S, 30 * S], (120, 120, 130)); d.rectangle([66 * S, 9 * S, 78 * S, 17 * S], (70, 70, 80))      # a round bomb
d.arc([72 * S, -2 * S, 100 * S, 22 * S], 180, 330, (225, 200, 140), 2 * S)
for r, c in ((8, (255, 140, 30)), (5, (255, 225, 90))): d.ellipse([(98 - r) * S, (5 - r + 3) * S, (98 + r) * S, (5 + r + 3) * S], c)
b = io.BytesIO(); im.resize((144, 80), Image.LANCZOS).quantize(64).save(b, 'PNG', optimize=True); b = b.getvalue()
o = os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../runtime/boot/save_icon.h')
open(o, 'w', newline='\n').write('/* made by tools/run/save_icon.py */\nstatic const unsigned char save_icon[] __attribute__((aligned(64))) = {\n' + '\n'.join(','.join(map(str, b[i:i + 32])) + ',' for i in range(0, len(b), 32)) + '\n};\n'); print(len(b), 'bytes')
