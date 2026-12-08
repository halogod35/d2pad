#!/bin/sh
# uninstall.sh - remove d2pad: restore the original ijl11.dll from _orig/, delete
# ijl11o.dll and d2pad.ini.default. Linux (Wine/Proton) and Windows (Git Bash).
#
#   sh uninstall.sh [GAME_DIR]
#
# GAME_DIR is found as in install.sh: the folder above the d2pad folder (or one
# level higher), else the current folder or the one above it. It also works when
# started from the game folder itself.
#
# Idempotent. Your d2pad.ini, d2pad.log / d2pad.old.log, and the _orig/ backup are
# left in place (delete them by hand if you want them gone). Run with the game closed.
set -eu
# the original ijl11.dll: 1.13c / 1.13d (unsigned) or 1.14d (the same code, Blizzard-signed)
ORIG_SHAS="5a0b1c4e5d91fd67a1ad23e5ce869899b79a7282cb6e5533dc5c074eb59306ec e9a77903b1aa13465b3d82a8e99d7fa726fec849735127c663d7f0f5a38bf3c1"
HERE="$(cd "$(dirname "$0")" && pwd)"

die() { echo "uninstall: ERROR: $*" >&2; exit 1; }
sha() {
    if command -v sha256sum >/dev/null 2>&1; then sha256sum "$1" | cut -d' ' -f1
    else shasum -a 256 "$1" | cut -d' ' -f1; fi
}
is_orig() { h="$(sha "$1")"; for o in $ORIG_SHAS; do [ "$h" = "$o" ] && return 0; done; return 1; }
has_game() { [ -f "$1/Game.exe" ] || [ -f "$1/game.exe" ] || [ -f "$1/GAME.EXE" ]; }
game_running() {
    case "$(uname -s 2>/dev/null)" in
        MINGW*|MSYS*|CYGWIN*) tasklist 2>/dev/null | grep -qi '^Game\.exe' ;;
        *) if command -v pgrep >/dev/null 2>&1; then
               pgrep -f '[Gg]ame\.exe' >/dev/null 2>&1 || return 1
               echo "uninstall: these processes look like the game:" >&2
               pgrep -fa '[Gg]ame\.exe' >&2 2>/dev/null || pgrep -fl '[Gg]ame\.exe' >&2 2>/dev/null || true
               return 0
           else echo "uninstall: WARNING: pgrep not found - cannot check whether Game.exe runs" >&2; return 1; fi ;;
    esac
}

GAME="${1:-}"
if [ -z "$GAME" ]; then
    for d in "$HERE/.." "$HERE/../.." "$PWD" "$PWD/.." "$HERE"; do
        if has_game "$d"; then GAME="$d"; break; fi
    done
    [ -n "$GAME" ] || die "Game.exe not found.
  Looked in: $HERE/..  $HERE/../..  $PWD  $PWD/..  $HERE
  Run it from the d2pad folder inside the game folder:
      cd \"<Diablo II folder>/d2pad-<version>\" && sh uninstall.sh
  or pass the game folder:
      sh uninstall.sh \"/path/to/Diablo II\""
fi
has_game "$GAME" || die "$GAME has no Game.exe - not a Diablo II folder"
GAME="$(cd "$GAME" && pwd)"
echo "uninstall: game folder $GAME"
cd "$GAME"

if game_running; then die "Game.exe is running - close the game first (on Linux, also let Wine/Proton finish)"; fi
[ -f _orig/ijl11.dll ] || die "_orig/ijl11.dll missing - nothing to restore from"
is_orig _orig/ijl11.dll || die "_orig/ijl11.dll SHA256 mismatch - refusing to restore"
OSHA="$(sha _orig/ijl11.dll)"

cp -p _orig/ijl11.dll ijl11.dll
[ "$(sha ijl11.dll)" = "$OSHA" ] || die "restored ijl11.dll SHA256 mismatch"
rm -f ijl11o.dll d2pad.ini.default

echo "uninstall: OK - ijl11.dll restored ($OSHA), ijl11o.dll and d2pad.ini.default removed"
[ -e d2pad.ini ] && echo "  kept: d2pad.ini (your settings)"
[ -e d2pad.log ] && echo "  kept: d2pad.log"
exit 0
