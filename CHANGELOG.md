# Changelog

## [Unreleased]

Groundwork for more game patches: 1.13d (tested in game) and 1.14d (development, untested in game). Nothing changes for 1.13c players apart from the new start-up check.

- **One build per game patch:** every patch-specific value (module identity, RVAs, IAT slots, ordinals, hook byte expectations, data-table and structure offsets) moved from `src/inc/d2pad.inc` to `src/patch/113c.inc`. `scripts/build.sh --patch <patch>` (default 113c) builds into `build/<patch>/<mode>/`. The 1.13c release and dev builds were byte-identical after the move (apart from the PE timestamp).
- **Diablo II 1.13d (new):** `src/patch/113d.inc` holds every 1.13d value (D2Client RVAs, D2Win offsets, the renumbered D2Common / D2gfx / D2Lang ordinals), each with its evidence. Tested in game on 1.13d with the stock renderer and D2DX (windowed and fullscreen): menus, movie skip (real Bink movies under D2DX), walking, combat and target lock, interact, stash, vendor buy / sell and the Yes/No prompt, waypoint, item labels, inventory / belt / skill tree / stat buttons, skill picker, automap and pan, belt refill, failsafe, Save and Exit. Log strings now name the patch's own PlayMovie ordinal and D2Client RVAs.
- **Diablo II 1.14d (new, development, untested in game):** `src/patch/114d.inc` holds every 1.14d value (Game.exe 1.14.3.71 links all the former game DLLs, so every value is an address in Game.exe), each with its evidence. `src/inc/gamecall.inc` holds what differs: module bases (the exe), function addresses instead of ordinals, and the calls whose calling convention changed in 1.14d (ClickMap, UnitTestSelect, the packet senders, PlaySound and three helpers); the cursor and movie hooks use 1.14d's prologues. The 1.13c and 1.13d builds are byte-identical to before (PE timestamp aside). In 1.14d the GetKeyState / GetAsyncKeyState hook sits in Game.exe's import table, so it covers every former module.
- **Start-up patch check:** d2pad compares the game DLLs (D2Win, D2gfx, D2Lang at start-up; D2Client, D2Common per game) with the patch it was built for. In any other patch it logs `d2pad: this build is for 1.13c, the game is 1.13d - d2pad disabled …` and does nothing at all (no hooks, no pad input); the game itself runs normally. The log's version line names the patch: `d2pad 1.1.0+dev for 1.13c (…)`.
- **Installers:** `install.sh` / `install.cmd` identify the game's patch (SHA-256 of D2Win.dll, or Game.exe), print it, and install the matching build from `bin/<patch>/` in the package (older single-DLL packages still install on 1.13c). An unknown patch, or one the package has no build for, is refused before anything changes. 1.14d is recognised by Game.exe, and the installers and uninstallers accept the 1.14d `ijl11.dll` (the same Intel library with a Blizzard signature) as the original.
- **Dev:** `D2PAD_PATCH_CHECK=0` (dev build) skips the start-up decision for test hosts; `tests/stage.sh` has a fourth stage that checks the disabled path, and two more that run a stand-in Game.exe with the 1.14d and 1.13c identities (`tests/fakegame.asm`): every build must switch itself off there.

## 1.1.0 (2026-12-06)

Fixes and new features from testing 1.0.0 on Linux (Lutris + Proton 7, with and without D2DX) and on Windows.

