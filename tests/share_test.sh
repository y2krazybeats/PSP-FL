#!/bin/bash
# The Wi-Fi share page: nothing without the code, everything with it, a pause after too many wrong codes.
cd "$(dirname "$0")/.."
T=$(mktemp -d); mkdir -p $T/PSPFL/projects $T/PSPFL/exports; head -c 300000 /dev/urandom > "$T/PSPFL/exports/My beat_01.wav"; echo private > $T/PSPFL/secret.txt
gcc -g -O1 -fsanitize=address,undefined -std=gnu11 -w -Isrc/core -Isrc/plat tests/share_test.c src/core/share.c src/core/storage.c src/plat/plat_host.c -o $T/t || exit 1
PSPFL_ROOT=$T/PSPFL $T/t 12 > $T/log & sleep 1
C=$(sed -n 's/^code //p' $T/log); W=$(( (10#$C + 1) % 10000 )); W=$(printf %04d $W); U=http://127.0.0.1:8080; bad=0
get() { curl -s --noproxy '*' --path-as-is -m 5 "$@"; }
ok() { if eval "$2"; then echo "ok   $1"; else echo "FAIL $1"; bad=1; fi; }
ok "front page asks for the code" '! get $U/ | grep -q "My beat" && get $U/ | grep -q "name=c"'
ok "old links without the code are gone" '! get "$U/f/exports/My%20beat_01.wav" | cmp -s - "$T/PSPFL/exports/My beat_01.wav"'
ok "wrong code shows nothing" '! get $U/$W/ | grep -q "My beat"'
ok "code in the address (QR) works" 'get -L $U/$C | grep -q "My beat"'
ok "typed code works" 'get -L "$U/?c=$C" | grep -q "My beat"'
ok "file arrives whole" 'get "$U/$C/f/exports/My%20beat_01.wav" | cmp -s - "$T/PSPFL/exports/My beat_01.wav"'
ok "no way out of the folder" '! get "$U/$C/f/exports/..%2fsecret.txt" | grep -q private && ! get "$U/$C/f/exports/../secret.txt" | grep -q private'
for i in $(seq 10); do get $U/$W/ > /dev/null; done
ok "pauses after 10 wrong codes" '! get -L $U/$C/ | grep -q "My beat" && get $U/ | grep -q "Too many"'
wait; rm -rf $T; exit $bad
