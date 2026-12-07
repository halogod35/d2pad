#!/bin/sh
# stage.sh - offline proxy test (Windows; no game needed, the game folder is never touched).
#
#   sh scripts/build.sh dev tests            (+ --patch each dev for the rewrite stage)
#   sh tests/stage.sh <path to the ORIGINAL ijl11.dll>   (e.g. <game>/_orig/ijl11.dll)
#
# PATCH=all (default) stages the all-patches dev build (build/dev/ijl11.dll);
# PATCH=113c / 113d / 114d stages that one-patch build (build/<patch>/dev/).
# Stage folders under build/stage/, each run by a 32-bit loader:
#   normal/     d2pad dev build + a copy of the original as ijl11o.dll  (normal case)
#   noorig/     d2pad only                                              (ijl11o.dll missing)
#   fakepad/    normal + fakexinput.dll as xinput1_4.dll                (scripted pad, change logging)
#   wrongpatch/ normal, but WITHOUT D2PAD_PATCH_CHECK=0: testhost.exe is no Diablo II,
#               so d2pad must disable itself (log line) while the proxy still forwards
# testhost exits 0 when the version struct came from the real library. testhost loads
# no game module, so the first three run with D2PAD_PATCH_CHECK=0 (dev build only).
# Three more stages run a stand-in Game.exe (tests/fakegame.asm) that loads ijl11.dll
# like the 1.14d Game.exe:
#   id114/      FileVersion 1.14.3.71 and the 1.14d Game.exe's PE TimeDateStamp, but a
#               small image: disabled ("mixed or modified" / "the game is 1.14d")
#   id113/      FileVersion 1.0.13.60 and no game DLLs: disabled
#   id114full/  FileVersion, PE TimeDateStamp AND SizeOfImage of the 1.14d Game.exe:
#               builds with 1.14d identify it, become active and hook the stand-in
#               PlayMovie; builds without 1.14d disable themselves
# All-patches build only, when Python 3 and the one-patch dev builds exist:
#   rewrite/    testhost with D2PAD_PATCH_CHECK=0 D2PAD_PATCH=<p> for each patch: the
#               .text d2pad rewrote for <p> in memory (D2PAD_DUMP_TEXT) must equal the
#               one-patch build's .text byte for byte (tests/check_patchvals.py --dump)
set -eu
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
ORIG="${1:-}"
[ -n "$ORIG" ] && [ -f "$ORIG" ] || { echo "usage: sh tests/stage.sh <original ijl11.dll>" >&2; exit 1; }
B="$ROOT/build"
P="${PATCH:-all}"                       # which build to stage
[ "$P" = all ] && DLL="$B/dev/ijl11.dll" || DLL="$B/$P/dev/ijl11.dll"
for f in "$DLL" "$B/tests/testhost.exe" "$B/tests/fakexinput.dll" "$B/tests/fakegame113.exe" \
         "$B/tests/fakegame114.exe" "$B/tests/fakegame114full.exe"; do
    [ -f "$f" ] || { echo "stage: $f missing - run: sh scripts/build.sh dev tests" >&2; exit 1; }
