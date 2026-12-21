"""plain_art.py <folder>: draws the plain bubble icon and LiveArea of the port into <folder> (port/assets): a road at night and
the name, with Pillow's own font (Aileron, CC0). Nothing of the game's artwork is used, so these may go into a published installer.
icon0.png 128x128, livearea/contents/bg.png 840x500 and startup.png 280x158, with a palette (the Vita takes no other PNG);
template.xml is written as well.
"""
import os, sys
from PIL import Image, ImageDraw, ImageFont

ORANGE, RED, WHITE, YELLOW = (255, 170, 40), (150, 20, 20), (245, 245, 245), (255, 200, 40)


def scene(w, h, horizon):
    """Night sky over a road that runs to the horizon in the middle."""
    im = Image.new('RGB', (w, h))
    d = ImageDraw.Draw(im)
    for y in range(horizon):                                    # sky: dark blue to violet
        t = y / max(1, horizon - 1)
        d.line([(0, y), (w, y)], fill=(int(15 + 60 * t), int(20 + 10 * t), int(60 + 50 * t)))
    for y in range(horizon, h):                                 # ground: dark green
        t = (y - horizon) / max(1, h - horizon - 1)
        d.line([(0, y), (w, y)], fill=(int(20 + 15 * t), int(45 + 25 * t), int(25 + 10 * t)))
    for i, colour in enumerate((RED, ORANGE, YELLOW)):          # three stripes at the horizon
        y = horizon - 3 * (3 - i) * h // 160 - 2
        d.rectangle([0, y, w, y + max(1, h // 80)], fill=colour)
    cx, top, bottom = w / 2, horizon, h
    d.polygon([(cx - w * 0.01, top), (cx + w * 0.01, top), (cx + w * 0.42, bottom), (cx - w * 0.42, bottom)], fill=(40, 40, 46))
    for side in (-1, 1):                                        # white edges
        d.line([(cx + side * w * 0.01, top), (cx + side * w * 0.40, bottom)], fill=WHITE, width=max(1, w // 160))
    for k in range(7):                                          # yellow dashes, longer towards the bottom
        a, b = (k / 7) ** 1.8, ((k + 0.5) / 7) ** 1.8
        y1, y2 = top + (bottom - top) * a, top + (bottom - top) * b
        half = lambda y: 0.5 + (y - top) / (bottom - top) * w * 0.012
        d.polygon([(cx - half(y1), y1), (cx + half(y1), y1), (cx + half(y2), y2), (cx - half(y2), y2)], fill=YELLOW)
    return im, d


def save(im, path):
    im.quantize(256, dither=Image.Dither.FLOYDSTEINBERG).save(path, optimize=True)


def text(d, xy, words, size, fill=ORANGE, anchor='mm'):
    font = ImageFont.load_default(size=size)
    d.text(xy, words, font=font, fill=fill, anchor=anchor, stroke_width=max(2, size // 9), stroke_fill=RED)


def main(out):
    os.makedirs(os.path.join(out, 'livearea', 'contents'), exist_ok=True)
    im, d = scene(128, 128, 70)
    text(d, (64, 24), 'EXTREME', 24)
    text(d, (64, 50), 'RACERS', 26)
    save(im, os.path.join(out, 'icon0.png'))
    im, d = scene(840, 500, 250)
    text(d, (420, 110), 'EXTREME RACERS', 92)
    text(d, (420, 470), 'PS Vita port - uses your own game files', 22, fill=WHITE)
    save(im, os.path.join(out, 'livearea', 'contents', 'bg.png'))
    im, d = scene(280, 158, 80)
    text(d, (140, 42), 'START', 52)
    save(im, os.path.join(out, 'livearea', 'contents', 'startup.png'))
    with open(os.path.join(out, 'livearea', 'contents', 'template.xml'), 'w') as f:
        f.write('<?xml version="1.0" encoding="utf-8"?>\n<livearea style="a1" format-ver="01.00" content-rev="1">\n'
                '  <livearea-background>\n    <image>bg.png</image>\n  </livearea-background>\n'
                '  <gate>\n    <startup-image>startup.png</startup-image>\n  </gate>\n</livearea>\n')


if __name__ == '__main__':
    main(sys.argv[1] if len(sys.argv) > 1 else 'port/assets')
