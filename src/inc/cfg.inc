; cfg.inc - d2pad.ini, log file (level, size cap, rotation), version.
; WORKER THREAD (called from 'worker' before the main loop starts). Included into
; ijl11.asm's code section.
;
; d2pad.ini lives next to the DLL (dev build: D2PAD_INI=<full path> overrides the
; path). It is read with GetPrivateProfileStringA (Windows and Wine). A missing file
; or a missing key = the built-in default, which is exactly the pre-P4 behaviour.
; Every value is validated and clamped; one log line per setting that differs from
; the built-in default, one per error (unknown section / key, bad value).
;
; Order: cfg_early (the [Log] section, silently) -> log_open (rotation) -> log the
; version -> cfg_load (everything, logged) -> cfg_apply (derived values; dev build:
; environment-variable overrides, which WIN over the ini and are logged as such).

; ---------------------------------------------------------------------------
; cfg_tok_from(src): copy the first token of src into cfg_tok, lower case.
; A token ends at NUL, blank, tab, ';' or '#'. eax = length (0..CFG_TOK_MAX).
proc cfg_tok_from uses esi edi, src
        mov     esi, [src]
        mov     edi, cfg_tok
        xor     ecx, ecx
  .skip:
        mov     al, [esi]
        cmp     al, ' '
        je      @f
        cmp     al, 9
        jne     .copy
    @@: inc     esi
        jmp     .skip
  .copy:
        mov     al, [esi]
        test    al, al
        jz      .end
        cmp     al, ' '
        je      .end
        cmp     al, 9
        je      .end
        cmp     al, ';'
        je      .end
        cmp     al, '#'
        je      .end
        cmp     al, 'A'
        jb      @f
        cmp     al, 'Z'
        ja      @f
        add     al, 20h
    @@: cmp     ecx, CFG_TOK_MAX
        jae     @f
        mov     [edi+ecx], al
        inc     ecx
    @@: inc     esi
        jmp     .copy
  .end: mov     byte [edi+ecx], 0
        mov     eax, ecx
        ret
endp

; cfg_streq(a, b): ZF=1 if the two zero-terminated strings are equal (exact).
proc cfg_streq uses esi edi, a, b
        mov     esi, [a]
        mov     edi, [b]
    @@: mov     al, [esi]
        cmp     al, [edi]
        jne     .r
        inc     esi
        inc     edi
        test    al, al
        jnz     @b
  .r:   ret
endp

; cfg_lower(dst, src): lower-case copy, blanks removed ("LT + R3" -> "lt+r3"), max 31.
proc cfg_lower uses esi edi, dst, src
        mov     esi, [src]
        mov     edi, [dst]
        xor     ecx, ecx
  .l:   mov     al, [esi]
        inc     esi
        test    al, al
        jz      .e
        cmp     al, ' '
        je      .l
        cmp     al, 9
        je      .l
        cmp     al, 'A'
        jb      @f
        cmp     al, 'Z'
        ja      @f
        add     al, 20h
    @@: cmp     ecx, CFG_TOK_MAX
        jae     .l
        mov     [edi+ecx], al
        inc     ecx
        jmp     .l
  .e:   mov     byte [edi+ecx], 0
        ret
endp

; cfg_parse_uint: cfg_tok -> eax (CF=1 if not a plain decimal number)
cfg_parse_uint:
        push    esi
        mov     esi, cfg_tok
        xor     eax, eax
        cmp     byte [esi], 0
        je      .bad
  .d:   movzx   ecx, byte [esi]
        test    ecx, ecx
        jz      .ok
        sub     ecx, '0'
        cmp     ecx, 9
        ja      .bad
        cmp     eax, 10000000
        jae     .bad                            ; > 9 digits: not a sane value
        imul    eax, 10
        add     eax, ecx
        inc     esi
        jmp     .d
  .ok:  clc
        pop     esi
        ret
  .bad: stc
        pop     esi
        ret

