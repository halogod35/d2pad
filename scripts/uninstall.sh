#!/bin/sh
# uninstall.sh - remove d2pad: restore the original ijl11.dll from _orig/, delete
# ijl11o.dll and d2pad.ini.default. Linux (Wine/Proton) and Windows (Git Bash).
#
#   sh uninstall.sh [GAME_DIR]      (GAME_DIR found as in install.sh)
#
# Idempotent. Your d2pad.ini, d2pad.log / d2pad.old.log and the _orig/ backup are
# left in place (delete them by hand if you want them gone). Run with the game closed.
set -eu
ORIG_SHA=5a0b1c4e5d91fd67a1ad23e5ce869899b79a7282cb6e5533dc5c074eb59306ec
HERE="$(cd "$(dirname "$0")" && pwd)"

die() { echo "uninstall: ERROR: $*" >&2; exit 1; }
sha() {
    if command -v sha256sum >/dev/null 2>&1; then sha256sum "$1" | cut -d' ' -f1
    else shasum -a 256 "$1" | cut -d' ' -f1; fi
}
game_running() {
    case "$(uname -s 2>/dev/null)" in
        MINGW*|MSYS*|CYGWIN*) tasklist 2>/dev/null | grep -qi '^Game\.exe' ;;
        *) if command -v pgrep >/dev/null 2>&1; then pgrep -f 'Game\.exe' >/dev/null 2>&1
           else echo "uninstall: WARNING: pgrep not found - cannot check whether Game.exe runs" >&2; return 1; fi ;;
    esac
}

GAME="${1:-}"
if [ -z "$GAME" ]; then
    if [ -f "$HERE/../Game.exe" ]; then GAME="$HERE/.."
    elif [ -f ./Game.exe ]; then GAME=.
    else die "Game.exe not found - run: sh uninstall.sh <Diablo II folder>"; fi
fi
[ -f "$GAME/Game.exe" ] || die "$GAME has no Game.exe - not a Diablo II folder"
cd "$GAME"

if game_running; then die "Game.exe is running - close it first"; fi
[ -f _orig/ijl11.dll ] || die "_orig/ijl11.dll missing - nothing to restore from"
[ "$(sha _orig/ijl11.dll)" = "$ORIG_SHA" ] || die "_orig/ijl11.dll SHA256 mismatch - refusing to restore"

cp -p _orig/ijl11.dll ijl11.dll
[ "$(sha ijl11.dll)" = "$ORIG_SHA" ] || die "restored ijl11.dll SHA256 mismatch"
rm -f ijl11o.dll d2pad.ini.default

echo "uninstall: OK - ijl11.dll restored ($ORIG_SHA), ijl11o.dll and d2pad.ini.default removed"
[ -e d2pad.ini ] && echo "  kept: d2pad.ini (your settings)"
[ -e d2pad.log ] && echo "  kept: d2pad.log"
exit 0
