; script.inc - TEST ONLY scripted pad (worker thread). Included into ijl11.asm.
;
; Active only while the script file exists: D2PAD_SCRIPT=<full path>, else
; d2pad_test.txt next to the DLL (which Fog.dll deletes at game start, see ijl11.asm).
; If the file disappears while a script runs, the run continues from memory and
; a WARNING is logged. The file is re-read
; whenever its timestamp changes; a (re)loaded script starts as soon as a
; player unit exists (game entry) and runs once. While it runs the real pad is
; ignored (but still polled: real input during a script is logged as a warning).
;
; One command per line, '#' starts a comment, case-insensitive, times in ms
; ("1500" or "1500ms"). After a command takes effect the script waits [ms]:
;   LX LY ms                 legacy triple: left stick for ms
;   stick LX LY [ms]         left stick  (XInput range, +Y = up)
;   rstick RX RY [ms]        right stick
;   <BTN> down [ms]          press and keep holding
;   <BTN> up [ms]            release
;   <BTN> tap [ms]           down, 120 ms, up, then wait ms
;   key <vk> down|up|tap [ms]  virtual key via the main-thread vkey primitive
;   release [ms]             all buttons up, both sticks centred
;   snap <0..2> [ms]         (dev) snapshot D2Client .data on the main thread
;   diff [ms]                (dev) log dwords that differ across snapshots 0/1/2
;   diffb [ms]               (dev) log dwords equal in snapshots 0 and 2 but different in 1
;   set <n> <value> [ms]     (dev) dv_table[n]: 0 stop mode, 1 stop distance,
;                            2/3 look-ahead min/max (quarter subtiles), 4 re-issue ms,
;                            5 direction span, 6 interact range, 7 danger range, 8 stick-pause
;                            safety cap ms, 9 walk %, 10 walk look-ahead, 11 stick pause mode
;                            (1 state-driven, 0 = fixed 800 ms, for measurements);
;                            (dev) n = 100 + slot (decimal): write that UI-table slot,
;                            e.g. "set 117 1" sets slot 0x11 (replays a stuck HUD slot)
;   wait ms
;   condition steps - end as soon as the condition holds, else after ms
;   (default 30000) the whole script STOPS with a TIMEOUT line:
;   waitgame [ms]            a player unit exists and is placed in the world
;   waitmenu [ms]            no player unit and the menu has navigable targets
;   waitbtn WORD [ms]        an active button whose text starts with WORD
;   waitsnap WORD [ms]       the pad's snapped menu target text starts with WORD
;                            (test guard: e.g. only continue when the pad is on that button)
;   a script starts as soon as the game window is subclassed (menu or game)
;   and runs ONCE per file load / change; it is no longer tied to game entry.
; BTN: A B X Y LB RB LT RT START BACK SELECT L3 R3 UP DOWN LEFT RIGHT

load_script:
        push    ebx esi edi
        mov     [script_n], 0
        invoke  CreateFileA, script_path, GENERIC_READ, FILE_SHARE_READ or FILE_SHARE_WRITE, 0, OPEN_EXISTING, \
                             FILE_ATTRIBUTE_NORMAL, 0
        cmp     eax, INVALID_HANDLE_VALUE
        je      .none
        push    eax
        invoke  ReadFile, eax, script_buf, SCRIPT_BUF_SIZE-1, script_read, 0
        call    [CloseHandle]                   ; handle pushed above
        mov     eax, [script_read]
        mov     byte [script_buf+eax], 0
        call    parse_script
        ccall   logf, fmt_script_banner, script_path, [script_n], [script_errors]
        ccall   logf, fmt_script_banner2
  .none:
        pop     edi esi ebx
        ret