; cfg_parse_factor: cfg_tok "1", "1.5", "1.25" -> eax = value x 100 (CF=1 if bad)
cfg_parse_factor:
        push    esi ebx
        mov     esi, cfg_tok
        xor     eax, eax
        xor     ebx, ebx                        ; fraction digits seen (-1 = no dot yet)
        dec     ebx
        cmp     byte [esi], 0
        je      .bad
  .d:   movzx   ecx, byte [esi]
        inc     esi
        test    ecx, ecx
        jz      .end
        cmp     ecx, '.'
        jne     @f
        cmp     ebx, -1
        jne     .bad
        xor     ebx, ebx
        jmp     .d
    @@: sub     ecx, '0'
        cmp     ecx, 9
        ja      .bad
        cmp     ebx, -1
        je      .int
        cmp     ebx, 2
        jae     .d                              ; more than 2 decimals: ignored
        inc     ebx
  .int: cmp     eax, 1000000
        jae     .bad
        imul    eax, 10
        add     eax, ecx
        jmp     .d
  .end: cmp     ebx, -1                         ; scale to x100
        jne     @f
        xor     ebx, ebx
    @@: cmp     ebx, 2
        jae     .ok
        imul    eax, 10
        inc     ebx
        jmp     @b
  .ok:  clc
        pop     ebx esi
        ret
  .bad: stc
        pop     ebx esi
        ret

; cfg_get(section, key) -> eax = length of the value (0 = absent/empty), text in cfg_val
proc cfg_get section, key
        invoke  GetPrivateProfileStringA, [section], [key], sz_empty, cfg_val, CFG_VAL_MAX, cfg_path
        ret
endp

; ---------------------------------------------------------------------------
; cfg_entry(esi = cfg_table entry): read, parse, clamp, store, log (unless cfg_quiet).
cfg_entry:
        push    ebx edi
        stdcall cfg_get, [esi], [esi+4]
        test    eax, eax
        jz      .ret                            ; absent: built-in default stays
        stdcall cfg_tok_from, cfg_val
        mov     ebx, [esi+24]                   ; kind
        cmp     ebx, CK_LEVEL
        jne     .notlevel
        xor     edi, edi                        ; off / normal / verbose or 0 / 1 / 2
  .lv:  stdcall cfg_streq, cfg_tok, [lvl_names+edi*4]
        je      .have
        inc     edi
        cmp     edi, 3
        jb      .lv
        call    cfg_parse_uint
        jc      .bad
        mov     edi, eax
        cmp     edi, 2
        ja      .bad
  .have:
        mov     eax, edi
        jmp     .range
  .notlevel:
        cmp     ebx, CK_FACTOR
        jne     .int
        call    cfg_parse_factor
        jc      .bad
        jmp     .range
  .int: call    cfg_parse_uint
        jc      .bad
        cmp     ebx, CK_BOOL
        jne     .range
        cmp     eax, 1
        ja      .bad
  .range:
        mov     edi, eax                        ; ini value (ini units)
        cmp     edi, [esi+16]
        jge     @f
        mov     edi, [esi+16]
        jmp     .clamped
    @@: cmp     edi, [esi+20]
        jle     .store
        mov     edi, [esi+20]
  .clamped:
        inc     [cfg_n_err]
        cmp     [cfg_quiet], 0
        jne     .store
        cmp     ebx, CK_FACTOR
        je      .clampf
        ccall   logf, fmt_ini_clamp, [esi], [esi+4], cfg_val, [esi+16], [esi+20], edi
        jmp     .store
  .clampf:
        call    .f100                           ; min / max / value as n.nn
        jmp     .store
  .store:
        mov     eax, edi
        cmp     ebx, CK_QUARTER
        jne     @f
        shl     eax, 2
    @@: mov     ecx, [esi+8]
        mov     [ecx], eax
        cmp     edi, [esi+12]
        je      .ret
        inc     [cfg_n_set]
        cmp     [cfg_quiet], 0
        jne     .ret
        cmp     ebx, CK_LEVEL
        je      .setl
        cmp     ebx, CK_FACTOR
        je      .setf
        ccall   logf, fmt_ini_set, [esi], [esi+4], edi, [esi+12]
        jmp     .ret
  .setl:
        mov     eax, [esi+12]
        ccall   logf, fmt_ini_sets, [esi], [esi+4], [lvl_names+edi*4], [lvl_names+eax*4]
        jmp     .ret
  .setf:
        mov     eax, edi
        xor     edx, edx
        mov     ecx, 100
        div     ecx
        mov     [cfg_tmp], eax
        mov     [cfg_tmp2], edx
        mov     eax, [esi+12]
        xor     edx, edx
        div     ecx
        ccall   logf, fmt_ini_setf, [esi], [esi+4], [cfg_tmp], [cfg_tmp2], eax, edx
        jmp     .ret
  .bad: inc     [cfg_n_err]
        cmp     [cfg_quiet], 0
        jne     .ret
        ccall   logf, fmt_ini_bad, [esi], [esi+4], cfg_val, [kind_hints+ebx*4]
  .ret: pop     edi ebx
        ret
  .f100:   ; log a clamped factor: "1.0..3.0 - clamped to n.nn"
        mov     eax, edi
        xor     edx, edx
        mov     ecx, 100
        div     ecx
        ccall   logf, fmt_ini_clampf, [esi], [esi+4], cfg_val, eax, edx
        ret

