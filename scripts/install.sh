#!/bin/sh
# install.sh - install d2pad (controller support, ijl11.dll proxy) into Diablo II LoD 1.13c.
# Works on Linux (Wine/Proton game folder) and on Windows (Git Bash / MSYS).
#
#   sh install.sh [release|dev] [GAME_DIR]
#
#   release (default) / dev   which build to install. A release package ships the
#                             release build next to this script; in the source tree
#                             the builds come from build/release or build/dev
#                             (sh scripts/build.sh).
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
# Steps (idempotent; run with the game closed):
#   1. back up the original ijl11.dll to _orig/ (once, SHA256-checked)
#   2. _orig/ijl11.dll -> ijl11o.dll   (the real Intel JPEG library, loaded by d2pad)
#   3. d2pad           -> ijl11.dll
#   4. d2pad.ini.default is (re)written; d2pad.ini is created only if it does not
#      exist yet - your own settings are never overwritten.
set -eu
ORIG_SHA=5a0b1c4e5d91fd67a1ad23e5ce869899b79a7282cb6e5533dc5c074eb59306ec
HERE="$(cd "$(dirname "$0")" && pwd)"

die() { echo "install: ERROR: $*" >&2; exit 1; }
sha() {
    if command -v sha256sum >/dev/null 2>&1; then sha256sum "$1" | cut -d' ' -f1
    else shasum -a 256 "$1" | cut -d' ' -f1; fi
}
is_proxy() { grep -q "ijl11 proxy" "$1" 2>/dev/null; }   # string only present in d2pad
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
        if [ -f "$p" ] && is_proxy "$(dirname "$p")/ijl11.dll"; then PKG="$(dirname "$p")"; break; fi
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

# the proxy: package (next to this script) or source tree (build/<mode>)
if [ -f "$HERE/ijl11.dll" ] && is_proxy "$HERE/ijl11.dll"; then
    [ "$MODE" = release ] || die "this package only contains the release build"
    SRC="$HERE/ijl11.dll"
    INI="$HERE/d2pad.ini"
else
    SRC="$HERE/../build/$MODE/ijl11.dll"
    INI="$HERE/../config/d2pad.ini"
    [ -f "$SRC" ] || die "no d2pad ijl11.dll next to this script and no source-tree build $SRC - in the source tree run: sh scripts/build.sh $MODE"
fi
is_proxy "$SRC" || die "$SRC does not look like the d2pad proxy"
[ -f "$INI" ] || die "$INI (the default settings) missing"
echo "install: game folder $GAME ($HOW)"
if game_running; then die "Game.exe is running - close the game first (on Linux, also let Wine/Proton finish)"; fi

cd "$GAME"
# 1. backup (once)
mkdir -p _orig
if [ ! -e _orig/ijl11.dll ]; then
    [ -f ijl11.dll ] || die "ijl11.dll not found in the game folder and no backup in _orig/"
    if [ "$(sha ijl11.dll)" != "$ORIG_SHA" ]; then
        if is_proxy ijl11.dll; then
            die "ijl11.dll in the game folder is already d2pad but _orig/ijl11.dll is missing - restore the original manually"
        fi
        die "ijl11.dll SHA256 $(sha ijl11.dll) != expected original $ORIG_SHA (is this Diablo II 1.13c?)"
    fi
    cp -p ijl11.dll _orig/ijl11.dll
    echo "install: backed up the original ijl11.dll to _orig/"
fi
[ "$(sha _orig/ijl11.dll)" = "$ORIG_SHA" ] || die "_orig/ijl11.dll SHA256 mismatch - the backup is not the original"

# sanity: the current ijl11.dll must be the original or d2pad, never something unknown
if [ -f ijl11.dll ] && [ "$(sha ijl11.dll)" != "$ORIG_SHA" ] && ! is_proxy ijl11.dll; then
    die "ijl11.dll in the game folder is neither the original nor d2pad - not overwriting"
fi

# 2. the real library as ijl11o.dll
cp -p _orig/ijl11.dll ijl11o.dll
[ "$(sha ijl11o.dll)" = "$ORIG_SHA" ] || die "ijl11o.dll hash mismatch after copy"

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

echo "install: OK ($MODE build) in $GAME"
echo "  ijl11.dll  = d2pad    $(sha ijl11.dll)"
echo "  ijl11o.dll = original $(sha ijl11o.dll)"
echo "  d2pad.ini  = $(cmp -s d2pad.ini d2pad.ini.default && echo defaults || echo 'your settings')"
exit 0
