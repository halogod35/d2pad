; patch.inc - which game patch is running? Included into ijl11.asm's code section.
;
; A d2pad DLL carries one row per supported game patch (the all-patches build: every
; file in src/patch/; a one-patch build: that one; see patchval.inc). Before d2pad
; does anything to the game, the worker identifies the running game:
;   - each row lists the modules that are already mapped when d2pad loads (1.13c /
;     1.13d: D2Win, D2gfx, D2Lang; 1.14d: Game.exe itself) with their PE
;     TimeDateStamp and SizeOfImage. The first row whose modules all match (headers
;     in memory) is the running patch. A module that is not loaded is a mismatch.
;   - Game.exe's FileVersion (VS_FIXEDFILEINFO of the process exe, kernel32 resource
;     calls, no version.dll) only names the game in the log; a different Game.exe
;     with matching modules logs a warning and d2pad stays active.
; Then pt_apply writes the identified patch's values over the patch-value sentinels
; in d2pad's own code and data (patchval.inc). Only after that does any other d2pad
; code run against the game.
; No row matches: the worker logs one line and ends: no movie hook, no window
; subclass, no game tick, no IAT or cursor patch, no reads of game data. The proxy
; exports keep forwarding to ijl11o.dll, so the game runs normally without d2pad.
; D2Client.dll and D2Common.dll are loaded later; game_tick checks their PE
; timestamp / image size together with the code signatures for every new D2Client
; base (game.inc), and leaves that D2Client alone on a mismatch.
;
; Dev build: D2PAD_PATCH_CHECK=0 skips the start-up decision (logged), e.g. for
; tests/testhost.exe, which loads d2pad without any game module; D2PAD_PATCH=<name>
; then picks the row (else the row Game.exe's FileVersion names, else the first).

; pe_ident(base) -> eax = PE TimeDateStamp, edx = SizeOfImage (0, 0 if the header is
; not a PE). Clobbers ecx. Reads the module's own header only.
proc pe_ident base
        mov     ecx, [base]
        xor     eax, eax
        xor     edx, edx
        test    ecx, ecx
        jz      .r
        cmp     word [ecx], 'MZ'
        jne     .r
        add     ecx, [ecx+3Ch]                  ; e_lfanew
        cmp     dword [ecx], 'PE'
        jne     .r
        mov     eax, [ecx+8]                    ; FILE_HEADER.TimeDateStamp
        mov     edx, [ecx+50h]                  ; OPTIONAL_HEADER.SizeOfImage
  .r:   ret
endp

; pc_check_row(row) -> eax = 0 when every start-up module of the row matches, else
; -> the first pmod entry that does not (its header values in pc_cr_ts / pc_cr_img).
proc pc_check_row uses ebx esi edi, row
        mov     ebx, [row]
        mov     esi, [ebx+PTR_MODS]
        mov     edi, [ebx+PTR_NMODS]
  .m:   test    edi, edi
        jz      .ok
        cmp     dword [ebx+PTR_ONE_EXE], 0
        je      .dll
        invoke  GetModuleHandleA, 0             ; one-exe patch: the entry is the process exe
        jmp     .id
  .dll: lea     eax, [esi+8]                    ; name
        invoke  GetModuleHandleA, eax
  .id:  stdcall pe_ident, eax
        cmp     eax, [esi]
        jne     .bad
        cmp     edx, [esi+4]
        jne     .bad
        add     esi, PMOD_SIZE
        dec     edi
        jmp     .m
  .ok:  xor     eax, eax
        ret
  .bad: mov     [pc_cr_ts], eax
        mov     [pc_cr_img], edx
        mov     eax, esi
        ret
endp

; pc_row_is_exe(row) -> ZF set when the row's Game.exe FileVersion is the running one
pc_row_is_exe:
        mov     edx, [pc_gv_ms]
        cmp     edx, [eax+PTR_GVMS]
        jne     @f
        mov     edx, [pc_gv_ls]
        cmp     edx, [eax+PTR_GVLS]
    @@: ret

; patch_identify: worker, first thing (before movie_install; nothing is logged yet).
; Sets patch_ok, pc_gv_ms / pc_gv_ls (Game.exe FileVersion, 0 = unreadable), selects a
; row (pc_row, pc_name, pc_one_exe, pc_vals, pc_texts, pc_exe) and rewrites the
; patch values (pt_apply). No match: pc_bad_* describe the mismatch for patch_log.
patch_identify:
        push    ebx esi edi
        ; --- Game.exe FileVersion (process exe; RT_VERSION 16, VS_VERSION_INFO 1) ---
        invoke  GetModuleHandleA, 0
        mov     ebx, eax
        invoke  FindResourceA, ebx, 1, 16
        test    eax, eax
        jz      .rows
        mov     esi, eax
        invoke  SizeofResource, ebx, esi
        mov     edi, eax
        invoke  LoadResource, ebx, esi
        test    eax, eax
        jz      .rows
        invoke  LockResource, eax
        test    eax, eax
        jz      .rows
        sub     edi, 16                         ; VS_FIXEDFILEINFO: signature, struc version, MS, LS
        jbe     .rows
        xor     ecx, ecx
  .sig: cmp     dword [eax+ecx], 0FEEF04BDh
        je      .gv
        add     ecx, 4
        cmp     ecx, edi
        jb      .sig
        jmp     .rows
  .gv:  mov     edx, [eax+ecx+8]
        mov     [pc_gv_ms], edx
        mov     edx, [eax+ecx+12]
        mov     [pc_gv_ls], edx

  .rows:  ; --- the first row whose start-up modules all match ---
        mov     esi, [pt_hdr_rows]
  .row: mov     ebx, [esi]
        test    ebx, ebx
        jz      .none
        stdcall pc_check_row, ebx
        test    eax, eax
        jz      .match
        mov     edi, eax                        ; log this row's mismatch if it is the
        cmp     [pc_bad_row], 0                 ; first one, or the row Game.exe's
        je      .rec                            ; FileVersion names
        mov     eax, ebx
        call    pc_row_is_exe
        jne     .next
  .rec: mov     [pc_bad_row], ebx
        mov     [pc_bad_mod], edi
        mov     eax, [pc_cr_ts]
        mov     [pc_bad_ts], eax
        mov     eax, [pc_cr_img]
        mov     [pc_bad_img], eax
  .next:
        add     esi, 4
        jmp     .row

  .none:
if DEV
        invoke  GetEnvironmentVariableA, sz_pc_env, env_buf, 16
        cmp     eax, 1
        jne     .ret
        cmp     byte [env_buf], '0'
        jne     .ret
        call    pc_forced_row                   ; -> ebx
        mov     [pc_forced], 1
        call    pc_select                       ; pc_exe stays 0: nothing of the game is
        jmp     .apply                          ; touched in a foreign process
else
        jmp     .ret
end if

  .match:
        call    pc_select
        cmp     [pc_one_exe], 0                 ; 1.14d: the game modules are this exe
        je      .apply
        invoke  GetModuleHandleA, 0
        mov     [pc_exe], eax
  .apply:
        call    pt_apply
        cmp     [pc_fixfail], 0
        jne     .ret
        mov     [patch_ok], 1
if DEV
        call    pc_dump_text
end if
  .ret: pop     edi esi ebx
        ret

; pc_select: ebx = row -> the selected patch's name, model, texts and values
pc_select:
        push    esi edi
        mov     [pc_row], ebx
        mov     eax, [ebx+PTR_NAME]
        mov     [pc_name], eax
        mov     eax, [ebx+PTR_ONE_EXE]
        mov     [pc_one_exe], eax
        lea     esi, [ebx+PTR_TEXTS]
        mov     edi, pc_texts
        mov     ecx, PT_NTEXT
        rep     movsd
        lea     esi, [ebx+PTR_VALS]
        mov     edi, pc_vals
        mov     ecx, PT_NIDS
        rep     movsd
        pop     edi esi
        ret

if DEV
; pc_forced_row -> ebx = the row named by D2PAD_PATCH, else the row Game.exe's
; FileVersion names, else the first row
pc_forced_row:
        push    esi edi
        invoke  GetEnvironmentVariableA, sz_pc_penv, env_buf, 16
        mov     esi, [pt_hdr_rows]
        test    eax, eax
        jz      .exe
        cmp     eax, 15
        ja      .exe
  .n:   mov     ebx, [esi]
        test    ebx, ebx
        jz      .exe
        mov     edi, [ebx+PTR_NAME]             ; '1.13c' vs env '113c' or '1.13c'
        mov     edx, env_buf
  .c:   mov     al, [edx]
        cmp     al, '.'
        jne     @f
        inc     edx
        jmp     .c
    @@: mov     cl, [edi]
        cmp     cl, '.'
        jne     @f
        inc     edi
        jmp     @b
    @@: or      al, 20h
        or      cl, 20h
        cmp     al, cl
        jne     .nx
        cmp     byte [edx], 0
        je      .found
        inc     edx
        inc     edi
        jmp     .c
  .nx:  add     esi, 4
        jmp     .n
  .exe: mov     esi, [pt_hdr_rows]
  .e:   mov     eax, [esi]
        test    eax, eax
        jz      .first
        call    pc_row_is_exe
        je      .ex
        add     esi, 4
        jmp     .e
  .ex:  mov     ebx, [esi]
        jmp     .found
  .first:
        mov     eax, [pt_hdr_rows]
        mov     ebx, [eax]
  .found:
        pop     edi esi
        ret
end if

; pt_apply: writes the selected patch's value + the recorded addend over every
; patch-value sentinel in d2pad's code and data (patchval.inc). Worker, once, before
; any code that uses a patch value runs (no other thread can be inside that code:
; the hooks, the subclass and the game tick are installed later). A site that does
; not hold its recorded sentinel is not written and fails the whole check.
pt_apply:
        push    ebx esi edi
        mov     esi, [pt_hdr_fix]
        mov     edi, [pt_hdr_nfix]
        test    edi, edi
        jz      .r                              ; one-patch build: plain values
        invoke  VirtualProtect, text_start, text_end - text_start, PAGE_EXECUTE_READWRITE, pc_oldprot
        test    eax, eax
        jz      .vpfail
  .f:   mov     ebx, [esi]                      ; site RVA
        add     ebx, [hSelf]
        mov     eax, [ebx]
        cmp     eax, [esi+4]                    ; the sentinel the line assembled
        jne     .skip
        movzx   edx, byte [esi+6]               ; id
        movzx   eax, word [esi+4]               ; 8000h + addend
        sub     eax, 8000h
        add     eax, [pc_vals+edx*4]
        mov     [ebx], eax
        inc     [pc_nfix]
  .skip:
        add     esi, 8
        dec     edi
        jnz     .f
        invoke  VirtualProtect, text_start, text_end - text_start, [pc_oldprot], pc_oldprot
        invoke  FlushInstructionCache, -1, text_start, text_end - text_start
        mov     eax, [pc_nfix]
        cmp     eax, [pt_hdr_nfix]
        je      .r
        mov     [pc_fixfail], 1
        jmp     .r
  .vpfail:
        invoke  GetLastError
        mov     [pc_fixerr], eax
        mov     [pc_fixfail], 1
  .r:   pop     edi esi ebx
        ret

if DEV
; pc_dump_text: dev, D2PAD_DUMP_TEXT=<file>: write d2pad's load address (dword), then
; its own .text as pt_apply left it, to that file (tests/stage.sh compares it with the
; one-patch DLL's .text, relocations undone)
pc_dump_text:
        push    ebx
        invoke  GetEnvironmentVariableA, sz_pc_dumpenv, orig_path, MAX_PATH
        test    eax, eax
        jz      .r
        cmp     eax, MAX_PATH
        jae     .r
        invoke  CreateFileA, orig_path, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0
        cmp     eax, INVALID_HANDLE_VALUE
        je      .r
        mov     ebx, eax
        invoke  WriteFile, ebx, hSelf, 4, log_written, 0
        invoke  WriteFile, ebx, text_start, text_end - text_start, log_written, 0
        invoke  CloseHandle, ebx
  .r:   pop     ebx
        ret
end if

; pc_gv_name -> eax = patch name of Game.exe's FileVersion (any patch file), or 0
pc_gv_name:
        mov     ecx, [pt_hdr_known]
  .k:   mov     eax, [ecx+8]
        test    eax, eax
        jz      .r
        mov     edx, [pc_gv_ms]
        cmp     edx, [ecx]
        jne     .n
        mov     edx, [pc_gv_ls]
        cmp     edx, [ecx+4]
        je      .r
  .n:   add     ecx, 12
        jmp     .k
  .r:   ret

; patch_log: worker, right after the log is open. Logs what patch_identify found.
; The caller ends the worker when patch_ok is 0.
patch_log:
        push    ebx esi edi
        call    pc_gv_name
        mov     ebx, eax                        ; Game.exe's patch name, or 0
        mov     esi, eax
        test    esi, esi
        jnz     @f
        mov     esi, sz_pc_unknown
    @@: mov     eax, [pc_gv_ls]
        movzx   ecx, ax
        shr     eax, 16
        mov     edx, [pc_gv_ms]
        movzx   edi, dx
        shr     edx, 16
        ccall   logf, fmt_pc_game, [pt_hdr_supp], edx, edi, eax, ecx, esi
        cmp     [pc_fixfail], 0
        jne     .fixfail
        cmp     [patch_ok], 0
        je      .bad
if DEV
        cmp     [pc_forced], 0
        jne     .forced
end if
        ccall   logf, fmt_pc_ok, [pc_name], [pc_nfix]
        mov     eax, [pc_row]                   ; another Game.exe, matching modules: only
        call    pc_row_is_exe                   ; a warning (a modded or renamed loader)
        je      .ret
        ccall   logf, fmt_pc_warn
        jmp     .ret
if DEV
  .forced:
        call    .modline
        ccall   logf, fmt_pc_forced, [pc_name]
        jmp     .ret
end if
  .fixfail:
        ccall   logf, fmt_pc_fixfail, [pc_name], [pc_nfix], [pt_hdr_nfix], [pc_fixerr]
        jmp     .ret
  .bad:
        call    .modline
        test    ebx, ebx
        jz      .unknown
        mov     esi, [pt_hdr_rows]              ; Game.exe's patch is one of this build's:
  .r:   mov     eax, [esi]                      ; a game module is not (mixed install)
        test    eax, eax
        jz      .other
        call    pc_row_is_exe
        je      .mixed
        add     esi, 4
        jmp     .r
  .mixed:
        mov     esi, [pc_bad_mod]
        lea     edi, [esi+8]                    ; module name
        ccall   logf, fmt_pc_mixed, ebx, edi
        jmp     .ret
  .other:
        ccall   logf, fmt_pc_off, [pt_hdr_supp], ebx
        jmp     .ret
  .unknown:
        ccall   logf, fmt_pc_off_unknown, [pt_hdr_supp]
  .ret: pop     edi esi ebx
        ret
  .modline:                                     ; the logged row's first mismatching module
        mov     esi, [pc_bad_mod]
        test    esi, esi
        jz      @f
        lea     edi, [esi+8]
        mov     eax, [pc_bad_row]
        ccall   logf, fmt_pc_mod, edi, [pc_bad_ts], [pc_bad_img], dword [eax+PTR_NAME], dword [esi], dword [esi+4]
    @@: retn
