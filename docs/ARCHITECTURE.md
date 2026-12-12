# How d2pad works

d2pad is one 32-bit DLL in flat assembler. It runs inside `Game.exe`, reads an XInput pad, and drives the game through the game's **own** code paths (the map-click function, the hotkey command handlers, synthetic window messages), the way D2R handles a controller. It never edits the MPQs or the game DLLs on disk; the only in-memory code patches are the optional cursor hook and the movie hook (D2gfx `PlayMovie`).

One build supports one game patch. Supported: Diablo II LoD **1.13c** and **1.13d** (D2Client.dll preferred base `6FAB0000` in both), and **1.14d** in development (everything in Game.exe, base `400000`; built and checked offline, untested in game). All RVAs are relative to the module base (1.14d: to Game.exe) and live, with comments, in the patch files [`src/patch/113c.inc`](../src/patch/113c.inc), [`src/patch/113d.inc`](../src/patch/113d.inc), and [`src/patch/114d.inc`](../src/patch/114d.inc); see [Game patches](#game-patches). The offset table at the end lists 1.13c values; the other patch files give each value for their patch, with the evidence.

## Source layout

| File | Holds |
|---|---|
| `src/ijl11.asm` | PE/exports (6 forwarding thunks to `ijl11o.dll` with error fallbacks), `DllMain`, the worker thread (XInput poll, D2Client poll, subclass, tick post), `logf` (levels, rotation), event ring drain, `.data`, imports |
| `src/inc/d2pad.inc` | Patch-independent constants: build mode and version, timings, game enums (UI slots, hotkey commands, stat ids, packet ids), the UI whitelist, action and button ids. Includes the patch table. |
| `src/patch/<patch>.inc` | Everything that depends on the game patch: module identity, RVAs, IAT slots, ordinals, hook byte expectations, data-table and structure offsets (`113c.inc`, `113d.inc`, `114d.inc`). The single source of truth for patch values. |
| `src/inc/patch_tab.inc` | **Generated** from the patch files by `scripts/gen_patchtab.py` (committed): the constants common to all patches, the patch-value ids, the log text escapes, one table row per patch |
| `src/inc/patchval.inc` | The `pv` / `pval` / `dbhex` macros, the patch-value sentinels, the `.d2pt` table section |
| `src/inc/gamecall.inc` | How d2pad reaches the game in each module model: module bases, function addresses (ordinal or RVA), and the calls whose calling convention differs in 1.14d (a runtime branch each) |
| `src/inc/patch.inc`, `patch_data.inc` | Identifying the running patch, selecting its row, writing its values over the patch-value sites (`pt_apply`); the per-D2Client-base check |
| `src/inc/game.inc` | The main-thread tick `game_tick`, signature check, area tracking, failsafe, IAT hooks, `vkey`, `run_cmd`, the binding dispatcher, casts, auto-target, target lock, run approach, stick walking, `click_world` |
| `src/inc/ui.inc` | UI mode: panel whitelist, target lists built from game data (grids, body slots, belt, stat buttons, skill icons, fixed buttons), snap navigation, free cursor, clicks, tabs, quick transfer, shop pacing, the shop's Yes/No prompt, Esc/NPC menu keys |
| `src/inc/interact.inc` | Highlight + A interact (including the own corpse), combat priority, item-label navigation (LB + right stick), stick pause, cursor parking |
| `src/inc/menu.inc`, `menu_data.inc` | Out-of-game menus from the D2Win control list, name entry, menu failsafe |
| `src/inc/cursor.inc` | Hidden in-game cursor (DrawCursor hook), mercenary panel command |
| `src/inc/refill.inc` | Automatic belt refill |
| `src/inc/items.inc` | `town_portal`, `merc_belt_1..4` |
| `src/inc/picker.inc`, `picker_data.inc` | Skill picker on the game's skill list; refill / picker strings |
| `src/inc/cfg.inc`, `cfg_data.inc` | `d2pad.ini` parser (settings table, bindings), log open / rotation, summary, version string, action and button name tables |
| `src/inc/feature_data.inc` | Strings for the shop prompt, label navigation, run approach, town portal, mercenary potions |
| `src/inc/movie.inc` | The D2gfx `PlayMovie` hook (movie start / end log), the pad skip, the dev movie simulation |
| `src/inc/script.inc` | Dev build only: the `D2PAD_SCRIPT` test engine |

## 1. Proxy load

`D2Win.dll` statically imports `ijl11.dll` (the Intel JPEG Library 1.1, ordinals 2/3/5); in 1.14d Game.exe imports it itself, by the same ordinals. So a DLL of that name in the game folder is loaded at process start, before any game code runs. The installer renames the real library to `ijl11o.dll`, and d2pad exports the same six ordinals and names as `jmp [slot]` thunks that are filled from `ijl11o.dll` at load. If `ijl11o.dll` is missing the thunks return an error code instead of crashing.

Under Wine/Proton this needs no `WINEDLLOVERRIDES`: Wine only prefers its builtin DLLs for system DLL names, and it has no builtin `ijl11`.

`DllMain` stays minimal because it runs under the loader lock: pin the module, `LoadLibrary("ijl11o.dll")`, fill the thunk slots, open a handle to the loading thread (the game's main thread), start **one worker thread**. It never waits on anything.

## 2. Worker thread

The worker:

0. identifies the game patch (see [Game patches](#game-patches)) and sets that patch's values in d2pad's own code; if the game is none of the supported patches it logs why and ends here, before it touches the game;
1. opens the log and reads `d2pad.ini` (dev builds also read `D2PAD_*` environment overrides);
2. loads XInput (`xinput1_4` → `xinput1_3` → `xinput9_1_0`) and polls pad 0 every ~16 ms; LT and RT are folded into the button mask as extra bits above a threshold;
3. polls for `D2Client.dll` (it is loaded only when a game is entered) and finds the game window through D2gfx `#10048`;
4. **subclasses the game window's WndProc** and posts one private tick message (`WM_APP+2D0h`) per poll, with at most one tick in flight;
5. drains the event ring into `d2pad.log`.

The worker never calls game code. It stops when the game window is destroyed or the game's main thread ends; if the window thread has ended but the process is still alive 2 s later, it ends the process, so a crashed game never lingers.

## 3. Main-thread tick

The subclassed WndProc handles the tick on the game's own thread, between frames, so **every game call happens on the main thread**:

`game_tick` → no player unit: `menu_tick` (out-of-game menus) → player: signature check (the first bytes of ClickMap and GetPlayerUnit) → IAT hooks + cursor patch once per D2Client base → area tracking → UI mode update → buttons → `ui_handle` → aim → cast → move → interact → refill → picker → cursor visibility.

The main thread never writes the log itself: it pushes events into a ring (`ev()`), and the worker formats them. Formats that start with a marker byte are verbose-only.

## 4. World input: ClickMap

Walking and casting go through D2Client's own map click, `ClickMap(type, x, y, flags)` (stdcall, `+1BF20`): types 0–5 = left/right down, hold, up; flag 8 = run, 4 = stand still. `click_world` follows the documented call sequence (as used by D2BS, re-implemented here):

1. map coordinates → screen with D2Common `#11087` (MapToAbsScreen);
2. minus the view offsets (`+3F6C0` / `+3F6D0`);
3. zero the stored mouse position, call ClickMap, restore it.

A unit target is made "hovered" for the call through the hover globals, so the game treats the click as a click on that unit. ClickMap sets a busy flag (`+11C4D8`) that the frame loop clears: one click per frame.

- **Stick walking** sends walk clicks a few subtiles ahead in the stick direction (walk or run by deflection), renewed every `reissue_ms`; release = stop.
- **Casts** select the F-key's skill with the game's hotkey command, then click at the auto-target while held. **Target lock** keeps the first target until it dies, leaves, or goes out of range, then retargets the nearest live hostile.
- **Run approach.** For a melee skill on a unit, the game walks the player into reach at walking speed regardless of the run flag. d2pad sends its own running ground clicks toward a locked target while it is out of reach, then attacks.

## 5. Keys: hotkey handlers and IAT hooks

- `run_cmd` calls D2Client's **hotkey command handlers** directly (table `+F4F10`, `{down, up, flag}` × 39h). This does not depend on how the keyboard is bound.
- `vkey` dispatches synthetic `WM_KEYDOWN`/`WM_CHAR`/`WM_KEYUP` synchronously into the WndProc (Esc, Enter, arrows for the menus).
- D2Client polls Shift/Alt with `GetKeyState`/`GetAsyncKeyState`. d2pad patches those two **IAT** slots of D2Client only (`+CF104` / `+CF0FC`) and merges its virtual key state in, so "Shift held" (belt to mercenary) or "Alt held" (item labels) work without touching the real keyboard state. In 1.14d the only import table is Game.exe's (`6CC45C` / `6CC460`), shared by every former module, so the hook is global there: besides the D2Client code it also answers the D2Win edit boxes (Shift) and a Storm routine (Caps Lock). d2pad only ever holds Shift, Alt, and the mouse buttons virtually, and only while it acts, so no caller filter is used.

### Mouse messages and renderer wrappers

Pad mouse input is synthetic `WM_MOUSEMOVE`/button messages sent synchronously with `CallWindowProcA`, in game pixels. A renderer wrapper such as D2DX subclasses the same window and converts mouse messages from window pixels to game pixels. If it sits **below** d2pad (it subclassed first: the Wine/Proton order), the pad's game-pixel messages would be scaled down a second time. `mp_select` (`src/inc/xform.inc`) runs once after subclassing and picks where pad mouse messages go:

- **a**: the next WndProc is in D2Win.dll (nothing in between; a wrapper, if any, is above d2pad, the Windows order). Unchanged.
- **b**: otherwise the window class's WndProc, if it is in D2Win.dll: past the wrapper, still in game pixels.
- **c**: otherwise the next WndProc, with points converted game -> window pixels the way D2DX converts back (`x = (cx - ox)/s`, `y = cy/s`, s = window height / game height, ox = the side bar in fullscreen only).

In b and c the real-mouse echo check maps the real `lParam` back to game pixels. Keyboard and `WM_CHAR` always go to the next WndProc.

## 6. UI mode and navigation

Only a whitelist of UI-table slots (`+FAD80`, DWORD[26h]) puts the pad into UI mode: inventory, character, skill tree, the skill list, NPC menu, Esc menu, vendor, waypoint, quest log, mercenary, trade, stash, cube. HUD flags and loading-screen slots are ignored, so a stray flag can't trap the pad.

Each tick the target list is rebuilt from game data: inventory/stash/cube/vendor grids from D2Common's inventory records (`#10584`, `#11012`, `#10760`), body slots, the belt (BeltsTxt via `#10991`), the stat `+` buttons, skill-tree icons, waypoint rows, and fixed buttons. The D-pad snaps to the best target in that direction; the cursor moves with synchronous `WM_MOUSEMOVE`/button messages, so the game stores the mouse position itself, and a real mouse move always wins.

In the vendor, trade, stash, and cube, clicks are paced: one click, then wait for the game's answer (gold, cursor item, or the trade state `+11BC34` changes). While the trade state is 5 the game shows its Yes/No buy prompt, and the pad drives that prompt with the menu keys.

The anvil window (UI slot 0Eh: Charsi's Imbue, Larzuk's Add Sockets) sits at fixed screen points at both resolutions (fixed-target anchor 4 = screen pixels). Its Esc and Cancel leave a placed item on the cursor, so B first clicks the box (the item comes back to the cursor) and then the item's old inventory cell (repeated until the server confirms), and only then sends Esc.

The game's gold dialog (drop, deposit, withdraw) sets no UI slot; d2pad sees it by its number edit control (`D2C_GOLD_EDIT`, checked against the control's vtable) and then drives only the dialog: the amount is set through the edit's own set-value call (vtable `+38h`, as the game's arrow buttons do) plus the amount variable, and A / B click the dialog's OK / Cancel. The dialog sits at fixed screen points (OK at 250, 287 bottom-left) at both resolutions and on every patch.

## 7. Item labels (LB + right stick)

While Alt is held the game lays out the item labels every frame: entries of 0x120 bytes at `+11FEF8` (`{left, top, right, bottom, UnitAny*, text}`), count at `+117800`, at most 32. d2pad reads that list on the game thread, uses only entries whose unit is a ground item present in the unit table, moves the highlight to the nearest label in the flick direction, and parks the cursor on it, so the game itself hovers that label and A picks it up.

## 8. Cursor hook

`DrawCursor` (`+16A90`) starts with `mov eax,[+11C4F0]` / `sub esp,4Ch` (8 bytes). d2pad replaces them with `jmp cursor_draw_hook` + 3 NOPs; the hook replays the two instructions and skips the draw in world mode while the pad was the last input. The original bytes are checked before patching; with `hide_cursor = 0` nothing is patched.

## 9. Belt refill packet

The refill replays the client's own Shift+click-to-belt branch without a click: item busy test (`+81CB0`) → D2Common `#10792` (beltable) and `#10020` (inventory page 0) → **packet 0x63 `[item id]`** sent through `+14940` → the pick-up sound → mark the item pending (`+81CE0`). At most one item per 150 ms; the result is confirmed by watching the belt for up to 1 s. Mercenary potions use the game's "use belt" handler with a virtual Shift held; `town_portal` uses the game's use-item request (`+148E0`).

## 10. Out-of-game menus: D2Win control lists

With no player unit, d2pad reads the D2Win **control list** (D2Win base `6F8E0000`): the first control at `+214A0`, the focused control at `+214B0`, and a modal list at `+214B8` when a dialog is open. A control has its type at `+0`, flags `+8`, x `+C`, **y = bottom** `+10`, width/height `+14`/`+18`, next `+3C`, button text `+64`, edit text `+5C`. Screens are recognised by their button texts; character-select slots and the class figures use measured rectangles.

## 11. Movies

D2Launch (intro, logos, the Cinematics menu) and D2Client (act movies) play a movie through D2gfx **#10027 `PlayMovie(path, flags, callback)`** (stdcall), but only if D2gfx #10044 (the renderer's "can play movies", table `+34h`) says yes; the GDI renderer says no and its `PlayMovie` entry is `ret 4`. #10027 calls the renderer's table `+38h`. D2DDraw, D2Direct3D, and D2Glide run the same Bink loop there: `PeekMessageA(…, PM_REMOVE)`, and the movie ends when the message is `WM_LBUTTONDOWN`, `WM_RBUTTONDOWN`, `WM_MBUTTONDOWN`, **`WM_CHAR`** (any character), or `WM_QUIT`; then `TranslateMessage` / `DispatchMessageA`. The test is on the message taken **from the thread's queue**, so d2pad's synchronous `vkey` (straight into the WndProc) can't end a movie.

- The worker patches the first 5 bytes of #10027 (`mov eax,[imm32]`, checked together with the following `test eax,eax`) with a `jmp` to d2pad's hook before the game window exists. The hook sets a flag, logs the start, calls the original through a trampoline, clears the flag, and logs the end.
- While the flag is set, a new press of A, B, or Start makes the worker post `WM_CHAR` (`VK_ESCAPE`) with `PostThreadMessageA` to the game thread. It has no window, so `DispatchMessage` hands it to nobody. The button is masked out of the pad state until released, so neither the press nor the release reaches the game or the menus.
- The main-thread tick does nothing while a movie plays (the movie loop dispatches it like any other message).

## 12. Corpses

A player who dies leaves a **corpse unit**: unit type 0 (player), mode `11h` (dead), its own unit id, the same `PlayerData` name (`+14` → `szName[16]`). The respawned player keeps the original unit. A left click with the corpse hovered retrieves the items (the server removes the corpse unit). Interact scans type 0 for a dead unit with the local player's name; the game's `UnitTestSelect` accepts it. Mercenary and monster corpses are type 1 in mode 0/12 and are never interact targets.

## Game patches

**One DLL for every supported patch** (1.13c, 1.13d, 1.14d). The patch files `src/patch/<patch>.inc` hold every value that can change between patches: the module identity, D2Client / D2Win RVAs, IAT slots, D2gfx / D2Common / D2Lang ordinals, the bytes the hooks expect, sgptDataTables offsets, `.txt` record layouts, and the game structures (UnitAny, Path, controls, item labels ...). What the game defines in its data files or protocol (stat ids, items.txt rows, packet ids) and the engine's enums (UI slots, hotkey command ids, unit modes, ClickMap click types) are the same in all three and stay in `d2pad.inc`. Two layout assumptions are coded into instructions (the command-table stride `*3*4` and the 128-bucket unit hash walk); `d2pad.inc` asserts them.

### The patch table

`scripts/gen_patchtab.py` reads all patch files (same symbols in the same order, checked) and writes `src/inc/patch_tab.inc`, which is committed, so a plain fasm build needs no Python. `scripts/build.sh` compares the SHA-256 of each patch file with the hashes in the table's header and refuses a stale table.

- **Constants.** A value that is the same in every patch file stays an assembly-time constant (109 of them today: every structure offset, the table sizes, the DrawCursor frame size, `D2C_TEXT_LO` ...). The generator checks the equality, so a patch that changes one of them turns it into a patch value automatically.
- **Patch values.** A value that differs (108 symbols, 127 ids with the two body-slot lists) gets an id `PVID_<name>`. In the all-patches build its symbol is the sentinel `4Dii8000h` (`ii` = id). Every source line that uses one is marked `pv` (about 300 lines): `pv` assembles the line unchanged and records the offset of each sentinel it finds in the bytes the line produced, with the addend the line added (`[ebx+D2C_UITABLE+0Ch*4]` gives sentinel + `30h`). The site list goes into the table section.
- **Texts.** `PATCH_NAME`, `TXT_*`, `MOD_*`, and the derived movie-function name ('D2gfx #10027' / 'Game.exe+0F5D90') become one-byte escapes (`10h`..) inside log formats; `logf` expands them for the running patch. `dbhex NAME, n` prints a patch value as hex (`1Fh`, id, n). The real DLL file names of the 1.13 module model (`DLL_D2CLIENT` ...) are constants (equal in 1.13c and 1.13d, never used for 1.14d).
- **Rows.** One row per patch: name, Game.exe FileVersion, `PATCH_ONE_EXE`, the start-up modules (`pmod` name / timestamp / image size), the texts, and the values by id. The rows, the site list, and the version string live in the section `.d2pt`, the last one before `.reloc`.

### Start-up: identify, then rewrite

Before anything else the worker (`patch_identify`, `src/inc/patch.inc`) reads Game.exe's `VS_FIXEDFILEINFO` file version through the kernel32 resource calls and tries the rows in order: the first row whose start-up modules all match (PE `TimeDateStamp` + `SizeOfImage` in memory: D2Win, D2gfx, D2Lang for 1.13c / 1.13d, which Game.exe and D2Win import; Game.exe itself for 1.14d) is the running patch. Game.exe's version only names the game in the log; a different Game.exe with matching modules logs a warning and d2pad stays on.

It then copies the row's values and texts (`pc_vals`, `pc_texts`, `pc_one_exe`, `pc_name`), and `pt_apply` writes value + addend over every recorded site: `VirtualProtect` of d2pad's own `.text`, about 400 dword writes (each site must still hold its recorded sentinel, else the start fails safe), protection restored, instruction cache flushed. Only then do the movie hook, the window subclass, and everything else run. The code that runs is the plain instruction with that patch's displacement or immediate: no table lookup and no extra register; the GetAsyncKeyState hook (about 240 000 calls/s in game) and the per-frame code are unchanged. The 1.13 / 1.14d differences in module model and calling conventions are one `cmp [pc_one_exe],0` + branch in each `gamecall.inc` macro and at a dozen marked spots (hook bytes, packets, sound, UnitTestSelect parking, code signatures); none is per message.

The first log lines name the result:

```
d2pad 1.2.1 for 1.13c, 1.13d, 1.14d (release build 2026-12-08) loaded: game patch 1.13d (module …, log …\d2pad.log)
patch: d2pad supports 1.13c, 1.13d, 1.14d; Game.exe file version 1.0.13.64 = 1.13d
patch: game patch 1.13d: the loaded game DLLs match (PE timestamp + image size) - d2pad active (429 patch values set)
```

When no row matches, the worker logs the closest mismatch and one clear line, and ends: no movie hook, no subclass, no tick, no IAT or cursor patch, no reads of game data, and the sentinels stay where they are (that code never runs). The proxy exports keep forwarding to `ijl11o.dll`.

```
d2pad 1.2.1 for 1.13c, 1.13d, 1.14d (release build 2026-12-08) loaded: game patch unknown (module …)
patch: d2pad supports 1.13c, 1.13d, 1.14d; Game.exe file version 0.0.0.0 = unknown patch
patch: D2Win.dll: PE timestamp 00000000, image size 00000000; 1.13c expects 4B95C21D, 000CF000 (0 = not loaded)
d2pad: the game is a different or unknown version (d2pad supports 1.13c, 1.13d, 1.14d) - d2pad disabled (no hooks, no pad input). The game runs normally.
```

A Game.exe of a supported patch with a foreign module logs `d2pad: Game.exe is 1.13c, but D2Win.dll is not (mixed or modified install) - d2pad disabled …`. D2Client.dll and D2Common.dll load later; `game_tick` checks their timestamp and image size (the running patch's values), with the code signatures, for every new D2Client base and leaves a mismatching one alone. The dev build skips the start-up decision with `D2PAD_PATCH_CHECK=0` (used by `tests/stage.sh`, whose host loads no game module); `D2PAD_PATCH=<patch>` then picks the row.

| Patch | Game.exe version | D2Win | D2gfx | D2Lang | D2Client | D2Common |
|---|---|---|---|---|---|---|
| 1.13c | 1.0.13.60 | `4B95C21D` / `CF000` | `4B95C154` / `21000` | `4B95C108` / `14000` | `4B95CA3E` / `135000` | `4B95C439` / `A9000` |
| 1.13d | 1.0.13.64 | `4E9DE451` / `CF000` | `4E9DE403` / `21000` | `4E9DE347` / `14000` | `4E9DE60A` / `136000` | `4E9DE3E3` / `AF000` |
| 1.14d | 1.14.3.71 | Game.exe `574DDFBC` / `5BA000` (the only module) | | | (= Game.exe) | (= Game.exe) |

(PE timestamp / SizeOfImage.)

### One-patch builds and the equality check

`fasm -d PATCH=113c` (`sh scripts/build.sh --patch 113c`) builds the same source for one patch only: the symbols are that patch's plain values, `pv` records nothing, the table holds one row, and the DLL stays inactive in every other patch. It is a developer tool and the oracle for the all-patches build: `tests/check_patchvals.py` takes the all-patches DLL, rewrites it for patch P exactly as `pt_apply` does, and compares it with the one-patch DLL for P. Everything outside `.d2pt` (code, data, imports, exports, base relocations) must be byte-identical, so the DLL that runs in game P is the DLL built for P alone. `sh scripts/build.sh check` runs this for release and dev; `tests/stage.sh` also lets the dev DLL rewrite itself in a test process (`D2PAD_PATCH=<p>`, `D2PAD_DUMP_TEXT`) and compares that `.text` with the one-patch build's. A line that uses a patch value without `pv` shows up there as a difference; a `pv` line without one stops the build.

**Installer.** `install.sh` / `install.cmd` identify the game by the SHA-256 of D2Win.dll (Game.exe when there is none, as in 1.14d), print the patch, refuse an unknown game before changing anything, and install the one `ijl11.dll`. The DLL lists its patches in its version string (`d2pad 1.2.1 for 1.13c, 1.13d, 1.14d (...)`), and the installer checks that the game's patch is in that list (older one-patch DLLs and `bin/<patch>/` packages still install on their patch).

### 1.14d: one executable

1.14d links D2Client, D2Common, D2Win, D2gfx, D2Lang, and the rest into Game.exe (image base `400000`, a `.reloc` section but no ASLR flag) and exports no ordinals. The patch file sets `PATCH_ONE_EXE = 1`; it becomes the row field `pc_one_exe`, and `src/inc/gamecall.inc` (plus the spots marked 'one-exe patch' in the code) branches on it at run time: one branch holds the 1.14d way of reaching the game, the other the instructions the 1.13 builds always had.

- **Module bases.** `gm_module` is `GetModuleHandleA("<name>.dll")` in 1.13; in 1.14d it is the exe base, which `patch_identify` stores only after Game.exe's PE timestamp and image size matched (`pc_exe`). Every `[base+RVA]` access therefore works unchanged with the patch file's RVAs (VA − `400000`). In any other process (the test host with `D2PAD_PATCH_CHECK=0`) it is 0, so nothing in the host is touched. `game_tick` sees the "D2Client" base from the first tick on, in the menus too, so the IAT and cursor patches go in at the main menu; the per-base identity check compares the exe again, and the code signatures are ClickMap's 1.14d prologue (`55 8B EC 83 EC 24 56 8B F1 B9 09 00 00 00`, the busy flag at `+23h`) and GetPlayerUnit.
- **Functions.** `gm_func` is `GetProcAddress(base, ordinal)` in 1.13 and `base + RVA` in 1.14d (the patch file's `ORD_*` are RVAs there). The D2Common functions d2pad calls kept `__stdcall`; sgptDataTables and Fog's `gdwBitMasks` are plain variables in the exe instead of import slots (`gm_dtvar`, `gm_bitmasks`).
- **Calling conventions that changed** (each checked by disassembly; the 1.14d shape is in `gamecall.inc` or next to the call):

| Function | 1.13c / 1.13d | 1.14d |
|---|---|---|
| ClickMap | stdcall (type, x, y, flags), `ret 10h` | ecx type, edx x, stack y, flags, `ret 8` |
| UnitTestSelect | stdcall (unit, x, y, flag), `ret 10h` | ecx unit, edx x, stack y, flag, `ret 8` |
| SkillDesc of a skill | eax = id | ecx = id |
| Item busy / mark pending | eax = item | ecx = item |
| Send 5-byte packet | al id, ecx dword | cl id, edx dword |
| Send 13-byte packet | al id, ecx, edx, stack dword, `ret 4` | cl id, edx, stack dword, dword, `ret 8` |
| PlaySound | ebx id, 4 stack args, `ret 10h` | ecx id, edx arg 1, 3 stack args, `ret 0Ch` |

  Unchanged: GetUnitX/Y (fastcall ecx), the mouse-offset and player getters, the click-flags helper, the hotkey handlers (no arguments), GetLocaleText (fastcall cx), GetHwnd and PlayMovie (stdcall), and every D2Common function used.
- **Hooks.** DrawCursor (`4684C0`) starts `push ebp / mov ebp,esp / sub esp,4Ch` (6 bytes, replaced by `jmp` + 1 NOP and replayed by the hook; the `cmp [cursor on],0` after it is checked, not replaced). PlayMovie (`4F5D90`, the renderer table's `+38h` entry) starts `push ebp / mov ebp,esp / mov eax,[imm32]` (8 bytes, replaced by `jmp` + 3 NOPs; the trampoline replays them and reads the `imm32` from the original bytes). No branch in Game.exe targets the inside of either patched range. The 1.14d Bink loop (`6BBE40`) ends on `WM_CHAR` like 1.13c's, so the thread-message skip is unchanged.
- **Window.** The class WndProc (`4F9A80`) is in Game.exe, so `mp_select`'s "in D2Win" test is "in the game image" there; D2DX (glide3x.dll) and d2pad stay outside it.

## Verified 1.13c offsets

D2Client.dll unless noted. "Known" = documented by prior projects (BH, D2BS, d2lootfilter, D2MOO) and verified against the local 1.13c DLLs; "found" = located by disassembly or memory diffing of the 1.13c DLLs.

| What | Offset | |
|---|---|---|
| ClickMap(type, x, y, flags), stdcall, ret 10h | `+1BF20` | known |
| ClickMap busy flag (one click per frame) | `+11C4D8` | found |
| GetMouseXOffset / GetMouseYOffset | `+3F6C0` / `+3F6D0` | known |
| Player unit pointer (GetPlayerUnit `+A4D60`) | `+11BBFC` | known |
| MouseX / MouseY | `+11B828` / `+11B824` | known |
| UI table DWORD[26h]; Esc menu = slot 9 | `+FAD80` / `+FADA4` | known |
| D2Common MapToAbsScreen | `#11087` | known |
| D2gfx GetHWND | `#10048` | known |
| D2gfx PlayMovie(path, flags, callback); can-play-movies | `#10027` (renderer table `+38h`); `#10044` (`+34h`) | found |
| Player corpse: unit type 0, mode `11h`; PlayerData name | UnitAny `+14` → `+0` char[16] | found (name offset known) |
| Hotkey command table `{down, up, flag}` × 39h; command gate | `+F4F10`; `+11C434` | found |
| Key table (10-byte entries) | `+11A2E0` … `+11A754` | found |
| Skill hotkey tables: skill / item / left hand | `+119D30` / `+119DD0` / `+119E20` | found |
| IAT GetKeyState / GetAsyncKeyState | `+CF104` / `+CF0FC` | found |
| Unit hash table `[type][128]`, chain at UnitAny `+E4` | `+10A608` | known (chain offset found) |
| GetUnitX / GetUnitY (fastcall) | `+1630` / `+1660` | found |
| UnitTestSelect | `+A68E0` | found |
| Hover state / hover type / hover id | `+11C2F4`, `+11C2F8` / `+11964C` / `+119638` | found |
| Click flags (run / stand still); run held / run toggle / stand still held | `+427C0`; `+11C3E8` / `+11C3EC` / `+11C3F0` | found |
| D2Common GetUnitStat | `#10973` | known |
| Cursor item | `+11B834` | known |
| Screen width / height; hi-res flag; expansion flag | `+DBC48` / `+DBC4C`; `+11B99C`; `+119854` | found |
| Inventory layout cache | `+10B2C0` … `+10B408` | found |
| Vendor tab / skill-tree page | `+11BC48` / `+E24F8` | found |
| Trade / shop cursor state (5 = Yes/No prompt) | `+11BC34` | found |
| NPC speech showing (flag) | `+113A80` | found |
| Gold dialog: kind (0/1 drop, 2 trade, 3 deposit, 4 withdraw); number edit (vtable `+D6870`: `+2Ch` value, `+38h` set; max at `[[edit]+8]+30h`); amount sent by OK | `+FAD5C`; `+FAD68`; `+11BBB0` | known (BH / d2bs: kind, amount); edit found |
| Mercenary hire list (list control, 0 = none); its pick callback | `+11977B`; `+47860` | found |
| D2Lang GetLocaleText (fastcall, cx = id) | `#10003` | known |
| D2Win first control / focus / modal list | `+214A0` / `+214B0` / `+214B8` | known (modal list found) |
| DrawCursor; cursor-on flag | `+16A90`; `+11C4F0` | found |
| Mercenary command handler; pet list (type 7 = hireling) | `+3AEE0`; `+11C4D4` | found |
| Belt type; belt pop-up hover; D2Common belt boxes | `+F5384`; `+11C46C`; `#10991` | found |
| Stat `+` button table (stride 14h) | `+DD810` | found |
| IAT → sgptDataTables (SkillsTxt `+B98`, 0x23C per record, flags `+4`) | `+CE474` | known |
| Send byte+dword packet; send byte+3 dwords; item busy; mark pending; play sound | `+14940`; `+148E0`; `+81CB0`; `+81CE0`; `+88A70` | found |
| Skill list side; icon x / bottom y / skill / item / count | `+11C420`; `+119968` / `+119A58` / `+119B48` / `+119C38` / `+119D28` | found |
| Item label layout (0x120-byte entries); label count | `+11FEF8`; `+117800` | found |
