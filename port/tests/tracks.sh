#!/bin/zsh
# tracks.sh: a single race of 25 seconds on each of the four tracks after the first, with the game's own driver (1.5 minutes). Pictures in tmp/shots/tr_sheet.jpg
cd "${0:A:h}/.."
one() { printf "menu\nwait 300\npress down\npress cross\nwait 800\npress up\n"; for i in $(seq $1); do printf "press cross\nwait 500\n"; done; printf "press down\nshot m$1\npress cross\nrace\nwait 3000\nautopilot\nwait 6000\nshot a$1\nwait 8000\nshot b$1\nwait 8000\nshot c$1\nwait 3000\nend\n"; }
export SETTINGS="ui_last_open_mission=9 ui_last_open_car=4" CFG='console_log=on timing_log=on' LINES_SHOWN=1
(one 1 | ./play.sh t1 55; one 3 | ./play.sh t3 55) > tmp/t13.out 2>&1 &
(export EMU=emu2; one 2 | ./play.sh t2 55; one 4 | ./play.sh t4 55) > tmp/t24.out 2>&1 &
wait; grep -v '^shot' tmp/t13.out tmp/t24.out
for t in 1 2 3 4; do grep -a -i 'maps/.*line\|Opening track' tmp/t$t.log | head -1 | cut -c1-120; grep -a 'opengl: [0-9]' tmp/t$t.log | tail -5 | cut -c1-165; grep -a 'error' tmp/t$t.log | sort | uniq -c | head -3; done
../tools/venv/bin/python ../scripts/sheet.py tmp/shots/tr_sheet.jpg $(for t in 1 2 3 4; do for k in m a b c; do echo tmp/shots/t${t}_$k$t.jpg; done; done); sips -Z 1900 tmp/shots/tr_sheet.jpg >/dev/null