; ---------------------------------------------------------------------------
; cfg_early: the [Log] settings only, silently (the log is not open yet).
cfg_early:
        mov     esi, cfg_table                  ; built-in defaults first (ini units -> variable)
  .def: cmp     dword [esi], 0
        je      .defd
        mov     eax, [esi+12]
        cmp     dword [esi+24], CK_QUARTER
        jne     @f
        shl     eax, 2
    @@: mov     ecx, [esi+8]
        mov     [ecx], eax
        add     esi, CFG_E_SIZE
        jmp     .def
  .defd:
if DEV
        invoke  GetEnvironmentVariableA, sz_ini_env, cfg_path, MAX_PATH
        test    eax, eax
        jz      @f
        cmp     eax, MAX_PATH
        jb      .have
    @@:
end if
        stdcall path_next_to_self, cfg_path, sz_ininame
  .have:
        invoke  GetFileAttributesA, cfg_path
        cmp     eax, -1
        setne   al
        movzx   eax, al
        mov     [cfg_found], eax
        test    eax, eax
        jz      .env
        mov     [cfg_quiet], 1
        mov     esi, cfg_log_entries
  .e:   cmp     dword [esi], 0
        je      .done
        call    cfg_entry
        add     esi, CFG_E_SIZE
        jmp     .e
  .done:
        mov     [cfg_quiet], 0
        mov     [cfg_n_set], 0
        mov     [cfg_n_err], 0
  .env:
if DEV
        stdcall read_env_uint, sz_loglevel_env, -1     ; dev: D2PAD_LOGLEVEL=0/1/2 wins
        cmp     eax, 2
        ja      @f
        mov     [log_level], eax
        inc     eax
        mov     [cfg_env_lv], eax               ; level + 1, re-applied after cfg_load
    @@:
end if
        ret

; ---------------------------------------------------------------------------
; log_open: open / append d2pad.log next to the DLL unless the level is off.
; A log already larger than max_kb is rotated to d2pad.old.log first.
log_open:
        stdcall path_next_to_self, log_path, sz_logname
        stdcall path_next_to_self, log_old_path, sz_oldlogname
        mov     eax, [log_cap_kb]
        shl     eax, 10
        mov     [log_cap], eax
        cmp     [log_level], LOGLV_OFF
        je      .ret
        invoke  CreateFileA, log_path, FILE_APPEND_DATA, FILE_SHARE_READ or FILE_SHARE_WRITE, \
                             0, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0
        mov     [hLog], eax
        cmp     eax, INVALID_HANDLE_VALUE
        je      .ret
        invoke  GetFileSize, eax, 0
        cmp     eax, -1
        jne     @f
        xor     eax, eax
    @@: mov     [log_bytes], eax
        cmp     eax, [log_cap]
        jb      .ret
        mov     [log_rot_start], eax
        call    log_rotate
  .ret: ret

; log_rotate: close d2pad.log, rename it to d2pad.old.log (replacing an older one),
; start a new d2pad.log. Worker only (logf calls it when the cap is passed).
log_rotate:
        invoke  CloseHandle, [hLog]
        mov     [hLog], INVALID_HANDLE_VALUE
        invoke  MoveFileExA, log_path, log_old_path, MOVEFILE_REPLACE_EXISTING
        mov     [log_rot_ok], eax
        invoke  CreateFileA, log_path, FILE_APPEND_DATA, FILE_SHARE_READ or FILE_SHARE_WRITE, \
                             0, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0
        mov     [hLog], eax
        cmp     eax, INVALID_HANDLE_VALUE
        je      .ret
        invoke  GetFileSize, eax, 0             ; 0 unless the rename failed (then: append)
        cmp     eax, -1
        jne     @f
        xor     eax, eax
    @@: mov     [log_bytes], eax
        inc     [log_rotations]
        mov     eax, [log_rot_ok]
        test    eax, eax
        jz      .failed
        ccall   logf, fmt_log_rotated, [log_cap_kb], log_old_path
        ret
  .failed:
        invoke  GetLastError
        ccall   logf, fmt_log_rotfail, log_old_path, eax
        ; avoid a rotate attempt per line: allow another cap's worth first
        mov     [log_bytes], 0
  .ret: ret

