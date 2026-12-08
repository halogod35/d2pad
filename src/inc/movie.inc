; movie.inc - cinematics: know when a movie plays, and skip it with the pad.
; Included into ijl11.asm's code section.
;
; HOW 1.13c PLAYS A MOVIE
;   D2Launch (intro, Blizzard logos, the Cinematics menu) and D2Client (act
;   movies, the ending) call D2gfx #10027 PlayMovie(path, flags, callback),
;   stdcall, ret 0Ch. It forwards to the video renderer's function table +38h.
;   D2DDraw (+8A90 -> loop +71F0), D2Direct3D (+6402) and D2Glide (+919E, also
;   with a glide3x wrapper such as D2DX) run their own Bink loop there:
;     PeekMessageA(&msg, 0, 0, 0, PM_REMOVE)
;       msg.message == WM_LBUTTONDOWN / WM_RBUTTONDOWN / WM_MBUTTONDOWN /
;                      WM_CHAR (any character: Esc, Space, ...)  -> end the movie
;       WM_QUIT -> end; then TranslateMessage + DispatchMessageA, next frame.
;   The test is on the message taken from the THREAD's queue. d2pad's keys
;   (vkey) go synchronously into the WndProc and never pass through that queue,
;   so 1.0.0's 'A/B/Start = Esc' never reached the movie loop. WM_KEYDOWN alone
;   is not a skip either (with a keyboard, TranslateMessage makes the WM_CHAR).
;   D2Gdi (GDI renderer, e.g. Game.exe -w here): table +38h is 'ret 4', no movie
;   at all - PlayMovie returns at once.
;
; WHAT d2pad DOES
;   movie_install (worker, first thing at start, before the game window exists):
;   D2gfx #10027 starts with 'mov eax,[D2gfx+11268]' (A1 imm32) / 'test eax,eax'.
;   The 5 bytes become 'jmp movie_hook'. movie_hook (game main thread) sets
;   mv_active, logs the start, calls the original through movie_tramp, clears
;   mv_active and logs the end (duration, skips). The bytes are checked first;
;   on a mismatch nothing is patched (logged).
;   movie_worker (worker, every pad poll, real pad or test script): while
;   mv_active, a NEW press of A, B, or Start posts WM_CHAR(VK_ESCAPE) as a THREAD
;   message (hwnd NULL) to the game's main thread. The movie loop sees WM_CHAR and
;   stops; DispatchMessage of a NULL-hwnd message does nothing, so no window
;   (menu, game, chat box) ever gets that Esc. Logged per press.
;   game_tick does nothing while mv_active (our tick still arrives: the movie
;   loop dispatches it), so no in-game action or menu key runs under a movie and a
;   button still held when the movie ends is not a new press.

; ---------------------------------------------------------------------------
; movie_install: worker, once. Sets mv_state (logged by movie_log_install).
movie_install:
        push    ebx esi
        gm_module sz_d2gfx
        mov     [mv_state], MVS_NOMODULE
        test    eax, eax
        jz      .ret
        gm_func eax, ORD_GFX_PLAYMOVIE
        mov     [mv_state], MVS_NOEXPORT
        test    eax, eax
        jz      .ret
        mov     esi, eax
        mov     [mv_func], esi
        mov     [mv_state], MVS_BADBYTES
        cmp     [pc_one_exe], 0                 ; one-exe patch (1.14d) here, 1.13 at .c113
        je      .c113_5
        ; 1.14d 4F5D90: push ebp / mov ebp,esp / mov eax,[imm32] (8 bytes, replaced:
        ; jmp + 3 nops) / test eax,eax. No branch into the first 8 bytes.
        cmp     dword [esi], 0A1EC8B55h
        jne     .ret
        cmp     word [esi+8], 0C085h
        jne     .ret
        mov     eax, [esi+4]
        mov     [mv_gaddr], eax                 ; the replayed load's address
        lea     eax, [esi+8]
        mov     [mv_resume], eax
        invoke  VirtualProtect, esi, 8, PAGE_EXECUTE_READWRITE, mv_oldprot
        jmp     .cend_5
  .c113_5:
        cmp     byte [esi], 0A1h                ; mov eax,[imm32]
        jne     .ret
        cmp     word [esi+5], 0C085h            ; test eax,eax
        jne     .ret
        mov     eax, [esi+1]
        mov     [mv_gaddr], eax                 ; the replayed load's address
        lea     eax, [esi+5]
        mov     [mv_resume], eax
        invoke  VirtualProtect, esi, 5, PAGE_EXECUTE_READWRITE, mv_oldprot
  .cend_5:
        mov     [mv_state], MVS_VPFAIL
        test    eax, eax
        jz      .ret
        mov     eax, movie_hook
        sub     eax, esi
        sub     eax, 5
        mov     [esi+1], eax                    ; nobody runs this yet (no window,
        mov     byte [esi], 0E9h                ;  no movie before the worker starts)
        cmp     [pc_one_exe], 0                 ; one-exe patch (1.14d) here, 1.13 at .c113
        je      .c113_6
        mov     byte [esi+5], 90h
        mov     word [esi+6], 9090h
        invoke  VirtualProtect, esi, 8, [mv_oldprot], mv_oldprot
        invoke  FlushInstructionCache, -1, esi, 8
        jmp     .cend_6
  .c113_6:
        invoke  VirtualProtect, esi, 5, [mv_oldprot], mv_oldprot
        invoke  FlushInstructionCache, -1, esi, 5
  .cend_6:
        mov     [mv_state], MVS_OK
  .ret: pop     esi ebx
        ret

