#!/bin/zsh
# same.sh <tag> [races ...]: pictures of the grid of some races, drawn by the native functions and by the translated ones (translated=1), and how much they differ
cd "${0:A:h}/.."; T=$1; shift; R=(${@:-10 9 8 7 6}); export SETTINGS="ui_last_open_mission=9 ui_last_open_car=4"; C="timing_log=on sound=off $CFG"
{ printf 'menu\nwait 300\npress cross\nwait 800\n'
  for n in $R; do [ $n = 10 ] || { printf 'press left\n'; for i in $(seq $((10 - n))); do printf 'press cross\nwait 200\n'; done; printf 'press down\n'; }
    printf "press cross\nrace\nwait 250\nshot r$n\npress start\nwait 400\npress left\npress cross\nmenu\nwait 500\n"; done; echo end; } > tmp/same.in
(CFG="$C" LINES_SHOWN=1 ./play.sh ${T}n 70 < tmp/same.in > tmp/${T}n.out 2>&1) & (CFG="$C translated=1" EMU=emu2 LINES_SHOWN=1 ./play.sh ${T}t 100 < tmp/same.in > tmp/${T}t.out 2>&1) & wait
../tools/venv/bin/python - $T $R <<'P'
import sys
from PIL import Image, ImageChops
import numpy as np
T = sys.argv[1]; rows = []
for r in sys.argv[2:]:
    a, b = (Image.open('tmp/shots/%s%s_r%s.jpg' % (T, k, r)).convert('RGB') for k in 'nt'); w, h = a.size
    d = np.asarray(ImageChops.difference(a, b)).max(axis=2)[int(h * 0.06):]
    print('race %s: mean difference %.2f of 255, %.2f %% of the points differ by more than 24' % (r, d.mean(), 100 * (d > 24).mean()))
    rows.append([x.resize((600, 360)) for x in (a, b, Image.fromarray(np.clip(np.asarray(ImageChops.difference(a, b)).astype(int) * 4, 0, 255).astype('uint8')))])
s = Image.new('RGB', (1800, 360 * len(rows)))
for y, row in enumerate(rows):
    for x, p in enumerate(row): s.paste(p, (600 * x, 360 * y))
s.save('tmp/shots/%s_same.jpg' % T)
P
