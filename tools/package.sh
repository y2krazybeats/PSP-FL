#!/bin/bash
set -e
cd "$(dirname "$0")/.."
V="${1:?version, e.g. v1.0.0}"
OUT="${2:-builds/released}"
[ -f EBOOT.PBP ] || { echo "build EBOOT.PBP first (make)"; exit 1; }
D="$(mktemp -d)/PSP-FL-$V"
G="$D/PSP/GAME/PSPFL"
mkdir -p "$G"
cp EBOOT.PBP "$G/"
cp -r data/PSPFL/. "$G/"
for d in samples projects exports midi templates; do mkdir -p "$G/$d"; done
printf 'Put your WAV samples here.\r\n' > "$G/samples/put your sounds here.txt"
printf 'Put .mid files here, then use SELECT > Import MIDI.\r\n' > "$G/midi/put midi files here.txt"
sed 's/$/\r/' "docs/HOW TO INSTALL.txt" > "$D/HOW TO INSTALL.txt"
mkdir -p "$OUT"
OUT="$(cd "$OUT" && pwd)"
rm -f "$OUT/PSP-FL-$V.zip"
(cd "$(dirname "$D")" && TZ=UTC zip -qrX "$OUT/PSP-FL-$V.zip" "PSP-FL-$V")
rm -rf "$(dirname "$D")"
ls -la "$OUT"
