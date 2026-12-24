#!/bin/bash
# Two copies of the app + the practice bot in one jam, over real sockets and the real server.
cd "$(dirname "$0")/.."
O=${1:-shots_jam}; rm -rf $O; mkdir -p $O/a $O/b
for p in a b; do mkdir -p $O/$p/root; cp -r data/PSPFL $O/$p/root/; done
printf 'name=Krazy\r\nserver=127.0.0.1:7790\r\ncode=\r\n' > $O/a/root/PSPFL/jam.txt
./server/jam_server 7790 > $O/server.log & S=$!
run() { PSPFL_REALTIME=1 PSPFL_SCRIPT=$2 PSPFL_SHOTS=$O/$1/shots PSPFL_ROOT=$O/$1/root/PSPFL timeout 90 ./pspfl_host 2> $O/$1/err.log; }
run a tools/s_jam_a.txt & A=$!
for i in $(seq 100); do C=$(sed -n 's/^code=\([A-Z]*\).*/\1/p' $O/a/root/PSPFL/jam.txt); [ -n "$C" ] && break; sleep 0.2; done
echo "room $C"
printf "name=Vita kid\r\nserver=127.0.0.1:7790\r\ncode=$C\r\n" > $O/b/root/PSPFL/jam.txt
(sleep 6; timeout 40 ./server/jam_bot 127.0.0.1:7790 $C Bot > $O/bot.log) &
run b tools/s_jam_b.txt
wait $A; kill $S
python3 - $O <<'P'
import sys, glob, os
from PIL import Image
for f in glob.glob(sys.argv[1] + "/*/shots/*.ppm"): Image.open(f).save(f[:-4] + ".png"); os.remove(f)
P
for p in a b; do echo "== $p"; python3 tools/ui_audit.py $O/$p/shots || exit 1; cat $O/$p/err.log; done
cat $O/server.log; cat $O/bot.log | head -30
grep -q '3 players' $O/server.log || { echo 'they never met'; exit 1; }
grep -q 'The host removed me' $O/bot.log || { echo 'remove did not work'; exit 1; }
exit 0
