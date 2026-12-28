import sys
from PIL import Image, ImageDraw

ring = Image.new('RGBA', (32 * 8, 32 * 8))
d = ImageDraw.Draw(ring)
d.ellipse((24, 24, 232, 232), fill=(0, 0, 0, 255))
d.ellipse((36, 36, 220, 220), fill=(255, 96, 96, 255))
d.ellipse((76, 76, 180, 180), fill=(0, 0, 0, 255))
d.ellipse((88, 88, 168, 168), fill=(0, 0, 0, 0))
ring = ring.resize((32, 32), Image.LANCZOS)
out = []
for y in range(32):
    for x in range(32):
        r, g, b, a = ring.getpixel((x, y))
        out += [b, g, r, a] if a else [0, 0, 0, 0]
lines = ['#pragma once', '#include <cstdint>', '', 'namespace port', '{', '', 'const uint8_t NitroRing[32 * 32 * 4] =', '{']
for i in range(0, len(out), 32):
    lines.append('    ' + ', '.join('0x%02x' % v for v in out[i:i + 32]) + ',')
lines += ['};', '', '}', '']
open(sys.argv[1], 'w').write('\n'.join(lines))
