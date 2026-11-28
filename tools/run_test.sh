#!/bin/sh
# Headless test run of the build in build/pc (or $BUILD): tools/run_test.sh <name> [seconds] [game]
# Screenshots every PBW_SHOTS_EVERY frames (default 300) in build/pc/shots_<name>,
# log in build/pc/<name>.log (symbolized stack on a crash). Keys: PBW_KEYS.
# The save (PBW_SAVE, default test.sav) is deleted first so that every run
# starts the same way; PBW_KEEP_SAVE=1 keeps it (reload tests).
name=${1:-run}
secs=${2:-150}
game=${3:-pokeblack}
dir=${BUILD:-$(dirname "$0")/../build/pc}
cd "$dir" || exit 1
mkdir -p "shots_$name"
[ "${PBW_KEEP_SAVE:-0}" = 1 ] || rm -f "${PBW_SAVE:-test.sav}"
PBW_HEADLESS=1 PBW_MUTE=${PBW_MUTE-1} PBW_SAVE=${PBW_SAVE:-test.sav} PBW_SHOTS="shots_$name" \
PBW_SHOTS_EVERY=${PBW_SHOTS_EVERY:-300} PBW_RTC=${PBW_RTC:-2026-11-25-14:00} \
    timeout "$secs" "./$game.exe" > "$name.out" 2> "$name.log"
echo "exit $?"
grep -v "pb2:stack\|pb2:fn" "$name.log" | tail -${TAILN:-15}
if grep -q "pb2:stack" "$name.log"; then
    python ../../tools/symbolize.py "$game.exe" "$name.log" 2>&1 | grep "pb2:stack" | grep -v "  run$" | head -14
    grep "pb2:fn" "$name.log" | tail -6
fi
ls "shots_$name" | tail -2