; ---------------------------------------------------------------------------
; cfg_load: (log open) read and log everything in d2pad.ini.
cfg_load:
        push    ebx esi edi
        cmp     [cfg_found], 0
        jne     .found
        ccall   logf, fmt_ini_none, cfg_path
        jmp     .bind_default
  .found:
        ccall   logf, fmt_ini_read, cfg_path
        ; --- unknown sections ---
        invoke  GetPrivateProfileStringA, 0, 0, sz_empty, cfg_names, CFG_NAMES_MAX, cfg_path
        mov     esi, cfg_names
  .sec: cmp     byte [esi], 0
        je      .secdone
        stdcall cfg_lower, cfg_tok2, esi
        xor     edi, edi
  .sl:  mov     eax, [sec_names+edi*4]
        test    eax, eax
        jz      .secbad
        stdcall cfg_lower, cfg_tok, eax
        stdcall cfg_streq, cfg_tok, cfg_tok2
        je      .secnext
        inc     edi
        jmp     .sl
  .secbad:
        inc     [cfg_n_err]
        ccall   logf, fmt_ini_badsec, esi
  .secnext:
    @@: lodsb                                   ; next name
        test    al, al
        jnz     @b
        jmp     .sec
  .secdone:
        ; --- unknown keys in the value sections ---
        xor     ebx, ebx
  .ks:  mov     eax, [sec_names+ebx*4]
        test    eax, eax
        jz      .values
        cmp     eax, sz_sec_bind
        je      .ksn                            ; [Bindings]: checked below
        invoke  GetPrivateProfileStringA, eax, 0, sz_empty, cfg_names, CFG_NAMES_MAX, cfg_path
        mov     esi, cfg_names
  .k:   cmp     byte [esi], 0
        je      .ksn
        cmp     byte [esi], ';'                 ; comment lines (some INI readers list them)
        je      .knext
        cmp     byte [esi], '#'
        je      .knext
        stdcall cfg_lower, cfg_tok2, esi
        mov     edi, cfg_table
  .kt:  cmp     dword [edi], 0
        je      .kbad
        mov     eax, [edi]
        cmp     eax, [sec_names+ebx*4]
        jne     .ktn
        stdcall cfg_streq, cfg_tok2, [edi+4]
        je      .knext
  .ktn: add     edi, CFG_E_SIZE
        jmp     .kt
  .kbad:
        inc     [cfg_n_err]
        ccall   logf, fmt_ini_badkey, [sec_names+ebx*4], esi
  .knext:
    @@: lodsb
        test    al, al
        jnz     @b
        jmp     .k
  .ksn: inc     ebx
        jmp     .ks
  .values:
        mov     esi, cfg_table
  .v:   cmp     dword [esi], 0
        je      .bindings
        call    cfg_entry
        add     esi, CFG_E_SIZE
        jmp     .v
  .bindings:
        call    bind_load
        ccall   logf, fmt_ini_summary, cfg_path, [cfg_n_set], [cfg_n_err]
        jmp     .labels
  .bind_default:
        call    bind_defaults
  .labels:
        call    bind_labels_build
        call    bind_log
        pop     edi esi ebx
        ret

; ---------------------------------------------------------------------------
; bind_defaults: bind_act = the built-in layout (bind_def)
bind_defaults:
        mov     esi, bind_def
        mov     edi, bind_act
        mov     ecx, BIND_ENTRIES
        rep     movsb
        ret

