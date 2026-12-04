# Changelog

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