done
# the patches this build supports (from its version string: "... for 1.13c, 1.13d, 1.14d (")
SUPP="$(tr -c '[:print:]' '\n' < "$DLL" | grep -m1 '^d2pad .* for .* (\(dev\|release\) build' | sed 's/.* for \(.*\) (\(dev\|release\) build.*/\1/')"
echo "stage: $DLL supports: $SUPP"
has() { case ", $SUPP, " in *", $1, "*) return 0 ;; esac; return 1; }
S="$B/stage"
mkdir -p "$S/normal" "$S/noorig" "$S/fakepad" "$S/wrongpatch"
cp -f "$ORIG" "$S/normal/ijl11o.dll"
cp -f "$ORIG" "$S/wrongpatch/ijl11o.dll"
cp -f "$ORIG" "$S/fakepad/ijl11o.dll"
cp -f "$B/tests/fakexinput.dll" "$S/fakepad/xinput1_4.dll"
rc=0
for d in normal noorig fakepad wrongpatch; do
    cp -f "$DLL" "$B/tests/testhost.exe" "$S/$d/"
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
# patch-identity stages: a stand-in Game.exe loads d2pad
for g in 114 113 114full; do
    d="$S/id$g"
    mkdir -p "$d"
    cp -f "$B/tests/fakegame$g.exe" "$d/Game.exe"
    cp -f "$DLL" "$d/ijl11.dll"
    cp -f "$ORIG" "$d/ijl11o.dll"
    rm -f "$d/d2pad.log"
    case $g in 114*)                    # PE TimeDateStamp := 574DDFBCh (1.14d Game.exe)
        pe=$(od -An -tu4 -j60 -N4 "$d/Game.exe" | tr -d ' ')
        printf '\274\337\115\127' | dd of="$d/Game.exe" bs=1 seek=$((pe + 8)) conv=notrunc 2>/dev/null ;;
    esac
    echo "=== id$g ==="
    (cd "$d" && env -u D2PAD_PATCH_CHECK -u D2PAD_PATCH ./Game.exe) && e=0 || e=$?
    grep 'loaded: game patch\|patch:\|d2pad:\|movie: \|Game.exe at\|XInput' "$d/d2pad.log" | cut -c26- || true
    active=0
    case $g in
        114) if has 1.14d; then want='Game.exe is 1.14d, but Game.exe is not (mixed or modified install) - d2pad disabled'
             else want='the game is 1.14d - d2pad disabled'; fi ;;
        113) if has 1.13c; then want='Game.exe is 1.13c, but D2Win.dll is not (mixed or modified install) - d2pad disabled'
             else want='the game is 1.13c - d2pad disabled'; fi ;;
        114full) if has 1.14d; then want='patch: game patch 1.14d: Game.exe matches (PE timestamp + image size) - d2pad active'; active=1
                 else want='the game is 1.14d - d2pad disabled'; fi ;;
    esac
    ok=0
    if [ $e = 0 ] && grep -q -- "$want" "$d/d2pad.log"; then
        if [ $active = 1 ]; then
            grep -q 'loaded: game patch 1.14d' "$d/d2pad.log" &&
            grep -q 'movie: hooked Game.exe+0F5D90 PlayMovie at 004F5D90' "$d/d2pad.log" &&
            grep -q 'XInput' "$d/d2pad.log" && ok=1
        else
            grep -q 'loaded: game patch unknown' "$d/d2pad.log" && ! grep -q -i 'xinput' "$d/d2pad.log" && ok=1
        fi
    fi
    if [ $ok = 1 ]; then
        echo "id$g: as expected ($want)"
    else
        echo "id$g: UNEXPECTED log (wanted: $want)" >&2; rc=1
    fi
done
# rewrite stage (all-patches build): d2pad's own rewrite of its .text, per patch
PY=
for c in python3 python; do command -v $c >/dev/null 2>&1 && { PY=$c; break; }; done
rw=skipped
if [ "$P" = all ] && [ -n "$PY" ]; then
    d="$S/rewrite"
    mkdir -p "$d"
    cp -f "$DLL" "$B/tests/testhost.exe" "$d/"
    cp -f "$ORIG" "$d/ijl11o.dll"
    rw=
    for p in $(cd "$ROOT/src/patch" && ls *.inc | sed 's/\.inc$//'); do
        if [ ! -f "$B/$p/dev/ijl11.dll" ]; then
            echo "rewrite $p: skipped (no build/$p/dev - sh scripts/build.sh --patch each dev)"; rw="$rw $p:skipped"; continue
        fi
        rm -f "$d/d2pad.log" "$d/text_$p.bin"
        dump="$d/text_$p.bin"
        command -v cygpath >/dev/null 2>&1 && dumpw="$(cygpath -w "$dump")" || dumpw="$dump"
        echo "=== rewrite $p ==="
        (cd "$d" && D2PAD_PATCH_CHECK=0 D2PAD_PATCH=$p D2PAD_DUMP_TEXT="$dumpw" ./testhost.exe >/dev/null) || true
        grep 'patch:' "$d/d2pad.log" | cut -c26- || true
        if "$PY" "$ROOT/tests/check_patchvals.py" --dump "$dump" "$B/$p/dev/ijl11.dll"; then
            rw="$rw $p:OK"
        else
            rw="$rw $p:FAIL"; rc=1
        fi
    done
fi
[ $rc = 0 ] && echo "stage: OK (normal 0, noorig 1, fakepad 0, wrongpatch disabled, id114 + id113 disabled, id114full as expected; rewrite:${rw})" || echo "stage: UNEXPECTED results" >&2
exit $rc