; bind_load: [Bindings] - every key must name a pad input ("X", "LT+R3"), every
; value an action. A key that is not in the file keeps the built-in binding.
bind_load:
        call    bind_defaults
        invoke  GetPrivateProfileStringA, sz_sec_bind, 0, sz_empty, cfg_names, CFG_NAMES_MAX, cfg_path
        mov     esi, cfg_names
  .k:   cmp     byte [esi], 0
        je      .done
        cmp     byte [esi], ';'
        je      .next
        cmp     byte [esi], '#'
        je      .next
        stdcall cfg_lower, cfg_tok2, esi
        ; "lt+" prefix
        xor     ebx, ebx
        mov     edi, cfg_tok2
        mov     eax, dword [edi]
        and     eax, 0FFFFFFh
        cmp     eax, 'lt+'
        jne     @f
        mov     ebx, BIND_LT
        add     edi, 3
    @@: xor     ecx, ecx                        ; button name -> index
  .b:   mov     eax, [btn_ini_names+ecx*8]
        test    eax, eax
        jz      .badkey
        push    ecx
        stdcall cfg_streq, edi, eax
        pop     ecx
        je      .bfound
        inc     ecx
        jmp     .b
  .bfound:
        add     ebx, [btn_ini_names+ecx*8+4]    ; entry
        stdcall cfg_get, sz_sec_bind, esi
        stdcall cfg_tok_from, cfg_val
        xor     edi, edi                        ; action name -> code
  .a:   cmp     edi, ACT_COUNT
        jae     .badact
        stdcall cfg_streq, cfg_tok, [act_names+edi*4]
        je      .afound
        inc     edi
        jmp     .a
  .afound:
        mov     eax, edi
        mov     [bind_act+ebx], al
        movzx   ecx, byte [bind_def+ebx]
        cmp     eax, ecx
        je      .next
        inc     [cfg_n_set]
        ccall   logf, fmt_ini_bind, esi, [act_names+eax*4], [act_names+ecx*4]
        jmp     .next
  .badact:
        inc     [cfg_n_err]
        movzx   ecx, byte [bind_def+ebx]
        ccall   logf, fmt_ini_badact, esi, cfg_val, [act_names+ecx*4]
        jmp     .next
  .badkey:
        inc     [cfg_n_err]
        ccall   logf, fmt_ini_badbtn, esi
  .next:
    @@: lodsb
        test    al, al
        jnz     @b
        jmp     .k
  .done:
        ret

; bind_labels_build: "LT+R3 = skill_tree" for every entry (cast / action log lines)
bind_labels_build:
        push    ebx
        xor     ebx, ebx
  .l:   mov     eax, ebx
        and     eax, 15
        cmp     eax, BIND_BTNS
        jae     .n
        mov     ecx, sz_empty
        test    ebx, BIND_LT
        jz      @f
        mov     ecx, sz_ltplus
    @@: movzx   edx, byte [bind_act+ebx]
        mov     eax, [btn_disp_names+eax*4]
        push    [act_names+edx*4] eax ecx fmt_bind_label
        mov     eax, ebx
        shl     eax, 5                          ; LABEL_LEN
        add     eax, bind_labels
        push    eax
        call    [wsprintfA]
        add     esp, 5*4
  .n:   inc     ebx
        cmp     ebx, BIND_ENTRIES
        jb      .l
        pop     ebx
        ret

; bind_log: the effective button map, two lines (plain / with LT held)
bind_log:
        push    ebx esi edi
        xor     esi, esi                        ; 0 = plain, BIND_LT = LT
  .line:
        mov     edi, cfg_line
        xor     ebx, ebx
  .e:   lea     ecx, [ebx+esi]
        movzx   edx, byte [bind_act+ecx]
        push    [act_names+edx*4] [btn_disp_names+ebx*4] fmt_bind_item edi
        call    [wsprintfA]
        add     esp, 4*4
        add     edi, eax
        inc     ebx
        cmp     ebx, BIND_BTNS
        jb      .e
        mov     eax, sz_bind_plain
        test    esi, esi
        jz      @f
        mov     eax, sz_bind_lt
    @@: ccall   logf, fmt_bind_line, eax, cfg_line
        add     esi, BIND_LT
        cmp     esi, BIND_LT
        jbe     .line
        pop     edi esi ebx
        ret

; ---------------------------------------------------------------------------
; cfg_apply: derived values + (dev build) environment overrides, then the
; effective configuration lines.
cfg_apply:
        ; --- movement ---
        mov     eax, [dv_repeat]
        mov     [repeat_ms], eax
        mov     eax, [dv_amax]
        cmp     eax, [dv_amin]
        jae     @f
        mov     [dv_amin], eax                  ; run look-ahead below 5 subtiles: min = max
    @@:
