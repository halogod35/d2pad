# d2pad

Controller support for **Diablo II: Lord of Destruction 1.13c, 1.13d, and 1.14d** (one DLL for all three), D2R-style. Walk with the stick, cast auto-targeted skills from the face buttons, drink potions from the D-pad, and drive every panel and the out-of-game menus with the pad. You don't need a mouse or keyboard.

d2pad is a single 32-bit DLL written in assembly (flat assembler). It takes the place of the game's `ijl11.dll` (the Intel JPEG library that the game loads at start) and forwards every JPEG call to the original, which is renamed `ijl11o.dll`. Nothing is installed system-wide, no game file other than `ijl11.dll` is touched, and the uninstaller restores the original.

> Not affiliated with Blizzard. Requires your own Diablo II: LoD 1.13c, 1.13d, or 1.14d. No game files are included.

## Features

- **World mode:** the left stick walks or runs. **A** interacts (items, chests, doors, NPCs, exits, your own corpse) or casts the left skill. **X B Y RB RT** are F1–F5, **LT +** those buttons are F6–F10, and **LT+A** is F11.
- **Auto-target and target lock:** held skills aim at the nearest monster in the direction you face and stay locked on it. When it dies they retarget at once. Melee skills run into reach. Auras and passives are only selected.
- **Right stick aim**, LB tap = weapon swap, and LB hold = item labels. The right stick then jumps between the labels, so you can pick one item out of a pile.
- **Belt on the D-pad**; LT + D-pad gives that potion to your mercenary; **automatic belt refill** from inventory potions.
- **UI mode** for the inventory, stash, cube, vendor, waypoint, character screen, skill tree, mercenary, and quest log. It has a snap cursor, a free cursor, click/sell/transfer, and tabs. Shop clicks go one at a time, the pad answers the shop's Yes/No question, and a turbo/repeat filter is built in.
- **Esc and NPC menus**, the **out-of-game menus**, character select, and character creation (including name entry), all on the pad. A, B, or Start skip the cinematics.
- **Skill picker** (LT + Select): bind skills to F1–F11 and set the left skill from the game's own skill list.
- The hand cursor is hidden in world mode and in the key-driven menus (NPC menu, Esc menu). Back + Start is a failsafe, and the chat box can't trap the pad.
- **`d2pad.ini`** handles bindings and tuning, and **`d2pad.log`** has log levels and rotation.

## Requirements

- Diablo II + Lord of Destruction, **patch 1.13c, 1.13d, or 1.14d** exactly. The installer checks the game's patch and the original `ijl11.dll` by SHA-256, and d2pad switches itself off on any other version.
- An **XInput** pad (pad 0). With an 8BitDo N30 Pro, use X-input mode (hold POWER + X) over USB.
- Windows 10, or Linux with **Lutris + Proton 7**.
- Single player. Tested in windowed mode (`Game.exe -w`) at 800×600 and 640×480 with the stock renderer, and with D2DX (`-3dfx`).

**Patches:** 1.13c, 1.13d, and 1.14d are tested in game on Windows, with the stock renderer and with D2DX (windowed and fullscreen). There is **one `ijl11.dll` for all three**: it recognises the patch when the game starts (the first log line names it) and switches itself off in any other version. Under Linux (Proton 7), 1.13c is tested; 1.13d and 1.14d are not tested there yet. Note for 1.14d: the first start of a 1.14d Game.exe moves the folder of the registry's `Save Path` to `Saved Games\Diablo II` (the game does this, not d2pad); back up your saves first if 1.13 installs share them.

## Install

Download the latest `d2pad-<version>.zip` from the releases page (below: `d2pad-1.2.1`).

### Windows

