# livearea.py <game.pak> <out folder>: the bubble icon and the LiveArea pictures, made only of the game's own menu picture
# (textures/lang_independent_gui/back_main.jpg). They are for the owner's own installation and not part of the port, whose own
# drawings are in port/assets. The Vita only accepts PNG files with a palette, in these sizes.
import io, os, sys, zipfile
from PIL import Image
PAK, OUT = sys.argv[1:3]
menu = Image.open(io.BytesIO(zipfile.ZipFile(PAK).read('textures/lang_independent_gui/back_main.jpg'))).convert('RGB')


def part(x, y, w, h, size):                     # of the picture as the game shows it, 1024x768
    return menu.resize((1024, 768), Image.LANCZOS).crop((x, y, x + w, y + h)).resize(size, Image.LANCZOS)


def save(im, name):
    path = os.path.join(OUT, name); os.makedirs(os.path.dirname(path), exist_ok=True)
    im.quantize(256, dither=Image.Dither.FLOYDSTEINBERG).save(path, optimize=True); print(name, im.size, os.path.getsize(path))


title = (20, 52, 900, 90)
icon = part(560, 300, 440, 440, (128, 128)); icon.paste(part(*title[:2], 900, 90, (128, 13)), (0, 4)); save(icon, 'icon0.png')
start = part(560, 320, 464, 262, (280, 158)); start.paste(part(*title[:2], 900, 90, (280, 28)), (0, 6)); save(start, 'livearea/contents/startup.png')
save(part(0, 0, 1024, 610, (840, 500)), 'livearea/contents/bg.png')
save(part(0, 0, 1024, 580, (960, 544)), 'pic0.png')
open(os.path.join(OUT, 'livearea/contents/template.xml'), 'w').write(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '../port/assets/livearea/contents/template.xml')).read())
