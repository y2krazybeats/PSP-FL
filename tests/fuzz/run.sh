#!/bin/bash
# Mutation-fuzzes the song, WAV and MIDI loaders under AddressSanitizer + UBSan.
# Usage: bash tests/fuzz/run.sh [iterations]
set -e
cd "$(dirname "$0")/../.."
N=${1:-20000}
OUT=$(mktemp -d)
SRC="$(ls src/core/*.c src/syrum/*.c src/mp3/*.c) src/plat/plat_host.c"
FLAGS="-g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -std=gnu11 -w -Isrc/core -Isrc/syrum -Isrc/mp3 -Isrc/plat -Isrc/ui"
for h in project wav midi; do gcc $FLAGS tests/fuzz/driver.c tests/fuzz/fz_$h.c $SRC -lm -o "$OUT/fz_$h"; done
export ASAN_OPTIONS=detect_leaks=0
"$OUT/fz_project" "$N" 1 tools/sim_extra/projects/*.dsfl
"$OUT/fz_midi" "$N" 2 tools/sim_extra/midi/*.mid
"$OUT/fz_wav" "$N" 3 data/PSPFL/kit/*.wav
rm -rf "$OUT"
