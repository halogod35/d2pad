#!/bin/sh
# stage.sh - offline proxy test (Windows; no game needed, the game folder is never touched).
#
#   sh scripts/build.sh dev tests
#   sh tests/stage.sh <path to the ORIGINAL ijl11.dll>   (e.g. <game>/_orig/ijl11.dll)
#
# Three stage folders under build/stage/, each run by testhost.exe (a 32-bit loader):
#   normal/   d2pad dev build + a copy of the original as ijl11o.dll  (normal case)
#   noorig/   d2pad only                                              (ijl11o.dll missing)
#   fakepad/  normal + fakexinput.dll as xinput1_4.dll                (scripted pad, change logging)
# testhost exits 0 when the version struct came from the real library.
set -eu
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
ORIG="${1:-}"
[ -n "$ORIG" ] && [ -f "$ORIG" ] || { echo "usage: sh tests/stage.sh <original ijl11.dll>" >&2; exit 1; }
B="$ROOT/build"
P="${PATCH:-113c}"                      # which patch build to stage (build/<patch>/dev)
for f in $P/dev/ijl11.dll tests/testhost.exe tests/fakexinput.dll; do
    [ -f "$B/$f" ] || { echo "stage: $B/$f missing - run: sh scripts/build.sh dev tests" >&2; exit 1; }
done
S="$B/stage"
mkdir -p "$S/normal" "$S/noorig" "$S/fakepad"
cp -f "$ORIG" "$S/normal/ijl11o.dll"
cp -f "$ORIG" "$S/fakepad/ijl11o.dll"
cp -f "$B/tests/fakexinput.dll" "$S/fakepad/xinput1_4.dll"
rc=0
for d in normal noorig fakepad; do
    cp -f "$B/$P/dev/ijl11.dll" "$B/tests/testhost.exe" "$S/$d/"
    rm -f "$S/$d/d2pad.log"
    echo "=== $d ==="
    if [ "$d" = fakepad ]; then
        (cd "$S/$d" && D2PAD_WAIT_MS=0 ./testhost.exe) && e=0 || e=$?
    else
        (cd "$S/$d" && ./testhost.exe) && e=0 || e=$?
    fi
    echo "testhost exit=$e"
    # expected: normal 0, noorig 1 (no real library), fakepad 0
    case "$d:$e" in normal:0|noorig:1|fakepad:0) ;; *) rc=1 ;; esac
done
[ $rc = 0 ] && echo "stage: OK (normal 0, noorig 1, fakepad 0)" || echo "stage: UNEXPECTED exit codes" >&2
exit $rc
