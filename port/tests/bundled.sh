#!/bin/zsh
# bundled.sh: the game's files only in the installer (app0:ExtremeRacers/), as on a Vita whose installer was built with them and
# whose ux0:data/ExtremeRacers/ holds nothing yet. In ../emu2: its data folder is put aside meanwhile and comes back afterwards.
# A short race and back to the menu (1 minute). The settings that the game saves have to land in the data folder, and nothing
# in the installer's folder may change.
cd "${0:A:h}/.."; R="${0:A:h:h:h}"; E=$R/emu2/portable/fs/ux0; A=$E/app/ERACERS01; D=$E/data/ExtremeRacers; G=$R/releases/ExtremeRacers
[ -e $D.keep ] && { echo "$D.keep is there: an earlier run did not finish"; exit 1; }
mv $D $D.keep && mkdir -p $D && rm -rf $A/ExtremeRacers && cp -R $G $A/ExtremeRacers || exit 1
printf 'menu\nwait 300\npress cross\nwait 800\npress cross\nrace\nwait 3000\nshot race\nhold r\nwait 1500\nrelease r\nfinish\nwait 1500\npress cross\nmenu\nwait 1500\nshot menu\nend\n' > tmp/bundled.in
EMU=emu2 CFG='timing_log=on' LINES_SHOWN=1 ./play.sh bundled 90 < tmp/bundled.in 2>&1 | grep -v 'autoexec.cfg: No such file'
sum() { (cd $1 && find . -type f | LC_ALL=C sort | xargs shasum -a 256) }
[ "$(sum $G)" = "$(sum $A/ExtremeRacers)" ] && echo "installer folder: unchanged" || echo "installer folder: CHANGED"
echo "written to the data folder:"; (cd $D && find . -type f | LC_ALL=C sort | xargs ls -l | awk '{print "  " $5, $9}')
grep -a -E 'game files|pak: |loading: |SetCurrentDirectory|not opened|cannot|\[error\]|\[fault\]' tmp/bundled.log | cut -c1-160 | head -20
rm -rf $A/ExtremeRacers $D && mv $D.keep $D && echo "emu2 restored"
