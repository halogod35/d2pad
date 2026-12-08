#!/bin/sh
# install.sh - install d2pad (controller support, ijl11.dll proxy) into Diablo II LoD.
# Works on Linux (Wine/Proton game folder) and on Windows (Git Bash / MSYS).
#
#   sh install.sh [release|dev] [GAME_DIR]
#
#   release (default) / dev   which build to install. A release package ships ONE
#                             ijl11.dll next to this script that supports every game
#                             patch d2pad knows (1.13c, 1.13d, 1.14d). Packages with
#                             one build per patch in bin/<patch>/ijl11.dll (1.2.0
#                             development snapshots) still install. In the source
#                             tree the build comes from build/<mode>/ (sh
#                             scripts/build.sh), else build/<patch>/<mode>/.
#   GAME_DIR                  the Diablo II folder (the one with Game.exe). Default:
#                             found automatically - the folder above this script's
#                             folder (the package unzipped INSIDE the game folder;
#                             also one level higher, for an unzip tool that added a
#                             second folder), else the current folder or the one
#                             above it.
#
# Typical use, with the package unzipped inside the game folder:
#   cd "<game folder>/d2pad-<version>" && sh install.sh
#   sh d2pad-<version>/install.sh                  (from the game folder)
#   sh install.sh "/path/to/Diablo II"             (package anywhere)
#
# The game's patch is identified by the SHA256 of D2Win.dll (or of Game.exe when there
# is no D2Win.dll, as in 1.14d) and printed; an unknown patch, or one the DLL does not
# support, is refused before anything is changed. d2pad identifies the patch again
# when the game starts and stays inactive in any other.
#
# Steps (idempotent; run with the game closed):
#   1. back up the original ijl11.dll to _orig/ (once, SHA256-checked)
#   2. _orig/ijl11.dll -> ijl11o.dll   (the real Intel JPEG library, loaded by d2pad)
#   3. d2pad           -> ijl11.dll
#   4. d2pad.ini.default is (re)written; d2pad.ini is created only if it does not
#      exist yet - your own settings are never overwritten.
set -eu
# the original ijl11.dll (Intel JPEG Library 1.1.2.16): 1.13c / 1.13d ship it unsigned,
# 1.14d the same code with a Blizzard Authenticode signature. Either is accepted.
ORIG_SHAS="5a0b1c4e5d91fd67a1ad23e5ce869899b79a7282cb6e5533dc5c074eb59306ec e9a77903b1aa13465b3d82a8e99d7fa726fec849735127c663d7f0f5a38bf3c1"
HERE="$(cd "$(dirname "$0")" && pwd)"

