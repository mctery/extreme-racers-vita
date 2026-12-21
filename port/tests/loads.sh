#!/bin/zsh
# The archive is read from the card here (preload=off): the replay does not know what the game had in memory.
# loads.sh <tag>: snapshots before the start of the game and before a race is loaded, with the build in build/, then where the main thread's time goes (tmp/snaps/<tag>_start.txt, _load.txt)
cd "${0:A:h}/.."; T=$1; mkdir -p tmp/snaps; D=portable/fs/ux0/data/ExtremeRacers; P=../tools/venv/bin/python
printf 'wait 300\nend\n' > tmp/ls.in; printf 'menu\nwait 300\npress cross\nwait 1500\nsnap load\npress cross\nwait 500\nend\n' > tmp/ll.in
(CFG="timing_log=on snapshot=start sound=off preload=off $CFG" LINES_SHOWN=1 ./play.sh ${T}s 30 < tmp/ls.in > tmp/ls.out 2>&1) &
EMU=emu2 CFG="timing_log=on sound=off preload=off $CFG" LINES_SHOWN=1 ./play.sh ${T}l 30 < tmp/ll.in > tmp/ll.out 2>&1; wait
cp build/er.elf tmp/snaps/$T.elf; mv ../emu/$D/start.snap tmp/snaps/${T}_start.snap; mv ../emu2/$D/load.snap tmp/snaps/${T}_load.snap
for r in start:4 load:14; do $P -I ../scripts/replay.py tmp/snaps/${T}_${r%:*}.snap tmp/snaps/$T.elf --frames ${r#*:} --top 70 --limit 60 --save tmp/snaps/${T}_${r%:*}.pickle > tmp/snaps/${T}_${r%:*}.txt 2>&1 & done; wait
grep -h 'frames (ms' tmp/snaps/${T}_start.txt tmp/snaps/${T}_load.txt | cut -c1-700
