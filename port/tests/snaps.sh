#!/bin/zsh
# snaps.sh <tag> [race] [ms ...]: snapshots r0, r1 ... of a race of the championship (1 to 10, normally 1) with the build in build/, the first
# 400 ms after the start, the others after these times, then the time per function of two frames of each (tmp/snaps/<tag>_r*.txt)
cd "${0:A:h}/.."; T=$1; N=${2:-1}; shift; [ $# -gt 0 ] && shift; W=(400 ${@:-6000 8000 8000}); [ $# -eq 0 ] && W=(400 6000 8000 8000)
mkdir -p tmp/snaps; D=../${EMU:-emu2}/portable/fs/ux0/data/ExtremeRacers; P=../tools/venv/bin/python
{ printf 'menu\nwait 300\npress cross\nwait 800\n'
  [ $N = 1 ] || { printf 'press left\n'; for i in $(seq $((10 - N))); do printf 'press cross\nwait 200\n'; done; printf 'press down\n'; }
  printf 'press cross\nrace\nwait 3000\nautopilot\n'; for i in {1..$#W}; do printf "wait $W[i]\nsnap r$((i - 1))\nshot r$((i - 1))\n"; done; printf 'wait 300\nend\n'; } > tmp/snaps_$T.in
[ $N = 1 ] || export SETTINGS="ui_last_open_mission=9 ui_last_open_car=4"
EMU=${EMU:-emu2} CFG="timing_log=on console_log=on sound=off $CFG" LINES_SHOWN=1 ./play.sh $T 60 < tmp/snaps_$T.in; cp build/er.elf tmp/snaps/$T.elf
for i in {1..$#W}; do r=r$((i - 1)); mv $D/$r.snap tmp/snaps/${T}_$r.snap
  $P -I ../scripts/replay.py tmp/snaps/${T}_$r.snap tmp/snaps/$T.elf --frames 2 --skip 1 --top 70 --limit 40 --save tmp/snaps/${T}_$r.pickle > tmp/snaps/${T}_$r.txt 2>&1 & done; wait
grep -h 'frames (ms' tmp/snaps/${T}_r*.txt | cut -c1-160