; check_script_file: once a second, reload when the file appears/changes/goes.
check_script_file:
        mov     eax, [now]
        sub     eax, [script_last_check]
        cmp     eax, 1000
        jb      .ret
        mov     eax, [now]
        mov     [script_last_check], eax
        invoke  GetFileAttributesExA, script_path, 0, script_fad
        test    eax, eax
        jz      .gone
        mov     eax, dword [script_fad+20]      ; ftLastWriteTime
        mov     ecx, dword [script_fad+24]
        cmp     eax, [script_mtime]
        jne     .changed
        cmp     ecx, [script_mtime+4]
        je      .ret
  .changed:
        mov     [script_mtime], eax
        mov     [script_mtime+4], ecx
        cmp     [script_running], 0
        je      @f
        mov     [script_running], 0
        ccall   logf, fmt_script_abort2
    @@: call    load_script
        mov     [script_started], 0             ; (re)start at the next poll, menu or game
        mov     [script_cond], 0
        mov     [mn_req_tok], 0
        ret
  .gone:
        cmp     [script_mtime], 0
        jne     @f
        cmp     [script_mtime+4], 0
        je      .ret
    @@: cmp     [script_running], 0             ; mid-run: never let a deletion change a test
        je      .off
        cmp     [script_vanished], 0
        jne     .ret
        mov     [script_vanished], 1
        ccall   logf, fmt_script_vanished
        ret
  .off: mov     [script_mtime], 0
        mov     [script_mtime+4], 0
        mov     [script_n], 0
        mov     [script_vanished], 0
        ccall   logf, fmt_script_removed
  .ret: ret

script_reset_pad:
        xor     eax, eax
        mov     [s_lstick], eax
        mov     [s_rstick], eax
        mov     [s_buttons], eax
        ret

; --- tokenizer: esi = cursor. get_tok -> eax = length (0 at end of line),
; token upper-cased into tok_buf. Never consumes the newline.
get_tok:
        push    edi
  .skip:
        mov     al, [esi]
        cmp     al, ' '
        je      .adv
        cmp     al, 9
        je      .adv
        cmp     al, 13
        je      .adv
        jmp     .start
  .adv: inc     esi
        jmp     .skip
  .start:
        cmp     al, '#'
        jne     @f
  .cmt: mov     al, [esi]                       ; comment: up to (not incl.) newline
        test    al, al
        jz      .eol
        cmp     al, 10
        je      .eol
        inc     esi
        jmp     .cmt
    @@: test    al, al
        jz      .eol
        cmp     al, 10
        je      .eol
        mov     edi, tok_buf
        xor     ecx, ecx
  .copy:
        mov     al, [esi]
        test    al, al
        jz      .end
        cmp     al, ' '
        je      .end
        cmp     al, 9
        je      .end
        cmp     al, 13
        je      .end
        cmp     al, 10
        je      .end
        cmp     al, '#'
        je      .end
        cmp     al, 'a'
        jb      @f
        cmp     al, 'z'
        ja      @f
        sub     al, 20h
    @@: cmp     ecx, 15
        jae     @f
        mov     [edi+ecx], al
        inc     ecx
    @@: inc     esi
        jmp     .copy
  .end: mov     byte [edi+ecx], 0
        mov     eax, ecx
        pop     edi
        ret
  .eol: xor     eax, eax
        mov     byte [tok_buf], 0
        pop     edi
        ret

; tok_int -> eax = value of tok_buf (optional '-', digits, any suffix), CF=1 if not a number
tok_int:
        push    ebx esi
        mov     esi, tok_buf
        xor     ebx, ebx
        cmp     byte [esi], '-'
        jne     @f
        inc     ebx
        inc     esi
    @@: movzx   eax, byte [esi]
        sub     eax, '0'
        cmp     eax, 9
        ja      .bad
        xor     edx, edx
  .num: imul    edx, 10
        add     edx, eax
        inc     esi
        movzx   eax, byte [esi]
        sub     eax, '0'
        cmp     eax, 9
        jbe     .num
        mov     eax, edx
        test    ebx, ebx
        jz      @f
        neg     eax
    @@: clc
        pop     esi ebx
        ret
  .bad: stc
        pop     esi ebx
        ret

; next_int -> eax (CF=1 if missing / not a number)
next_int:
        call    get_tok
        test    eax, eax
        jz      .miss
        jmp     tok_int
  .miss:
        stc
        ret

; opt_ms -> eax = optional trailing time, 0 if absent
opt_ms:
        call    next_int
        jnc     @f
        xor     eax, eax
    @@: ret

