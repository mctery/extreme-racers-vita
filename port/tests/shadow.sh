#!/bin/zsh
# shadow.sh: shadows of the cars, alone at a wall and with six cars (1 minute). Pictures in tmp/shots/sha_sheet.jpg
cd "${0:A:h}/.."
(printf "menu\nwait 300\npress down\npress cross\nwait 800\npress cross\nrace\nwait 4800\nshot a\nhold r\nwait 3000\nshot b\nstick 250\nwait 900\nstick 0\nwait 1800\nshot c\nwait 2500\nshot d\nend\n" | CFG='console_log=on timing_log=on' LINES_SHOWN=1 ./play.sh sha 42 > tmp/sha.out 2>&1) &
(printf "menu\nwait 300\npress cross\nwait 800\npress cross\nrace\nwait 3000\nshot a\nhold r\nwait 1500\nshot b\nwait 1500\nshot c\ndraws\nend\n" | EMU=emu2 CFG='console_log=on timing_log=on' LINES_SHOWN=1 ./play.sh shb 42 > tmp/shb.out 2>&1) &
wait; cat tmp/sha.out tmp/shb.out | grep -v '^shot'; grep -a 'opengl:' tmp/sha.log tmp/shb.log | tail -8 | cut -c1-230
../tools/venv/bin/python ../scripts/sheet.py tmp/shots/sha_sheet.jpg tmp/shots/sha_{a,b,c,d}.jpg tmp/shots/shb_{a,b}.jpg
