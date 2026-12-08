# d2pad on Linux (Lutris + Proton 7)

Diablo II 1.13c and d2pad run under Wine/Proton. The verified setup is **Lutris with Proton 7** on Arch Linux, with an 8BitDo N30 Pro in X-input mode.

## Which runtime

| Runtime | Status |
|---|---|
| **Lutris + Proton 7** | **Works. This is the verified runtime.** The game, d2pad, the pad (XInput, USB, and Bluetooth), target lock, and refill are verified. |
| Proton Experimental, Proton Hotfix | **Fail to start** with `unable to use parent for game drive` when the game folder is **inside** the Wine prefix. Keep the game folder outside the prefix (below). |
| Arch system Wine 11 (pure WoW64) | **Does not work.** The unmodified game crashes at start-up with a stack overflow in Fog.dll, with or without d2pad. |
| wine-ge-8 | **Does not work**, same Fog.dll crash. |

Other Wine/Proton versions are untested. If the game itself won't start, try Proton 7 before looking at d2pad: remove d2pad (`sh uninstall.sh`) and check whether the plain game starts.

**Prefixes and Proton versions**

- Keep the **game folder outside the Wine prefix** (e.g. `~/Games/diablo2`, not `~/Games/diablo2-prefix/drive_c/...`). Newer Proton builds refuse a game that lives inside the prefix they map as the game drive.
- Give **each Proton version its own prefix**. Switching the Wine version of an existing prefix makes Proton upgrade it, and going back to an older Proton then fails or prints `Removing newer prefix` and can break the prefix.
- **Back up `save/`** before you try another Proton version or another prefix. The characters are the `.d2s` files in the game folder's `save/` (or in the prefix, if your install keeps them there).

> **Cinematics** (intro and act movies): with the stock renderer under Proton 7 the movie sound plays but the picture doesn't render. **With D2DX (section 7) the cinematics play**, and A, B, or Start skip them (verified on Arch + Lutris + Proton 7 + D2DX). The log shows `movie: start …`, `movie: skip requested via …`, and `movie: end …`.

## 1. Packages (Arch)

```sh
sudo pacman -S --needed lutris sdl2-compat unzip procps-ng
# optional, for checking the pad:
sudo pacman -S --needed evtest
```

- **`sdl2-compat` is required.** Wine's gamepad driver (winebus) uses SDL to present the pad as an XInput device; without SDL the pad never reaches the game as XInput.
- `procps-ng` provides `pgrep`, which the install scripts use to refuse running while `Game.exe` is running.
- Vulkan/GPU drivers as usual for your system (`mesa` plus `vulkan-radeon`, `vulkan-intel`, or `nvidia-utils`).

On other distributions install the equivalents (Lutris, SDL2, unzip, pgrep).

## 2. Proton 7

Lutris needs Proton 7 as a Wine version for the game. One way is Valve's **Proton 7.0**: in Steam, Library → Tools → *Proton 7.0* → Install. Recent Lutris versions list installed Proton builds in the Wine version menu; how it is named there depends on your Lutris version.

## 3. The game in Lutris

You need your own Diablo II + Lord of Destruction installation patched to **1.13c** (1.13d and 1.14d are supported too, but not yet tested under Wine) (copy the game folder from a Windows install, or install it in the prefix). Keep the path free of special characters, e.g. `~/Games/diablo2`.

Lutris → **+** → *Add locally installed game*:

