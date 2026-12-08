# Third-party notices

d2pad is written from scratch in flat assembler (fasm). It contains **no source code copied or adapted from any other project**. This file credits the projects whose published knowledge it relies on.

## 1. Game-memory offsets and structure layouts

The Diablo II 1.13c addresses d2pad uses (D2Client ClickMap, the player unit, mouse position, UI table, unit hash tables, hotkey tables, D2Common ordinals, etc.) were cross-checked against the following projects, then verified, and in most cases newly found, by disassembling the 1.13c game DLLs. Offsets and calling conventions are facts about the game; no code from these projects was copied.

| Project | Licence | Used for |
|---|---|---|
| [BH / slashdiablo-maphack](https://github.com/planqi/slashdiablo-maphack) | AGPL-3.0 | 1.13c offsets, UI slot and structure names (consulted only) |
| [D2BS](https://github.com/ds-hwang/d2bs), patch-113 branch | no licence file published | 1.13c offsets, the D2Win control list; d2pad's ClickMap call follows the same documented call sequence (screen conversion, mouse-offset correction, ClickMap), re-implemented in assembly, not copied |
| [d2lootfilter](https://github.com/dschu012/d2lootfilter) by dschu012 | MIT | the `D2Ptrs.h` 1.13c offset table (consulted only) |
| [D2MOO](https://github.com/ThePhrozenKeep/D2MOO), ThePhrozenKeep | MIT | struct, field, and column names, e.g. the skills.txt flag order (consulted only) |

The MIT licences of d2lootfilter and D2MOO require their notice only when their code is redistributed; d2pad redistributes none. Their notices are reproduced here as a courtesy:

> d2lootfilter - Copyright (c) dschu012. MIT License.
> D2MOO - Copyright (c) ThePhrozenKeep contributors. MIT License.
> (holder names as published by each project; see their LICENSE files)
>
> Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions: The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software. THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED.

## 2. Build tool

[flat assembler](https://flatassembler.net) 1.73 assembles d2pad. The fasm include files it uses (`win32a.inc` and friends) are part of the fasm package. fasm is not part of this repository or of the release package.

## 3. Game files

Diablo II and Lord of Destruction are © Blizzard Entertainment. This project is not affiliated with or endorsed by Blizzard, and neither this repository nor the release package contains any game files. At install time the game's own `ijl11.dll` (Intel JPEG Library 1.1, shipped with the game) is copied to `ijl11o.dll` and loaded by d2pad, which forwards every JPEG call to it unchanged; the original is backed up to `_orig/ijl11.dll` and restored by the uninstaller.
