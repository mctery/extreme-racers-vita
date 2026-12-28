#!/bin/zsh
cd "${0:A:h}/.."; R="${0:A:h:h:h}"; E=$R/emu2/portable/fs/ux0; A=$E/app/ERACERS01; D=$E/data/ExtremeRacers; G=$R/releases/ExtremeRacers
I=${1:-$R/original/extreme_racers.exe}
[ -f "$I" ] || { echo "usage: unpack.sh [extreme_racers.exe]"; exit 1; }
[ -e $D.keep ] && { echo "$D.keep is there: an earlier run did not finish"; exit 1; }
mv $D $D.keep && mkdir -p $D && rm -rf $A/ExtremeRacers && cp "$I" $D/extreme_racers.exe || exit 1
printf 'menu\nwait 300\npress cross\nwait 800\npress cross\nrace\nwait 3000\nshot race\nhold r\nwait 1500\nrelease r\nfinish\nwait 1500\npress cross\nmenu\nwait 1500\nshot menu\nend\n' > tmp/unpack.in
EMU=emu2 CFG='timing_log=on' LINES_SHOWN=1 ./play.sh unpack 300 < tmp/unpack.in 2>&1 | grep -v 'autoexec.cfg: No such file'
bad=0
for f in ${(f)"$(cd $G && find . -type f ! -name .DS_Store ! -name er.cfg | LC_ALL=C sort)"}; do
  [ $f = ./game/autoexec.cfg ] && continue
  cmp -s "$G/$f" "$D/$f" || { echo "different: $f"; bad=1; }
done
[ $bad = 0 ] && echo "unpacked files: the same as releases/ExtremeRacers"
for f in $D/**/*.part(N); do echo "left over: ${f#$D/}"; done
grep -a -E 'unpacking|nitro hint|progress|game files|loading: |\[error\]|\[fault\]' tmp/unpack.log | cut -c1-160 | head -20
rm -rf $D && mv $D.keep $D && echo "emu2 restored"
