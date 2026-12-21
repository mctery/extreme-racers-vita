#!/bin/zsh
# play.sh <tag> [seconds]: runs the built port in ../emu (Vita3K) with the test script read from standard input (commands:
# src/port/input.cpp). Takes a picture of the window at each "shot" and stops at the end of the script.
# EMU=emu2 uses the second copy of the emulator, so two tests can run at the same time. EBOOT=<file> runs another build. CFG="key=value ..." adds lines to er.cfg, SETTINGS="name=value ..." settings of the game, for example ui_last_open_mission=9 for all tracks. Pictures: tmp/shots/<tag>_<name>.jpg, log: tmp/<tag>.log
HERE="${0:A:h}"; cd "$HERE"; T=${1:-play}; S=${2:-60}; E="${HERE:h}/${EMU:-emu}"; A="$E/portable/fs/ux0/app/ERACERS01"; D="$E/portable/fs/ux0/data/ExtremeRacers"
RUN="$E/Vita3K.app/Contents/MacOS/Vita3K"; pkill -f "$RUN" 2>/dev/null; sleep 0.3
mkdir -p "$A/sce_sys" tmp/shots; [ -x tmp/winlist ] || swiftc -O ../scripts/winlist.swift -o tmp/winlist
cp "${EBOOT:-build/eboot.bin}" "$A/eboot.bin"; cp build/param.sfo "$A/sce_sys/param.sfo"; cp -R assets/*.png assets/livearea "$A/sce_sys/"; rm -f "$D/er.log" tmp/shots/${T}_*.jpg(N)
cp ../original/raw/app/game/autoexec.cfg "$D/game/autoexec.cfg"    # the game saves its settings when it ends
for c in ${=SETTINGS}; do echo "set ${c%%=*} \"${c#*=}\"" >> "$D/game/autoexec.cfg"; done
cat > "$D/input.txt"; { echo "input_script=input.txt"; for c in ${=CFG}; do echo "$c"; done; } > "$D/er.cfg"
cd "$E"; "$RUN" --frontend sdl -r ERACERS01 > portable/run.log 2>&1 &
P=$!; cd "$HERE"
N=0; END=$((SECONDS+S)); sleep 1
while [ $SECONDS -lt $END ]; do
  sleep 0.15; L=$(grep -a -o 'script: shot .*' "$D/er.log" 2>/dev/null | sed -n "$((N+1))p")
  if [ -n "$L" ]; then N=$((N+1)); W=$(tmp/winlist Vita3K $P 2>/dev/null | head -1)
    [ -n "$W" ] && F="tmp/shots/${T}_${L#script: shot }.jpg" && screencapture -x -o -t jpg -l$W "$F" && sips -Z 960 "$F" >/dev/null && echo "shot ${L#script: shot }"; fi
  grep -a -q 'script: end' "$D/er.log" 2>/dev/null && break
  kill -0 $P 2>/dev/null || { echo "emulator exited"; break; }
done
kill $P 2>/dev/null; cp "$D/er.log" "tmp/$T.log"
grep -a -v -E 'gxm: |cores: |self-test|config: ' "tmp/$T.log" | tail -${LINES_SHOWN:-40} | cut -c1-200
grep -a -E '\|C\||crash|\[fault\]' "$E/portable/run.log" | cut -c1-200 | sort -u | head -5
