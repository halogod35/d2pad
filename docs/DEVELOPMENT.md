# Development

## Toolchain

- **flat assembler 1.73** (built and tested with 1.73.35) from <https://flatassembler.net>. Windows: unpack the `fasmw` zip; Linux: the `fasm` package of your distribution or the Linux tarball from the same site.
- fasm needs its **include files** (`win32a.inc` and friends, the `INCLUDE` folder of the Windows package). `scripts/build.sh` finds them next to the fasm binary; otherwise set the `INCLUDE` environment variable to that folder.
- A POSIX shell: Git Bash / MSYS on Windows, any `sh` on Linux.
- Optional, for the tests: Python 3 with `pefile`; PowerShell 5 for `tests/d2ctl.ps1` (Windows).

`scripts/build.sh` looks for fasm in this order:

1. `$FASM` (full path to `fasm` / `FASM.EXE`; a Windows path is fine under Git Bash),
2. `fasm` on the `PATH`,
3. `tools/fasm/` inside the repository (`fasm`, `fasm.exe` or `FASM.EXE`; the folder is git-ignored).

```sh
FASM='C:\tools\fasm\FASM.EXE' sh scripts/build.sh          # Windows, Git Bash
sh scripts/build.sh                                          # fasm on the PATH or in tools/fasm/
```

## Build modes

| Command | Output | Contents |
|---|---|---|
| `sh scripts/build.sh release` | `build/release/ijl11.dll` | What ships. Reads `d2pad.ini` only. |
| `sh scripts/build.sh dev` | `build/dev/ijl11.dll` | Release + the `D2PAD_SCRIPT` test engine, dev script ops, scan/trace/UI-dump logging and `D2PAD_*` environment overrides. |
| `sh scripts/build.sh tests` | `build/tests/` | `testhost.exe`, `fakexinput.dll`, `vpad.dll` |
| `sh scripts/build.sh` | release + dev | |

fasm gets `-d DEV=0|1 -d BUILD_YMD=yyyymmdd`. The date is part of the version string (`d2pad 1.0.0 (release build 2026-12-04)`); set `BUILD_YMD` to rebuild a given day. A bare `fasm ijl11.asm` (in `src/`) gives a dev build with date 0.

**Reproducibility.** With the same `BUILD_YMD`, a rebuild is byte-identical except for the PE header's `TimeDateStamp` (file offset `0x88`) and `CheckSum` (`0xD8`), which fasm fills in from the time of the build. `cmp -l a.dll b.dll` lists only bytes in `0x88–0x8B` and `0xD8–0xDB`.

## Install a build

```sh
sh scripts/install.sh release "/path/to/Diablo II"    # or: dev
sh scripts/uninstall.sh "/path/to/Diablo II"
```

From the source tree the scripts take `build/<mode>/ijl11.dll` and `config/d2pad.ini`. Windows without Git Bash: `scripts\install.cmd "C:\path\to\Diablo II"` (release build only). In a release package the same scripts take the `ijl11.dll` and `d2pad.ini` next to them and find the game folder themselves (the folder above the package, one more level up, the current folder or its parent). The scripts check the original `ijl11.dll` by SHA-256, keep a backup in `<game>/_orig/`, refuse while `Game.exe` runs and never overwrite an existing `d2pad.ini`.

## Dev build options

Environment variables (dev build only; they **win over the ini**, and the log shows `env: … overrides` lines):

| Variable | Effect |
|---|---|
| `D2PAD_SCRIPT=<full path>` | Run a test script (below). Without it, `d2pad_test.txt` next to the DLL is used if present. |
| `D2PAD_INI=<path>` | Use another ini file. |
| `D2PAD_LOGLEVEL=0\|1\|2` | Log level (2 = verbose). |
| `D2PAD_TRACE=1` | Log the player position every main-thread tick. |
| `D2PAD_SCANLOG=1` | Log every auto-target candidate once per second. |
| `D2PAD_UIDUMP=1` | Log every UI target-list rebuild. |
| `D2PAD_STATUS_MS=n` | Status / position log interval. |
| `D2PAD_REPEAT_MS`, `D2PAD_AHEAD`, `D2PAD_CAST_MS` | Walk re-issue interval, look-ahead, cast re-issue interval. |
| `D2PAD_SHOWCURSOR=1`, `D2PAD_AUTOREFILL=0` | Old switches for `hide_cursor = 0` / `auto_refill = 0`. |
| `D2PAD_WAIT_MS=n` | D2Client wait (used by `testhost`). |
| `D2PAD_MOUSE_PROC=chain\|class\|map` | Force where pad mouse messages go (case a / b / c of the start-up choice, `src/inc/xform.inc`). |
| `D2PAD_SUBCLASS_DELAY_MS=n` | Subclass the game window n ms after it appears, so a renderer wrapper (D2DX) subclasses first and sits below d2pad: the Wine/Proton order, reproducible on Windows. |

### Test scripts (`D2PAD_SCRIPT`)

A script drives a virtual pad from a text file, one command per line, `#` comments, times in ms. While it runs the real pad is ignored but still polled: real input during a script logs `*** WARNING *** real pad input while the test script runs`.