; tok_is(str) : ZF=1 if tok_buf equals the zero-terminated upper-case str
proc tok_is uses esi edi, str
        mov     esi, tok_buf
        mov     edi, [str]
    @@: mov     al, [esi]
        cmp     al, [edi]
        jne     .ret
        inc     esi
        inc     edi
        test    al, al
        jnz     @b
  .ret: ret
endp

; add_step(op, a, b, ms)
proc add_step op, a, b, ms
        mov     ecx, [script_n]
        cmp     ecx, MAX_SCRIPT_STEPS_P2
        jae     .full
        shl     ecx, 4
        mov     eax, [op]
        mov     [script_steps+ecx], eax
        mov     eax, [a]
        mov     [script_steps+ecx+4], eax
        mov     eax, [b]
        mov     [script_steps+ecx+8], eax
        mov     eax, [ms]
        mov     [script_steps+ecx+12], eax
        inc     [script_n]
        ret
  .full:
        inc     [script_errors]
        ret
endp

; parse_script: script_buf -> script_steps / script_n / script_errors
parse_script:
        push    ebx esi edi ebp
        mov     esi, script_buf
        mov     [script_errors], 0
        mov     [script_ntok], 0
  .line:
        call    get_tok
        test    eax, eax
        jnz     .cmd
        cmp     byte [esi], 0
        je      .done
        inc     esi                             ; newline
        jmp     .line
  .cmd: call    tok_int
        jc      .word
        mov     ebx, eax                        ; legacy "LX LY ms"
        call    next_int
        jc      .err
        mov     edi, eax
        call    next_int
        jc      .err
        stdcall add_step, SOP_STICK, ebx, edi, eax
        jmp     .eol
  .word:
        stdcall tok_is, sz_t_stick
        jne     @f
        mov     ebp, SOP_STICK
        jmp     .xy
    @@: stdcall tok_is, sz_t_rstick
        jne     @f
        mov     ebp, SOP_RSTICK
  .xy:  call    next_int
        jc      .err
        mov     ebx, eax
        call    next_int
        jc      .err
        mov     edi, eax
        call    opt_ms
        stdcall add_step, ebp, ebx, edi, eax
        jmp     .eol
    @@: stdcall tok_is, sz_t_wait
        jne     @f
        call    next_int
        jc      .err
        stdcall add_step, SOP_WAIT, 0, 0, eax
        jmp     .eol
    @@: stdcall tok_is, sz_t_release
        jne     @f
        call    opt_ms
        stdcall add_step, SOP_RELEASE, 0, 0, eax
        jmp     .eol
    @@: stdcall tok_is, sz_t_snap               ; dev: snap <0..2> [ms]
        jne     @f
        call    next_int
        jc      .err
        mov     ebx, eax
        call    opt_ms
        stdcall add_step, SOP_KEY, ebx, KOP_SNAP, eax
        jmp     .eol
    @@: stdcall tok_is, sz_t_diff               ; dev: diff [ms]
        jne     @f
        call    opt_ms
        stdcall add_step, SOP_KEY, 0, KOP_DIFF, eax
        jmp     .eol
    @@: stdcall tok_is, sz_t_diffb              ; dev: diffb [ms] = snapshots 0 == 2 != 1
        jne     @f
        call    opt_ms
        stdcall add_step, SOP_KEY, 1, KOP_DIFF, eax
        jmp     .eol
    @@: stdcall tok_is, sz_t_mouse              ; dev: mouse x y [ms]
        jne     @f
        call    next_int
        jc      .err
        mov     ebx, eax
        call    next_int
        jc      .err
        mov     edi, eax
        call    opt_ms
        stdcall add_step, SOP_MOUSE, ebx, edi, eax
        jmp     .eol
    @@: stdcall tok_is, sz_t_set                ; dev: set <var 0..8> <value> [ms]
        jne     @f
        call    next_int
        jc      .err
        mov     ebx, eax
        call    next_int
        jc      .err
        mov     edi, eax
        call    opt_ms
        stdcall add_step, SOP_SET, ebx, edi, eax
        jmp     .eol
    @@: stdcall tok_is, sz_t_movie              ; dev: movie <duration ms> [ms]
        jne     @f
        call    next_int
        jc      .err
        mov     ebx, eax
        call    opt_ms
        stdcall add_step, SOP_KEY, ebx, KOP_MOVIE, eax
        jmp     .eol
    @@: stdcall tok_is, sz_t_peek               ; dev: peek <rva> <off1|-1> <off2|-1> [ms]
        jne     @f
        call    next_int
        jc      .err
        mov     ebx, eax                        ; a = rva
        call    next_int
        jc      .err
        movzx   edi, ax                         ; b = off1 (16 bit, FFFFh = none) | off2 << 16
        call    next_int
        jc      .err
        shl     eax, 16
        or      edi, eax
        call    opt_ms
        stdcall add_step, SOP_PEEK, ebx, edi, eax
        jmp     .eol
    @@: stdcall tok_is, sz_t_char               ; dev: char <code> [ms]
        jne     @f
        call    next_int
        jc      .err
        mov     ebx, eax
        call    opt_ms
        stdcall add_step, SOP_KEY, ebx, KOP_CHAR, eax
        jmp     .eol
    @@: stdcall tok_is, sz_t_units              ; dev: units [ms]
        jne     @f
        call    opt_ms
        stdcall add_step, SOP_KEY, 0, KOP_UNITS, eax
        jmp     .eol
    @@: stdcall tok_is, sz_t_waitgame          ; waitgame [timeout ms]
        jne     @f
        mov     ebp, SOP_WAITGAME
        jmp     .wcond
    @@: stdcall tok_is, sz_t_waitmenu          ; waitmenu [timeout ms]
        jne     @f
        mov     ebp, SOP_WAITMENU
  .wcond:
        call    opt_ms
        test    eax, eax                        ; (opt_ms: 0 when absent)
        jnz     .wc2
        mov     eax, SCRIPT_COND_DEFAULT_MS
  .wc2: stdcall add_step, ebp, 0, 0, eax
        jmp     .eol
    @@: stdcall tok_is, sz_t_waitbtn           ; waitbtn / waitsnap <WORD> [timeout ms]
        mov     ebp, SOP_WAITBTN
        je      .wbgo
        stdcall tok_is, sz_t_waitsnap
        mov     ebp, SOP_WAITSNAP
        jne     .not_wb
  .wbgo:
        call    get_tok
        test    eax, eax
        jz      .err
        mov     ecx, [script_ntok]
        cmp     ecx, SCRIPT_MAX_TOK
        jae     .err
        inc     [script_ntok]
        shl     ecx, 4
        lea     edi, [script_toks+ecx]
        push    esi
        mov     esi, tok_buf
        mov     ecx, 4
        rep     movsd
        pop     esi
        sub     edi, 16
        mov     ebx, edi
        call    opt_ms
        test    eax, eax
        jnz     .wb2
        mov     eax, SCRIPT_COND_DEFAULT_MS
  .wb2: stdcall add_step, ebp, ebx, 0, eax
        jmp     .eol
  .not_wb:
        stdcall tok_is, sz_t_key
        jne     .button
        call    next_int
        jc      .err
        mov     ebx, eax                        ; vk
        call    get_tok
        call    action_code
        jc      .err
        mov     edi, eax
        call    opt_ms
        stdcall add_step, SOP_KEY, ebx, edi, eax
        jmp     .eol
  .button:
        xor     ecx, ecx                        ; look the name up
  .bn:  mov     eax, [btn_name_table+ecx*8]
        test    eax, eax
        jz      .err
        push    ecx
        stdcall tok_is, eax
        pop     ecx
        je      .bfound
        inc     ecx
        jmp     .bn
  .bfound:
        mov     ebx, [btn_name_table+ecx*8+4]   ; mask
        call    get_tok
        call    action_code
        jc      .err
        mov     edi, eax
        call    opt_ms
        mov     ebp, eax
        cmp     edi, 1
        je      .bdown
        jb      .bup
        stdcall add_step, SOP_BDOWN, ebx, 0, SCRIPT_TAP_MS   ; tap = down, 120 ms, up
        stdcall add_step, SOP_BUP, ebx, 0, ebp
        jmp     .eol
  .bdown:
        stdcall add_step, SOP_BDOWN, ebx, 0, ebp
        jmp     .eol
  .bup: stdcall add_step, SOP_BUP, ebx, 0, ebp
        jmp     .eol
  .err: inc     [script_errors]
  .eol: call    get_tok                         ; ignore the rest of the line
        test    eax, eax
        jnz     .eol
        jmp     .line
  .done:
        pop     ebp edi esi ebx
        ret

