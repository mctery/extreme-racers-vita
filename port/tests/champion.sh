#!/bin/zsh
# champion.sh <tag> [seconds]: every race of the championship for a while (8 s) with six cars, five in each copy of the emulator, one after the other without leaving the game.
# Prints draws and main thread time per race; pictures in tmp/shots/<tag>_sheet.jpg
cd "${0:A:h}/.."; T=$1; W=${2:-8}; export SETTINGS="ui_last_open_mission=9 ui_last_open_car=4" CFG="console_log=on timing_log=on $CFG" LINES_SHOWN=1
some() { printf 'menu\nwait 300\npress cross\nwait 800\n'         # the page opens with the last race each time
  for n in $@; do [ $n = 10 ] || { printf 'press left\n'; for i in $(seq $((10 - n))); do printf 'press cross\nwait 200\n'; done; printf 'press down\n'; }
    printf "log RACE $n\npress cross\nrace\nwait 3000\nautopilot\nwait $((W * 500 - 500))\nshot r${n}a\nwait $((W * 500 - 500))\nshot r${n}b\npress start\nwait 400\npress left\npress cross\nmenu\nwait 500\n"; done; echo end; }
(some 10 9 8 7 6 | ./play.sh ${T}a $((W * 5 + 60)) > tmp/${T}a.out 2>&1) & (some 5 4 3 2 1 | EMU=emu2 ./play.sh ${T}b $((W * 5 + 60)) > tmp/${T}b.out 2>&1) & wait
grep -v '^shot' tmp/${T}a.out tmp/${T}b.out | cut -c1-200
cat tmp/${T}a.log tmp/${T}b.log | grep -a 'RACE\|opengl: [0-9]\|Opening track\|maps/' | awk '/RACE/ { if (r) print r, "draws most", d, "ms most", m, "mean", s / (n ? n : 1), "least fps", f; r = $0; d = m = s = n = 0; f = 99 } /opengl: / { split($0, a, /[ ,]+/); for (i in a) { if (a[i] == "draws") dr = a[i - 1]; if (a[i] == "between") ms = a[i - 2]; if (a[i] == "fps") fp = a[i - 1] } if (dr > 60) { ++n; s += ms; if (dr > d) d = dr; if (ms > m) m = ms; if (fp < f) f = fp } } END { print r, "draws most", d, "ms most", m, "mean", s / (n ? n : 1), "least fps", f }'
grep -a -h -i 'error\|aligned\|fatal' tmp/${T}a.log tmp/${T}b.log | sort | uniq -c | head -5
../tools/venv/bin/python ../scripts/sheet.py tmp/shots/${T}_sheet.jpg tmp/shots/${T}[ab]_r*.jpg; sips -Z 1800 tmp/shots/${T}_sheet.jpg > /dev/null