| Op | Meaning |
|---|---|
| `stick LX LY [ms]`, `rstick RX RY [ms]` | Left / right stick (XInput range, +Y = up) |
| `<BTN> down\|up\|tap [ms]` | `BTN` = `A B X Y LB RB LT RT START BACK SELECT L3 R3 UP DOWN LEFT RIGHT` |
| `key <vk> down\|up\|tap [ms]` | Virtual key through d2pad's `vkey` |
| `release [ms]` | All buttons up, sticks centred |
| `wait ms` | |
| `waitgame [ms]`, `waitmenu [ms]` | Wait until in game / at a menu with targets |
| `waitbtn WORD [ms]`, `waitsnap WORD [ms]` | Wait for an active menu button / the snapped target whose text starts with WORD |
| `set n v` | Dev knobs (stop mode, look-ahead, ranges, stick-pause mode, …); `set 1nn v` writes UI-table slot nn |
| `snap 0..2`, `diff`, `diffb` | Snapshot D2Client's `.data` and log the dwords that changed (for finding new offsets) |
| `units` | Log the players / corpses, monsters, objects, ground items and tiles within 40 subtiles |
| `movie ms` | Call D2gfx `PlayMovie` through the hook (a missing file), then run the renderers' movie message loop for up to `ms` with the movie flag set: tests the A / B / Start skip where no movie can play (menu or game) |
| `mouse x y` | Move the game's cursor |

A condition step that times out (default 30 s) stops the script with a `TIMEOUT` line. A script starts as soon as the game window is subclassed and runs once per file load. Fog.dll deletes `d2*.txt` files in the game folder at start, so keep scripts elsewhere.

Example (PowerShell):

```powershell
$env:D2PAD_SCRIPT = 'C:\d2test\walk.txt'
$env:D2PAD_LOGLEVEL = '2'
Start-Process Game.exe -ArgumentList '-w' -WorkingDirectory 'C:\path\to\Diablo II'
```

**Back up your saves before scripted tests.** A script plays the game for real.

## Tests (`tests/`)

| File | What it is |
|---|---|
| `testhost.asm` | 32-bit console loader: loads `ijl11.dll` from its folder, calls ordinals 1/2/3/6 and prints the version struct and `d2pad.log`. Exit 0 when the version came from the real library. |
| `fakexinput.asm` | A scripted `XInputGetState`, staged as `xinput1_4.dll` next to `testhost.exe` to exercise the pad logging without a pad. |
| `stage.sh` | Runs `testhost` in three stage folders under `build/stage/`: normal, without `ijl11o.dll`, and with the fake pad. Needs the original `ijl11.dll` as argument. |
| `verify_exports.py` | Checks that d2pad's export table (name, ordinal base, ordinals, names) matches the original and that relocations are present. |
| `vpad.asm` | A file-driven virtual pad (`xinput1_4.dll`) for smoke-testing a **release** build, which has no script engine: `XInputGetState(0)` returns the 16 bytes of the file named by `%D2VPAD%`. It replaces the real pad while present: copy it into the game folder only for the test and delete it afterwards. |
| `d2ctl.ps1` | Drives a running `Game.exe -w`: `info`, `shot <out.jpg>` (the game's own PrintScreen, so only the game frame is captured), `click`, `key`, `text`, `park`, `move`, `hold`. |

```sh
sh scripts/build.sh dev tests
sh tests/stage.sh "/path/to/Diablo II/_orig/ijl11.dll"     # stage: OK (normal 0, noorig 1, fakepad 0)
python tests/verify_exports.py build/release/ijl11.dll "/path/to/Diablo II/_orig/ijl11.dll"
```

In-game testing: dev build + a script, then read `d2pad.log` (`*** TEST SCRIPT *** finished` or `TIMEOUT`, no `WARNING` lines). Release builds are smoke-tested by hand (or with `vpad.dll`).

## Adding an action

1. `src/inc/d2pad.inc`: a new `ACT_*` id before `ACT_COUNT` (bump it). Ids from `ACT_LEFT` on dispatch through `act_jump`.
2. `src/inc/cfg_data.inc`: the ini name (`sz_aNN db 'name',0`), appended to `act_names` and `act_jump`; change `bind_def` only if it gets a default button.
3. `src/inc/game.inc` (or a new include): the handler, on the main thread. Use `run_cmd` for a game hotkey command, `vkey` for keys. Held actions go into `act_is_hold` (and `bind_release`); actions allowed in UI mode into `bind_gate`.
4. Log per-press lines with a verbose-only format; state changes and errors at normal level.
5. Update `config/d2pad.ini` (comment + default line) and `docs/CONFIG.md`.
6. A new pad input (not just an action) also needs `BI_*`, `BIND_BTNS`, `bind_mask` and the button name tables.
7. Build both modes; test the binding and an ini override; check the `ini:` and `bindings` log lines.

New offsets go into `src/inc/d2pad.inc` with a comment on how they were found; see [ARCHITECTURE.md](ARCHITECTURE.md).