die() { echo "install: ERROR: $*" >&2; exit 1; }
sha() {
    if command -v sha256sum >/dev/null 2>&1; then sha256sum "$1" | cut -d' ' -f1
    else shasum -a 256 "$1" | cut -d' ' -f1; fi
}
is_proxy() { grep -q "ijl11 proxy" "$1" 2>/dev/null; }   # string only present in d2pad
is_orig() { h="$(sha "$1")"; for o in $ORIG_SHAS; do [ "$h" = "$o" ] && return 0; done; return 1; }
# dll_patches DLL -> the game patches a d2pad build supports, space-separated (its version
# string: "d2pad 1.2.0 for 1.13c, 1.13d, 1.14d (..." or "... for 1.13d (..."; builds
# before that name no patch and are all 1.13c)
dll_patches() {
    v="$(grep -a -o 'd2pad [0-9][0-9A-Za-z.+-]* for [0-9][0-9a-z., ]* (' "$1" 2>/dev/null | head -n 1)"
    if [ -n "$v" ]; then v="${v##* for }"; v="${v% (}"; echo "$v" | tr -d ,; else echo 1.13c; fi
}
# supports DLL PATCH -> true if the build supports that patch
supports() { case " $(dll_patches "$1") " in *" $2 "*) return 0 ;; esac; return 1; }
# known game files: patch, file, SHA256 (the original Blizzard files)
KNOWN="1.13c D2Win.dll a9afb52d5116f77534f3e83eeb71e6d2d980a6b1c59be5dd38d503c2334730fb
1.13d D2Win.dll 7a08cd22d8f881dc55a9bc4c97d16b5d4ab4054ff4ca5acaa368a0d014210266
1.13c Game.exe 74fe9c092a521f7710392548c82f81544e531107db2358617e83818874db40a2
1.13d Game.exe 6ca6f345c11f47eaf6dc629457ec2ea0020fa7fba4aa9bb2248f911b66870ddd
1.14d Game.exe 631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a79982589adaaf"
# ci_file DIR NAME -> DIR/<name in any letter case>, or nothing
ci_file() {
    want="$(printf %s "$2" | tr A-Z a-z)"
    for f in "$1"/*; do
        if [ "$(basename "$f" | tr A-Z a-z)" = "$want" ]; then echo "$f"; return 0; fi
    done
    return 0
}
# detect_patch DIR -> sets PATCH (empty = unknown) and PATCH_HOW
detect_patch() {
    PATCH=; PATCH_HOW=
    for n in D2Win.dll Game.exe; do
        f="$(ci_file "$1" "$n")"
        [ -n "$f" ] || continue
        h="$(sha "$f")"
        PATCH="$(printf '%s\n' "$KNOWN" | while read -r p kf ks; do
                     if [ "$kf" = "$n" ] && [ "$ks" = "$h" ]; then echo "$p"; fi; done | head -n 1)"
        PATCH_HOW="$PATCH_HOW $n SHA256 $h"
        if [ -n "$PATCH" ]; then PATCH_HOW="$n SHA256 $h"; return 0; fi
        if [ "$n" = D2Win.dll ]; then return 0; fi   # a D2Win.dll we do not know decides: unknown
    done
    return 0
}
has_game() { [ -f "$1/Game.exe" ] || [ -f "$1/game.exe" ] || [ -f "$1/GAME.EXE" ]; }
game_running() {
    case "$(uname -s 2>/dev/null)" in
        MINGW*|MSYS*|CYGWIN*) tasklist 2>/dev/null | grep -qi '^Game\.exe' ;;
        *) if command -v pgrep >/dev/null 2>&1; then
               pgrep -f '[Gg]ame\.exe' >/dev/null 2>&1 || return 1
               echo "install: these processes look like the game:" >&2
               pgrep -fa '[Gg]ame\.exe' >&2 2>/dev/null || pgrep -fl '[Gg]ame\.exe' >&2 2>/dev/null || true
               return 0
           else echo "install: WARNING: pgrep not found - cannot check whether Game.exe runs" >&2; return 1; fi ;;
    esac
}

MODE=release
case "${1:-}" in release|dev) MODE=$1; shift ;; esac
GAME="${1:-}"
HOW="given on the command line"
if [ -z "$GAME" ]; then
    for d in "$HERE/.." "$HERE/../.." "$PWD" "$PWD/.." "$HERE"; do
        if has_game "$d"; then GAME="$d"; break; fi
    done
    [ -n "$GAME" ] || die "Game.exe not found.
  Looked in: $HERE/..  $HERE/../..  $PWD  $PWD/..
  Unzip the d2pad package INSIDE the Diablo II folder (next to Game.exe) and run
      cd \"<Diablo II folder>/d2pad-<version>\" && sh install.sh
  or pass the game folder:
      sh install.sh \"/path/to/Diablo II\""
    case "$GAME" in
        "$HERE/..")    HOW="the folder above the d2pad folder" ;;
        "$HERE/../..") HOW="two folders above the d2pad folder" ;;
        *)             HOW="the current folder or the one above it" ;;
    esac
fi
has_game "$GAME" || die "$GAME has no Game.exe - not a Diablo II folder"
GAME="$(cd "$GAME" && pwd)"

if [ "$GAME" = "$HERE" ]; then
    # this script sits in the game folder itself (copied out of the package)
    PKG=
    for p in "$GAME"/d2pad*/install.sh "$GAME"/d2pad*/*/install.sh; do
        [ -f "$p" ] || continue
        for q in "$(dirname "$p")"/ijl11.dll "$(dirname "$p")"/bin/*/ijl11.dll; do
            [ -f "$q" ] || continue
            if is_proxy "$q"; then PKG="$(dirname "$p")"; break 2; fi
        done
    done
    MSG="install.sh was started from the game folder itself ($GAME).
  Run it from the d2pad folder instead: the package has its own ijl11.dll, which
  must never be copied loose into the game folder (it would replace the game's
  original ijl11.dll)."
    if [ -n "$PKG" ]; then
        MSG="$MSG
  The d2pad folder is $PKG - run:
      cd \"$PKG\" && sh install.sh"
    else
        MSG="$MSG
  Unzip the package inside the game folder (it makes a d2pad-<version> folder) and run:
      cd \"$GAME/d2pad-<version>\" && sh install.sh"
    fi
    MSG="$MSG
  Then delete the install.sh / uninstall.sh copies from the game folder."
    if [ -f "$GAME/ijl11.dll" ] && is_proxy "$GAME/ijl11.dll" && [ ! -e "$GAME/_orig/ijl11.dll" ]; then
        MSG="$MSG
  WARNING: the game folder's ijl11.dll is d2pad and _orig/ has no backup, so the
  original was overwritten. Restore it from your game install first."
    fi
    die "$MSG"
fi

echo "install: game folder $GAME ($HOW)"

# which game patch? (the DLL checks the same at start-up and stays off in any other)
detect_patch "$GAME"
# what this package / source tree offers: one DLL for every patch (ijl11.dll next to
# this script; build/<mode>/ in the source tree), or one per patch (bin/<patch>/ in an
# older package; build/<patch>/<mode>/ in the source tree)
if [ -f "$HERE/ijl11.dll" ] && is_proxy "$HERE/ijl11.dll"; then
    LAYOUT=single; HAVE="$(dll_patches "$HERE/ijl11.dll")"
elif [ -d "$HERE/bin" ]; then
    LAYOUT=package; HAVE="$(cd "$HERE/bin" && for d in */; do [ -f "$d/ijl11.dll" ] && printf "%s " "${d%/}"; done; true)"
elif [ -f "$HERE/../build/$MODE/ijl11.dll" ]; then
    LAYOUT=source; HAVE="$(dll_patches "$HERE/../build/$MODE/ijl11.dll")"
else
    LAYOUT=source1; HAVE="$(cd "$HERE/../build" 2>/dev/null && for d in */; do [ -f "$d$MODE/ijl11.dll" ] && printf "%s " "$(dll_patches "$d$MODE/ijl11.dll")"; done; true)"
fi
[ -n "$PATCH" ] || die "unknown Diablo II version in $GAME -$PATCH_HOW
  (SHA256 of the files above; d2pad knows the original Blizzard files of 1.13c, 1.13d, and 1.14d).
  d2pad here supports: ${HAVE:-nothing}. Nothing was changed."
echo "install: game patch $PATCH ($PATCH_HOW)"
case "$LAYOUT" in
    single)
        [ "$MODE" = release ] || die "this package only contains the release build"
        SRC="$HERE/ijl11.dll"
        INI="$HERE/d2pad.ini" ;;
    package)
        [ "$MODE" = release ] || die "this package only contains release builds"
        SRC="$HERE/bin/$PATCH/ijl11.dll"
        INI="$HERE/d2pad.ini" ;;
    source)
        SRC="$HERE/../build/$MODE/ijl11.dll"
        INI="$HERE/../config/d2pad.ini" ;;
    source1)
        SRC="$HERE/../build/$(printf %s "$PATCH" | tr -d .)/$MODE/ijl11.dll"
        INI="$HERE/../config/d2pad.ini" ;;
