#!/bin/sh
# stage.sh - offline proxy test (Windows; no game needed, the game folder is never touched).
#
#   sh scripts/build.sh dev tests
#   sh tests/stage.sh <path to the ORIGINAL ijl11.dll>   (e.g. <game>/_orig/ijl11.dll)
#
# Four stage folders under build/stage/, each run by testhost.exe (a 32-bit loader):
#   normal/     d2pad dev build + a copy of the original as ijl11o.dll  (normal case)
#   noorig/     d2pad only                                              (ijl11o.dll missing)
#   fakepad/    normal + fakexinput.dll as xinput1_4.dll                (scripted pad, change logging)
#   wrongpatch/ normal, but WITHOUT D2PAD_PATCH_CHECK=0: testhost.exe is no Diablo II,
#               so d2pad must disable itself (log line) while the proxy still forwards
# testhost exits 0 when the version struct came from the real library. testhost loads
# no game module, so the first three run with D2PAD_PATCH_CHECK=0 (dev build only).
# Two more stages run a stand-in Game.exe (tests/fakegame.asm) that loads ijl11.dll
# like the 1.14d Game.exe; d2pad must disable itself in both, whatever PATCH is:
#   id114/      FileVersion 1.14.3.71 and the 1.14d Game.exe's PE TimeDateStamp, but a
#               small image: 1.13 builds see "the game is 1.14d", the 1.14d build sees
#               a modified Game.exe
#   id113/      FileVersion 1.0.13.60 and no game DLLs: the 1.14d build sees "the game
#               is 1.13c", the 1.13c build a mixed install, the 1.13d build 1.13c
set -eu
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
ORIG="${1:-}"
[ -n "$ORIG" ] && [ -f "$ORIG" ] || { echo "usage: sh tests/stage.sh <original ijl11.dll>" >&2; exit 1; }
B="$ROOT/build"
P="${PATCH:-113c}"                      # which patch build to stage (build/<patch>/dev)
for f in $P/dev/ijl11.dll tests/testhost.exe tests/fakexinput.dll tests/fakegame113.exe tests/fakegame114.exe; do
    [ -f "$B/$f" ] || { echo "stage: $B/$f missing - run: sh scripts/build.sh dev tests" >&2; exit 1; }
done
S="$B/stage"
mkdir -p "$S/normal" "$S/noorig" "$S/fakepad" "$S/wrongpatch"
cp -f "$ORIG" "$S/normal/ijl11o.dll"
cp -f "$ORIG" "$S/wrongpatch/ijl11o.dll"
cp -f "$ORIG" "$S/fakepad/ijl11o.dll"
cp -f "$B/tests/fakexinput.dll" "$S/fakepad/xinput1_4.dll"
rc=0
for d in normal noorig fakepad wrongpatch; do
    cp -f "$B/$P/dev/ijl11.dll" "$B/tests/testhost.exe" "$S/$d/"
    rm -f "$S/$d/d2pad.log"
    echo "=== $d ==="
    if [ "$d" = fakepad ]; then
        (cd "$S/$d" && D2PAD_PATCH_CHECK=0 D2PAD_WAIT_MS=0 ./testhost.exe) && e=0 || e=$?
    elif [ "$d" = wrongpatch ]; then
        (cd "$S/$d" && env -u D2PAD_PATCH_CHECK ./testhost.exe) && e=0 || e=$?
    else
        (cd "$S/$d" && D2PAD_PATCH_CHECK=0 ./testhost.exe) && e=0 || e=$?
    fi
    echo "testhost exit=$e"
    # expected: normal 0, noorig 1 (no real library), fakepad 0, wrongpatch 0
    case "$d:$e" in normal:0|noorig:1|fakepad:0|wrongpatch:0) ;; *) rc=1 ;; esac
done
# wrongpatch: disabled line, and the worker never got as far as XInput
if grep -q 'd2pad disabled' "$S/wrongpatch/d2pad.log" && ! grep -q -i 'xinput' "$S/wrongpatch/d2pad.log"; then
    echo "wrongpatch: d2pad disabled itself, the proxy forwarded"
else
    echo "wrongpatch: UNEXPECTED log" >&2; rc=1
fi
# patch-identity stages: a stand-in Game.exe loads d2pad; d2pad must stay disabled
mkdir -p "$S/id114" "$S/id113"
for g in 114 113; do
    d="$S/id$g"
    cp -f "$B/tests/fakegame$g.exe" "$d/Game.exe"
    cp -f "$B/$P/dev/ijl11.dll" "$d/"
    cp -f "$ORIG" "$d/ijl11o.dll"
    rm -f "$d/d2pad.log"
    if [ $g = 114 ]; then                   # PE TimeDateStamp := 574DDFBCh (1.14d Game.exe)
        pe=$(od -An -tu4 -j60 -N4 "$d/Game.exe" | tr -d ' ')
        printf '\274\337\115\127' | dd of="$d/Game.exe" bs=1 seek=$((pe + 8)) conv=notrunc 2>/dev/null
    fi
    echo "=== id$g ==="
    (cd "$d" && env -u D2PAD_PATCH_CHECK ./Game.exe) && e=0 || e=$?
    grep 'patch:\|d2pad:' "$d/d2pad.log" || true
    case "$P:$g" in
        113c:114|113d:114) want='the game is 1.14d - d2pad disabled' ;;
        114d:114) want='Game.exe is 1.14d, but Game.exe is not (mixed or modified install) - d2pad disabled' ;;
        114d:113|113d:113) want='the game is 1.13c - d2pad disabled' ;;
        113c:113) want='D2Win.dll is not (mixed or modified install) - d2pad disabled' ;;
        *) want='d2pad disabled' ;;
    esac
    if [ $e = 0 ] && grep -q -- "$want" "$d/d2pad.log" && ! grep -q -i 'xinput' "$d/d2pad.log"; then
        echo "id$g: d2pad disabled itself ($want)"
    else
        echo "id$g: UNEXPECTED log (wanted: $want)" >&2; rc=1
    fi
done
[ $rc = 0 ] && echo "stage: OK (normal 0, noorig 1, fakepad 0, wrongpatch 0 + disabled, id114 + id113 disabled)" || echo "stage: UNEXPECTED results" >&2
exit $rc