- **Own corpse:** after a death, A now retrieves your corpse. The corpse is a separate player unit (type 0, mode dead) that 1.0.0 never offered as an interact target, so A cast the left skill instead. It is now highlighted like an item, A left-clicks it (as a mouse click does) and the items return. It also takes priority over the "monster close: A attacks" rule, because your gear is on it. Other players' corpses and live players are never targeted; mercenary and monster corpses are still ignored. New normal-level log lines: `interact: own corpse in range …`, `interact: A -> own corpse …`, `interact: own corpse id … retrieved`.
- **Cinematics can be skipped:** A, B or Start now skip the intro and act movies. The game's movie loop (DirectDraw, Direct3D and Glide renderers) only ends on a mouse click or a character message taken from the thread's message queue; 1.0.0 sent its Esc straight into the window procedure, which that loop never sees. d2pad now hooks D2gfx `PlayMovie` (#10027) to know when a movie runs, and posts `WM_CHAR` Esc to the game thread's queue (with no window, so nothing else receives it). The button used to skip is held back from the game and the menus until it is released. New normal-level log lines: `movie: start …`, `movie: skip requested via …`, `movie: end … after … ms`.
- **Scaled windows (D2DX):** on Linux the snapped cursor and pad clicks landed at a fraction of the intended spot (1/2, 1/3 ...) whenever D2DX drew the game scaled up into a bigger window or the full screen. D2DX converts every mouse message from window pixels to game pixels in its own window procedure. Where it sits relative to d2pad depends on who subclasses the game window first: on Windows D2DX ends up above d2pad (d2pad's messages never pass through it, which was already right), under Wine/Proton below it (d2pad's game-pixel messages were scaled down a second time). d2pad now checks at start-up where its mouse messages would go: (a) straight to the game's own window procedure in D2Win.dll: unchanged; (b) otherwise, if the window class's procedure is D2Win's, d2pad sends its mouse messages there, past the wrapper, still in game pixels; (c) otherwise it converts its points to window pixels the way D2DX does (with D2DX's side-bar offset in fullscreen only). Keyboard messages are unchanged. Tested on Windows with the stock renderer and with D2DX across 27 `d2dx.cfg` variations (every opt-out on and off, scale 1/2/3, fixed sizes, frameless, fullscreen), and in the Linux order forced by a dev switch (cases b and c, fullscreen and scale 2). New normal-level log lines: `window: next WndProc … class WndProc …`, `window: pad mouse messages -> …: case a/b/c …`, `window: client WxH, game WxH -> …`.
- **Hidden cursor and the NPC menu:** talking to an NPC with A showed the game cursor on top of the NPC while the Talk / Trade / Cancel box was open (since 1.0.0). That box is answered with Up / Down and A, so the cursor now stays hidden there; it appears once a real panel opens from it (trade, vendor, stash ...), as before. Closing any panel no longer flashes the cursor for a frame.
- **Automap panning (new):** hold Select and move the right stick to pan the automap, like the game's arrow keys but smooth (speed grows with the stick deflection). A closed map opens first; the Select release after a pan does not toggle the map, a plain tap still does. LT+Select (skill picker) and Back+Start (failsafe) are unchanged, and while a pan runs nothing else uses the right stick (aim, LB label pick, free cursor). The game re-centres the map each time it opens. d2pad adds to the game's own automap shift (D2Client +11C1E8 / +11C1EC); no code is patched. `[Features] map_pan = 0` turns it off. New normal-level log lines: `automap: pan start …`, `automap: pan end …`.
- **Installers:** `install.sh` / `uninstall.sh` and the `.cmd` versions find the game folder from inside the package folder (`cd d2pad-<version> && sh install.sh`), from the game folder (`sh d2pad-<version>/install.sh`), with an unzip tool that added a second folder level, or with an explicit game folder. They print the game folder they use. Started from the game folder itself, the installer explains what to run instead and names the package folder it found. In the source tree, `scripts/install.sh` now takes the build from `build/<mode>` and the defaults from `config/d2pad.ini`.
- **Docs:** Linux: Proton 7 is the verified runtime; Proton Experimental / Hotfix and the game folder inside the prefix; one prefix per Proton version and a `save/` backup before switching; `-3dfx` needs a Glide wrapper; Bluetooth with `xpadneo`. CONFIG: lowering `[UI] repeat_min_ms` for faster buying. README: a list of what has been tested.
- **Docs:** D2DX: verified with d2pad (Arch + Lutris + Proton 7); cinematics play and the pad skips them. A purist `d2dx.cfg` is documented in docs/LINUX.md.

## 1.0.0 (2026-12-04)

First public release.

- Controller support for Diablo II: Lord of Destruction 1.13c through an XInput pad, D2R-style. d2pad loads as the game's `ijl11.dll` and keeps the original as `ijl11o.dll`.
- World mode:
  - Stick walking and running.
  - A interacts, or casts the left skill.
  - X B Y RB RT = F1–F5, LT + those = F6–F10, LT+A = F11.
  - Skills cast while held, at an auto-target (the facing cone first, then the nearest monster), with a target lock and an instant retarget.
  - Melee skills run into reach.
  - Auras and passives are only selected.
- Right-stick aim. LB tap swaps weapons; LB hold shows the item labels, and the right stick jumps between them to pick one item out of a pile.
- Belt on the D-pad, LT + D-pad gives the potion to the mercenary, and the belt refills automatically from inventory potions.
- UI mode for the inventory, stash, cube, vendor, waypoint, character screen, skill tree, mercenary and quest log:
  - Snap cursor and free cursor.
  - Left/right click, sell, transfer, tabs.
  - The pad answers the shop's Yes/No question.
  - Shop clicks go one at a time, with a turbo/repeat filter.
- Esc and NPC menus use the game's own keys. The out-of-game menus, character select and character creation (including name entry) work on the pad.
- Skill picker (LT + Select): bind skills to F1–F11 and set the left skill.
- Hidden hand cursor in world mode, Back + Start failsafe, chat-box guard. If the game crashes, its process can't linger.
- `d2pad.ini`: bindings, movement, targeting, features, UI and log settings. `d2pad.log`: log levels and rotation.
- Install and uninstall scripts for Windows (cmd, Git Bash) and Linux, with hash checks of the original `ijl11.dll`.