esac
[ -f "$SRC" ] || die "no d2pad build for $PATCH here ($SRC); d2pad here supports: ${HAVE:-nothing}
  (in the source tree: sh scripts/build.sh $MODE). Nothing was changed."
is_proxy "$SRC" || die "$SRC does not look like the d2pad proxy"
supports "$SRC" "$PATCH" || die "$SRC supports $(dll_patches "$SRC"), the game is $PATCH. Nothing was changed."
echo "install: d2pad build $SRC supports $(dll_patches "$SRC")"
[ -f "$INI" ] || die "$INI (the default settings) missing"
if game_running; then die "Game.exe is running - close the game first (on Linux, also let Wine/Proton finish)"; fi

cd "$GAME"
# 1. backup (once)
mkdir -p _orig
if [ ! -e _orig/ijl11.dll ]; then
    [ -f ijl11.dll ] || die "ijl11.dll not found in the game folder and no backup in _orig/"
    if ! is_orig ijl11.dll; then
        if is_proxy ijl11.dll; then
            die "ijl11.dll in the game folder is already d2pad but _orig/ijl11.dll is missing - restore the original manually"
        fi
        die "ijl11.dll SHA256 $(sha ijl11.dll) is not an original (the Intel JPEG library of 1.13c / 1.13d / 1.14d: $ORIG_SHAS)"
    fi
    cp -p ijl11.dll _orig/ijl11.dll
    echo "install: backed up the original ijl11.dll to _orig/"
fi
is_orig _orig/ijl11.dll || die "_orig/ijl11.dll SHA256 mismatch - the backup is not the original"

# sanity: the current ijl11.dll must be the original or d2pad, never something unknown
if [ -f ijl11.dll ] && ! is_orig ijl11.dll && ! is_proxy ijl11.dll; then
    die "ijl11.dll in the game folder is neither the original nor d2pad - not overwriting"
fi

# 2. the real library as ijl11o.dll
cp -p _orig/ijl11.dll ijl11o.dll
[ "$(sha ijl11o.dll)" = "$(sha _orig/ijl11.dll)" ] || die "ijl11o.dll hash mismatch after copy"

# 3. d2pad
cp -p "$SRC" ijl11.dll
cmp -s "$SRC" ijl11.dll || die "d2pad copy verify failed"

# 4. settings
cp -p "$INI" d2pad.ini.default
if [ -e d2pad.ini ]; then
    echo "install: kept your d2pad.ini (the shipped defaults are in d2pad.ini.default)"
else
    cp -p "$INI" d2pad.ini
    echo "install: created d2pad.ini (default settings)"
fi

# warnings
for f in xinput*.dll XInput*.dll fakexinput.dll; do
    [ -e "$f" ] && echo "install: WARNING: $f present in the game folder (not part of d2pad) - check it" >&2
done
[ -e d2pad_test.txt ] && echo "install: WARNING: d2pad_test.txt present - a dev build would run it as a test script" >&2

echo "install: OK ($MODE build for $PATCH) in $GAME"
echo "  ijl11.dll  = d2pad    $(sha ijl11.dll)"
echo "  ijl11o.dll = original $(sha ijl11o.dll)"
echo "  d2pad.ini  = $(cmp -s d2pad.ini d2pad.ini.default && echo defaults || echo 'your settings')"
exit 0
