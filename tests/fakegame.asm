; fakegame.asm - a stand-in "Game.exe" for the offline patch-identity stages of
; tests/stage.sh (no game files needed). It loads ijl11.dll from its own folder,
; as the 1.14d Game.exe does (static import), waits for d2pad's worker and exits.
;   -d FG=114      FileVersion 1.14.3.71 (stage.sh then patches the PE TimeDateStamp to
;                  the 1.14d Game.exe's, 574DDFBCh; the image size stays small)
;   -d FG=114full  the same, and the image is as large as the 1.14d Game.exe
;                  (SizeOfImage 5BA000h), so d2pad identifies 1.14d and becomes
;                  active. Two 1.14d functions exist as stand-ins at their 1.14d
;                  addresses: GetHwnd 4F59A0 returns 0 (no window: d2pad waits for
;                  one), and PlayMovie 4F5D90 starts with the 1.14d bytes d2pad's
;                  movie hook checks (never called). Nothing else of the game exists:
;                  d2pad never gets a window, so it never reads game data.
;   -d FG=113      FileVersion 1.0.13.60 (1.13c's Game.exe; no game DLLs are loaded)
; Exit code 0.
format PE GUI 4.0 at 400000h
entry start
include 'win32a.inc'

match =FG, FG { FG equ 114 }
FULL = 0
match =114full, FG { FULL = 1 }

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
match =113, FG {
versioninfo version, VOS__WINDOWS32, VFT_APP, VFT2_UNKNOWN, LANG_ENGLISH+SUBLANG_DEFAULT, 0, 'FileVersion', '1.0.13.60', 'ProductVersion', '1.0.13.60' }
match =114, FG {
versioninfo version, VOS__WINDOWS32, VFT_APP, VFT2_UNKNOWN, LANG_ENGLISH+SUBLANG_DEFAULT, 0, 'FileVersion', '1.14.3.71', 'ProductVersion', '1.14.3.71' }
match =114full, FG {
versioninfo version, VOS__WINDOWS32, VFT_APP, VFT2_UNKNOWN, LANG_ENGLISH+SUBLANG_DEFAULT, 0, 'FileVersion', '1.14.3.71', 'ProductVersion', '1.14.3.71' }

if FULL
section '.pad1' data readable writeable          ; uninitialised: no file space
        rb 0F5000h - rva $
section '.game' code readable executable
        db 9A0h dup 0CCh
        xor     eax, eax                        ; 4F59A0 GetHwnd: no window yet
        ret
        db 0D90h - 9A3h dup 0CCh
        db      55h, 8Bh, 0ECh                  ; 4F5D90 PlayMovie: the 1.14d prologue
        db      0A1h                            ; push ebp / mov ebp,esp (8B EC form) /
        dd      fake_movie_var                  ; mov eax,[imm32] / test eax,eax
        db      85h, 0C0h
        xor     eax, eax
        pop     ebp
        ret     0Ch
fake_movie_var dd 0
section '.pad2' data readable writeable
        rb 5BA000h - rva $                      ; SizeOfImage = the 1.14d Game.exe's
end if