; movie_log_install: worker, after the log is open.
movie_log_install:
        mov     eax, [mv_state]
        ccall   logf, [mv_state_fmt+eax*4], [mv_func]
        ret

; ---------------------------------------------------------------------------
; movie_hook: replaces D2gfx #10027 PlayMovie(path, flags, callback), stdcall.
; Game main thread (the only thread that plays movies).
movie_hook:
        push    ebx esi edi                     ; [esp+16] path, +20 flags, +24 callback
        mov     esi, [esp+16]
        mov     edi, mv_name
        mov     ecx, MV_NAME_LEN-1
        test    esi, esi
        jz      .z
  .c:   mov     al, [esi]
        test    al, al
        jz      .z
        mov     [edi], al
        inc     esi
        inc     edi
        dec     ecx
        jnz     .c
  .z:   mov     byte [edi], 0
        invoke  GetTickCount
        mov     [mv_start_t], eax
        mov     [mv_skips], 0
        mov     [mv_active], 1
        mov     ebx, [esp+20]
        stdcall ev, fmt_ev_movie_start, mv_name, ebx, 0, 0, 0, 0
        push    dword [esp+24]                  ; callback
        push    dword [esp+24]                  ; flags
        push    dword [esp+24]                  ; path
        call    movie_tramp
        mov     ebx, eax
        call    movie_over
        invoke  GetTickCount
        sub     eax, [mv_start_t]
        stdcall ev, fmt_ev_movie_end, mv_name, eax, [mv_skips], ebx, 0, 0
        mov     eax, ebx
        pop     edi esi ebx
        ret     0Ch
; movie_over: main thread, a movie (or the dev simulation) ended. Buttons held now
; are not new presses for the game / menu code afterwards.
movie_over:
        mov     [mv_active], 0
        mov     eax, [pad_buttons]
        mov     [m_prev_buttons], eax
        mov     [mn_prev], eax
        ret
movie_tramp:                                    ; the original first instruction(s), then +5
        cmp     [pc_one_exe], 0                 ; (1.14d: the 3 replaced ones, then +8)
        je      .cend_7
        push    ebp
        mov     ebp, esp
  .cend_7:
        mov     eax, [mv_gaddr]
        mov     eax, [eax]
        jmp     [mv_resume]