1. Close the game.
2. Unzip so the `d2pad-1.2.1` folder sits **inside** the Diablo II folder, next to `Game.exe`.
3. Run `d2pad-1.2.1\install.cmd` (or `sh install.sh` in that folder from Git Bash). It backs up the original `ijl11.dll` to `_orig\`, installs d2pad, and creates `d2pad.ini` if you don't have one. It ends with `install: OK`.
4. Connect the pad and start the game.

Uninstall: `uninstall.cmd` (or `sh uninstall.sh`), with the game closed.

### Linux (Lutris + Proton 7)

1. Add the game to Lutris (runner Wine, executable `Game.exe`, arguments `-w`) and select **Proton 7** as the Wine version. On Arch, install `sdl2-compat`.
2. Unzip the package inside the game folder, then, with the game closed: `cd d2pad-1.2.1 && sh install.sh` (or `sh d2pad-1.2.1/install.sh` from the game folder). Keep the package files in their own folder; don't copy them into the game folder.
3. Start the game from Lutris. `d2pad.log` in the game folder starts with `d2pad 1.2.1`.

Keep the game folder **outside** the Wine prefix and use one prefix per Proton version; back up `save/` before switching Proton versions. Proton Experimental / Hotfix fail with the game inside the prefix, and Arch's system Wine 11 and wine-ge-8 are known **not** to work (the unmodified game already crashes at start-up there). See [docs/LINUX.md](docs/LINUX.md) for the full setup, the controller in X-input mode (USB, or Bluetooth with `xpadneo`), and troubleshooting.

## Controls (defaults)

| Input | World mode | With LT held |
|---|---|---|
| Left stick | Walk / run | |
| Right stick | Aim a held skill | |
| A | Interact, else left skill | F11 (Town Portal) |
| X / B / Y / RB / RT | F1 / F2 / F3 / F4 / F5 | F6 / F7 / F8 / F9 / F10 |
| LB | Tap: swap weapons · hold: item labels (+ right stick picks a label) | |
| D-pad | Belt columns 1–4 | Give that potion to the mercenary |
| L3 / R3 | Character / inventory | Mercenary / skill tree |
| Select / Start | Automap (hold + right stick: pan it) / game menu | Skill picker / game menu |
| Back + Start (1 s) | Failsafe | |

In panels: the D-pad snaps between cells and buttons, A is left click, X is right click, Y sells or transfers, B closes, and LB/RB switch tabs. Everything in world mode can be remapped. See [docs/CONTROLS.md](docs/CONTROLS.md) and [docs/CONFIG.md](docs/CONFIG.md).

## Documentation

| Document | Contents |
|---|---|
| [docs/CONTROLS.md](docs/CONTROLS.md) | Every control, how the features work, first-time setup |
| [docs/CONFIG.md](docs/CONFIG.md) | The full `d2pad.ini` reference, the log, troubleshooting |
| [docs/LINUX.md](docs/LINUX.md) | Lutris + Proton 7, the pad under Wine, known-bad Wine versions |
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | How it works, and the verified 1.13c offsets |
| [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md) | Toolchain, build modes, the dev test-script engine, tests |

## Building from source

You need [flat assembler 1.73](https://flatassembler.net) and a POSIX shell (Git Bash on Windows).

```sh
FASM=/path/to/fasm sh scripts/build.sh release     # -> build/release/ijl11.dll (1.13c, 1.13d, and 1.14d)
sh scripts/build.sh check                          # + the equality check against the one-patch builds (Python 3)
sh scripts/install.sh release "/path/to/Diablo II"
```

`build.sh` finds fasm through `$FASM`, then `fasm` on the `PATH`, then `tools/fasm/`. See [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md).

## Repository layout

```
src/         ijl11.asm and src/inc/*.inc (the DLL)
config/      d2pad.ini (the shipped defaults)
scripts/     build.sh, install / uninstall (.sh and .cmd)
tests/       offline test host, fake / virtual pads, export check, game-window helper
docs/        user and developer documentation
```

## Known limitations

- Patches 1.13c, 1.13d, and 1.14d (1.13d and 1.14d not yet tested under Linux), single player only. Pad 0 only, XInput only, no rumble.
- Renderer mods other than D2DX are untested (see [docs/LINUX.md](docs/LINUX.md#7-renderers)).
- Cinematics: with the stock renderer they don't show a picture under Lutris + Proton 7, and the Windows test install with `-w` plays none. With **D2DX** they play under Proton 7, and A, B, or Start skip them (verified).
- F9/F10/F11 icon labels only show if a key is bound to those skills in Configure Controls (cosmetic).
- `-3dfx` needs a Glide wrapper (`glide3x.dll` from D2DX or nGlide); without one the game exits at once.
- Player-to-player trade, the Act V anvil, and long character lists (more than 8) were not exercised in testing.

## Credits

Written from scratch in flat assembler. No code from other projects is included. The game offsets were cross-checked against the published work of **BH (slashdiablo-maphack)**, **D2BS**, **d2lootfilter**, and **D2MOO**, and verified on the 1.13c DLLs. See [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md).

## License

[MIT](LICENSE) © 2026 Halogod35.

Diablo II and Lord of Destruction are trademarks of Blizzard Entertainment. This project is not affiliated with or endorsed by Blizzard. It requires your own copy of Diablo II: LoD 1.13c, and no game files are included.
