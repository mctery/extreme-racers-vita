"""One picture out of several: sheet.py <out.jpg> <pictures...>"""
import sys
from PIL import Image
a = [Image.open(f).resize((800, 480)) for f in sys.argv[2:]]
o = Image.new('RGB', (1600 if len(a) > 1 else 800, 480 * ((len(a) + 1) // 2)))
for n, i in enumerate(a): o.paste(i, ((n % 2) * 800, (n // 2) * 480))
o.save(sys.argv[1], quality=88)
