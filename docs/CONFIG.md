# Configuration: d2pad.ini, log, troubleshooting

The shipped file is [`config/d2pad.ini`](../config/d2pad.ini); every value in it is the built-in default.

`d2pad.ini` sits in the game folder next to `ijl11.dll` and is read once at game start: **restart the game after a change**.

- Section and key names ignore case; `;` starts a comment, also after a value.
- A missing file, section, or key means the built-in default. **The shipped `d2pad.ini` spells out every default**, so the tables below and the file agree.
- Bad values, unknown keys, and out-of-range numbers are reported in `d2pad.log` as `ini: ERROR …` (out-of-range values are clamped). Every setting that differs from the default is logged too.
- `d2pad.ini.default` always holds the shipped defaults. Copy it over `d2pad.ini` to reset. The installer never changes an existing `d2pad.ini`.

## [Bindings]

`Button = action`. Prefix `LT+` for the button with LT held, e.g. `LT+X = skill_6`.

**Buttons:** `A B X Y LB RB RT L3 R3 Select Start Up Down Left Right` (`Back` is accepted for `Select`; Up/Down/Left/Right = D-pad). LT itself can't be bound: it is always the modifier.

| Action | Does |
|---|---|
| `skill_1` … `skill_11` | Game skill hotkey F1…F11: select and cast at the auto-target while held (auras/passives: select only). `skill_11` = F11, LT+A by default |
| `left_skill` | Interact if something is highlighted, else cast the current left skill |
| `inventory`, `character`, `skill_tree`, `merc`, `automap` | Open/close that panel |
| `menu` | Esc: game menu, or close the open panel |
| `swap_weapons` | Swap weapon sets |
| `show_items` | Show item labels while held (+ right stick = jump between labels, A picks) |
| `swap_or_show_items` | Tap = swap weapons, hold (0.25 s) = show items |
| `belt_1` … `belt_4` | Use belt column 1…4 |
| `skill_picker` | The game's skill list (see [CONTROLS.md](CONTROLS.md#skill-picker-lt--select)) |
| `merc_belt_1` … `merc_belt_4` | Give the potion of belt column 1…4 to the mercenary (Shift + belt key) |
| `town_portal` | Optional, not bound by default: use a Tome of Town Portal from the inventory, else a TP scroll from the belt or inventory (outside town only) |
| `none` | Nothing |

Defaults (as in the shipped `d2pad.ini`):

| Button | Default | LT + button | Default |
|---|---|---|---|
| A | `left_skill` | LT+A | `skill_11` |
| B | `skill_2` | LT+B | `skill_7` |
| X | `skill_1` | LT+X | `skill_6` |
| Y | `skill_3` | LT+Y | `skill_8` |
| RB | `skill_4` | LT+RB | `skill_9` |
| RT | `skill_5` | LT+RT | `skill_10` |
| LB | `swap_or_show_items` | LT+LB | `swap_or_show_items` |
| L3 | `character` | LT+L3 | `merc` |
| R3 | `inventory` | LT+R3 | `skill_tree` |
| Select | `automap` | LT+Select | `skill_picker` |
| Start | `menu` | LT+Start | `menu` |
| Up / Right / Down / Left | `belt_1` / `belt_2` / `belt_3` / `belt_4` | LT+same | `merc_belt_1` / `merc_belt_2` / `merc_belt_3` / `merc_belt_4` |

**Fixed rules (not remappable):**
- In UI mode, A B X Y LB RB, the D-pad, and the sticks keep their panel meanings; only L3, R3, Select, and Start run their bindings there, and only panel actions (`inventory character skill_tree merc automap menu skill_picker`). In the Esc menu only `menu` runs.
- Select and Start run tap actions **on release**, so Back + Start can be the failsafe. Hold actions (`skill_N`, `left_skill`, `show_items`, `swap_or_show_items`) bound to Select or Start start on the press, so the failsafe combo would also start them.
- B without LT first ends an NPC's speech.
- The out-of-game menu layout and the picker's A / LB / D-pad are fixed.

## [Movement]

