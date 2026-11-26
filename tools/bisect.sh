#!/bin/sh
# Finds a mistranslated function by bisection: interpreting [lo, hi) must make
# the run pass. tools/bisect.sh <lo hex> <hi hex> <seconds> <pass command>
# <pass command> is run in build/pc with $LOG set to the run's log; exit 0 = pass.
# Example pass test: 'grep -q "tag  5" $LOG && ! grep -q OS_Terminate $LOG'
lo=$((0x$1)); hi=$((0x$2)); secs=$3; test=$4
cd "$(dirname "$0")/../${BUILD:-build/pc}" || exit 1
run() {   # $1 $2: range interpreted
    r=$(printf "%08X-%08X" $1 $2)
    PBW_INTERP_RANGE=$r PBW_HEADLESS=1 PBW_MUTE=1 PBW_SAVE=bisect.sav PBW_RTC=2026-11-25-14:00 \
        timeout "$secs" ./${EXE:-pokeblack}.exe > bisect.out 2> bisect.log
    LOG=bisect.log sh -c "$test"
}
while [ $((hi - lo)) -gt 2 ]; do
    mid=$(( (lo + hi) / 2 & ~1 ))
    if run $lo $mid; then
        hi=$mid
    else
        lo=$mid
    fi
    printf "bisect: %08X-%08X\n" $lo $hi
done
printf "culprit near %08X\n" $lo
