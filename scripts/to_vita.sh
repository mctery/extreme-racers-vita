#!/bin/zsh
SELF="${0:A}"; cd "${SELF:h}/../releases"; V=ftp://${2:-172.20.10.3:1337}; R=ux0:/data/ExtremeRacers; B=../port/tmp/back
files() { (cd ExtremeRacers; find . -type f ! -name .DS_Store | sed 's#^\./##' | LC_ALL=C sort); }
case $1 in
vpk)   curl -sS --connect-timeout 10 -T ExtremeRacers.vpk "$V/ux0:/downloads/ExtremeRacers.vpk" || exit 1
       mkdir -p "$B"; curl -sS -o "$B/vpk" "$V/ux0:/downloads/ExtremeRacers.vpk"; shasum -a 256 ExtremeRacers.vpk "$B/vpk"
       cmp "$B/vpk" ExtremeRacers.vpk && echo "sent, the same on the Vita"; rm -rf "$B";;
log)   L=../analysis/vita_logs; N=$(date +%Y-%m-%d_%H%M)
       curl -sS --connect-timeout 10 -o "$L/er_$N.log" "$V/$R/er.log" && curl -sS -o "$L/autoexec_$N.cfg" "$V/$R/game/autoexec.cfg" && ls -la "$L";;
data)  curl -s --connect-timeout 10 "$V/ux0:/data/" | grep -q ' ExtremeRacers$' && { echo "$R is there already"; exit 1; }
       (cd ExtremeRacers; find . -type d | sed 's#^\.##' | LC_ALL=C sort) | while read -r d; do curl -s --connect-timeout 10 -Q "MKD $R$d" "$V/" -o /dev/null; done
       files | while read -r f; do curl -sS --ftp-method nocwd --connect-timeout 10 -T "ExtremeRacers/$f" "$V/$R/$f" && echo "sent $f"; done;;
exe)   I=${INSTALLER:-../original/extreme_racers.exe}; [ -f "$I" ] || { echo "$I is missing"; exit 1; }
       curl -s --connect-timeout 10 -Q "MKD $R" "$V/" -o /dev/null
       curl -sS --ftp-method nocwd --connect-timeout 10 -T "$I" "$V/$R/extreme_racers.exe" || exit 1
       mkdir -p "$B"; curl -sS --ftp-method nocwd -o "$B/exe" "$V/$R/extreme_racers.exe"; shasum -a 256 "$I" "$B/exe"
       cmp "$B/exe" "$I" && echo "sent, the same on the Vita"; rm -rf "$B";;
check) rm -rf "$B"; mkdir -p "$B"; bad=0
       curl -sS -o "$B/vpk" "$V/ux0:/downloads/ExtremeRacers.vpk"; cmp "$B/vpk" ExtremeRacers.vpk || bad=1
       for f in ${(f)"$(files)"}; do curl -sS --create-dirs --ftp-method nocwd -o "$B/$f" "$V/$R/$f"; cmp "$B/$f" "ExtremeRacers/$f" || bad=1; done
       [ $bad = 0 ] && echo "all the same"; rm -rf "$B";;
*)     cat <<'EOF'
to_vita.sh vpk|exe|log|data|check [address]: sends releases/ to a Vita whose VitaShell has its FTP server open (default 172.20.10.3:1337).
  vpk    releases/ExtremeRacers.vpk as ux0:/downloads/ExtremeRacers.vpk, and compares it (to be installed by hand in VitaShell)
  exe    GameTop's installer ($INSTALLER, else original/extreme_racers.exe) as ux0:/data/ExtremeRacers/extreme_racers.exe,
         and compares it. The port unpacks the game from it when it starts
  log    gets er.log and the saved settings into analysis/vita_logs/, with the time in their names
  data   releases/ExtremeRacers/ as ux0:/data/ExtremeRacers/, for an installer built without the game's files (build.py --game-files '').
         Refuses when that folder exists: the progress is saved in it
  check  reads everything back and compares it with what was sent. After the first game the saved settings differ
EOF
       ;;
esac
