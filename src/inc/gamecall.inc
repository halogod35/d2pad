; gamecall.inc - how d2pad reaches the game: module bases, function addresses and
; the calls whose shape depends on the patch. Included by d2pad.inc after the
; patch table (patch_tab.inc / patchval.inc).
;
; Two module models, chosen at run time by the identified patch (pc_one_exe, set by
; patch_identify from the row's PATCH_ONE_EXE):
;
; 1.13c / 1.13d (pc_one_exe = 0): one DLL per game module. A module base is
; GetModuleHandleA('<name>.dll'), a function is GetProcAddress(base, ordinal) or
; base + RVA, and the game functions use the 1.13 conventions (stdcall, or the
; register shapes documented in src/patch/113c.inc).
;
; 1.14d (pc_one_exe = 1): every former module lives in Game.exe. A "module base" is
; the exe (pc_exe, 400000h; base + RVA also holds if the exe were ever relocated),
; ORD_* are RVAs in the exe, and the compiler changed several calling conventions
; (all checked by disassembly, src/patch/114d.inc).
;
; Every macro is one compare and branch on pc_one_exe around the two instruction
; sequences the per-patch builds had; none of them is on a per-message hot path.
; The macros mark their own patch-value lines with pv: do not put pv in front of a
; gamecall macro. Every macro clobbers the flags (cmp).

; gm_module name: eax = base of the game module whose 1.13 file name is the string
; 'name'. 1.14d: the exe base that patch_identify stored after the exe's PE
; timestamp and image size matched (pc_exe); 0 in any other process (e.g.
; tests/testhost.exe with D2PAD_PATCH_CHECK=0), so d2pad then touches nothing.
macro gm_module name {
 local m, e
        cmp     [pc_one_exe], 0
        je      .#m
        mov     eax, [pc_exe]
        jmp     .#e
 .#m:   invoke  GetModuleHandleA, name
 .#e: }

; gm_func base, fn: eax = address of game function fn (1.13: ordinal; 1.14d: RVA)
; in the module whose base is in the register 'base'.
macro gm_func base, fn {
 local m, e
        cmp     [pc_one_exe], 0
        je      .#m
pv      lea     eax, [base+fn]
        jmp     .#e
 .#m:
pv      invoke  GetProcAddress, base, fn
 .#e: }

; gm_dtvar reg: reg = D2Client base in, address of D2Common's sgptDataTables
; variable out (1.13: read from D2Client's import slot; 1.14d: the variable itself).
macro gm_dtvar reg {
 local m, e
        cmp     [pc_one_exe], 0
        je      .#m
pv      lea     reg, [reg+D2C_IAT_DATATABLES]
        jmp     .#e
 .#m:
pv      mov     reg, [reg+D2C_IAT_DATATABLES]
 .#e: }

; gm_bitmasks reg, base: reg = address of Fog's gdwBitMasks array (1.13: read from
; D2Win's import slot; 1.14d: the array in the exe), base = D2Win base.
macro gm_bitmasks reg, base {
 local m, e
        cmp     [pc_one_exe], 0
        je      .#m
pv      lea     reg, [base+D2W_IAT_BITMASKS]
        jmp     .#e
 .#m:
pv      mov     reg, [base+D2W_IAT_BITMASKS]
 .#e: }

; gc_clickmap fn, ptype, px, py, pflags: ClickMap(type, x, y, flags); fn = a
; register (not ecx / edx) holding its address. Clobbers eax, ecx, edx.
;   1.13: void __stdcall (type, x, y, flags), ret 10h
;   1.14d 462D00: ecx = type, edx = x, stack y, flags, ret 8
macro gc_clickmap fn, ptype, px, py, pflags {
 local m, e
        cmp     [pc_one_exe], 0
        je      .#m
        push    pflags
        push    py
        mov     edx, px
        mov     ecx, ptype
        call    fn
        jmp     .#e
 .#m:   stdcall fn, ptype, px, py, pflags
 .#e: }

; gc_uts fn, punit, px, py, pflag: eax = UnitTestSelect(unit, x, y, flag); fn = a
; register (not ecx / edx). Clobbers ecx, edx.
;   1.13: BOOL __stdcall (unit, x, y, flag), ret 10h
;   1.14d 466870: ecx = unit, edx = x, stack y, flag, ret 8
macro gc_uts fn, punit, px, py, pflag {
 local m, e
        cmp     [pc_one_exe], 0
        je      .#m
        push    pflag
        push    py
        mov     edx, px
        mov     ecx, punit
        call    fn
        jmp     .#e
 .#m:   stdcall fn, punit, px, py, pflag
 .#e: }

; gc_item fn, item, base: eax = D2C_ITEM_BUSY / D2C_ITEM_MARK (fn) of item, base =
; D2Client base register. Clobbers ecx, edx.
;   1.13: eax = item;  1.14d 4C2240 / 4C21F0: ecx = item
macro gc_item fn, item, base {
 local m, e
        cmp     [pc_one_exe], 0
        je      .#m
        mov     ecx, item
pv      lea     eax, [base+fn]
        call    eax
        jmp     .#e
 .#m:   mov     eax, item
pv      lea     ecx, [base+fn]
        call    ecx
 .#e: }

; gc_skilldesc base: eax = skill id in, eax = SkillDesc* (0 = none) out. Clobbers
; ecx, edx.  1.13: eax = id;  1.14d 4A89D0: ecx = id
macro gc_skilldesc base {
 local m, e
        cmp     [pc_one_exe], 0
        je      .#m
        mov     ecx, eax
pv      lea     eax, [base+D2C_SKILLDESC_OF]
        call    eax
        jmp     .#e
 .#m:   mov     ecx, base
pv      add     ecx, D2C_SKILLDESC_OF
        call    ecx
 .#e: }

; text of the function d2pad hooks for movies, inside a log format
; ('D2gfx #10027' / 'Game.exe+0F5D90', generated from ORD_GFX_PLAYMOVIE)
macro db_moviefn { db TXT_MOVIEFN }