| Tab | Setting |
|---|---|
| Game info | Name: Diablo II; Runner: **Wine** |
| Game options | Executable: `~/Games/diablo2/Game.exe` (**not** `Diablo II.exe`, a launcher stub that only spawns Game.exe) |
| | Arguments: `-w` (windowed; recommended for the first tests) |
| | Working directory: `~/Games/diablo2` (the game finds its MPQs relative to it) |
| | Wine prefix: a new folder, e.g. `~/Games/diablo2-prefix` (64-bit; don't use a 32-bit prefix) |
| Runner options | Wine version: **Proton 7** |

No `WINEDLLOVERRIDES` are needed for d2pad: Wine has no builtin `ijl11`, so the game-folder `ijl11.dll` is loaded as usual.

Start the game once **without** d2pad to make sure the runtime works.

## 4. The controller

- **8BitDo N30 Pro:** turn it on in **X-input mode = hold POWER + X**, connected by **USB** first. `lsusb` should show `045e:028e Microsoft Corp. Xbox360 Controller` and the kernel driver is `xpad`.
  - Switch mode (`057e:2009`, `hid-nintendo`) goes through hidraw and never becomes an XInput pad.
  - D-input mode only works if SDL has a mapping for it; none is known for this pad.
  - **Bluetooth works with the `xpadneo` driver** (AUR `xpadneo-dkms`); verified with d2pad. Set it up after USB works (X-input mode, hold PAIR ~3 s to pair).
- Other XInput-style pads (Xbox controllers, most 8BitDo pads in X-input mode) should work the same way. d2pad uses pad 0, the first one connected.
- Plug the pad in **before** starting the game.
- **Steam Input / remappers:** if Steam is running, its desktop layout or Steam Input can turn the pad into mouse/keyboard input or add a second virtual pad. Quit Steam or disable Steam Input for the game, and don't run AntiMicroX, input-remapper, sc-controller, or xboxdrv at the same time.
- Check that Wine sees the pad: in Lutris, select the game → *Wine control panel* → *Game Controllers*. The pad must be listed and react on the **XInput** tab. If it only shows on the DInput tab, check the mode (above) and `sdl2-compat`.
- `evtest` (as root) shows the raw events: `BTN_SOUTH/EAST/NORTH/WEST`, `ABS_X/Y`, `ABS_RX/RY`, `ABS_Z/RZ` (triggers; the N30 Pro's are digital, 0 or max, which is normal), `ABS_HAT0X/Y`.

## 5. Install d2pad

Unzip the release package **inside** the game folder and run the installer with the game closed:

```sh
cd ~/Games/diablo2
unzip ~/Downloads/d2pad-1.2.0.zip          # -> ~/Games/diablo2/d2pad-1.2.0/
cd d2pad-1.2.0 && sh install.sh
```

All of these work: `cd d2pad-1.2.0 && sh install.sh` (from the package folder), `sh d2pad-1.2.0/install.sh` (from the game folder), and `sh install.sh ~/Games/diablo2` (package anywhere, game folder given). Without a game folder argument the installer looks for `Game.exe` in the folder above the package folder, one level higher (for unzip tools that add a second folder), then in the current folder and its parent. It prints the game folder it found. **Don't copy `install.sh` or the other package files into the game folder itself**: the installer then stops and tells you which command to run instead.

Expected output (the first lines only on a first install):

```
install: backed up the original ijl11.dll to _orig/
install: created d2pad.ini (default settings)
install: OK (release build) in /home/<you>/Games/diablo2
  ijl11.dll  = d2pad    <sha256 of the d2pad DLL>
  ijl11o.dll = original 5a0b1c4e5d91fd67a1ad23e5ce869899b79a7282cb6e5533dc5c074eb59306ec
  d2pad.ini  = defaults
```

The installer checks the SHA-256 of the original `ijl11.dll` (the 1.13c/1.13d file, or the signed 1.14d copy) and refuses anything else, refuses while `Game.exe` runs, and never overwrites an existing `d2pad.ini`. **Uninstall:** `cd d2pad-1.2.0 && sh uninstall.sh` (or `sh d2pad-1.1.0/uninstall.sh` from the game folder) (restores the original `ijl11.dll`; keeps `d2pad.ini`, the logs, and `_orig/`).

From a source checkout: `sh scripts/build.sh release`, then `sh scripts/install.sh release ~/Games/diablo2` (see [DEVELOPMENT.md](DEVELOPMENT.md)).

## 6. First launch: check the log

Start the game from Lutris. d2pad writes `d2pad.log` next to `ijl11.dll` (`tail -f ~/Games/diablo2/d2pad.log`). Under Wine, paths in it show as `Z:\…`.

| Line | Meaning |
|---|---|
| `d2pad 1.2.1-dev for 1.13c, 1.13d, 1.14d (release build …) loaded: game patch 1.13c (module …, log Z:\…\d2pad.log)` | d2pad loaded and recognised the game's patch (`unknown` = d2pad stays off, see the `d2pad:` line after it). |
| `movie: hooked D2gfx #10027 PlayMovie …` | Movies can be skipped with A, B, or Start. |
| `ijl11o.dll at …: loaded, exports forwarded` | The original JPEG library was found. `MISSING` = re-run the installer. |
| `XInput: using xinput1_4.dll at …` | Wine's builtin XInput (1_4, 1_3, or 9_1_0 are all fine). `XInput: none …` is bad: see troubleshooting. |
| `ini: …\d2pad.ini applied: 0 setting(s) differ from the built-in defaults, 0 error(s)` | The ini was read. |
| `pad 0 connected` | The pad arrived as XInput pad 0. |
| `game window … subclassed …` | d2pad is hooked into the game window. |
| `D2Client.dll at …`, `level: in area …` | Logged once you enter a game with a character (D2Client loads only then). |
| `summary: …` | Once a minute in game: about 3500–3600 ticks per minute. |

Lines that mean trouble: `d2pad disabled`, `ini: ERROR`, `does not match 1.13`, `SetWindowLongA … failed`, `IAT patch … failed`, `pad 0 disconnected`.

## 7. Renderers

d2pad works with the game's stock renderer in windowed mode (`-w`) and with **D2DX**, a Glide wrapper (`glide3x.dll` in the game folder, game started with `-3dfx`). D2DX is the way to get **cinematics** under Proton; tested on Arch + Lutris + Proton 7 + D2DX with the pad over Bluetooth: menus, cursor snapping, the widescreen mode, and the movie skip all work.

### D2DX settings

D2DX changes a lot by default (higher frame rate, widescreen, anti-aliasing, a logo). Put a `d2dx.cfg` in the game folder. None of its settings is required for d2pad. D2DX draws the game scaled up into a bigger window (or the full screen) and converts mouse positions from window pixels to game pixels; d2pad detects where D2DX sits relative to itself and delivers its cursor positions so they land on target at any window size (see the `window: pad mouse messages -> …: case …` line in `d2pad.log`). Tested on Windows with every D2DX opt-out on and off, scale 1–3, fixed sizes, frameless, and fullscreen.

Everything is taste. A setup that keeps the original look and feel (all opt-outs default to `false`):

```ini
[window]
scale=1
position=[-1,-1]
frameless=false

[game]
size=[-1,-1]
filtering=0

[optouts]
noclipcursor=true        # let the mouse leave the window (taste)
nofpsfix=true            # otherwise the character-select idle animations run too fast
noresmod=false           # purist choice; no difference for d2pad
nowide=false             # either works; snapping and scaling also work in widescreen
nologo=true              # no D2DX logo on the title screen
novsync=false            # no visible difference
noaa=true                # purist: no anti-aliasing
nocompatmodefix=false
notitlechange=false
nomotionprediction=true  # purist: no high-fps motion prediction
```

**`-3dfx` needs a Glide wrapper.** The argument selects the game's Glide renderer, which loads `glide3x.dll` from the game folder. Without one (D2DX's `glide3x.dll`, or nGlide) the game exits at once, with no window and no error. Remove `-3dfx`, or install a wrapper.

## Troubleshooting

| Symptom | Likely cause | Fix |
|---|---|---|
| The game crashes at start-up, `Unhandled stack overflow` in Fog.dll | The Wine/Proton version (also without d2pad) | Use **Proton 7** in Lutris. Arch's system Wine 11 and wine-ge-8 are known to fail. |
| No `pad 0 connected`, nothing reacts | SDL missing | `sudo pacman -S sdl2-compat`, then restart the game (and `wineserver -k` for the prefix). |
| | Wrong pad mode | X-input mode (N30 Pro: POWER + X); `lsusb` must show `045e:028e`. |
| | Plugged in late | Plug the pad in before starting the game. |
| | Permissions | `ls -l /dev/input/event*`: your user needs access (normal on a local desktop session). |
| Pad detected but triggers/axes wrong | Bluetooth driver or D-input mode | Use USB, or install `xpadneo-dkms`. LT/RT reading only 0 or 255 is normal for the N30 Pro. |
| Double input (cursor jumps, extra clicks) | Steam Input or a remapper | Quit Steam / disable Steam Input, stop remappers. Keep the real mouse still. |
| No `d2pad.log` | d2pad not loaded, or `[Log] level = off` | Run `grep -c "ijl11 proxy" ijl11.dll` in the game folder: 0 means the original is in place, re-run `install.sh`. Check that `ijl11o.dll` exists and the folder is writable. |
| `install.sh` says `Game.exe is running` | The game (or a leftover Wine process) still runs | Close it; `pgrep -af 'Game\.exe'` shows what matched. |
| `install.sh` says `install.sh was started from the game folder itself` | `install.sh` (or the whole package) was copied loose into the game folder | Run it from the package folder: `cd d2pad-1.2.0 && sh install.sh` (the message names the folder it found). Delete the copies from the game folder. |
| `install.sh` says `Game.exe not found` | The package isn't inside the game folder | Unzip it inside the game folder, or pass the folder: `sh install.sh ~/Games/diablo2`. |
| The game exits at once with `-3dfx` | No Glide wrapper | Install `glide3x.dll` (D2DX or nGlide) in the game folder, or drop `-3dfx`. |
| Proton: `unable to use parent for game drive` | The game folder is inside the Wine prefix (Proton Experimental / Hotfix) | Move the game folder outside the prefix, or use Proton 7. |
| Proton: `Removing newer prefix`, or the prefix stops working after switching Proton | The prefix was upgraded by a newer Proton | Use one prefix per Proton version. Back up `save/` before switching. |
| Black screen in fullscreen | Display mode switch | Use `-w`. |
| Mouse trapped in the window | Wine mouse capture | Wine configuration → Graphics → untick "Automatically capture the mouse in full-screen windows". |
| A notes file vanished from the game folder | Fog.dll deletes `d2*.txt` without a recent date at start | Don't name files `d2….txt` in the game folder. |

For everything not Linux-specific see [CONFIG.md](CONFIG.md#troubleshooting). Bug reports: set `[Log] level = verbose`, reproduce, close the game, and attach `d2pad.log`, the output of `install.sh`, your Lutris/Proton version, and the pad mode.
