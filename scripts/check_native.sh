#!/bin/zsh
# check_native.sh <snap> <elf> <frames> <address> [...]: does the native version of these functions do the same as the translated one?
# Replays the snapshot twice, once with the functions at these addresses translated, and compares the game's memory afterwards.
# Differences below 0x908000 are what lies on the stack; floats may differ in the last digits.
cd "${0:A:h}"; P=../tools/venv/bin/python; S=${1:A}; E=${2:A}; N=$3; shift 3; T=../port/tmp
GUEST="" $P -I replay.py $S $E --frames $N --skip 1 --clock 2400 --out $T/native.bin --top 0 > $T/native.txt 2>&1 &
GUEST="$*" $P -I replay.py $S $E --frames $N --skip 1 --clock 2400 --out $T/guest.bin --probe probe_guest.py --top 0 > $T/guest.txt 2>&1; wait
grep -h 'stopped\|Error\|^about' $T/native.txt $T/guest.txt; $P memdiff.py $T/native.bin $T/guest.bin; rm -f $T/native.bin $T/guest.bin