; action_code: tok_buf DOWN/UP/TAP -> eax 1/0/2 (CF=1 otherwise)
action_code:
        stdcall tok_is, sz_t_down
        jne     @f
        mov     eax, 1
        clc
        ret
    @@: stdcall tok_is, sz_t_up
        jne     @f
        xor     eax, eax
        clc
        ret
    @@: stdcall tok_is, sz_t_tap
        jne     @f
        mov     eax, 2
        clc
        ret
    @@: stc
        ret

; script_step -> eax = 1 while the script owns the pad (worker)
; a (re)loaded script starts as soon as the game window is subclassed -
; at the menu or in game - and runs ONCE (no restart on game entry, no abort when
; the player leaves: one script can drive launch -> menus -> game -> menus).
; Condition steps (waitgame / waitmenu / waitbtn) end when the condition holds,
; or stop the whole script with a TIMEOUT line after their ms.
script_step:
        cmp     [script_n], 0
        je      .no
        cmp     [script_running], 0
        jne     .adv
        cmp     [script_started], 0
        jne     .no                             ; already ran once for this file
        cmp     [subclassed], 0
        je      .no
        mov     [script_started], 1
        mov     [script_idx], 0
        mov     [script_running], 1
        mov     [script_cond], 0
        call    script_reset_pad
        ccall   logf, fmt_script_start
        mov     eax, [now]
        mov     [script_end], eax
        call    apply_step
  .adv: cmp     [script_cond], 0
        je      .time
        call    script_cond_met
        test    eax, eax
        jz      .time
        mov     eax, [now]
        sub     eax, [script_cond_t0]
        ccall   logf, fmt_script_condok, [script_cond], eax
        mov     [script_cond], 0
        mov     eax, [now]
        mov     [script_end], eax
        jmp     .next
  .time:
        mov     eax, [now]
        sub     eax, [script_end]
        js      .apply                          ; now < end of current step
        cmp     [script_cond], 0
        je      .next
        ccall   logf, fmt_script_timeout, [script_cond]
        mov     [script_cond], 0
        jmp     .finished
  .next:
        inc     [script_idx]
        mov     ecx, [script_idx]
        cmp     ecx, [script_n]
        jae     .finished
        call    apply_step
        jmp     .adv
  .finished:
        mov     [script_running], 0
        call    script_reset_pad
        ccall   logf, fmt_script_done
        jmp     .no
  .apply:
        mov     eax, 1
        ret
  .no:  xor     eax, eax
        ret