if DEV
        stdcall read_env_uint, sz_repeat_env, -1
        cmp     eax, -1
        je      @f
        cmp     eax, 40                         ; never faster than one game frame
        jae     .rp
        mov     eax, 40
  .rp:  mov     [repeat_ms], eax
        mov     [dv_repeat], eax
        ccall   logf, fmt_env_over, sz_repeat_env, eax
    @@: stdcall read_env_uint, sz_ahead_env, -1
        cmp     eax, -1
        je      @f
        cmp     eax, 2
        jae     .ah
        mov     eax, 2
  .ah:  ccall   logf, fmt_env_over, sz_ahead_env, eax
        shl     eax, 2
        mov     [dv_amax], eax
        cmp     eax, [dv_amin]
        jae     @f
        mov     [dv_amin], eax
    @@: stdcall read_env_uint, sz_status_env, STATUS_MS
        cmp     eax, 50
        jae     @f
        mov     eax, 50
    @@: mov     [status_ms], eax
        stdcall read_env_uint, sz_castms_env, CAST_MS_DEFAULT
        cmp     eax, 20
        jae     @f
        mov     eax, 20
    @@: mov     [cast_ms], eax
        stdcall read_env_uint, sz_trace_env, 0
        mov     [trace_on], eax
        stdcall read_env_uint, sz_scan_env, 0
        mov     [scan_log], eax
        stdcall read_env_uint, sz_uidump_env, 0
        mov     [ui_dump], eax
        stdcall read_env_uint, sz_showcur_env, 0        ; D2PAD_SHOWCURSOR=1: never hide
        cmp     eax, 1
        jne     @f
        mov     [cur_cfg_hide], 0
        ccall   logf, fmt_env_over, sz_showcur_env, eax
    @@: stdcall read_env_uint, sz_autorefill_env, -1    ; D2PAD_AUTOREFILL=0/1
        cmp     eax, -1
        je      @f
        neg     eax
        sbb     eax, eax
        neg     eax
        mov     [rf_cfg], eax
        ccall   logf, fmt_env_over, sz_autorefill_env, eax
    @@: mov     eax, [cfg_env_lv]
        test    eax, eax
        je      @f
        dec     eax
        mov     [log_level], eax
        ccall   logf, fmt_env_over, sz_loglevel_env, eax
    @@:
else
        mov     [status_ms], STATUS_MS
        mov     [cast_ms], CAST_MS_DEFAULT
end if
        ; --- deadzone ---
        mov     eax, [cfg_deadzone]
        mov     [i_deadzone], eax
        mov     ecx, 32767
        sub     ecx, eax
        mov     [i_dzspan], ecx
        imul    eax, eax
        mov     [cfg_dz2], eax
        ; --- targeting ---
        mov     eax, [cfg_trange]
        imul    eax, eax
        mov     [cfg_trange2], eax
        mov     [m_cu_range2], eax
        mov     eax, [cfg_trange]               ; lock range = range x factor (x100)
        imul    eax, [cfg_lockpct]
        mov     [cfg_tmp], eax
        fild    [cfg_tmp]
        fmul    [f_pct]                         ; subtiles
        fmul    st0, st0
        fistp   [cfg_lock2]                     ; (default 15 x 1.5)^2 = 506.25 -> 506
        fild    [cfg_cone]                      ; cos(cone half-angle)
        fldpi
        fmulp
        fidiv   [i_180]
        fcos
        fstp    [f_cos45]
        ; --- effective configuration (normal level) ---
        ccall   logf, fmt_cfg, [repeat_ms], [dv_amin], [dv_amax], [dv_stopq], [cfg_deadzone], [status_ms]
        ccall   logf, fmt_cfg5, [dv_walkpct], [dv_wlook]
        ccall   logf, fmt_cfg4, [dv_irange], IT_RANGE_LB, [dv_danger], [dv_iagrace]
        mov     eax, [cfg_lockpct]
        xor     edx, edx
        mov     ecx, 100
        div     ecx
        ccall   logf, fmt_cfg2, [cast_ms], [cfg_trange], [cfg_cone], eax, edx, [cfg_lock2]
        ccall   logf, fmt_cfg3, NAV_FIRST_MS, NAV_REPEAT_MS, CURSOR_SPEED
        ccall   logf, fmt_cfg_feat, [cur_cfg_hide], [rf_cfg], [cfg_bhold], [cfg_mappan]
        ccall   logf, fmt_cfg_ui, [cfg_repmin], CP_QUIET_MS, CP_TIMEOUT_MS, ENTER_GAP_MS
        mov     eax, [log_level]
        ccall   logf, fmt_cfg_log, [lvl_names+eax*4], [log_cap_kb], log_old_path
if DEV
        ccall   logf, fmt_cfg_dev, [trace_on], [scan_log], [ui_dump]
end if
        ret
