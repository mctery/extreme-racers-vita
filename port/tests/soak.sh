#!/bin/zsh
# soak.sh [A] [B]: A, ten races after one another, each ended after a few seconds (2 minutes); B, three races of one lap driven by the
# game's own driver, with result and unlocking (5 minutes). The second press of cross closes "Congratulations". Both at once without arguments.
cd "${0:A:h}/.."; W=${*:-A B}
python3 - > tmp/soakA.txt <<'PY'
print("menu\nwait 300\npress cross\nwait 800")
for i in range(1,11):
    print(f"press cross\nrace\nwait 3000\nhold r\nwait 1500\nrelease r\nfinish\nwait 1500\npress cross\nmenu\nwait 1000")
print("shot end\nend")
PY
python3 - > tmp/soakB.txt <<'PY'
print("menu\nwait 300\npress cross\nwait 800")
for i in range(1,4):
    print(f"shot m{i}\npress cross\nwait 700\npress cross\nrace\nwait 3000\npoke 65385c 1\nautopilot\nwait 20000\nshot r{i}\nwait 65000\nshot w{i}\npress cross\nmenu\nwait 1000")
print("shot end\nend")
PY
[[ $W != *A* ]] || (CFG='console_log=on timing_log=on' LINES_SHOWN=1 ./play.sh soakA 200 < tmp/soakA.txt > tmp/soakA.out 2>&1) &
[[ $W != *B* ]] || (EMU=emu2 CFG='console_log=on timing_log=on' LINES_SHOWN=1 ./play.sh soakB 330 < tmp/soakB.txt > tmp/soakB.out 2>&1) &
wait
