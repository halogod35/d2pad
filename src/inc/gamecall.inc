; gamecall.inc - how d2pad reaches the game: module bases, function addresses and
; the calls whose shape depends on the patch. Included by d2pad.inc right after
; the patch file (src/patch/<PATCH>.inc).
;
; 1.13c / 1.13d (PATCH_ONE_EXE = 0): one DLL per game module. A module base is
; GetModuleHandleA('<name>.dll'), a function is GetProcAddress(base, ordinal) or
; base + RVA, and the game functions use the 1.13 conventions (stdcall, or the
; register shapes documented in src/patch/113c.inc). Every macro below assembles
; to exactly the instructions the 1.13 code had before this file existed.
;
; 1.14d (PATCH_ONE_EXE = 1): every former module lives in Game.exe. A "module
; base" is GetModuleHandleA(NULL) (the exe, 400000h; base + RVA also holds if the
; exe were ever relocated), ORD_* are RVAs in the exe, and the compiler changed
; several calling conventions (all checked by disassembly, src/patch/114d.inc).

; gm_module name: eax = base of the game module named by the string 'name'.
; 1.14d: the exe base that patch_identify stored after the exe's PE timestamp and
; image size matched (pc_exe); 0 in any other process (e.g. tests/testhost.exe
; with D2PAD_PATCH_CHECK=0), so d2pad then touches nothing, as 1.13 builds do there.
macro gm_module name {
 if PATCH_ONE_EXE
        mov     eax, [pc_exe]
 else
        invoke  GetModuleHandleA, name
 end if }

; gm_func base, fn: eax = address of game function fn (1.13: ordinal; 1.14d: RVA)
; in the module whose base is in the register 'base'.
macro gm_func base, fn {
 if PATCH_ONE_EXE
        lea     eax, [base+fn]
 else
        invoke  GetProcAddress, base, fn
 end if }

; gm_dtvar reg: reg = D2Client base in, address of D2Common's sgptDataTables
; variable out (1.13: read from D2Client's import slot; 1.14d: the variable itself).
macro gm_dtvar reg {
 if PATCH_ONE_EXE
        lea     reg, [reg+D2C_IAT_DATATABLES]
 else
        mov     reg, [reg+D2C_IAT_DATATABLES]
 end if }

; gm_bitmasks reg, base: reg = address of Fog's gdwBitMasks array (1.13: read from
; D2Win's import slot; 1.14d: the array in the exe), base = D2Win base.
macro gm_bitmasks reg, base {
 if PATCH_ONE_EXE
        lea     reg, [base+D2W_IAT_BITMASKS]
 else
        mov     reg, [base+D2W_IAT_BITMASKS]
 end if }

; gc_clickmap fn, ptype, px, py, pflags: ClickMap(type, x, y, flags); fn = a
; register (not ecx / edx) holding its address. Clobbers eax, ecx, edx.
;   1.13: void __stdcall (type, x, y, flags), ret 10h
;   1.14d 462D00: ecx = type, edx = x, stack y, flags, ret 8
macro gc_clickmap fn, ptype, px, py, pflags {
 if PATCH_ONE_EXE
        push    pflags
        push    py
        mov     edx, px
        mov     ecx, ptype
        call    fn
 else
        stdcall fn, ptype, px, py, pflags
 end if }

; gc_uts fn, punit, px, py, pflag: eax = UnitTestSelect(unit, x, y, flag); fn = a
; register (not ecx / edx). Clobbers ecx, edx.
;   1.13: BOOL __stdcall (unit, x, y, flag), ret 10h
;   1.14d 466870: ecx = unit, edx = x, stack y, flag, ret 8
macro gc_uts fn, punit, px, py, pflag {
 if PATCH_ONE_EXE
        push    pflag
        push    py
        mov     edx, px
        mov     ecx, punit
        call    fn
 else
        stdcall fn, punit, px, py, pflag
 end if }

; gc_item fn, item, base: eax = D2C_ITEM_BUSY / D2C_ITEM_MARK (fn) of item, base =
; D2Client base register. Clobbers ecx, edx.
;   1.13: eax = item;  1.14d 4C2240 / 4C21F0: ecx = item
macro gc_item fn, item, base {
 if PATCH_ONE_EXE
        mov     ecx, item
        lea     eax, [base+fn]
        call    eax
 else
        mov     eax, item
        lea     ecx, [base+fn]
        call    ecx
 end if }

; gc_skilldesc base: eax = skill id in, eax = SkillDesc* (0 = none) out. Clobbers
; ecx, edx.  1.13: eax = id;  1.14d 4A89D0: ecx = id
macro gc_skilldesc base {
 if PATCH_ONE_EXE
        mov     ecx, eax
        lea     eax, [base+D2C_SKILLDESC_OF]
        call    eax
 else
        mov     ecx, base
        add     ecx, D2C_SKILLDESC_OF
        call    ecx
 end if }

; text of the function d2pad hooks for movies, inside a log string
macro db_moviefn {
 if PATCH_ONE_EXE
        db      'Game.exe+'
        dbhex   ORD_GFX_PLAYMOVIE, 6
 else
        db      'D2gfx #'
        dbdec5  ORD_GFX_PLAYMOVIE
 end if }
