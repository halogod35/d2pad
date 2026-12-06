# Changelog

## [Unreleased]

Fixes from the 1.0.0 test on Linux (Lutris + Proton 7). Test builds are labelled `1.0.1-dev`.

- **Own corpse:** after a death, A now retrieves your corpse. The corpse is a separate player unit (type 0, mode dead) that 1.0.0 never offered as an interact target, so A cast the left skill instead. It is now highlighted like an item, A left-clicks it (as a mouse click does) and the items return. It also takes priority over the "monster close: A attacks" rule, because your gear is on it. Other players' corpses and live players are never targeted; mercenary and monster corpses are still ignored. New normal-level log lines: `interact: own corpse in range …`, `interact: A -> own corpse …`, `interact: own corpse id … retrieved`.
- **Cinematics can be skipped:** A, B or Start now skip the intro and act movies. The game's movie loop (DirectDraw, Direct3D and Glide renderers) only ends on a mouse click or a character message taken from the thread's message queue; 1.0.0 sent its Esc straight into the window procedure, which that loop never sees. d2pad now hooks D2gfx `PlayMovie` (#10027) to know when a movie runs, and posts `WM_CHAR` Esc to the game thread's queue (with no window, so nothing else receives it). The button used to skip is held back from the game and the menus until it is released. New normal-level log lines: `movie: start …`, `movie: skip requested via …`, `movie: end … after … ms`.
- **Scaled windows (D2DX):** the snapped cursor and pad clicks landed at a fraction of the intended spot (1/2, 1/3 ...) whenever D2DX drew the game scaled up into a bigger window or the full screen. D2DX converts every mouse message from window pixels to game pixels; d2pad sent game pixels, so they were scaled down twice. d2pad now measures the window and sends window pixels (the exact inverse of D2DX's mapping, including the fullscreen side bars), in the game and in the menus. Stock renderer: unchanged (window = game size). New normal-level log line: `window: client WxH, game WxH -> scaled renderer ...`.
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
