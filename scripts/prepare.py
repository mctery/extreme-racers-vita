import hashlib, io, os, shutil, sys, zipfile
from PIL import Image, ImageDraw
GAME, OUT = sys.argv[1:3]
FILES = ['game.exe', 'rendererx86.dll', 'game/autoexec.cfg', 'game/cgamex86.dll', 'game/gamex86.dll', 'game/uix86.dll', 'game/game.pak', 'game/engine_sounds/engine.wav']
HINT = 'textures/lang_independent_gui/nitrohelp_txt.tga'

for name in FILES:
    to = os.path.join(OUT, name); os.makedirs(os.path.dirname(to), exist_ok=True)
    if not os.path.exists(to) or open(to, 'rb').read() != open(os.path.join(GAME, name), 'rb').read(): shutil.copyfile(os.path.join(GAME, name), to)
    print(hashlib.sha256(open(to, 'rb').read()).hexdigest()[:16], name)

hint = Image.open(io.BytesIO(zipfile.ZipFile(os.path.join(GAME, 'game/game.pak')).read(HINT))).convert('RGBA')
hint.paste((0, 0, 0, 0), (122, 0, 189, 32))
ring = Image.new('RGBA', (32 * 8, 32 * 8)); d = ImageDraw.Draw(ring)
d.ellipse((24, 24, 232, 232), fill=(0, 0, 0, 255)); d.ellipse((36, 36, 220, 220), fill=(255, 96, 96, 255)); d.ellipse((76, 76, 180, 180), fill=(0, 0, 0, 255)); d.ellipse((88, 88, 168, 168), fill=(0, 0, 0, 0))
hint.alpha_composite(ring.resize((32, 32), Image.LANCZOS), (139, 0))
to = os.path.join(OUT, 'game', HINT); os.makedirs(os.path.dirname(to), exist_ok=True); hint.save(to)
print('made', HINT)
