#!/bin/bash
# Plays a button script on the PC build, saves screenshots + audio, then runs the UI checks.
cd "$(dirname "$0")/.."
script=${1:-tools/s_tour.txt}
out=${2:-shots}
rm -rf "$out"; mkdir -p "$out"
rm -rf simms; mkdir -p simms; cp -r data/PSPFL simms/PSPFL
[ -d tools/sim_extra ] && cp -r tools/sim_extra/. simms/PSPFL/
PSPFL_SCRIPT=$script PSPFL_SHOTS=$out PSPFL_ROOT=simms/PSPFL timeout 600 ./pspfl_host 2> "$out/stderr.log"
python3 - "$out" <<'P'
import sys, glob, os
from PIL import Image
for f in glob.glob(sys.argv[1] + "/*.ppm"):
    Image.open(f).save(f[:-4] + ".png"); os.remove(f)
P
python3 tools/ui_audit.py "$out"
python3 tools/edge_check.py "$out"
