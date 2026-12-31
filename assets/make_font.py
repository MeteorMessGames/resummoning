# Builds src/font.h (ASCII 32-126) from DejaVu Sans Bold. Needs Pillow.
import sys
from PIL import Image, ImageDraw, ImageFont
H = 32
f = ImageFont.truetype(sys.argv[1], 26)
adv = [round(f.getlength(chr(c))) for c in range(32, 127)]
W = 512; x = y = 0; pos = []
im = Image.new('L', (W, 512)); d = ImageDraw.Draw(im)
for i, a in enumerate(adv):
    if x + a + 3 > W: x = 0; y += H
    d.text((x + 1, y), chr(32 + i), fill=255, font=f); pos.append((x, y, a)); x += a + 3
im = im.crop((0, 0, W, y + H))
px = [v // 17 for v in im.tobytes()]
with open(sys.argv[2], 'w') as o:
    o.write('/* Made by assets/make_font.py from DejaVu Sans Bold (assets/DEJAVU-LICENSE.txt). */\n')
    o.write(f'enum {{ FONT_W = {W}, FONT_ROWS = {y + H}, FONT_H = {H} }};\n')
    o.write('static const struct { short x, y, w; } font_at[95] = {' + ','.join('{%d,%d,%d}' % p for p in pos) + '};\n')
    o.write('/* One hex digit of opacity per pixel. */\nstatic const char *const font_px[] = {\n')
    for r in range(y + H): o.write('"' + ''.join('%x' % v for v in px[r * W:(r + 1) * W]) + '",\n')
    o.write('};\n')
