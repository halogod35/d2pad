; fakegame.asm - a stand-in "Game.exe" for the offline patch-identity stages of
; tests/stage.sh (no game files needed). It loads ijl11.dll from its own folder,
; as the 1.14d Game.exe does (static import), waits for d2pad's worker and exits.
;   -d FG=114  FileVersion 1.14.3.71 (stage.sh then patches the PE TimeDateStamp to
;              the 1.14d Game.exe's, 574DDFBCh; the image size stays small)
;   -d FG=113  FileVersion 1.0.13.60 (1.13c's Game.exe; no game DLLs are loaded)
; Exit code 0.
format PE GUI 4.0
entry start
include 'win32a.inc'

match =FG, FG { FG equ 114 }

section '.text' code readable executable
start:  invoke  LoadLibraryA, sz_ijl
        invoke  Sleep, 2500
        invoke  ExitProcess, 0

section '.data' data readable writeable
sz_ijl  db 'ijl11.dll',0

section '.idata' import data readable writeable
library kernel32,'KERNEL32.DLL'
import kernel32, LoadLibraryA,'LoadLibraryA', Sleep,'Sleep', ExitProcess,'ExitProcess'

section '.rsrc' resource data readable
directory RT_VERSION, versions
resource versions, 1, LANG_NEUTRAL, version
match =114, FG {
versioninfo version, VOS__WINDOWS32, VFT_APP, VFT2_UNKNOWN, LANG_ENGLISH+SUBLANG_DEFAULT, 0, 'FileVersion', '1.14.3.71', 'ProductVersion', '1.14.3.71' }
match =113, FG {
versioninfo version, VOS__WINDOWS32, VFT_APP, VFT2_UNKNOWN, LANG_ENGLISH+SUBLANG_DEFAULT, 0, 'FileVersion', '1.0.13.60', 'ProductVersion', '1.0.13.60' }