; script_cond_met -> eax = 1 if the current condition step's condition holds (worker;
; reads dwords the main thread publishes: g_player, g_menu_targets, mn_req_found)
script_cond_met:
        mov     eax, [script_cond]
        cmp     eax, SOP_WAITGAME
        jne     @f
        xor     eax, eax
        cmp     [g_player], 0
        je      .r
        cmp     [g_pos], 0                      ; and placed in the world
        setne   al
        ret
    @@: cmp     eax, SOP_WAITMENU
        jne     @f
        xor     eax, eax
        cmp     [g_player], 0
        jne     .r
        cmp     [g_menu_targets], 0
        setne   al
        ret
    @@: xor     eax, eax
        mov     ecx, [mn_req_tok]
        test    ecx, ecx
        jz      .r
        cmp     ecx, [mn_req_found]
        sete    al
  .r:   ret

; apply_step: perform step [script_idx], extend script_end by its ms, log it.
apply_step:
        push    ebx esi
        mov     ebx, [script_idx]
        shl     ebx, 4
        lea     esi, [script_steps+ebx]
        mov     eax, [esi+12]
        add     [script_end], eax
        mov     eax, [esi]
        cmp     eax, SOP_STICK
        jne     @f
        movzx   eax, word [esi+4]
        movzx   ecx, word [esi+8]
        shl     ecx, 16
        or      eax, ecx
        mov     [s_lstick], eax
        jmp     .log
    @@: cmp     eax, SOP_RSTICK
        jne     @f
        movzx   eax, word [esi+4]
        movzx   ecx, word [esi+8]
        shl     ecx, 16
        or      eax, ecx
        mov     [s_rstick], eax
        jmp     .log
    @@: cmp     eax, SOP_BDOWN
        jne     @f
        mov     eax, [esi+4]
        or      [s_buttons], eax
        jmp     .log
    @@: cmp     eax, SOP_BUP
        jne     @f
        mov     eax, [esi+4]
        not     eax
        and     [s_buttons], eax
        jmp     .log
    @@: cmp     eax, SOP_RELEASE
        jne     @f
        call    script_reset_pad
        jmp     .log
    @@: cmp     eax, SOP_MOUSE
        jne     @f
        movzx   eax, word [esi+4]
        movzx   ecx, word [esi+8]
        shl     ecx, 16
        or      eax, ecx
        mov     [s_mouse_xy], eax
        mov     eax, [kr_head]
        mov     ecx, eax
        sub     ecx, [kr_tail]
        cmp     ecx, KR_COUNT
        jae     .log
        and     eax, KR_COUNT-1
        mov     dword [kr_ring+eax*4], KOP_MOUSE shl 16
        inc     [kr_head]
        jmp     .log
    @@: cmp     eax, SOP_PEEK                   ; dev: offsets for the main thread
        jne     @f
        mov     eax, [esi+4]
        mov     [s_peek_rva], eax
        movsx   eax, word [esi+8]
        mov     [s_peek_off], eax
        movsx   eax, word [esi+10]
        mov     [s_peek_off+4], eax
        mov     eax, [kr_head]
        mov     ecx, eax
        sub     ecx, [kr_tail]
        cmp     ecx, KR_COUNT
        jae     .log
        and     eax, KR_COUNT-1
        mov     dword [kr_ring+eax*4], KOP_PEEK shl 16
        inc     [kr_head]
        jmp     .log
    @@: cmp     eax, SOP_SET                    ; dev knob (main thread reads it next tick)
        jne     @f
        mov     eax, [esi+4]
        mov     ecx, [esi+8]
        cmp     eax, 100                        ; dev: set 1nn v = write UI-table
        jb      .dv                             ; slot nn (hex-free decimal index) = v, to
        sub     eax, 100                        ; replay a stuck HUD slot (e.g. 117 = 0x11)
        cmp     eax, UI_COUNT
        jae     .log
        mov     edx, [g_d2client]
        test    edx, edx
        jz      .log
