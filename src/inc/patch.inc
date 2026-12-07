; patch.inc - which game patch is running? Included into ijl11.asm's code section.
;
; One d2pad DLL is built for exactly one game patch (src/patch/<PATCH>.inc). Before
; d2pad does anything to the game, the worker compares the running game with the
; identity in that file:
;   - the modules already mapped when d2pad loads (patch_early_modules: D2Win, D2gfx,
;     D2Lang for 1.13c): PE TimeDateStamp and SizeOfImage from their headers in
;     memory. These decide. A module that is not loaded counts as a mismatch.
;   - Game.exe's FileVersion (VS_FIXEDFILEINFO of the process exe, kernel32 resource
;     calls, no version.dll): only named in the log ("the game is 1.13d"); a
;     different Game.exe with matching DLLs logs a warning and d2pad stays active.
; On a mismatch the worker logs it and ends: no movie hook, no window subclass, no
; game tick, no IAT or cursor patch, no reads of game data. The proxy exports keep
; forwarding to ijl11o.dll, so the game runs normally without d2pad.
; D2Client.dll and D2Common.dll are loaded later; game_tick checks their PE
; timestamp / image size together with the code signatures for every new D2Client
; base (game.inc), and leaves that D2Client alone on a mismatch.
;
; Dev build: D2PAD_PATCH_CHECK=0 skips the start-up decision (logged), e.g. for
; tests/testhost.exe, which loads d2pad without any game module.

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

; patch_identify: worker, first thing (before movie_install; nothing is logged yet).
; Sets patch_ok, pc_gv_ms / pc_gv_ls (Game.exe FileVersion, 0 = unreadable) and, on a
; module mismatch, pc_bad_mod / pc_bad_ts / pc_bad_img.
patch_identify:
        push    ebx esi edi
        ; --- Game.exe FileVersion (process exe; RT_VERSION 16, VS_VERSION_INFO 1) ---
        invoke  GetModuleHandleA, 0
        mov     ebx, eax
        invoke  FindResourceA, ebx, 1, 16
        test    eax, eax
        jz      .mods
        mov     esi, eax
        invoke  SizeofResource, ebx, esi
        mov     edi, eax
        invoke  LoadResource, ebx, esi
        test    eax, eax
        jz      .mods
        invoke  LockResource, eax
        test    eax, eax
        jz      .mods
        sub     edi, 16                         ; VS_FIXEDFILEINFO: signature, struc version, MS, LS
        jbe     .mods
        xor     ecx, ecx
  .sig: cmp     dword [eax+ecx], 0FEEF04BDh
        je      .gv
        add     ecx, 4
        cmp     ecx, edi
        jb      .sig
        jmp     .mods
  .gv:  mov     edx, [eax+ecx+8]
        mov     [pc_gv_ms], edx
        mov     edx, [eax+ecx+12]
        mov     [pc_gv_ls], edx

  .mods:  ; --- the modules d2pad touches that are already mapped ---
        mov     esi, pc_mods
  .m:   cmp     esi, pc_mods_end
        jae     .ok
        lea     edi, [esi+8]                    ; name
if PATCH_ONE_EXE
        invoke  GetModuleHandleA, 0             ; 1.14d: the one entry is the process exe
else
        invoke  GetModuleHandleA, edi
end if
        stdcall pe_ident, eax
        cmp     eax, [esi]
        jne     .bad
        cmp     edx, [esi+4]
        jne     .bad
        add     esi, PMOD_SIZE
        jmp     .m
  .bad: mov     [pc_bad_mod], esi
        mov     [pc_bad_ts], eax
        mov     [pc_bad_img], edx
if DEV
        invoke  GetEnvironmentVariableA, sz_pc_env, env_buf, 16
        cmp     eax, 1
        jne     .ret
        cmp     byte [env_buf], '0'
        jne     .ret
        mov     [pc_forced], 1
        mov     [patch_ok], 1
end if
        jmp     .ret
  .ok:  mov     [patch_ok], 1
if PATCH_ONE_EXE                                ; 1.14d: the game modules are this exe
        invoke  GetModuleHandleA, 0
        mov     [pc_exe], eax
end if
  .ret: pop     edi esi ebx
        ret

; pc_gv_name -> eax = patch name of Game.exe's FileVersion, or 0 if unknown
pc_gv_name:
        mov     ecx, pc_known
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
        ccall   logf, fmt_pc_game, sz_pc_build, edx, edi, eax, ecx, esi
        cmp     [patch_ok], 0
        je      .bad
if DEV
        cmp     [pc_forced], 0
        jne     .forced
end if
        ccall   logf, fmt_pc_ok
        cmp     [pc_gv_ms], PATCH_GAMEVER_MS    ; another Game.exe, matching DLLs: only a
        jne     .warn                           ; warning (a modded or renamed loader)
        cmp     [pc_gv_ls], PATCH_GAMEVER_LS
        je      .ret
  .warn:
        ccall   logf, fmt_pc_warn
        jmp     .ret
if DEV
  .forced:
        mov     esi, [pc_bad_mod]
        lea     edi, [esi+8]
        ccall   logf, fmt_pc_mod, edi, [pc_bad_ts], [pc_bad_img], dword [esi], dword [esi+4]
        ccall   logf, fmt_pc_forced
        jmp     .ret
end if
  .bad:
        mov     esi, [pc_bad_mod]
        lea     edi, [esi+8]                    ; module name
        ccall   logf, fmt_pc_mod, edi, [pc_bad_ts], [pc_bad_img], dword [esi], dword [esi+4]
        test    ebx, ebx
        jz      .unknown
        cmp     [pc_gv_ms], PATCH_GAMEVER_MS    ; Game.exe is this build's patch, a DLL is not
        jne     .other
        cmp     [pc_gv_ls], PATCH_GAMEVER_LS
        jne     .other
        ccall   logf, fmt_pc_mixed, edi
        jmp     .ret
  .other:
        ccall   logf, fmt_pc_off, ebx
        jmp     .ret
  .unknown:
        ccall   logf, fmt_pc_off_unknown
  .ret: pop     edi esi ebx
        ret
