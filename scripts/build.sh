#!/bin/sh
# build.sh - assemble d2pad (the ijl11.dll proxy) with flat assembler 1.73.
#
#   sh scripts/build.sh                  release + dev
#   sh scripts/build.sh release          build/release/ijl11.dll  (d2pad.ini only)
#   sh scripts/build.sh dev              build/dev/ijl11.dll      (+ D2PAD_SCRIPT test engine, dev ops,
#                                                                  D2PAD_* environment overrides)
#   sh scripts/build.sh tests            build/tests/: testhost.exe, fakexinput.dll, vpad.dll
#   sh scripts/build.sh release dev tests
#
# fasm is looked up in this order:
#   1. $FASM                 (path to fasm / FASM.EXE)
#   2. fasm on the PATH
#   3. ./tools/fasm/         (fasm, fasm.exe or FASM.EXE inside the repository; ignored by git)
# fasm needs its include files (win32a.inc ...). If $INCLUDE is not set, the
# INCLUDE / include folder next to the fasm binary is used.
#
# The build date (yyyymmdd) is part of the version string ("d2pad 1.0.0 (release
# build 2026-12-04)"). Set BUILD_YMD=yyyymmdd to reproduce a build of another day.
set -eu
ROOT="$(cd "$(dirname "$0")/.." && pwd)"

die() { echo "build: ERROR: $*" >&2; exit 1; }

# --- locate fasm ---
if [ -n "${FASM:-}" ]; then
    command -v cygpath >/dev/null 2>&1 && FASM="$(cygpath -u "$FASM")"
    [ -f "$FASM" ] || die "FASM=$FASM does not exist"
elif command -v fasm >/dev/null 2>&1; then
    FASM="$(command -v fasm)"
else
    FASM=
    for f in fasm fasm.exe FASM.EXE; do
        [ -f "$ROOT/tools/fasm/$f" ] && { FASM="$ROOT/tools/fasm/$f"; break; }
    done
    [ -n "$FASM" ] || die "fasm not found. Get flat assembler 1.73 from https://flatassembler.net
  and either set FASM=/path/to/fasm, put fasm on the PATH, or unpack it into tools/fasm/."
fi

# --- locate the fasm include files ---
if [ -z "${INCLUDE:-}" ]; then
    FDIR="$(cd "$(dirname "$FASM")" && pwd)"
    for d in "$FDIR/INCLUDE" "$FDIR/include" "$FDIR/../share/fasm/include" "$FDIR/../lib/fasm/include"; do
        [ -f "$d/win32a.inc" ] || [ -f "$d/WIN32A.INC" ] || continue
        INCLUDE="$(cd "$d" && (pwd -W 2>/dev/null || pwd))"
        break
    done
    [ -n "${INCLUDE:-}" ] || die "fasm's include folder (with win32a.inc) not found next to $FASM - set INCLUDE"
fi
export INCLUDE

YMD="${BUILD_YMD:-$(date +%Y%m%d)}"
case "$YMD" in [0-9][0-9][0-9][0-9][0-9][0-9][0-9][0-9]) ;; *) die "BUILD_YMD must be yyyymmdd" ;; esac

targets="${*:-release dev}"
for t in $targets; do
    case "$t" in
        release|dev)
            [ "$t" = dev ] && d=1 || d=0
            mkdir -p "$ROOT/build/$t"
            # relative paths: Windows fasm under Git Bash/MSYS gets no POSIX paths
            (cd "$ROOT/src" && "$FASM" ijl11.asm "../build/$t/ijl11.dll" -d DEV=$d -d BUILD_YMD=$YMD)
            ;;
        tests)
            mkdir -p "$ROOT/build/tests"
            for f in testhost fakexinput vpad; do
                e=exe; grep -qi '^format.* dll' "$ROOT/tests/$f.asm" && e=dll
                (cd "$ROOT/tests" && "$FASM" "$f.asm" "../build/tests/$f.$e")
            done
            ;;
        *) die "unknown target '$t' (release | dev | tests)" ;;
    esac
done
for t in release dev; do
    [ -f "$ROOT/build/$t/ijl11.dll" ] && ls -l "$ROOT/build/$t/ijl11.dll"
done
exit 0