pv      mov     [edx+D2C_UITABLE+eax*4], ecx
        jmp     .log
  .dv:  cmp     eax, DV_COUNT
        jae     .log
        mov     [dv_table+eax*4], ecx
        jmp     .log
    @@: cmp     eax, SOP_WAITGAME               ; condition steps
        jb      .notcond
        cmp     eax, SOP_WAITSNAP
        ja      .notcond
        mov     [script_cond], eax
        mov     ecx, [now]
        mov     [script_cond_t0], ecx
        cmp     eax, SOP_WAITBTN
        jb      .log
        xor     ecx, ecx
        cmp     eax, SOP_WAITSNAP
        sete    cl
        mov     [mn_req_mode], ecx
        mov     [mn_req_found], 0
        mov     ecx, [esi+4]
        mov     [mn_req_tok], ecx
        ccall   logf, fmt_script_waitbtn, ecx
        jmp     .log
  .notcond:
        cmp     eax, SOP_KEY
        jne     .log
        mov     eax, [kr_head]                  ; queue for the main thread
        mov     ecx, eax
        sub     ecx, [kr_tail]
        cmp     ecx, KR_COUNT
        jae     .log
        and     eax, KR_COUNT-1
        mov     ecx, [esi+8]
        shl     ecx, 16
        mov     cx, word [esi+4]
        mov     [kr_ring+eax*4], ecx
        inc     [kr_head]
  .log: mov     ecx, [script_idx]
        inc     ecx
        mov     eax, [esi]
        ccall   logf, fmt_script_step, ecx, [script_n], [sop_names+eax*4], [esi+4], [esi+8], [esi+12]
        pop     esi ebx
        ret