| Key | Default | Range | Meaning |
|---|---|---|---|
| `deadzone` | 8000 | 1000–30000 | Stick deflection (of 32767) ignored around the centre. Also applies to the right stick. Raise it if the character creeps with the stick released. |
| `walk_threshold` | 50 | 0–100 | Below this % of the travel past the deadzone you walk, above it you run. 0 = always run. |
| `run_look_ahead` | 7 | 3–15 | How far ahead (subtiles) d2pad clicks when running at full deflection. Longer = smoother, shorter = tighter turns. |
| `walk_look_ahead` | 3 | 2–8 | How far ahead (subtiles) d2pad clicks when walking. |
| `reissue_ms` | 80 | 40–500 | How often (ms) the walk click is renewed while the stick is held. |

## [Targeting]

| Key | Default | Range | Meaning |
|---|---|---|---|
| `auto_target_range` | 15 | 5–40 | Auto-target radius, subtiles. |
| `cone_degrees` | 45 | 10–90 | Auto-target half-angle around your facing direction. |
| `lock_range_factor` | 1.5 | 1.0–3.0 | A locked target is kept out to `auto_target_range` × this (two decimals allowed). |
| `interact_range` | 5 | 2–12 | Highlight/interact radius for `left_skill`, subtiles. |
| `combat_priority_range` | 5 | 0–15 | A hostile within this range makes `left_skill` attack instead of interact. 0 = never. |

## [Features]