; ---------------------------------------------------------------------------
; movie_worker: worker, every pad poll (after pad_buttons is set). A new press
; of A / B / Start while a movie plays -> WM_CHAR Esc into the main thread's queue.
; The button that skipped is SWALLOWED: it is masked out of pad_buttons until it is
; released, so the game / menu code never sees that press or its release (a tick
; still queued behind the movie would otherwise take it for a new A / Start press:
; a menu click, a cast, or Start's on-release Esc menu).
; In: eax = raw buttons (real pad or test script). Out: eax = what pad_buttons gets.
movie_worker:
        push    esi
        mov     esi, eax
        mov     edx, [mv_wprev]
        mov     [mv_wprev], eax
        and     [mv_swallow], eax               ; released buttons are no longer swallowed
        cmp     [mv_active], 0
        je      .mask
        not     edx
        and     eax, edx
        and     eax, MV_SKIP_BTNS
        jz      .mask
        or      [mv_swallow], eax
        push    ebx
        mov     ebx, sz_mvb_a
        test    eax, BTN_A
        jnz     @f
        mov     ebx, sz_mvb_b
        test    eax, BTN_B
        jnz     @f
        mov     ebx, sz_mvb_start
    @@: mov     ecx, [tid_wnd]                  ; the window's thread plays the movie
        test    ecx, ecx
        jnz     @f
        mov     ecx, [tid_main]
    @@: push    ecx
        invoke  PostThreadMessageA, ecx, WM_CHAR, VK_ESCAPE, 1
        pop     ecx
        inc     [mv_skips]
        ccall   logf, fmt_movie_skip, ebx, ecx, eax, mv_name
        pop     ebx
  .mask:
        mov     eax, [mv_swallow]
        not     eax
        and     eax, esi
        pop     esi
        ret

; ---------------------------------------------------------------------------
; dev_movie(ms) - dev build, script 'movie <ms>' (main thread, menu or game).
;   1. calls D2gfx #10027 through the hook with a path that does not exist:
;      exercises movie_hook (start / end lines, arguments, return value). With
;      the GDI renderer (Game.exe -w here) the renderer's entry is 'ret 4'.
;   2. then runs the renderers' Bink message loop on its own (same PeekMessage /
;      WM_CHAR / button-down test, then TranslateMessage + DispatchMessage) for up
;      to ms with mv_active set, so the real skip path - pad or script press ->
;      worker -> PostThreadMessage -> this queue - is tested where no movie can
;      play. Logs what ended it.
if DEV
proc dev_movie uses ebx esi edi, ms
        cmp     [mv_state], MVS_OK
        jne     @f
        stdcall [mv_func], sz_dev_movie, 0, 0
        stdcall ev, fmt_ev_dmovie_ret, eax, 0, 0, 0, 0, 0
    @@: mov     esi, sz_dev_sim
        mov     edi, mv_name
    @@: lodsb
        stosb
        test    al, al
        jnz     @b
        mov     [mv_skips], 0
        mov     [mv_active], 1
        invoke  GetTickCount
        mov     ebx, eax
        stdcall ev, fmt_ev_dmovie_start, [ms], 0, 0, 0, 0, 0
  .loop:
        invoke  GetTickCount
        sub     eax, ebx
        cmp     eax, [ms]
        jae     .timeout
        invoke  PeekMessageA, dm_msg, 0, 0, 0, PM_REMOVE
        test    eax, eax
        jz      .idle
        mov     eax, [dm_msg+4]                 ; MSG.message
        cmp     eax, WM_QUIT
        je      .quit
        cmp     eax, WM_CHAR
        je      .skip
        cmp     eax, WM_LBUTTONDOWN
        je      .skip
        cmp     eax, WM_RBUTTONDOWN
        je      .skip
        cmp     eax, WM_MBUTTONDOWN
        je      .skip
        invoke  TranslateMessage, dm_msg
        invoke  DispatchMessageA, dm_msg
        jmp     .loop
  .idle:
        invoke  Sleep, 5
        jmp     .loop
  .skip:
        invoke  TranslateMessage, dm_msg
        invoke  DispatchMessageA, dm_msg
        invoke  GetTickCount
        sub     eax, ebx
        push    eax
        call    movie_over
        pop     eax
        stdcall ev, fmt_ev_dmovie_skip, eax, [dm_msg+4], [dm_msg+8], [dm_msg], [mv_skips], 0
        ret
  .quit:
        invoke  PostQuitMessage, [dm_msg+8]
  .timeout:
        invoke  GetTickCount
        sub     eax, ebx
        push    eax
        call    movie_over
        pop     eax
        stdcall ev, fmt_ev_dmovie_end, eax, [mv_skips], 0, 0, 0, 0
        ret
endp
end if
