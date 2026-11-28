#!/bin/sh
# Translates and builds one game, both languages:
#   tools/build_all.sh black|white [build dir]
# ROMs are taken from $ROMS (default D:/data/LUC/pokemonall/roms). Run heavy jobs
# through D:/data/LUC/pokemonall/tools/heavy.sh on the shared machine.
set -e
game=${1:-black}
ROMS=${ROMS:-/d/data/LUC/pokemonall/roms}
cd "$(dirname "$0")/.."
BEN="$ROMS/Pokemon - Black Version (USA, Europe) (NDSi Enhanced).nds"
BFR="$ROMS/Pokemon - Version Noire (France) (NDSi Enhanced).nds"
WEN="$ROMS/Pokemon - White Version (USA, Europe) (NDSi Enhanced).nds"
WFR="$ROMS/Pokemon - Version Blanche (France) (NDSi Enhanced).nds"
R=tools/recomp
# Local SDL2 source (avoids a download); override with $SDL2_SRC.
SDL2_SRC=${SDL2_SRC:-D:/data/LUC/pokemonall/decomp/pokeheartgold-master/pokeheartgold-master/build-clang/_deps/sdl2-src}
SDLOPT=""
[ -d "$SDL2_SRC" ] && SDLOPT="-DFETCHCONTENT_SOURCE_DIR_SDL2=$SDL2_SRC"
if [ "$game" = black ]; then
    [ -f build/waddr_bfr.json ] || python $R/waddr.py "$BEN" "$BFR" ../pokeblack build/waddr_bfr.json
    python $R/recomp.py ../pokeblack build/rc --lang en --rom "$BEN" | tail -1
    python $R/recomp.py ../pokeblack build/rc_fr --lang fr --addr-map build/waddr_bfr.json --rom "$BFR" | tail -1
    out=${2:-build/pc}
    cmake -S . -B "$out" -G Ninja -DCMAKE_C_COMPILER=clang -DPBW_VERSION=black $SDLOPT > /dev/null
else
    [ -f build/waddr.json ] || python $R/waddr.py "$BEN" "$WEN" ../pokeblack build/waddr.json
    [ -f build/waddr_wfr.json ] || python $R/waddr.py "$BEN" "$WFR" ../pokeblack build/waddr_wfr.json
    python $R/recomp.py ../pokeblack build/rc_w --version white --lang en --addr-map build/waddr.json --rom "$WEN" | tail -1
    python $R/recomp.py ../pokeblack build/rc_wfr --version white --lang fr --addr-map build/waddr_wfr.json --rom "$WFR" | tail -1
    out=${2:-build/pc_w}
    cmake -S . -B "$out" -G Ninja -DCMAKE_C_COMPILER=clang -DPBW_VERSION=white $SDLOPT > /dev/null
fi
cmake --build "$out" -j"${HEAVY_JOBS:-5}" 2>&1 | grep -E " error|Linking C executable" || true