| Key | Default | Range | Meaning |
|---|---|---|---|
| `hide_cursor` | 1 | 0 / 1 | Hide the hand cursor in world mode, the NPC menu, and the Esc menu while you use the pad. 0 = always show it (the game's code is then not patched at all). |
| `auto_refill` | 1 | 0 / 1 | Refill emptied belt columns from inventory potions. |
| `b_hold_binds_f2` | 1 | 0 / 1 | Skill picker, plain B: 1 = tap closes, hold 0.5 s binds B's hotkey (F2 by default); 0 = B closes at once and never binds. |
| `map_pan` | 1 | 0 / 1 | Hold Select + right stick pans the automap (opens it if closed); the Select release after a pan does not toggle the map. Not with LT held (skill picker) or Start held (failsafe). |

## [UI]

| Key | Default | Range | Meaning |
|---|---|---|---|
| `repeat_min_ms` | 150 | 0–2000 | In panels (inventory, vendor, stash, cube, menus), a press of A, X, Y, or B sooner than this many milliseconds after the last accepted press of the same button is ignored (turbo buttons, key bounce). 0 = off. The one-click-at-a-time rule in the vendor, trade, stash, and cube is always on. |

**Faster buying.** `repeat_min_ms` can be lowered, for example to `50`, or to `0` to turn the filter off, so a turbo button or fast taps buy faster. It stays safe because the shop pacing doesn't depend on it: d2pad still sends one vendor/trade/stash/cube click at a time and waits for the game's answer (gold, the item on the cursor, or the trade state) before the next one, and the shop's Yes/No question is answered one press at a time.

## [Log]

| Key | Default | Range | Meaning |
|---|---|---|---|
| `level` | `normal` | `off` / `normal` / `verbose` (or 0 / 1 / 2) | See [The log file](#the-log-file). |
| `max_kb` | 1024 | 64–102400 | When `d2pad.log` passes this size it is renamed `d2pad.old.log` (replacing the old one) and a new log starts. |

## The log file

`d2pad.log` is written in the game folder (next to `ijl11.dll`); the previous one is kept as `d2pad.old.log`. Under Wine the path shows as `Z:\…` in the log.

- **`normal`** (default): start-up (version, settings, bindings), pad connect/disconnect, game entry/exit, area changes, panels opened and closed, refills, picker binds, the failsafe, errors and warnings, and one `summary:` line per minute in game. A short session is about a hundred lines.
- **`verbose`**: every button, click, target, and cursor move. **Use this for a bug report about a button**, because `normal` doesn't log button presses. Verbose logs grow fast; rotation keeps them bounded.
- **`off`**: no log file at all.

A healthy start looks like this:
```
d2pad 1.2.1-dev for 1.13c, 1.13d, 1.14d (release build 2026-12-07) loaded: game patch 1.13c (module …, log …\d2pad.log)
ijl11o.dll at …: loaded, exports forwarded
patch: d2pad supports 1.13c, 1.13d, 1.14d; Game.exe file version 1.0.13.60 = 1.13c
patch: game patch 1.13c: the loaded game DLLs match (PE timestamp + image size) - d2pad active (412 patch values set)
XInput: using xinput1_4.dll at …
ini: …\d2pad.ini applied: 0 setting(s) differ from the built-in defaults, 0 error(s)
bindings (buttons): A=left_skill  B=skill_2  X=skill_1 …
pad 0 connected
game window … subclassed (…); game calls run on the main thread
worker: watching game thread … (DLL loaded on thread …, handle …): d2pad stops when it ends or the window is destroyed
```
and on entering a game: `D2Client.dll at …`, `IAT hooks installed`, `cursor: draw patch installed`, `level: in area …`, `player unit … (in game …)`.

## Troubleshooting

| Problem | What to do |
|---|---|
| **No pad**: no `pad 0 connected` line, nothing reacts | Use X-input mode (N30 Pro: POWER + X) over USB. Plug it in before starting the game. `XInput: none …` in the log means no XInput DLL was found. On Linux, install `sdl2-compat` and check the pad on the XInput tab of `wine control joy.cpl` (run in the game's prefix). Only the first pad is used. |
| **No `d2pad.log` at all** | d2pad isn't loaded: re-run the installer and check it ends with `install: OK`. Make sure `ijl11o.dll` exists and that `[Log] level` isn't `off`. |
| **The game crashes at start-up under Linux** (stack overflow in Fog.dll) | A runtime problem, not d2pad: it also happens without d2pad. Use Lutris + Proton 7; Arch's system Wine 11 and wine-ge-8 are known to fail. |
| **Double input** (cursor jumps, extra clicks or keys) | Something else also turns the pad into mouse/keyboard input: quit Steam or set **Steam Input = Disabled** for the game, and close DS4Windows, JoyToKey, AntiMicroX, x360ce, input-remapper, etc. Don't put any `xinput*.dll` in the game folder. Keep the real mouse still while you play with the pad. |
| **Stuck in UI mode** (stick doesn't walk, buttons click) | Hold **Back + Start for 1 s** (failsafe). It closes the open panels first; if one won't close, d2pad stays in UI mode and the log says `FAILSAFE: gave up`. Then report it with the log. |
| **A panel or the shop won't close; Select logs `skipped: game input gate 2`** | The gate line alone is normal in a shop, stash, or cube. If B/Start do nothing, check for a chat line at the bottom of the screen (B or Start closes it) and use the failsafe. Send the log lines starting with `ui: slot`, `game input gate`, `shop:`, and `FAILSAFE`. |
| **`d2pad: the game is a different or unknown version …` - d2pad disabled** | The game is none of the patches d2pad supports (1.13c, 1.13d, 1.14d), or a modified one. d2pad stays off and the game runs normally. (An older one-patch build says `this build is for 1.13c, the game is …`: install the current d2pad.) |
| **`d2pad: Game.exe is 1.13c, but D2Win.dll is not (mixed or modified install)`** | Game.exe and the game DLLs come from different patches, or a DLL was modified. d2pad stays off. Re-apply the patch. |
| **Movement disabled** / `does not match 1.13c (…)` | D2Client.dll / D2Common.dll are not the files of the patch named in the first log line (a mixed or modified install). d2pad leaves the game alone. |
| **A button does the wrong thing** | Look for `ini: ERROR` lines and the `bindings (…)` lines in the log; they show the button map actually in use. |
| **Cursor visible / not hidden** | It's shown on purpose in panels, with an item on the cursor, and after any real mouse movement. Touch the pad to hide it again. `hide_cursor = 0` turns hiding off. |
| **A text file vanished from the game folder** | The game itself (Fog.dll) deletes any `d2*.txt` in the game folder whose name doesn't end in a recent date when it starts. Don't keep notes named `d2….txt` there. d2pad's own files (`d2pad.ini`, `d2pad.log`) are safe. |
| **Installer: `ijl11.dll SHA256 … is not the original`** | Your game's `ijl11.dll` is not the known 1.13c file. The installer won't touch it. |
| **Installer: `Game.exe is running`** | Close the game first. |

**Bug reports:** set `level = verbose`, reproduce the problem, close the game, and send `d2pad.log` with a line on what you pressed and what happened.

On Linux, see also [LINUX.md](LINUX.md#troubleshooting).
