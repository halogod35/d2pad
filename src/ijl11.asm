; ijl11.asm - proxy ijl11.dll + d2pad skeleton
;
; D2Win.dll imports ijl11.dll by ordinal (2 ijlInit, 3 ijlFree, 5 ijlWrite).
; At install time the real Intel lib is renamed ijl11o.dll and this DLL takes
; its place. Every export is a 'jmp [slot]' thunk; DllMain fills the slots from
; ijl11o.dll with GetProcAddress. Until then (or if ijl11o.dll is missing) the
; slots point at local fallbacks that return an error instead of crashing.
;
; DllMain stays minimal (loader lock): DisableThreadLibraryCalls, pin self,
; load ijl11o.dll, start one worker thread. Everything else (log file, XInput,
; polling for D2Client.dll, pad polling) happens in the worker.
;
; left stick -> walk. The worker subclasses the game window and posts
; WM_D2PAD_TICK; our WndProc runs on the game's main thread and calls
; D2CLIENT_ClickMap there (see THREADING below). Test-only scripted stick:
; d2pad_test.txt next to the DLL (see load_script).
;
; combat + hotkeys (inc\game.inc, main thread): skill slots, auto-target,
; belt, menus, weapon swap / show items, synchronous virtual keys and IAT hooks
; on D2Client's GetKeyState/GetAsyncKeyState. Test script grew button events
; (inc\script.inc). Main-thread events reach d2pad.log through ev_ring.
;
; stick clicks R3 inventory / L3 character / LT+R3 skill tree / LT+L3
; mercenary inventory; the game's own cursor is not drawn in world mode while
; the pad drives it (inc\cursor.inc: D2Client+16A90 draw patch).
;
; skill layout A = cast the LEFT skill (left click, no skill change;
; interact first), X B Y RB RT = skill hotkeys F1..F5, LT + those = F6..F10,
; LT+A reserved; aura / passive hotkeys are only selected (SkillsTxt flags);
; target lock while a cast button is held; UI navigation reaches every row of
; an expanded belt (belts.txt, pop-up) and the character screen's stat '+' buttons.
;
; automatic belt refill from inventory potions (the client's Shift+click
; packet 63h path, inc\refill.inc); LT+Select opens the game's skill picker (mini
; skill list, UI slot 03) where the pad binds F1..F10 and sets the left skill
; (inc\picker.inc).
;
; d2pad.ini (inc\cfg.inc: bindings, tuning, features,
; log level / size cap + rotation), binding-table dispatch (game.inc
; handle_buttons), release vs dev build (DEV: script engine, dev ops, scan log,
; trace, UI dump, env overrides), version string with the build date.
;
; cinematics: D2gfx PlayMovie hook (start / end log) and an A / B / Start skip that
; posts WM_CHAR Esc into the game thread's queue (inc\movie.inc); A retrieves the
; player's own corpse (interact.inc).
;
; Build:  sh src/build.sh [release|dev]   (fasm 1.73, INCLUDE = _tools/fasm/INCLUDE)

format PE GUI 4.0 DLL at 5F000000h      ; any free base; .reloc makes it movable
entry DllMain

include 'win32a.inc'
include 'inc/d2pad.inc'

; ===========================================================================
section '.text' code readable executable
        pv_area                         ; assembly-time list of patch-value sites
text_start:                             ; .text bounds for pt_apply (VirtualProtect)

; --- export thunks (exported by ordinal 1..6, same names as the original) ---
ijlGetLibVersion:  jmp [slots+0*4]
ijlInit:           jmp [slots+1*4]
ijlFree:           jmp [slots+2*4]
ijlRead:           jmp [slots+3*4]
ijlWrite:          jmp [slots+4*4]
ijlErrorStr:       jmp [slots+5*4]

; --- fallbacks used while ijl11o.dll is not available (stdcall, same arg sizes)
fb_GetLibVersion:  mov  eax, fb_version
                   ret
fb_ret4:           mov  eax, IJL_EXCEPTION_DETECTED     ; ijlInit / ijlFree
                   ret  4
fb_ret8:           mov  eax, IJL_EXCEPTION_DETECTED     ; ijlRead / ijlWrite
                   ret  8
fb_ErrorStr:       mov  eax, sz_fb_err
                   ret  4

; ---------------------------------------------------------------------------
proc DllMain hinst, reason, reserved
        cmp     [reason], DLL_PROCESS_ATTACH
        je      .attach
        cmp     [reason], DLL_PROCESS_DETACH
        jne     .done
        ; never wait here (loader lock). At process exit the worker is
        ; already gone (ExitProcess kills the other threads before DETACH); the
        ; flag only matters for an unexpected unload. Nothing is freed or joined.
        mov     [stop_flag], 1          ; worker exits at its next poll
        jmp     .done

  .attach:
        push    ebx esi
        mov     eax, [hinst]
        mov     [hSelf], eax
        invoke  DisableThreadLibraryCalls, eax
        ; Pin ourselves: the worker thread must never outlive our code.
        invoke  GetModuleHandleExA, GET_MODULE_HANDLE_EX_FLAG_PIN or GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, DllMain, pin_tmp

        ; Load "<our dir>\ijl11o.dll", falling back to the normal search order.
        stdcall path_next_to_self, orig_path, sz_orig
        invoke  LoadLibraryA, orig_path
        test    eax, eax
        jnz     @f
        invoke  LoadLibraryA, sz_orig
    @@: mov     [hOrig], eax
        test    eax, eax
        jz      .start_worker

        ; Resolve the six functions; keep the fallback for any that fail.
        xor     esi, esi
  .resolve:
        invoke  GetProcAddress, [hOrig], [export_names+esi*4]
        test    eax, eax
        jz      @f
        mov     [slots+esi*4], eax
    @@: inc     esi
        cmp     esi, 6
        jb      .resolve

  .start_worker:
        ; a handle to the loading thread (= the game's main thread: D2Win,
        ; which imports us, is loaded by Game.exe's WinMain). The worker exits when
        ; that thread is gone, so d2pad can never keep a crashed Game.exe alive.
        ; DuplicateHandle is a plain kernel call - fine under the loader lock.
        invoke  GetCurrentThreadId
        mov     [tid_main], eax
        invoke  GetCurrentProcess
        mov     ebx, eax
        invoke  GetCurrentThread
        invoke  DuplicateHandle, ebx, eax, ebx, h_watch, 0, FALSE, DUPLICATE_SAME_ACCESS
        test    eax, eax
        jnz     @f
        mov     [h_watch], 0
    @@: invoke  CreateThread, 0, 0, worker, 0, 0, 0
        test    eax, eax
        jz      @f
        invoke  CloseHandle, eax
    @@: pop     esi ebx
  .done:
        mov     eax, TRUE
        ret
endp

; ---------------------------------------------------------------------------
; path_next_to_self(buf, name): buf = directory of this DLL + name.
; buf must hold MAX_PATH + 16 bytes.
proc path_next_to_self uses esi edi, buf, name
        invoke  GetModuleFileNameA, [hSelf], [buf], MAX_PATH
        mov     edi, [buf]
        mov     ecx, eax                ; length
        lea     edx, [edi]              ; edx = char after last separator
        xor     esi, esi
  .scan:
        cmp     esi, ecx
        jae     .copy
        mov     al, [edi+esi]
        inc     esi
        cmp     al, '\'
        je      .sep
        cmp     al, '/'
        jne     .scan
  .sep: lea     edx, [edi+esi]
        jmp     .scan
  .copy:
        mov     esi, [name]
    @@: lodsb
        mov     [edx], al
        inc     edx
        test    al, al
        jnz     @b
        ret
endp

; ---------------------------------------------------------------------------
; logf(fmt, ...)  cdecl. Appends "YYYY-MM-DD hh:mm:ss.mmm  <text>\r\n" to
; d2pad.log. Only the worker thread logs, so static buffers are fine.
; a format that starts with the byte LV is a VERBOSE line (skipped below
; [Log] level = verbose); the file is rotated to d2pad.old.log at max_kb.
logf:
        cmp     [hLog], INVALID_HANDLE_VALUE
        je      .out
        mov     eax, [esp+4]
        cmp     byte [eax], LV
        jne     @f
        cmp     [log_level], LOGLV_VERBOSE
        jb      .out
        inc     dword [esp+4]                   ; skip the marker (our own argument slot)
    @@: push    ebx
        invoke  GetLocalTime, systime
        movzx   eax, [systime.wMilliseconds]
        push    eax
        movzx   eax, [systime.wSecond]
        push    eax
        movzx   eax, [systime.wMinute]
        push    eax
        movzx   eax, [systime.wHour]
        push    eax
        movzx   eax, [systime.wDay]
        push    eax
        movzx   eax, [systime.wMonth]
        push    eax
        movzx   eax, [systime.wYear]
        push    eax
        push    fmt_stamp
        push    line_buf
        call    [wsprintfA]
        add     esp, 9*4
        mov     ebx, eax                ; length of the timestamp prefix
        lea     eax, [esp+12]           ; va_list -> first vararg
        mov     ecx, [esp+8]            ; fmt
        call    fmt_expand              ; patch text escapes (patchval.inc)
        lea     edx, [line_buf+ebx]
        invoke  wvsprintfA, edx, ecx, eax   ; writes at most 1024 bytes
        add     ebx, eax
        mov     word [line_buf+ebx], 0A0Dh  ; "\r\n"
        add     ebx, 2
        invoke  WriteFile, [hLog], line_buf, ebx, log_written, 0
        add     [log_bytes], ebx
        mov     eax, [log_bytes]
        cmp     eax, [log_cap]
        jb      @f
        call    log_rotate                      ; (logs one line itself, below the cap)
    @@: pop     ebx
  .out: ret

; fmt_expand: ecx = log format -> ecx = the same format, or fmt_xbuf holding it with
; the patch escapes expanded (patch_tab.inc / patchval.inc): 10h + k = text k of the
; running patch ('D2Client' / 'Game.exe' ...), 1Fh id n = patch value id as n hex
; digits. Before a patch is selected the texts read '?'. Keeps eax, edx.
; Only the format is expanded: a %s argument with escapes goes through
; fmt_expand_to first (edi = another FMT_XBUF_SIZE buffer, e.g. arg_xbuf).
; Worker thread only (static buffers).
fmt_expand:
        push    edi
        mov     edi, fmt_xbuf
        call    fmt_expand_to
        pop     edi
        ret
; fmt_expand_to: ecx = text, edi = buffer -> ecx = the text, or the buffer holding it
; expanded. Keeps eax, edx, esi, edi.
fmt_expand_to:
        push    eax edx esi edi
        push    edi                             ; [esp] = the buffer
        mov     esi, ecx
  .scan:
        mov     al, [esi]
        inc     esi
        test    al, al
        jz      .r
        cmp     al, 10h
        jb      .scan
        cmp     al, 1Fh
        ja      .scan
        mov     esi, ecx                        ; escapes present: copy + expand
        mov     edi, [esp]
  .c:   lodsb
        cmp     al, 10h
        jb      .put
        cmp     al, 1Fh
        ja      .put
        je      .hex
        movzx   eax, al
        mov     eax, [pc_texts+(eax-10h)*4]
        test    eax, eax
        jnz     .t
        mov     eax, sz_pc_qmark
  .t:   mov     dl, [eax]
        test    dl, dl
        jz      .c
        mov     [edi], dl
        inc     eax
        inc     edi
        mov     ecx, [esp]
        add     ecx, FMT_XBUF_SIZE-16
        cmp     edi, ecx
        jb      .t
        jmp     .c
  .hex: movzx   eax, byte [esi]                 ; id
        movzx   ecx, byte [esi+1]               ; digits
        add     esi, 2
        mov     edx, [pc_vals+eax*4]
        jecxz   .c
        lea     eax, [ecx*4]                    ; rol 32 - 4n: the n-digit field moves to
        neg     eax                             ; the top, each rol 4 below then brings
        add     eax, 32                         ; its next digit to bits 0..3
        xchg    eax, ecx
        rol     edx, cl
        xchg    eax, ecx
  .hd:  rol     edx, 4
        mov     eax, edx
        and     eax, 0Fh
        cmp     al, 10
        sbb     al, 69h
        das                                     ; 0..9 -> '0'..'9', 10..15 -> 'A'..'F'
        stosb
        loop    .hd
        jmp     .c
  .put: stosb
        test    al, al
        jz      .done
        mov     ecx, [esp]
        add     ecx, FMT_XBUF_SIZE-1
        cmp     edi, ecx
        jb      .c
        mov     byte [edi], 0
  .done:
        mov     ecx, [esp]
  .r:   pop     eax                             ; (the buffer)
        pop     edi esi edx eax
        ret


; ===========================================================================
; THREADING
;   worker thread : log file, XInput / test script, D2Client presence poll,
;                   window subclassing, posts WM_D2PAD_TICK, all logging.
;   game main thread (our subclassed WndProc, inside the game's own
;                   PeekMessage/DispatchMessage pump - the same place the game
;                   handles WM_LBUTTONDOWN): reads the player unit, UI table,
;                   computes the target and calls D2CLIENT_ClickMap.
;   Shared data are aligned dwords, written by one side only:
;     worker -> main : pad_lstick/pad_rstick/pad_buttons, kr_ring (vkey requests),
;                      tick_pending(=1)
;     main -> worker : g_* (player, position, counters), ev_ring (log lines),
;                      tick_pending(=0)
; ===========================================================================

; ---------------------------------------------------------------------------
; read_env_uint(name, default) -> eax: decimal env var, or default if unset/bad
; (dev build only - the release build reads d2pad.ini and nothing else)
if DEV
proc read_env_uint uses esi, name, default
        invoke  GetEnvironmentVariableA, [name], env_buf, 16
        dec     eax
        cmp     eax, 15                         ; 1..15 chars -> parse
        jae     .def
        xor     eax, eax
        mov     esi, env_buf
  .digit:
        movzx   ecx, byte [esi]
        test    ecx, ecx
        jz      .ret
        sub     ecx, '0'
        cmp     ecx, 9
        ja      .def
        imul    eax, 10
        add     eax, ecx
        inc     esi
        jmp     .digit
  .def: mov     eax, [default]
  .ret: ret
endp
end if

; ---------------------------------------------------------------------------
; Worker thread: everything that must not run under the loader lock.
proc worker uses ebx esi edi, param
        call    patch_identify                  ; first: does the game match this build?
        cmp     [patch_ok], 0
        je      @f                              ; no: never touch the game (logged below)
        call    movie_install                   ; before any movie can start
    @@:
        ; --- config: d2pad.ini [Log] -> open / rotate d2pad.log, version line ---
        call    cfg_early
        call    log_open
        ccall   logf, fmt_loaded, [pt_hdr_version], [pc_name], [hSelf], log_path
        mov     eax, sz_orig_ok
        cmp     [hOrig], 0
        jne     @f
        mov     eax, sz_orig_missing
    @@: ccall   logf, fmt_orig, [hOrig], eax
        call    patch_log
        cmp     [patch_ok], 0
        je      .exit                           ; wrong patch: the worker ends, the proxy forwards
        call    movie_log_install

        ; --- XInput: 1_4 -> 1_3 -> 9_1_0 ---
        mov     esi, xinput_names
  .try_xinput:
        mov     ebx, [esi]
        test    ebx, ebx
        jz      .no_xinput
        invoke  LoadLibraryA, ebx
        test    eax, eax
        jz      .xinput_next
        mov     edi, eax
        invoke  GetProcAddress, edi, sz_XInputGetState
        test    eax, eax
        jz      .xinput_next
        mov     [pXInputGetState], eax
        invoke  GetProcAddress, edi, sz_XInputGetCapabilities
        mov     [pXInputGetCaps], eax           ; optional
        ccall   logf, fmt_xinput, ebx, edi
        jmp     .init_rest
  .xinput_next:
        ccall   logf, fmt_xinput_fail, ebx
        add     esi, 4
        jmp     .try_xinput

  .no_xinput:  ; --- fallback: winmm joyGetPosEx (logged only, no polling yet) ---
        invoke  LoadLibraryA, sz_winmm
        test    eax, eax
        jz      .no_joy
        invoke  GetProcAddress, eax, sz_joyGetPosEx
        test    eax, eax
        jz      .no_joy
        mov     [joyinfo], JOYINFOEX_SIZE       ; dwSize
        mov     [joyinfo+4], JOY_RETURNALL      ; dwFlags
        stdcall eax, 0, joyinfo                 ; joyGetPosEx(JOYSTICKID1, &ji)
        ccall   logf, fmt_joy, eax
        jmp     .init_rest
  .no_joy:
        ccall   logf, fmt_nojoy

  .init_rest:
        ; d2pad.ini (all sections, logged), derived values, dev env overrides
        call    cfg_load
        call    cfg_apply
if DEV
        ; test script: D2PAD_SCRIPT=<full path>, else d2pad_test.txt next to the DLL
        ; (NB: Fog.dll's startup log cleanup deletes '<gamedir>\d2*.txt' files whose
        ; names do not end in a recent yymmdd date - so the fallback name is wiped at
        ; every game start; use D2PAD_SCRIPT for anything that must survive a launch.)
        invoke  GetEnvironmentVariableA, sz_script_env, script_path, MAX_PATH
        test    eax, eax
        jz      @f
        cmp     eax, MAX_PATH
        jb      .have_script_path
    @@: stdcall path_next_to_self, script_path, sz_scriptname
  .have_script_path:
        ccall   logf, fmt_script_path, script_path
        call    check_script_file               ; loads it if present
end if

  .loop:  ; --- main worker loop, ~60 Hz, runs until process exit ---
        cmp     [stop_flag], 0
        jne     .exit
        call    worker_should_quit              ; game window / main thread gone
        test    eax, eax
        jnz     .quit
        invoke  GetTickCount
        mov     [now], eax

        call    ensure_subclass

        ; D2Client presence: every 500 ms, no time limit; log load/unload.
        mov     eax, [now]
        sub     eax, [last_d2c_poll]
        cmp     eax, D2CLIENT_POLL_MS
        jb      .input
        mov     eax, [now]
        mov     [last_d2c_poll], eax
        gm_module sz_d2client
        cmp     eax, [seen_d2c]
        je      .input
        mov     [seen_d2c], eax
        test    eax, eax
        jz      .d2c_gone
        ccall   logf, fmt_d2client, eax
        jmp     .input
  .d2c_gone:
        ccall   logf, fmt_d2client_gone

  .input:
        call    poll_xinput                     ; always polled (logs real input)
if DEV
        call    check_script_file
        call    script_step                     ; eax=1: script owns the pad
        test    eax, eax
        jz      .realpad
        mov     eax, [s_lstick]
        mov     [pad_lstick], eax
        mov     eax, [s_rstick]
        mov     [pad_rstick], eax
        mov     eax, [s_buttons]
        call    movie_worker                    ; A / B / Start skip a playing movie
        mov     [pad_buttons], eax
        cmp     [xi_active], 0                  ; the player touched the pad during a script
        je      .post
        cmp     [script_warned], 0
        jne     .post
        mov     [script_warned], 1
        ccall   logf, fmt_script_interfere
        jmp     .post
  .realpad:
        mov     [script_warned], 0
end if
        mov     eax, [xi_lstick]
        mov     [pad_lstick], eax
        mov     eax, [xi_rstick]
        mov     [pad_rstick], eax
        mov     eax, [xi_buttons]
        call    movie_worker                    ; A / B / Start skip a playing movie
        mov     [pad_buttons], eax

  .post:  ; one tick in flight at most: no queue build-up during loading screens
        cmp     [subclassed], 0                 ; ticks also before D2Client loads
        je      .status                         ; (menu mode runs on the same tick)
        cmp     [tick_pending], 0
        jne     .status
        mov     [tick_pending], 1
        mov     eax, [now]
        mov     [tick_post_time], eax
        invoke  PostMessageA, [hwnd_game], WM_D2PAD_TICK, 0, 0
        test    eax, eax
        jnz     .status
        mov     [tick_pending], 0

  .status:
        call    ev_drain
        call    status_log
        invoke  Sleep, PAD_POLL_MS
        jmp     .loop

  .quit:  ; the game is going away (window destroyed, its thread ended):
        ; flush the log and end this thread, so d2pad never keeps the process alive.
        ccall   logf, fmt_worker_quit, eax
        call    ev_drain
        call    worker_last_watch
  .exit:
        xor     eax, eax
        ret
endp

; worker_last_watch (worker, after the quit line): the game WINDOW's thread is the
; game. In a normal exit Game.exe calls ExitProcess right after destroying the
; window, and this thread is simply killed. If instead that thread ENDS (crash /
; ExitThread) while the process stays up - other threads, e.g. Windows' XInput
; host thread (inputhost.dll, seen offline) or the game's own, keep it alive and
; the launcher reports 'process never exits' - end the process ourselves:
; WaitForSingleObject up to WL_WAIT_MS for the thread, then WL_GRACE_MS for a
; normal exit, then TerminateProcess with the thread's exit code (no DLL detach
; code runs: nothing can deadlock on a lock the dead thread held). Only after
; the window was subclassed, i.e. only for the window's own thread.
worker_last_watch:
        cmp     [subclassed], 0
        je      .r
        cmp     [h_watch], 0
        je      .r
        invoke  WaitForSingleObject, [h_watch], WL_WAIT_MS
        test    eax, eax
        jnz     .alive
        invoke  Sleep, WL_GRACE_MS              ; ExitProcess may still be on its way
        invoke  GetExitCodeThread, [h_watch], wl_code
        ccall   logf, fmt_worker_term, [tid_wnd], [wl_code], WL_GRACE_MS
        call    ev_drain
        invoke  GetCurrentProcess
        invoke  TerminateProcess, eax, [wl_code]
  .r:   ret
  .alive:
        ccall   logf, fmt_worker_alive, [tid_wnd], WL_WAIT_MS
        ret

; worker_should_quit (worker) -> eax = 0, or a reason string: the subclassed game
; window got WM_DESTROY/WM_NCDESTROY or no longer exists, or the watched game
; thread (the window's thread once known, before that the thread that loaded us)
; has ended. Checked every poll (~16 ms); WaitForSingleObject with timeout 0.
worker_should_quit:
        mov     eax, sz_quit_destroy
        cmp     [wnd_gone], 0
        jne     .ret
        cmp     [subclassed], 0
        je      .thr
        invoke  IsWindow, [hwnd_game]
        test    eax, eax
        mov     eax, sz_quit_nowin
        jz      .ret
  .thr: xor     eax, eax
        cmp     [h_watch], 0
        je      .ret
        invoke  WaitForSingleObject, [h_watch], 0
        test    eax, eax                        ; WAIT_OBJECT_0: the thread has ended
        mov     eax, sz_quit_thread
        jz      .ret
        xor     eax, eax
  .ret: ret

; ---------------------------------------------------------------------------
; ensure_subclass: once the game window exists, subclass it (worker thread;
; SetWindowLong(GWL_WNDPROC) is allowed from any thread of the owning process,
; on Windows and on Wine). chain_proc is filled BEFORE the swap so our WndProc
; never sees a NULL chain target.
ensure_subclass:
        cmp     [subclassed], 0
        jne     .ret
        cmp     [subclass_failed], 0
        jne     .ret
        cmp     [pGetHwnd], 0
        jne     .have
        gm_module sz_d2gfx
        test    eax, eax
        jz      .ret
        gm_func eax, ORD_GFX_GETHWND
        test    eax, eax
        jz      .ret
        mov     [pGetHwnd], eax
  .have:
        call    [pGetHwnd]
        test    eax, eax
        jz      .ret
if DEV  ; D2PAD_SUBCLASS_DELAY_MS: subclass n ms after the window appears (lets a
        ; renderer wrapper such as D2DX subclass first, below us: the Linux order)
        cmp     [sc_delay_init], 0
        jne     .scd
        mov     [sc_delay_init], 1
        push    eax
        stdcall read_env_uint, sz_scdelay_env, 0
        mov     [sc_delay], eax
        mov     ecx, [now]
        mov     [sc_first], ecx
        test    eax, eax
        jz      @f
        ccall   logf, fmt_scdelay, eax
    @@: pop     eax
  .scd: mov     ecx, [now]
        sub     ecx, [sc_first]
        cmp     ecx, [sc_delay]
        jb      .ret
end if
        mov     [hwnd_game], eax
        invoke  GetWindowLongA, eax, GWL_WNDPROC
        test    eax, eax
        jz      .fail
        mov     [chain_proc], eax
        mov     [m_mouse_proc], eax
        invoke  SetWindowLongA, [hwnd_game], GWL_WNDPROC, d2pad_wndproc
        test    eax, eax
        jz      .fail
        mov     [chain_proc], eax
        mov     [m_mouse_proc], eax
        mov     [subclassed], 1
        ccall   logf, fmt_subclass, [hwnd_game], eax
        call    mp_select                       ; where our mouse messages go
        ; from now on watch the window's own thread (normally the same
        ; thread that loaded us; if not, switch to it).
        invoke  GetWindowThreadProcessId, [hwnd_game], 0
        mov     [tid_wnd], eax
        cmp     eax, [tid_main]
        je      .same
        invoke  OpenThread, SYNCHRONIZE, FALSE, [tid_wnd]
        test    eax, eax
        jz      .same
        xchg    eax, [h_watch]
        test    eax, eax
        jz      .same
        invoke  CloseHandle, eax
  .same:
        ccall   logf, fmt_watch, [tid_wnd], [tid_main], [h_watch]
  .ret: ret
  .fail:
        mov     [subclass_failed], 1
        invoke  GetLastError
        ccall   logf, fmt_subclass_fail, [hwnd_game], eax
        ret

; ---------------------------------------------------------------------------
; Our window procedure (game main thread).
proc d2pad_wndproc hwnd, msg, wparam, lparam
        cmp     [msg], WM_D2PAD_TICK
        jne     .sc
        call    game_tick
        mov     [tick_pending], 0               ; after the tick: next one may be posted
        xor     eax, eax
        ret
  .sc:  ; the game window is being destroyed: the worker stops (it must
        ; never keep the process alive after the game has gone)
        cmp     [msg], WM_DESTROY
        je      .gone
        cmp     [msg], WM_NCDESTROY
        jne     .sc2
  .gone:
        mov     [wnd_gone], 1
        jmp     .chain
  .sc2: ; while the game cursor is hidden (cursor.inc), keep the Windows
        ; arrow off the client area too. Anything else: the game decides.
        cmp     [msg], WM_SETCURSOR
        jne     .mm
        cmp     [m_cur_hide], 0
        je      .chain
        cmp     word [lparam], HTCLIENT
        jne     .chain
        inc     [g_setcursor_n]
        invoke  SetCursor, 0
        mov     eax, 1
        ret
  .mm:  ; our own mouse messages go straight to chain_proc, so every
        ; WM_MOUSEMOVE seen here is the real mouse. In UI mode a repeat of the last
        ; real position (Windows re-sends it on focus/timer changes) would yank the
        ; pad cursor back: drop it. A real move (new position) still wins.
        ; the same in world mode while the pad parks the cursor on the
        ; interact target; a real move with a new position is timestamped (the
        ; most recently used device owns the cursor).
        cmp     [msg], WM_MOUSEMOVE
        jne     .chain
        mov     eax, [lparam]
        cmp     eax, [m_real_mm]
        mov     [m_real_mm], eax
        jne     .realmove
        cmp     [m_ui_active], 0
        jne     .drop
        cmp     [m_park_active], 0
        je      .chain
  .drop:
        inc     [g_mm_dropped]
        xor     eax, eax
        ret
  .chain:
        invoke  CallWindowProcA, [chain_proc], [hwnd], [msg], [wparam], [lparam]
        ret
  .realmove:   ; a move onto the game's own cursor position is an echo of our
        ; parking (e.g. a clamp / SetCursorPos inside the game), not the player
        call    xf_game                         ; client -> game pixels (scaled window)
        mov     ecx, [m_base]
        test    ecx, ecx
        jz      @f
        movzx   edx, ax
pv      cmp     edx, [ecx+D2C_MOUSEX]
        jne     @f
        shr     eax, 16
pv      cmp     eax, [ecx+D2C_MOUSEY]
        je      .chain
    @@: invoke  GetTickCount
        mov     [m_real_mouse_t], eax
        jmp     .chain
endp

include 'inc/game.inc'
include 'inc/ui.inc'
include 'inc/interact.inc'
include 'inc/menu.inc'                  ; out-of-game menus
include 'inc/cursor.inc'                ; hidden game cursor, merc panel
include 'inc/refill.inc'                ; automatic belt refill
include 'inc/items.inc'                 ; town_portal, merc_belt_1..4
include 'inc/picker.inc'                ; skill-assignment picker
include 'inc/mappan.inc'                ; Select + right stick pans the automap
include 'inc/cfg.inc'                   ; d2pad.ini, log level / rotation
include 'inc/movie.inc'                 ; cinematics: start / end log, pad skip
include 'inc/xform.inc'                 ; scaled windows (D2DX): game -> client mouse points
include 'inc/patch.inc'                 ; runtime check: does the game match this build's patch?

; ---------------------------------------------------------------------------
; poll_xinput: worker. Writes xi_* (0 when no pad). Change-only log.
proc poll_xinput uses ebx esi
        xor     eax, eax
        mov     [xi_lstick], eax
        mov     [xi_rstick], eax
        mov     [xi_buttons], eax
        mov     [xi_active], eax
        cmp     [pXInputGetState], 0
        je      .ret
        cmp     [was_connected], 1
        je      .do                             ; connected: every loop (~60 Hz)
        mov     eax, [now]                      ; absent/unknown: once per second
        sub     eax, [last_pad_poll]
        cmp     eax, PAD_ABSENT_POLL_MS
        jb      .ret
  .do:  mov     eax, [now]
        mov     [last_pad_poll], eax
        stdcall [pXInputGetState], 0, xstate
        xor     ecx, ecx
        test    eax, eax                        ; ERROR_SUCCESS = connected
        setz    cl
        cmp     ecx, [was_connected]
        je      .same_conn
        mov     [was_connected], ecx
        mov     [last_sig], -1                  ; force a state line after connect
        test    ecx, ecx
        jz      .disconnected
        ccall   logf, fmt_connected
        call    log_caps
        jmp     .same_conn
  .disconnected:
        ccall   logf, fmt_disconnected, eax
  .same_conn:
        cmp     [was_connected], 0
        je      .ret

        ; signature = buttons | LT>30 <<16 | RT>30 <<17 | stick zones <<18..25
        movzx   ebx, word [xstate+XS_BUTTONS]
        cmp     byte [xstate+XS_LT], TRIGGER_THRESHOLD
        jbe     @f
        or      ebx, 1 shl 16
    @@: cmp     byte [xstate+XS_RT], TRIGGER_THRESHOLD
        jbe     @f
        or      ebx, 1 shl 17
    @@: xor     esi, esi                        ; axis index 0..3 (LX LY RX RY)
        mov     edx, 1 shl 18                   ; edx = "negative" bit, edx*2 = "positive"
  .axis:
        movsx   eax, word [xstate+XS_LX+esi*2]
        mov     ecx, [cfg_deadzone]             ; d2pad.ini [Movement] deadzone
        neg     ecx
        cmp     eax, ecx
        jge     @f
        or      ebx, edx
    @@: cmp     eax, [cfg_deadzone]
        jle     @f
        lea     ecx, [edx*2]
        or      ebx, ecx
    @@: shl     edx, 2
        inc     esi
        cmp     esi, 4
        jb      .axis

        cmp     ebx, [last_sig]
        je      .pack
        mov     eax, [now]                      ; rate limit: >= 100 ms between lines
        mov     ecx, eax
        sub     ecx, [last_log_tick]
        cmp     ecx, LOG_MIN_GAP_MS
        jb      .pack                           ; last_sig untouched -> logged later
        mov     [last_log_tick], eax
        mov     [last_sig], ebx
        movsx   eax, word [xstate+XS_RY]
        push    eax
        movsx   eax, word [xstate+XS_RX]
        push    eax
        movsx   eax, word [xstate+XS_LY]
        push    eax
        movsx   eax, word [xstate+XS_LX]
        push    eax
        movzx   eax, byte [xstate+XS_RT]
        push    eax
        movzx   eax, byte [xstate+XS_LT]
        push    eax
        movzx   eax, word [xstate+XS_BUTTONS]
        push    eax
        push    fmt_state
        call    logf
        add     esp, 8*4
  .pack:
        mov     [xi_active], ebx                ; non-zero = something pressed / deflected
        mov     eax, dword [xstate+XS_LX]       ; LX low word, LY high word
        mov     [xi_lstick], eax
        mov     eax, dword [xstate+XS_RX]
        mov     [xi_rstick], eax
        movzx   eax, word [xstate+XS_BUTTONS]
        cmp     byte [xstate+XS_LT], TRIGGER_THRESHOLD
        jbe     @f
        or      eax, BTN_LT
    @@: cmp     byte [xstate+XS_RT], TRIGGER_THRESHOLD
        jbe     @f
        or      eax, BTN_RT
    @@: mov     [xi_buttons], eax
  .ret: ret
endp

; log_caps: XInputGetCapabilities(0, 0, &caps) once per connect (worker).
log_caps:
        cmp     [pXInputGetCaps], 0
        je      .ret
        stdcall [pXInputGetCaps], 0, 0, xcaps
        test    eax, eax
        jnz     .err
        movzx   eax, word [xcaps+XC_VIB_R]
        push    eax
        movzx   eax, word [xcaps+XC_VIB_L]
        push    eax
        movsx   eax, word [xcaps+XC_RY]
        push    eax
        movsx   eax, word [xcaps+XC_RX]
        push    eax
        movsx   eax, word [xcaps+XC_LY]
        push    eax
        movsx   eax, word [xcaps+XC_LX]
        push    eax
        movzx   eax, byte [xcaps+XC_RT]
        push    eax
        movzx   eax, byte [xcaps+XC_LT]
        push    eax
        movzx   eax, word [xcaps+XC_BUTTONS]
        push    eax
        movzx   eax, word [xcaps+XC_FLAGS]
        push    eax
        movzx   eax, byte [xcaps+XC_SUBTYPE]
        push    eax
        movzx   eax, byte [xcaps+XC_TYPE]
        push    eax
        push    fmt_caps
        call    logf
        add     esp, 13*4
  .ret: ret
  .err: ccall   logf, fmt_caps_err, eax
        ret

if DEV
include 'inc/script.inc'                ; dev build only (D2PAD_SCRIPT test engine)
end if

; ---------------------------------------------------------------------------
; ev_drain (worker): format the main thread's queued events into d2pad.log.
ev_drain:
        push    esi
  .next:
        mov     eax, [ev_tail]
        cmp     eax, [ev_head]
        je      .done
        and     eax, EV_COUNT-1
        shl     eax, 5
        lea     esi, [ev_ring+eax]
        push    dword [esi+24] dword [esi+20] dword [esi+16] dword [esi+12] dword [esi+8] dword [esi+4] dword [esi]
        call    logf
        add     esp, 7*4
        inc     [ev_tail]
        jmp     .next
  .done:
        mov     eax, [ev_dropped]
        cmp     eax, [log_dropped]
        je      @f
        mov     [log_dropped], eax
        ccall   logf, fmt_ev_dropped, eax
    @@: pop     esi
        ret

; ---------------------------------------------------------------------------
; status_log (worker, every status_ms): player enter/leave, position while it
; changes, UI pause, version mismatch, stalled ticks; player state,
; hotkey table, hook statistics, tick/click rates.
status_log:
        mov     eax, [now]
        sub     eax, [last_status]
        cmp     eax, [status_ms]
        jb      .out
        push    ebx esi edi
        call    .body
        pop     edi esi ebx
  .out: ret
  .body:
        mov     eax, [now]
        mov     [last_status], eax
        call    summary_log                     ; once a minute in game

        mov     eax, [g_badver]
        cmp     eax, [log_badver]
        je      @f
        mov     [log_badver], eax
        ccall   logf, fmt_badver, eax
    @@:
        mov     eax, [g_player]
        cmp     eax, [log_player]
        je      .pos
        mov     [log_player], eax
        test    eax, eax
        jz      .left
        mov     ecx, [eax+UNIT_ID]
        ccall   logf, fmt_player_in, eax, ecx, [g_d2client]
        mov     [log_pos], -1                   ; always log the first position
        mov     [log_hk_sum], -1
        mov     [log_state_sum], -1
        jmp     .pos
  .left:
        ccall   logf, fmt_player_out
  .pos:
        cmp     [g_player], 0
        je      .ui
        mov     eax, [g_pos]
        cmp     eax, [log_pos]
        jne     .logpos
        mov     eax, [g_clicks]
        cmp     eax, [log_clicks]
        je      .state
  .logpos:
        mov     eax, [g_pos]
        mov     [log_pos], eax
        mov     eax, [g_clicks]
        mov     [log_clicks], eax
        movsx   eax, word [pad_lstick+2]
        movsx   ecx, word [pad_lstick]
        mov     edx, [g_pos]
        shr     edx, 16
        movzx   ebx, word [g_pos]
        push    [g_ui_block] [g_level] [g_move_err] [g_ticks] [g_sy] [g_sx] [g_ty] [g_tx] [g_busy] [g_stops] [g_starts] [g_clicks] eax ecx edx ebx
        push    fmt_pos
        call    logf
        add     esp, 17*4
  .state:  ; hp / hand skills / town / stand-still / show-items: log on change
        mov     eax, [g_hp]
        imul    eax, 31
        add     eax, [g_mana]
        imul    eax, 31
        add     eax, [g_lskill]
        imul    eax, 31
        add     eax, [g_rskill]
        imul    eax, 31
        add     eax, [g_town]
        imul    eax, 31
        add     eax, [g_standstill]
        imul    eax, 31
        add     eax, [g_altdown]
        imul    eax, 31
        add     eax, [g_maxhp]
        imul    eax, 31
        add     eax, [g_gold]
        cmp     eax, [log_state_sum]
        je      .hk
        mov     [log_state_sum], eax
        ccall   logf, fmt_state2, [g_hp], [g_maxhp], [g_mana], [g_lskill], [g_rskill], [g_town], [g_standstill], [g_altdown], [g_gold]
  .hk:  mov     eax, [g_hk_sum]
        cmp     eax, [log_hk_sum]
        je      .rate
        mov     [log_hk_sum], eax
        xor     esi, esi                        ; two lines of 8 hotkeys
  .hkline:
        mov     edi, 7
  .hkpush:
        lea     ecx, [esi+edi]
        mov     eax, 'R'
        cmp     [g_hk_left+ecx*4], 0
        je      @f
        mov     eax, 'L'
    @@: push    eax
        push    dword [g_hk_skill+ecx*4]
        dec     edi
        jns     .hkpush
        lea     eax, [esi+8]
        push    eax
        lea     eax, [esi+1]
        push    eax
        push    fmt_hotkeys
        call    logf
        add     esp, 19*4
        add     esi, 8
        cmp     esi, 16
        jb      .hkline
  .rate:   ; per-second tick/click rate, only while something is being clicked
        mov     eax, [g_r_seq]
        cmp     eax, [log_r_seq]
        je      .hooks
        mov     [log_r_seq], eax
        mov     eax, [g_r_clicks]
        or      eax, [g_r_busy]
        jz      .hooks
        ccall   logf, fmt_rate, [g_r_ticks], [g_r_clicks], [g_r_busy], [g_r_maxgap]
  .hooks:  ; when a virtual key was answered, else once a minute
        mov     eax, [now]
        sub     eax, [log_hook_time]
        mov     ecx, [hk_hits]
        cmp     ecx, [log_hook_sum]
        je      @f
        cmp     eax, 1000
        jae     .hooklog
    @@: cmp     eax, 60000
        jb      .ui
  .hooklog:
        mov     eax, [now]
        mov     [log_hook_time], eax
        mov     eax, [hk_hits]
        mov     [log_hook_sum], eax
        ccall   logf, fmt_hookstats, [hk_calls_gks], [hk_calls_gaks], [hk_hits], [g_scan_n]
  .ui:
        mov     eax, [g_ui_block]
        cmp     eax, [log_ui]
        je      .stall
        mov     [log_ui], eax
        test    eax, eax
        jz      .ui_clear
        ccall   logf, fmt_ui_block, eax
        jmp     .stall
  .ui_clear:
        ccall   logf, fmt_ui_clear
  .stall:
        cmp     [tick_pending], 0
        je      .nostall
        mov     eax, [now]
        sub     eax, [tick_post_time]
        cmp     eax, TICK_STALL_MS
        jb      .ret
        cmp     [stall_logged], 0
        jne     .ret
        mov     [stall_logged], 1
        ccall   logf, fmt_stall, eax
        ret
  .nostall:
        cmp     [stall_logged], 0
        je      .ret
        mov     [stall_logged], 0
        ccall   logf, fmt_stall_end
  .ret: ret

; summary_log (worker, from status_log): normal-level heartbeat - one line
; per SUMMARY_MS while a player is in game: area, hp, mana, gold and the counters
; of the last minute (ticks, map clicks, target locks, belt refills), log size.
summary_log:
        mov     eax, [now]
        sub     eax, [last_summary]
        cmp     eax, SUMMARY_MS
        jb      .r
        mov     eax, [now]
        mov     [last_summary], eax
        cmp     [g_player], 0
        je      .base
        mov     eax, [log_bytes]
        shr     eax, 10
        push    eax [g_ui_block]
        mov     eax, [g_rf_sends]
        sub     eax, [sum_refills0]
        push    eax
        mov     eax, [g_locks]
        sub     eax, [sum_locks0]
        push    eax
        mov     eax, [g_clicks]
        sub     eax, [sum_clicks0]
        push    eax
        mov     eax, [g_ticks]
        sub     eax, [sum_ticks0]
        push    eax
        push    [g_gold] [g_mana] [g_maxhp] [g_hp] [g_level] fmt_summary
        call    logf
        add     esp, 12*4
  .base:
        mov     eax, [g_ticks]
        mov     [sum_ticks0], eax
        mov     eax, [g_clicks]
        mov     [sum_clicks0], eax
        mov     eax, [g_locks]
        mov     [sum_locks0], eax
        mov     eax, [g_rf_sends]
        mov     [sum_refills0], eax
  .r:   ret
text_end:

; ===========================================================================
section '.data' data readable writeable

; Thunk targets, ordinal order. Start at the fallbacks; DllMain overwrites.
slots         dd fb_GetLibVersion, fb_ret4, fb_ret4, fb_ret8, fb_ret8, fb_ErrorStr
export_names  dd n1, n2, n3, n4, n5, n6

; Returned by the ijlGetLibVersion fallback (same layout as IJLibVersion).
fb_version    dd 0, 0, 0, sz_fb_name, sz_fb_ver, sz_fb_ver, sz_fb_ver, sz_fb_ver
sz_fb_name    db 'ijl11 proxy (d2pad)',0
sz_fb_ver     db 'ijl11o.dll missing',0
sz_fb_err     db 'ijl11 proxy: ijl11o.dll is missing',0

sz_orig       db ORIG_DLL_NAME,0
sz_logname    db LOG_FILE_NAME,0
if DEV                                  ; dev build only
sz_scriptname db SCRIPT_FILE_NAME,0
sz_repeat_env db REPEAT_ENV_NAME,0
sz_ahead_env  db AHEAD_ENV_NAME,0
sz_status_env db STATUS_ENV_NAME,0
sz_castms_env db CAST_MS_ENV_NAME,0
sz_trace_env  db TRACE_ENV_NAME,0
sz_scan_env   db SCAN_ENV_NAME,0
sz_uidump_env db UIDUMP_ENV_NAME,0
sz_scdelay_env db 'D2PAD_SUBCLASS_DELAY_MS',0
sz_mp_env     db 'D2PAD_MOUSE_PROC',0
fmt_scdelay   db 'env: D2PAD_SUBCLASS_DELAY_MS = %u: the game window is subclassed that long after it appears (dev build)',0
align 4
sc_delay_init dd 0
sc_delay      dd 0
sc_first      dd 0
end if
if DEV                                  ; dev build only
sz_script_env db 'D2PAD_SCRIPT',0
fmt_script_path db 'test script path: %s (D2PAD_SCRIPT or d2pad_test.txt next to the DLL; inactive unless the file exists)',0
fmt_script_vanished db '*** TEST SCRIPT *** WARNING: the script file disappeared during the run - continuing from the copy in memory',0
end if
sz_d2client   db DLL_D2CLIENT,0         ; 1.13 module model only (gm_module)
sz_d2common   db DLL_D2COMMON,0
sz_d2gfx      db DLL_D2GFX,0
sz_XInputGetState db 'XInputGetState',0
sz_XInputGetCapabilities db 'XInputGetCapabilities',0
sz_winmm      db 'winmm.dll',0
sz_joyGetPosEx db 'joyGetPosEx',0
xinput_names  dd sz_xi14, sz_xi13, sz_xi910, 0
sz_xi14       db 'xinput1_4.dll',0
sz_xi13       db 'xinput1_3.dll',0
sz_xi910      db 'xinput9_1_0.dll',0
sz_orig_ok      db 'loaded, exports forwarded',0
sz_orig_missing db 'MISSING - ijl exports return errors',0

fmt_stamp     db '%04u-%02u-%02u %02u:%02u:%02u.%03u  ',0
fmt_loaded    db '%s loaded: game patch %s (module %08X, log %s)',0
fmt_orig      db 'ijl11o.dll at %08X: %s',0
fmt_movie_hook_ok   db 'movie: hooked '
                    db_moviefn
                    db ' PlayMovie at %08X (start / end logged; A, B, or Start skips a playing movie)',0
fmt_movie_hook_nomod db 'movie: ', MOD_D2GFX, ' not loaded - no movie hook (%08X)',0
fmt_movie_hook_noexp db 'movie: '
                    db_moviefn
                    db ' not found - no movie hook (%08X)',0
fmt_movie_hook_bad  db 'movie: '
                    db_moviefn
                    db ' at %08X has unexpected bytes (not ', PATCH_NAME, '?) - not hooked, movies cannot be skipped with the pad',0
fmt_movie_hook_vp   db 'movie: VirtualProtect failed on '
                    db_moviefn
                    db ' at %08X - not hooked',0
mv_state_fmt  dd fmt_movie_hook_nomod, fmt_movie_hook_noexp, fmt_movie_hook_bad, fmt_movie_hook_vp, fmt_movie_hook_ok
fmt_ev_movie_start db 'movie: start %s (flags %u)',0
fmt_ev_movie_end   db 'movie: end %s after %u ms (skip requests %u, result %u)',0
fmt_movie_skip     db 'movie: skip requested via %s -> WM_CHAR Esc posted to thread %u (ok %u) [%s]',0
sz_mvb_a      db 'A',0
sz_mvb_b      db 'B',0
sz_mvb_start  db 'Start',0
fmt_xinput    db 'XInput: using %s at %08X',0
fmt_xinput_fail db 'XInput: %s not available',0
fmt_joy       db 'XInput: none; winmm joyGetPosEx found, joy 0 returned %u (polling not implemented yet)',0
fmt_nojoy     db 'XInput: none; winmm joyGetPosEx not available either',0
fmt_cfg       db 'movement: re-issue every %u ms, run look-ahead %u..%u quarter-subtiles by deflection, release = L-up stop %u quarter-subtiles ahead; deadzone %u (radial); status log every %u ms',0
fmt_cfg3      db 'ui: D-pad/left-stick snap (repeat %u/%u ms), right-stick free cursor %u px/tick',0
fmt_cfg5      db 'movement: deflection below %u%% walks (look-ahead %u quarter-subtiles), above runs',0
fmt_cfg4      db 'interact: range %u subtiles (LB + right stick: %u), combat priority when a hostile is within %u, stick pause after an interact click: state-driven (item picked up / unit gone / object activated / panel opened / player stopped / fresh stick deflection), safety cap %u ms',0
fmt_ev_stop2  db LV,'move: still moving past the stop target -> L-up again at (%u,%u) (retry %u), player 16.16 (%08X,%08X)',0
fmt_ev_stop   db LV,'move: stick released -> stop (mode %u) click at (%u,%u), player 16.16 (%08X,%08X)',0
fmt_ev_danger_on db LV,'interact: combat priority ON - hostile id %u txt %u at dist2 %u (within %u): A casts the left skill, cursor on it',0
fmt_ev_danger_off db LV,'interact: combat priority off (no hostile within %u)',0
fmt_ev_it_target db LV,'interact: target -> %s id %u mode<<16|txt %08X at (%d,%d) dist2 %u',0
fmt_ev_it_target2 db LV,'    (%s; player at (%u,%u)) %s',0
fmt_ev_it_none db LV,'interact: no target within %u subtiles',0
fmt_ev_hov_ok db LV,'interact: highlight OK - the game hovers the %s id %u, cursor parked at (%d,%d) (hit-test offset #%d, %u ticks)',0
fmt_ev_hov_fail db LV,'interact: highlight NOT confirmed for %s id %u at (%d,%d): game hover type<<16|flag %08X id %d',0
fmt_ev_hov_fail2 db LV,'    feet at (%d,%d), hit-test offset #%d, MouseX/Y (%d,%d), hover lock %u',0
fmt_ev_park_mouse db 'interact: real mouse moved (to %u,%u) - the cursor follows the mouse until the next pad input',0
fmt_ev_ia_press db LV,'interact: A -> %s id %u mode<<16|txt %08X at (%d,%d) (explicit pick %u)',0
fmt_ev_ia_click db LV,'    ClickMap type 0 (left down) at screen (%d,%d) flags 8 on unit type %u id %u (busy retries %u)',0
fmt_ev_ia_busy db 'interact: click on type %u id %u not delivered (ClickMap busy 10 ticks)',0
fmt_ev_ia_gone db LV,'interact: type %u id %u vanished before the click',0
fmt_ev_ia_combat db LV,'interact: A -> left skill (combat priority): hostile id %u txt %u within %u subtiles; %s id %u not used',0
fmt_ev_ia_none db LV,'interact: A - nothing to interact with within %u subtiles: cast the left skill',0
fmt_ev_corpse_target db 'interact: own corpse in range - id %u (%s) at (%d,%d): A retrieves it (left click on the corpse)',0
fmt_ev_corpse_press db 'interact: A -> own corpse id %u at (%d,%d): left click to retrieve the items',0
fmt_ev_corpse_done db 'interact: own corpse id %u retrieved (the unit left the game %u ms after the click)',0
fmt_ev_corpse_wait db 'interact: own corpse id %u still there %u ms after the click',0
fmt_ev_pk_ok  db LV,'interact: item id %u left the ground (picked up); gold %u -> %u',0
fmt_ev_pk_refused db 'interact: item id %u txt %u still on the ground %u ms after A while standing next to it (no room?) - not offered again for %u ms',0
fmt_ev_pk_far db LV,'interact: item id %u still on the ground but the player did not reach it (dist2 %u) - offered again',0
sz_it_facing  db 'nearest in facing direction',0
sz_it_picked  db 'picked with LB + right stick',0
sz_kt0        db 'player',0
sz_kt1        db 'monster/NPC',0
sz_kt2        db 'object',0
sz_kt3        db 'missile',0
sz_kt4        db 'item',0
sz_kt5        db 'exit/tile',0
if DEV                                  ; dev build only
sz_t_set      db 'SET',0
sz_op8        db 'set dev var (n, value)',0
end if
fmt_ev_cur_off   db 'cursor: hiding is OFF (d2pad.ini [Features] hide_cursor = 0) - ', TXT_CLIENT, ' draw code not patched',0
fmt_ev_cur_patch db 'cursor: draw patch installed at %08X (', TXT_CLIENT, '+'
                 dbhex D2C_DRAWCURSOR, 5
                 db ' DrawCursor) -> hook %08X, resumes at %08X',0
fmt_ev_cur_bad   db 'cursor: ', TXT_CLIENT, '+'
                 dbhex D2C_DRAWCURSOR, 5
                 db ' at %08X does not hold the expected bytes (%08X %08X) - NOT patched, the cursor stays visible',0
fmt_ev_cur_hidden db LV,'cursor: game cursor HIDDEN (world mode, the NPC menu alone or the Esc menu; the pad is the last input; %u draws skipped so far)',0
fmt_ev_cur_shown db LV,'cursor: game cursor SHOWN - %s (%u draws skipped so far)',0
fmt_ev_cur_os    db 'cursor: Windows cursor display count of the game thread = %d (%d during the probe); < 0 = no OS arrow over the window',0
fmt_ev_merc_none db LV,'action: LT+L3 = mercenary inventory: no hireling in the pet list (expansion %u) - the game will ignore the command',0
fmt_ev_merc_have db LV,'action: LT+L3 = mercenary inventory: hireling unit id %u',0
sz_cr_hidden  db 'hidden',0
sz_cr_off     db 'hiding off / not patched',0
sz_cr_ui      db 'UI mode (panel open)',0
sz_cr_item    db 'an item is on the cursor',0
sz_cr_nopad   db 'the pad has not been used yet',0
sz_cr_mouse   db 'the real mouse moved after the last pad input',0
cur_reason_names dd sz_cr_hidden, sz_cr_off, sz_cr_ui, sz_cr_item, sz_cr_nopad, sz_cr_mouse
fmt_cfg2      db 'combat: cast hold re-issue every %u ms, auto-target range %u subtiles, cone +-%u deg, a locked target is kept out to x%u.%02u (dist2 %u)',0
fmt_d2client  db MOD_D2CLIENT, ' at %08X',0
fmt_d2client_gone db MOD_D2CLIENT, ' unloaded',0
fmt_subclass  db 'game window %08X subclassed (previous WndProc %08X); game calls run on the main thread',0
fmt_watch     db 'worker: watching game thread %u (DLL loaded on thread %u, handle %08X): d2pad stops when it ends or the window is destroyed',0
fmt_worker_term db 'worker: the game window thread %u has ended (exit code %u) but the process is still running %u ms later - ending the process (TerminateProcess)',0
fmt_worker_alive db 'worker: the game window thread %u is still running %u ms after its window went away - d2pad stays stopped, the game decides',0
fmt_worker_quit db 'worker: stopping - %s; d2pad no longer keeps the process alive',0
sz_quit_destroy db 'game window destroyed (WM_DESTROY/WM_NCDESTROY)',0
sz_quit_nowin   db 'game window no longer exists',0
sz_quit_thread  db 'game main thread has ended',0
fmt_subclass_fail db 'game window %08X: SetWindowLongA(GWL_WNDPROC) failed, error %u - movement disabled',0
fmt_badver    db TXT_CLIENT, ' at %08X does not match ', PATCH_NAME, ' (', TXT_BADVER, ' PE timestamp + image size, code signatures) - movement disabled',0
fmt_player_in db 'player unit %08X id %u (in game, ', TXT_CLIENT, ' %08X)',0
fmt_player_out db 'player unit NULL (left game)',0
fmt_pos       db LV,'pos x=%u y=%u | stick=(%d,%d) clicks=%u starts=%u stops=%u busy=%u last target=(%d,%d) screen=(%d,%d) ticks=%u dirErr=%dmrad | area %u ui 0x%02X',0
fmt_state2    db LV,'state: hp %u/%u mana %u | left skill %d, right skill %d | town %u standstill %u showitems %u | gold %u',0
fmt_hotkeys   db 'skill hotkeys %u-%u: %d%c %d%c %d%c %d%c %d%c %d%c %d%c %d%c  (-1 = unassigned, L/R = hand)',0
fmt_rate      db LV,'rate: %u ticks/s, %u clicks/s, %u busy/s, max tick gap %u ms',0
fmt_hookstats db LV,'IAT hooks: GetKeyState %u calls, GetAsyncKeyState %u calls, %u answered virtual-down | last scan %u units',0
fmt_ui_block  db LV,'movement paused: UI panel 0x%02X open',0
fmt_ui_clear  db LV,'UI clear: movement allowed',0
fmt_stall     db 'main thread has not taken a tick for %u ms (loading screen?)',0
fmt_stall_end db 'main thread ticks resumed',0
fmt_connected db 'pad 0 connected',0
fmt_caps      db 'pad 0 caps: Type=%u SubType=%u Flags=%04X Buttons=%04X LT=%u RT=%u LX=%d LY=%d RX=%d RY=%d Vib=(%u,%u)',0
fmt_caps_err  db 'pad 0 caps: XInputGetCapabilities failed (%u)',0
fmt_disconnected db 'pad 0 disconnected (XInputGetState=%u)',0
fmt_state     db LV,'pad 0 buttons=%04X LT=%u RT=%u LS=(%d,%d) RS=(%d,%d)',0
if DEV                                  ; dev build only
fmt_script_banner  db '*** TEST SCRIPT MODE *** %s loaded: %u steps, %u parse errors. The REAL PAD IS IGNORED while it runs.',0
fmt_script_banner2 db '*** TEST SCRIPT MODE *** delete the script file to disable. Runs once (menu or game) per file load/change.',0
fmt_script_start db '*** TEST SCRIPT *** started',0
fmt_script_step  db '*** TEST SCRIPT *** step %u/%u: %s %d %d, then %u ms',0
fmt_script_done  db '*** TEST SCRIPT *** finished; real pad input resumes',0
fmt_script_abort db '*** TEST SCRIPT *** aborted (player left game)',0
fmt_script_abort2 db '*** TEST SCRIPT *** file changed: restarting',0
fmt_script_removed db '*** TEST SCRIPT *** script file removed: script mode off',0
fmt_script_interfere db '*** WARNING *** real pad input while the test script runs (user hands-on?)',0
end if
fmt_ev_dropped db 'warning: %u main-thread log events dropped (ring full)',0
; main-thread events
fmt_ev_buttons db LV,'pad: pressed %05X released %05X (held %05X)',0
fmt_ev_cmd    db LV,'action: %s -> hotkey command 0x%02X, handler %08X called on the main thread',0
fmt_ev_cmd_skip db 'action: %s (command 0x%02X) skipped: %s',0
fmt_ev_vkey   db LV,'vkey: %s vk=%02X msg=%04X lParam=%08X dispatched synchronously to the game WndProc',0
fmt_ev_hooks  db 'IAT hooks installed: [%08X] GetKeyState %08X -> %08X, [%08X] GetAsyncKeyState %08X -> %08X',0
fmt_ev_patch_fail db 'IAT patch at %08X failed: VirtualProtect error %u',0
fmt_ev_lbhold db LV,'action: show items held: holding vk %02X (the key bound to command 0x25)',0
fmt_ev_slot   db LV,'skill %s: skill %d on the %s hand -> select via command 0x%02X (hands before: L=%d R=%d)',0
fmt_ev_unassigned db LV,'skill %s: no skill assigned to that hotkey - ignored',0
fmt_ev_skillblocked db LV,'skill %s ignored: UI panel 0x%02X open / player mode %u',0
fmt_ev_cast   db LV,'cast %s: target %s world (%u,%u) unit id %d txt %u',0
fmt_ev_cast2  db LV,'    ClickMap type %u at screen (%d,%d) flags %X (holds so far %u)',0
fmt_ev_castup db LV,'cast %s released: %u hold clicks over %u ms (hands now L=%d R=%d)',0
fmt_ev_scan   db LV,'scan: id %u mode<<16|txt %08X monflags %08X owner(type<<16|id) %08X align<<16|dist2 %08X -> %s',0
fmt_ev_trace  db LV,'T %u x=%u y=%u clicks=%u stick=%08X',0
sz_down       db 'down',0
sz_up         db 'up',0
sz_left       db 'LEFT',0
sz_right      db 'RIGHT',0
; skill layout / target lock / belt / stat buttons
fmt_ev_lta    db LV,'action: LT+A is reserved (no action yet)',0
fmt_ev_aleft  db LV,'skill A = LEFT skill %d (cast with a left click; no skill command - the right skill %d stays)',0
fmt_ev_selonly db LV,'skill %s: skill %d is %s (SkillsTxt flags %08X) - selected only, no cast click',0
sz_sk_aura    db 'an aura',0
sz_sk_passive db 'passive',0
fmt_ev_skf    db LV,'skills.txt: skill %u flags %08X -> select-only bits (aura 20 / passive 10) %02X',0
fmt_ev_lock_on db LV,'target lock: ON id %u txt %u (dist2 %u) for %s (%u = chosen at the press, 0 = retarget)',0
fmt_ev_lock_lost db LV,'target lock: id %u txt %u lost (%s, dist2 %u) while %s is held - retargeting',0
fmt_ev_lock_off db LV,'target lock: OFF (id %u txt %u) - %s released',0
; normal level (low frequency): what happens when a held cast loses its target
fmt_ev_relock db 'target lock: lost id %u (%s) while %s is held -> new lock id %u txt %u (dist2 %u)',0
fmt_ev_relock_none db 'target lock: lost id %u txt %u (%s) while %s is held -> no target: idle hold (stand-still shift-click at the facing point, no walking; a monster in range is picked up at once)',0
fmt_ev_notarget db 'cast %s: no target: idle hold (stand-still shift-click at the facing point, no walking; a monster in range is picked up at once)',0
;
fmt_ev_appeared db 'cast %s: target appeared during the idle hold -> lock id %u txt %u (dist2 %u)',0
fmt_ev_cast_walkoff db LV,'cast %s: stick walk state cleared at the press (stop watch was %u) - the cast clicks own the motion, no stale stop click after it',0
fmt_ev_cast_rearm db 'cast %s: re-armed after the area change to %u (the button is still held)',0
sz_why_gone   db 'gone from the unit table',0
fmt_ev_lock_kept db LV,'target lock: KEPT id %u (dist2 %u) - the plain auto-target would now pick id %u txt %u (dist2 %u) for %s',0
sz_cl_a       db 'A (left skill)',0
sz_fk1        db 'F1',0
sz_fk2        db 'F2',0
sz_fk3        db 'F3',0
sz_fk4        db 'F4',0
sz_fk5        db 'F5',0
sz_fk6        db 'F6',0
sz_fk7        db 'F7',0
sz_fk8        db 'F8',0
sz_fk9        db 'F9',0
sz_fk10       db 'F10',0
sz_fk11       db 'F11',0
fmt_ev_belt   db 'belt: belts.txt type %u (hires %u): %u boxes = %u rows; HUD box 1 at t<<16|l %08X, top-left box at %08X',0
fmt_ev_beltpop db LV,'belt: pop-up shown %u (hover state %u, UI slot 1F %u; %u rows)',0
fmt_ev_beltopen db LV,'belt: Up from the HUD row -> pop-up opened by %s (%u rows reachable)',0
fmt_ev_beltfail db 'belt: Up from the HUD row: the pop-up did not open (%u rows, belt type %u)',0
sz_belt_hover db 'hovering the HUD row (game mouse-over)',0
sz_belt_cmd   db 'the game command 0x16 Show Belt',0
sz_showbelt   db 'belt: Up = Show Belt (pop-up)',0
sz_showbelt_off db 'belt: cursor left the belt = Show Belt again (close the pop-up we opened)',0
fmt_ev_statpts db 'ui: character screen - unspent stat points %d (the + buttons are targets while > 0)',0
sz_gated      db 'game input gate 2 (shop/stash/cube panel open - the keyboard hotkey does nothing there either)',0
sz_chatopen   db 'chat box open (the game has its hotkeys off; B or Start closes it)',0
; game keyboard mode / chat box / failsafe / pacing
gate_names    dd sz_gate0, sz_gate1, sz_gate2
sz_gate0      db 'chat box open: game hotkeys off, only WM_CHAR Esc/Enter close it',0
sz_gate1      db 'normal',0
sz_gate2      db 'shop/stash/cube panel: only some hotkeys',0
sz_gate_x     db 'unknown',0
fmt_ev_gate   db 'game input gate %u -> %u (%s); shop slot %u, chat slot %u',0
fmt_ev_chat_open db 'ui: chat box opened (not by d2pad) - B or Start closes it',0
fmt_ev_chat_ours db 'ui: chat box opened %u ms after an Enter d2pad sent (A in the NPC/Esc menu) - closed it again (WM_CHAR Esc)',0
fmt_ev_chat_btn  db 'ui: chat box open - B/Start closes it (WM_CHAR Esc)',0
fmt_ev_enter_gap db LV,'ui: A in the NPC/Esc menu ignored: only %u ms after the last Enter (an extra Enter would open the chat box)',0
fmt_ev_go_done   db 'FAILSAFE: done after %u step(s) - no panel open (game input gate %u); world mode is back',0
fmt_ev_go_fail   db 'FAILSAFE: gave up after %u steps - UI slots %08X %08X still open (chat %u, gate %u, trade state %u); d2pad STAYS in UI mode (no walking/casting). Close it with the mouse, or leave the game',0
fmt_ev_go_chat   db 'FAILSAFE step %u: chat box open - WM_CHAR Esc',0
fmt_ev_go_esc    db 'FAILSAFE step %u: Esc keypress (open UI slots %08X %08X, gate %u, trade state %u)',0
fmt_ev_go_click  db 'FAILSAFE step %u: click the close button of slot 0x%02X (%s) at (%d,%d)',0
fmt_ev_turbo1    db 'ui: %s pressed again after %u ms - ignored (repeat_min_ms %u: turbo / repeat filter; further drops are verbose-only)',0
fmt_ev_turbo     db LV,'ui: %s pressed again after %u ms - ignored (repeat_min_ms %u)',0
fmt_ev_cp_start  db LV,'shop: click sent - waiting for the game (trade state %u, cursor item %08X, gold %u)',0
fmt_ev_cp_done   db LV,'shop: click confirmed after %u ms (trade state %u, gold %u -> %u, cursor item %08X)',0
fmt_ev_cp_hold1  db 'shop: click held until the transaction completes (%u ms since the last click, trade state %u, waiting %u)',0
fmt_ev_cp_hold   db LV,'shop: click held (%u ms, trade state %u, waiting %u)',0
fmt_ev_cp_tmo    db 'shop: no answer from the game %u ms after a click (trade state %u, gold %u -> %u, cursor item %08X) - clicks allowed again',0
align 4
ui_rep_btns   dd BTN_A, BTN_X, BTN_Y, BTN_B
ui_rep_names  dd sz_rp_a, sz_rp_x, sz_rp_y, sz_rp_b
sz_rp_a       db 'A',0
sz_rp_x       db 'X',0
sz_rp_y       db 'Y',0
sz_rp_b       db 'B',0
m_gate_prev   dd -1                 ; (reset_session sets -1 again)
sz_nohandler  db 'no handler',0
sz_automap    db 'Select = automap',0
sz_inventory  db 'R3 = inventory',0                 ; stick-click map
sz_character  db 'L3 = character',0
sz_skilltree  db 'LT+R3 = skill tree',0
sz_merc       db 'LT+L3 = mercenary inventory',0
sz_swap       db 'swap_or_show_items tap = swap weapons',0
sz_selectskill db 'select skill',0
sz_belt1      db 'D-pad up = belt 1',0
sz_belt2      db 'D-pad right = belt 2',0
sz_belt3      db 'D-pad down = belt 3',0
sz_belt4      db 'D-pad left = belt 4',0
sz_kind0      db 'facing point',0
sz_kind1      db 'AUTO unit',0
sz_kind2      db 'right-stick aim point',0
sz_why_type   db 'not a monster',0
sz_why_dead   db 'dead',0
sz_why_npc    db 'npc',0
sz_why_owner  db 'player-owned',0
sz_why_ally   db 'ally',0
sz_why_select db 'not selectable',0
sz_why_range  db 'out of range',0
sz_why_cone   db 'outside cone',0
sz_why_ok     db 'CANDIDATE',0
; script tokens / names
if DEV                                  ; dev build only
sz_t_stick    db 'STICK',0
sz_t_rstick   db 'RSTICK',0
sz_t_wait     db 'WAIT',0
sz_t_release  db 'RELEASE',0
sz_t_key      db 'KEY',0
sz_t_snap     db 'SNAP',0
sz_t_diff     db 'DIFF',0
sz_t_diffb    db 'DIFFB',0
sz_t_units    db 'UNITS',0
sz_t_mouse    db 'MOUSE',0
sz_t_peek     db 'PEEK',0
sz_t_char     db 'CHAR',0
sz_op13       db 'peek (rva, offsets)',0
fmt_ev_peek   db 'dev: peek ', TXT_CLIENT, '+%X = %X; +%d -> %X; +%d -> %X',0
sz_t_movie    db 'MOVIE',0
sz_dev_movie  db 'data\local\video\d2pad-dev-test.bik',0
sz_dev_sim    db 'dev: simulated Bink loop',0
fmt_ev_dmovie_ret   db 'dev: movie: PlayMovie (hooked) returned %u',0
fmt_ev_dmovie_start db 'dev: movie: simulated Bink message loop for up to %u ms (press A, B, or Start)',0
fmt_ev_dmovie_skip  db 'dev: movie: simulated loop ENDED after %u ms by message %04X wParam %X hwnd %08X (skip requests %u)',0
fmt_ev_dmovie_end   db 'dev: movie: simulated loop ran out after %u ms, not skipped (skip requests %u)',0
dm_msg        rd 7
end if
fmt_ev_mouse  db LV,'dev: cursor placed at (%d,%d)',0
fmt_ev_hires  db LV,'data: inventory.txt record<<8|hires %04X: InvRect l %d r %d t %d b %d',0
fmt_ev_hires2 db LV,'data:     InvGrid cols|rows<<8 %04X left %d top %d right %d bottom %d',0
fmt_ev_itemdump db LV,'ui:   item grid %u txt %u loc|node<<8 %04X at col %u row %u size w<<8|h %04X',0
fmt_ev_unit   db LV,'dev: unit type %u id %u txt %u at (%d,%d) selectable %u',0
fmt_ev_unit1  db LV,'dev:     monster mode %u unitflags %08X unitflags2 %08X monstats flags %08X (npc 100, interact 200, intown 400) name str %u "%s"',0
sz_empty      db 0
fmt_ev_npc_speech db LV,'interact: B = Esc - NPC speech showing (speech flag %u, no NPC menu): ended like the keyboard Esc',0
fmt_ev_npc_skip db LV,'interact: NPC "%s" (monstats %u, id %u) is not talkable - MonStats flags %08X have no interact bit (200); game selectable %u; dist2 %u - not a target',0
fmt_ev_ms_hdr db LV,'dev: MonStats table: record size %u, row 0 at %08X - rows with the npc (100) or interact (200) flag:',0
fmt_ev_ms_row db LV,'dev:   monstats %u flags %08X name str %u "%s"',0
fmt_ev_ms_end db LV,'dev: MonStats table: %u rows',0
sz_d2lang     db DLL_D2LANG,0
fmt_ev_ia_left db LV,'interact: clicked item id %u left the ground %u ms after the click (mode %u)',0
fmt_ev_ia_pend db LV,'interact: stick pause ended after %u ms: %s (item left the ground: %d ms after the click; -1 = n/a)',0
fmt_ev_ia_pstart db LV,'interact: stick paused for the walk to %s id %u (mode %u); stick %s at the click; cap %u ms, mode %u',0
fmt_ev_mv_first db LV,'move: first stick click %u ms after the stick pause ended (%d ms after the item left the ground; -1 = n/a)',0
fmt_ev_wp_def db LV,'ui: waypoint panel opened in area %u -> act %u row %u (label %08X) at (%d,%d)',0
fmt_ev_wp_tab db LV,'ui: nav up -> waypoint act tab label %08X (the shown act) at (%d,%d)',0
fmt_ev_wp_resnap db LV,'ui: waypoint row held: the game moved the cursor while the panel opened - put back on the row %u time(s) in %u ticks (label %08X)',0
fmt_ev_wp_nolabel db 'ui: waypoint panel opened in area %u: row label %08X not found',0
sz_pe_stick   db 'stick moved again after a release (the player overrides)',0
sz_pe_panel   db 'a panel opened (stash / waypoint / NPC menu / vendor)',0
sz_pe_item    db 'the item was picked up',0
sz_pe_gone    db 'the unit is gone',0
sz_pe_obj     db 'the object was activated (mode changed)',0
sz_pe_stand   db 'the player stopped (target reached, or the click did nothing)',0
sz_pe_cap     db 'safety cap',0
sz_pe_legacy  db 'Fixed-timer pause (dev mode 0)',0
sz_st_held    db 'deflected',0
sz_st_rel     db 'released',0
fmt_ev_interact db LV,'town: A -> interact with type %u id %u txt %u at (%d,%d) (dist2 %u)',0
fmt_ev_nointeract db LV,'town: A - no NPC / object in front within range, normal skill',0
if DEV                                  ; dev build only
sz_t_down     db 'DOWN',0
sz_t_up       db 'UP',0
sz_t_tap      db 'TAP',0
sz_b_a        db 'A',0
sz_b_b        db 'B',0
sz_b_x        db 'X',0
sz_b_y        db 'Y',0
sz_b_lb       db 'LB',0
sz_b_rb       db 'RB',0
sz_b_lt       db 'LT',0
sz_b_rt       db 'RT',0
sz_b_start    db 'START',0
sz_b_back     db 'BACK',0
sz_b_select   db 'SELECT',0
sz_b_l3       db 'L3',0
sz_b_r3       db 'R3',0
sz_b_left     db 'LEFT',0
sz_b_right    db 'RIGHT',0
sz_op0        db 'stick',0
sz_op1        db 'rstick',0
sz_op2        db 'button down',0
sz_op3        db 'button up',0
sz_op4        db 'wait',0
sz_op5        db 'release all',0
sz_op6        db 'key (vk, 0 up/1 down/2 tap/3 snap/4 diff/5 units)',0
sz_op7        db 'mouse (x, y)',0
end if

; --- UI navigation strings ---
fmt_ev_uislot   db 'ui: slot 0x%02X %u -> %u (%s)',0
fmt_ev_uiignored db 'ui: slot 0x%02X (%s) is not a panel - ignored, the pad stays in world mode (logged once per game)',0
fmt_ev_lvl_first db 'level: in area %u (player unit %08X); unspent stat points %u, skill points %u',0
fmt_ev_lvl_change db 'level: area %u -> %u (player unit %08X -> %08X); unspent stat points %u, skill points %u - transient state reset',0
fmt_ev_lvl_state db 'level:   before the reset: UI mode %u, moving %u, pending interact %u, cast held %u, stop watch %u, clicks %u',0
fmt_ev_lvl_ui    db 'level:   UI slots set now: %08X %08X (only whitelisted panels take control); busy refusals so far %u',0
fmt_ev_failsafe  db 'FAILSAFE: Back + Start held 1 s (UI mode was %u, slot 0x%02X; open UI slots %08X %08X, game input gate %u, trade state %u) - d2pad state reset, closing the open panels before world mode',0
fmt_ev_uimode_on  db LV,'UI mode ON: cursor (%d,%d), screen %ux%u, hires %u, expansion %u - pad drives the cursor',0
fmt_ev_uimode_off db LV,'UI mode OFF: cursor (%d,%d) - pad drives the character again',0
fmt_ev_extmove  db LV,'ui: cursor moved by the real mouse to (%d,%d) - unsnapped',0
fmt_ev_esckey   db LV,'ui: Esc menu key %s',0
fmt_ev_echo   db LV,'ui: cursor move repeated at (%d,%d) (the merc panel tooltip follows the 2nd move)',0
fmt_ev_hire_pick db 'ui: hire list (list control %08X): A = the list''s own pick (as a click on the highlighted row) - the game hires it or asks Yes / No',0
fmt_ev_hire_bad db 'ui: hire list: the pick callback does not reference the list variable (%08X, expected %08X) - A sends Enter (logged once)',0
fmt_ev_escpark  db 'ui: Esc menu open - cursor (%d,%d) parked at (%d,%d), off the menu entries (the game selects the entry under the cursor)',0
sz_esc_up       db 'Up',0
sz_esc_down     db 'Down',0
sz_esc_enter    db 'Enter (A)',0
sz_esc_esc      db 'Esc (B)',0
fmt_ev_ci       db LV,'ui: cursor item %08X txt %u size %ux%u (origin known %u)',0
fmt_ev_ci_none  db LV,'ui: cursor item %08X put down / gone - cursor empty',0
fmt_ev_ciuse    db 'ui: identify cursor (item %08X txt %u, cursor mode %u): not a held item - targets are hovered at their centre, A uses it on the item there',0
fmt_ev_ciuse_end db LV,'ui: identify cursor ended (item %08X)',0
fmt_ev_ciuse_b  db 'ui: B = end the identify cursor (item %08X): right click on the empty inventory background',0
fmt_ev_ciuse_y  db 'ui: Y ignored - the identify cursor is up (item %08X); A identifies, B cancels',0
fmt_ev_ci_world db LV,'world: %s ignored - item %08X is on the cursor (open the inventory with R3 to place it)',0
sz_cast         db 'skill cast',0
sz_walk         db 'stick walk',0
sz_d2pad_file   db 'd2pad',0
fmt_ev_targets  db LV,'ui: %u targets (%u free cells, %u items, %u body slots, %u fixed)',0
fmt_ev_layout   db LV,'ui: grid %u at ', TXT_CLIENT, '+%05X: cols|rows<<8 %04X left %d top %d cellw|cellh<<8 %04X',0
fmt_ev_comp     db LV,'ui: body slot group %u index %u: l %d r %d t %d b %d',0
fmt_ev_rect     db LV,'ui: panel rect (UI slot 0x%02X): l %d r %d t %d b %d',0
fmt_ev_tdump    db LV,'ui:   t%u label %08X rect (%d,%d)-(%d,%d)',0
fmt_ev_nav      db LV,'ui: nav %s -> %s label %08X at (%d,%d) cursor item %08X',0
fmt_ev_navedge  db LV,'ui: nav %s: nothing further that way (label %08X)',0
fmt_ev_refuse   db LV,'ui: A refused at (%d,%d): an item is on the cursor and this is outside every panel (it would drop it)',0
fmt_ev_click    db LV,'ui: %s = %s at (%d,%d) label %08X cursor item %08X',0
sz_btn_a        db 'A',0
sz_btn_x        db 'X',0
sz_btn_y        db 'Y',0
sz_click_l      db 'left click',0
sz_click_r      db 'right click',0
sz_click_ctrl   db 'Ctrl+left click (sell)',0
sz_click_shift  db 'Shift+left click',0
fmt_ev_return   db LV,'ui: B with an item on the cursor -> returning it to (%d,%d) where it was picked up (item %08X); panel stays open',0
fmt_ev_keep     db 'ui: B with item %08X on the cursor (swapped in, no free origin) -> panel stays open: place the item first, or Back + Start closes the panel anyway',0
fmt_ev_close    db LV,'ui: B = Esc (close panel)',0
fmt_ev_tab      db LV,'ui: tab -> label %08X at (%d,%d) (tabs shown: mask %X)',0
fmt_ev_notab    db LV,'ui: tab label %08X not on screen',0
sz_ui_swap      db 'LB/RB (no tabs here) = swap weapons',0
fmt_ev_qt       db LV,'ui: Y quick-transfer item %08X -> grid %u at col %u row %u (size %ux%u)',0
fmt_ev_qt_full  db LV,'ui: Y quick-transfer item %08X: no room in grid %u for %ux%u',0
fmt_ev_qt_fail  db LV,'ui: quick-transfer failed (%s), cursor item %08X',0
fmt_ev_qt_done  db LV,'ui: quick-transfer done: item %08X now in grid %u col %u row %u',0
sz_qt_pick      db 'item did not reach the cursor',0
sz_qt_gone      db 'destination grid closed',0
sz_qt_place     db 'item still on the cursor - B returns it',0
fmt_ev_snap     db LV,'dev: snapshot %u of ', TXT_CLIENT, ' .data taken',0
fmt_ev_diff     db LV,'dev: diff ', TXT_CLIENT, '+%05X: %u / %u / %u',0
fmt_ev_diffend  db LV,'dev: diff done, %u candidates',0
sz_g0  db '-',0
sz_g1  db 'inventory',0
sz_g2  db 'stash',0
sz_g3  db 'cube',0
sz_g4  db 'vendor',0
sz_g5  db 'body',0
sz_g6  db 'merc',0
sz_g7  db 'button',0
sz_g8  db 'skill',0
sz_g9  db 'belt',0
sz_d0  db 'up',0
sz_d1  db 'right',0
sz_d2  db 'down',0
sz_d3  db 'left',0
sz_d4  db 'snap',0
; UI table slot names (BH Constants.h; indices verified in game where noted)
sz_ui00 db 'game',0
sz_ui01 db 'inventory',0
sz_ui02 db 'character',0
sz_ui03 db 'mini skill',0
sz_ui04 db 'skill tree',0
sz_ui05 db 'chat',0
sz_ui06 db 'level-up: new stats button (HUD)',0
sz_ui07 db 'level-up: new skills button (HUD)',0
sz_ui08 db 'npc menu',0
sz_ui09 db 'esc menu',0
sz_ui0A db 'automap',0
sz_ui0B db 'hotkey config',0
sz_ui0C db 'npc shop',0
sz_ui0D db 'alt / ground items',0
sz_ui0E db 'anvil',0
sz_ui0F db 'quest log',0
sz_ui10 db 'bark scroll',0
sz_ui11 db 'quest-update alert (packet 5D, HUD)',0
sz_ui12 db 'status area',0
sz_ui13 db 'esc menu ex',0
sz_ui14 db 'waypoint',0
sz_ui15 db 'mini panel bar (HUD)',0
sz_ui16 db 'party',0
sz_ui17 db 'trade',0
sz_ui18 db 'message log',0
sz_ui19 db 'stash',0
sz_ui1A db 'cube',0
sz_ui1B db '1B',0
sz_ui1C db 'inventory ex',0
sz_ui1D db 'inventory exx',0
sz_ui1E db '1E',0
sz_ui1F db 'belt',0
sz_ui20 db '20',0
sz_ui21 db 'help menu',0
sz_ui22 db 'help button (HUD)',0
sz_ui23 db 'HUD portraits (hidden by the Esc menu)',0
sz_ui24 db 'merc',0
sz_ui25 db 'scroll',0

align 4
ui_slot_names dd sz_ui00, sz_ui01, sz_ui02, sz_ui03, sz_ui04, sz_ui05, sz_ui06, sz_ui07
              dd sz_ui08, sz_ui09, sz_ui0A, sz_ui0B, sz_ui0C, sz_ui0D, sz_ui0E, sz_ui0F
              dd sz_ui10, sz_ui11, sz_ui12, sz_ui13, sz_ui14, sz_ui15, sz_ui16, sz_ui17
              dd sz_ui18, sz_ui19, sz_ui1A, sz_ui1B, sz_ui1C, sz_ui1D, sz_ui1E, sz_ui1F
              dd sz_ui20, sz_ui21, sz_ui22, sz_ui23, sz_ui24, sz_ui25
group_names   dd sz_g0, sz_g1, sz_g2, sz_g3, sz_g4, sz_g5, sz_g6, sz_g7, sz_g8, sz_g9, sz_g10
sz_g10        db 'skill picker',0
align 4
dir_names     dd sz_d0, sz_d1, sz_d2, sz_d3, sz_d4
ui_nav_mask   dd UI_NAV_LO, UI_NAV_HI
i_cursor_speed dd CURSOR_SPEED
; body-slot rects cached by D2Client +408C0 (#10701 component 0..9, in call order)
label inv_comp_rvas dword
pv            dd D2C_INV_COMPS
label merc_comp_rvas dword
pv            dd D2C_MERC_COMPS
; UI slot -> panel rect (a held item may be clicked inside these)
label panel_rects dword
pv            dd 01h, D2C_INV_RECT, 19h, D2C_BIGBANK_RECT, 1Ah, D2C_CUBE_RECT, 0Ch, D2C_STORE_RECT, 24h, D2C_MERC_RECT, -1
; tab groups: dd ui slot, current-tab RVA (0 = tracked by d2pad), db count, first value, 0, 0, dd group id
label tab_groups dword
pv            dd 04h, D2C_SKILLPAGE, 0103h + (4 shl 16), 1   ; skill tree pages 1..3
pv            dd 0Ch, D2C_STORE_TAB, 0004h + (1 shl 16), 2   ; vendor tabs 0..3 (byte)
              dd 14h, 0, 0005h, 3                           ; waypoint acts (tracked by d2pad)
              dd 0Fh, 0, 0005h, 4                           ; quest log acts (tracked by d2pad)
              dd -1
; waypoint table (levels.txt 'Waypoint' column 0..38, in panel order): the
; level number of each waypoint; acts start at index 0 / 9 / 18 / 27 / 30
wp_levels     db 1, 3, 4, 5, 6, 27, 29, 32, 35                ; act I
              db 40, 48, 42, 57, 43, 44, 52, 74, 46           ; act II
              db 75, 76, 77, 78, 79, 80, 81, 83, 101          ; act III
              db 103, 106, 107                                ; act IV
              db 109, 111, 112, 113, 115, 117, 118, 119, 129  ; act V
WP_COUNT = 39
wp_act_first  db 0, 9, 18, 27, 30, 39
act_first_lvl db 1, 40, 75, 103, 109, 0FFh                    ; first level number of each act
align 4
skill_col_off dd 131h, 0ECh, 0A7h                ; D2Client +27C50 (columns 1..3)
skill_row_off dd 1A2h, 15Eh, 11Ah, 0D6h, 91h, 4Dh ; D2Client +27CA0 (rows 1..6)
; records whose 640x480 / 800x600 data is logged once (first = player, patched at run time)
hires_recs    dd 0, 12, 8, 9, 13, 5, 6, -1
; fixed targets: db ui slot, anchor, tab group, index / dw x0, y0, x1, y1 (relative to the anchor)
; Measured on 640x480 game frames, relative to the panel origin
; (anchor 0 = right panel = player InvRect l/t from inventory.txt; 1 = left panel = that - 320).
macro fx slot, anc, grp, idx, x0, y0, x1, y1 { db slot, anc, grp, idx
                                               dw x0, y0, x1, y1 }
ui_fixed:
        fx 01h, 0, 0, 1,  20, 388,  48, 416     ; inventory: close
        fx 01h, 0, 0, 2,  85, 392, 107, 412     ; inventory: gold (drop)
        fx 01h, 0, 0, 3,  19,  24,  45,  42     ; inventory: weapon set I
        fx 01h, 0, 0, 4,  52,  24,  80,  42     ; inventory: weapon set II
        fx 19h, 1, 0, 1,  74,  22,  96,  42     ; stash: gold (withdraw)
        fx 19h, 0, 0, 3,  85, 392, 107, 412     ; inventory: gold (deposit; slot 01 stays 0 with the stash)
        fx 19h, 1, 0, 2, 272, 386, 304, 418     ; stash: close
        fx 1Ah, 1, 0, 1, 142, 259, 178, 295     ; cube: Transmute (below the grid)
        fx 1Ah, 1, 0, 2, 273, 385, 307, 418     ; cube: close
        fx 17h, 0, 0, 1,  85, 392, 107, 412     ; player trade: the inventory's gold button (gold to offer)
        fx 17h, 1, 0, 2, 222, 384, 256, 418     ; player trade: accept (check mark)
        fx 17h, 1, 0, 3, 274, 384, 308, 418     ; player trade: cancel
        fx 0Eh, 4, 0, 1, 120, 102, 210, 219     ; anvil (Imbue / Add Sockets): the item box (screen
        fx 0Eh, 4, 0, 2, 120, 225, 155, 259     ; anvil: OK (check mark; an axe while an item  pixels:
        fx 0Eh, 4, 0, 3, 176, 225, 211, 259     ; anvil: Cancel         is on it)    the same at
                                                ; 640x480 and 800x600)
        fx 24h, 1, 0, 1, 272, 384, 306, 418     ; mercenary: close
        fx 0Ch, 1, 2, 0,   4,   2,  76,  28     ; vendor tab 0
        fx 0Ch, 1, 2, 1,  82,   2, 156,  28     ; vendor tab 1
        fx 0Ch, 1, 2, 2, 162,   2, 236,  28     ; vendor tab 2
        fx 0Ch, 1, 2, 3, 242,   2, 316,  28     ; vendor tab 3
        fx 0Ch, 1, 0, 1, 114, 386, 148, 418     ; vendor button 1
        fx 0Ch, 1, 0, 2, 167, 386, 201, 418     ; vendor button 2 (repair)
        fx 0Ch, 1, 0, 3, 220, 386, 254, 418     ; vendor button 3
        fx 0Ch, 1, 0, 4, 272, 386, 306, 418     ; vendor button 4
        fx 14h, 1, 3, 0,   5,   2,  65,  28     ; waypoint act tab I
        fx 14h, 1, 3, 1,  66,   2, 126,  28     ; act II   (tabs II..V: spacing assumed, only act I reachable)
        fx 14h, 1, 3, 2, 127,   2, 187,  28     ; act III
        fx 14h, 1, 3, 3, 188,   2, 248,  28     ; act IV
        fx 14h, 1, 3, 4, 249,   2, 309,  28     ; act V
        fx 14h, 1, 0, 1,  17,  62, 300,  94     ; waypoint rows 1..9 (35 px apart)
        fx 14h, 1, 0, 2,  17,  97, 300, 129
        fx 14h, 1, 0, 3,  17, 132, 300, 164
        fx 14h, 1, 0, 4,  17, 167, 300, 199
        fx 14h, 1, 0, 5,  17, 202, 300, 234
        fx 14h, 1, 0, 6,  17, 237, 300, 269
        fx 14h, 1, 0, 7,  17, 272, 300, 304
        fx 14h, 1, 0, 8,  17, 307, 300, 339
        fx 14h, 1, 0, 9,  17, 342, 300, 374
        fx 14h, 1, 0, 10, 272, 386, 306, 418    ; waypoint: close
        fx 0Fh, 1, 4, 0,   5,   2,  65,  28     ; quest log act tab I (II..V assumed like the waypoints)
        fx 0Fh, 1, 4, 1,  66,   2, 126,  28
        fx 0Fh, 1, 4, 2, 127,   2, 187,  28
        fx 0Fh, 1, 4, 3, 188,   2, 248,  28
        fx 0Fh, 1, 4, 4, 249,   2, 309,  28
        fx 0Fh, 1, 0, 1,  27,  45,  97, 125     ; quest icons 1..6
        fx 0Fh, 1, 0, 2, 125,  45, 195, 125
        fx 0Fh, 1, 0, 3, 223,  45, 293, 125
        fx 0Fh, 1, 0, 4,  27, 140,  97, 220
        fx 0Fh, 1, 0, 5, 125, 140, 195, 220
        fx 0Fh, 1, 0, 6, 223, 140, 293, 220
        fx 0Fh, 1, 0, 7, 226, 391, 258, 423     ; quest log: replay
        fx 0Fh, 1, 0, 8, 277, 391, 309, 423     ; quest log: close
        fx 02h, 1, 0, 1, 127, 388, 159, 420     ; character: close
        fx 04h, 0, 1, 2, 233, 113, 317, 213     ; skill tree tab page 3 (top)
        fx 04h, 0, 1, 1, 233, 222, 317, 320     ; page 2
        fx 04h, 0, 1, 0, 233, 325, 317, 420     ; page 1 (bottom)
        fx 04h, 0, 0, 1, 171, 386, 203, 418     ; skill tree: close
        ; the HUD belt (all rows) is no longer a fixed entry here: ui.inc add_belt
        ; builds it from belts.txt (D2Common #10991) for the equipped belt.
        db 0FFh

; close buttons the failsafe clicks (copies of the ui_fixed rows above
; measurements). The NPC shop has no measured close button of its own: in trade
; the inventory panel (slot 01) is open too, and its close button ends the trade.
; Shop / cube / NPC menu / Esc menu otherwise rely on the Esc keypress.
go_close_tab:
        fx 19h, 1, 0, 2, 272, 386, 304, 418     ; stash: close
        fx 14h, 1, 0, 10, 272, 386, 306, 418    ; waypoint: close
        fx 0Fh, 1, 0, 8, 277, 391, 309, 423     ; quest log: close
        fx 04h, 0, 0, 1, 171, 386, 203, 418     ; skill tree: close
        fx 02h, 1, 0, 1, 127, 388, 159, 420     ; character: close
        fx 01h, 0, 0, 1,  20, 388,  48, 416     ; inventory: close (also ends a trade)
        db 0FFh

align 4
if DEV                                  ; dev build only
btn_name_table dd sz_b_a, BTN_A, sz_b_b, BTN_B, sz_b_x, BTN_X, sz_b_y, BTN_Y
               dd sz_b_lb, BTN_LB, sz_b_rb, BTN_RB, sz_b_lt, BTN_LT, sz_b_rt, BTN_RT
               dd sz_b_start, BTN_START, sz_b_back, BTN_BACK, sz_b_select, BTN_BACK
               dd sz_b_l3, BTN_L3, sz_b_r3, BTN_R3, sz_t_up, BTN_DUP, sz_t_down, BTN_DDOWN
               dd sz_b_left, BTN_DLEFT, sz_b_right, BTN_DRIGHT, 0, 0
sop_names     dd sz_op0, sz_op1, sz_op2, sz_op3, sz_op4, sz_op5, sz_op6, sz_op7, sz_op8, sz_op9, sz_op10, sz_op11, sz_op12, sz_op13
end if
it_kind_names dd sz_kt0, sz_kt1, sz_kt2, sz_kt3, sz_kt4, sz_kt5
; dev knobs (script 'set n v'); main thread reads, worker writes (dwords)
dv_table:
dv_stopmode   dd 2                  ; 2 L-up just ahead; dev: 0 L-down own subtile, 1 none, 3 L-up own, 4 L-down ahead
dv_stopq      dd 4                  ; stop click distance, quarter subtiles (1.0)
dv_amin       dd 20                 ; running look-ahead at the run threshold, quarter subtiles (5.0 = game minimum)
dv_amax       dd 28                 ; running look-ahead at full deflection (7.0; D2PAD_AHEAD x4)
dv_repeat     dd REPEAT_MS_DEFAULT  ; stick re-issue interval (D2PAD_REPEAT_MS)
dv_span       dd 6                  ; best-rounded direction searched over +1.5 subtiles
dv_irange     dd 5                  ; interact range, subtiles
dv_danger     dd 5                  ; combat priority radius, subtiles
dv_iagrace    dd IA_CAP_MS          ; safety cap of the stick pause after an interact click, ms (was a fixed 800 ms pause)
dv_walkpct    dd 50                 ; deflection below this % (past the deadzone) walks, above runs; 0 = always run
dv_wlook      dd 12                 ; walking look-ahead, quarter subtiles (3.0 = game minimum)
dv_iamode     dd 1                  ; 1 = state-driven stick pause after A; dev: 0 = fixed 800 ms (before/after measurement)
; hit-test offsets tried for the highlight, (dx, dy) pixels from the unit's feet
hover_offsets db 0,-8, 0,-16, 0,0, 0,-24, 0,-32, 0,-40, 0,-48, 0,-56, 0,-64, 0,-72
              db -8,-16, 8,-16, -8,-32, 8,-32, 0,-88, 0,-104, 0,4, -128,0
align 4
f_hyst        dd 1.3
f_pct         dd 0.01
f_256         dd 256.0
f_dirw        dd 100.0
f_big         dd 1.0e9
skill_buttons dd BTN_A, BTN_X, BTN_B, BTN_Y, BTN_RB, BTN_RT ; A = left skill, X..RT = F1..F5 (LT: F6..F10)
fkey_labels   dd sz_fk1, sz_fk2, sz_fk3, sz_fk4, sz_fk5, sz_fk6, sz_fk7, sz_fk8, sz_fk9, sz_fk10, sz_fk11
; reference skills whose SkillsTxt flags are logged once per game (0 ends):
; 98 Might (aura), 103 Thorns (aura), 130 Howl (warcry), 149 Battle Orders (warcry),
; 127 Sword Mastery (passive), 9 Critical Strike (passive), 126 Bash, 36 Fire Bolt
skf_ref_ids   dw 98, 103, 130, 149, 127, 9, 126, 36, 0
align 4
m_tl_id       dd -1                 ; target lock: locked unit id, -1 none
m_tl_alt      dd -1                 ; last other unit logged as "would have been picked"
m_tl_d2       dd ?
g_lock_kept   dd ?
m_cu_range2   dd TARGET_RANGE*TARGET_RANGE ; check_unit range (LOCK_RANGE2 during a lock check)
m_belt_type   dd -1
m_stat_pts_prev dd -1
belt_buttons  dd BTN_DUP, BTN_DRIGHT, BTN_DDOWN, BTN_DLEFT
belt_names    dd sz_belt1, sz_belt2, sz_belt3, sz_belt4
target_kind_names dd sz_kind0, sz_kind1, sz_kind2
f_half        dd 0.5
f_one         dd 1.0
f_two         dd 2.0
f_three       dd 3.0
f_four        dd 4.0
f_six         dd 6.0
f_quarter     dd 0.25
f_thousand    dd 1000.0
f_cos45       dd 0.70710678
f_inv65536    dd 0.0000152587890625
i_deadzone    dd STICK_DEADZONE
i_dzspan      dd 32767-STICK_DEADZONE
i_castmin     dd CAST_POINT_MIN
fpu_cw_ours   dw 027Fh
align 4
hLog          dd INVALID_HANDLE_VALUE
last_sig      dd -1
was_connected dd -1                 ; -1 = unknown, so the first poll always logs
log_pos       dd -1
hSelf         dd ?
hOrig         dd ?
pXInputGetState dd ?
pXInputGetCaps dd ?
stop_flag     dd ?
wnd_gone      dd ?                  ; main thread -> worker: WM_DESTROY / WM_NCDESTROY seen
h_watch       dd ?                  ; game thread handle (SYNCHRONIZE) the worker watches
tid_main      dd ?                  ; thread that loaded us (DllMain)
tid_wnd       dd ?                  ; the game window's thread
mv_state      dd ?                  ; movie.inc: MVS_*
mv_func       dd ?                  ; D2gfx #10027
mv_gaddr      dd ?                  ; address loaded by its first instruction
mv_resume     dd ?                  ; #10027 + 5
mv_oldprot    dd ?
mv_active     dd ?                  ; main thread: 1 while PlayMovie runs
mv_start_t    dd ?
mv_skips      dd ?                  ; worker: skip requests during this movie
mv_wprev      dd ?                  ; worker: buttons at the previous poll
mv_swallow    dd ?                  ; worker: skip buttons masked out until released
mv_name       rb MV_NAME_LEN
wl_code       dd ?                  ; its exit code
pin_tmp       dd ?
last_log_tick dd ?
log_written   dd ?
; worker
now           dd ?
last_d2c_poll dd ?
last_pad_poll dd ?
last_status   dd ?
seen_d2c      dd ?
pGetHwnd      dd ?
hwnd_game     dd ?
subclassed    dd ?
subclass_failed dd ?
tick_post_time dd ?
stall_logged  dd ?
repeat_ms     dd ?
ahead         dd ?
status_ms     dd ?
cast_ms       dd ?
trace_on      dd ?
scan_log      dd ?
log_player    dd ?
log_clicks    dd ?
log_ui        dd ?
log_badver    dd ?
log_dropped   dd ?
log_state_sum dd ?
log_hk_sum    dd ?
log_r_seq     dd ?
log_hook_time dd ?
log_hook_sum  dd ?
if DEV                                  ; dev build only
script_n      dd ?
script_errors dd ?
script_idx    dd ?
script_end    dd ?
script_running dd ?
script_seen_player dd ?
script_read   dd ?
script_last_check dd ?
script_warned dd ?
script_vanished dd ?
script_mtime  dd ?, ?
s_lstick      dd ?
s_rstick      dd ?
s_buttons     dd ?
end if
xi_lstick     dd ?
xi_rstick     dd ?
xi_buttons    dd ?
xi_active     dd ?
; shared (single writer each)
chain_proc    dd ?                  ; worker writes once, before subclassing
tick_pending  dd ?
pad_lstick    dd ?                  ; worker -> main: LX low word, LY high word
pad_rstick    dd ?                  ; worker -> main: RX low word, RY high word
pad_buttons   dd ?                  ; worker -> main: XInput buttons | LT<<16 | RT<<17
ev_head       dd ?                  ; main writes
ev_tail       dd ?                  ; worker writes
ev_dropped    dd ?
kr_head       dd ?                  ; worker writes
kr_tail       dd ?                  ; main writes
orig_GetKeyState dd ?               ; main writes before patching the IAT
orig_GetAsyncKeyState dd ?
hk_calls_gks  dd ?                  ; hook statistics (any thread, approximate)
hk_calls_gaks dd ?
hk_hits       dd ?
g_d2client    dd ?                  ; main -> worker (logging only)
g_player      dd ?
g_pos         dd ?
g_ui_block    dd ?
g_badver      dd ?
g_ticks       dd ?
g_clicks      dd ?
g_starts      dd ?
g_stops       dd ?
g_busy        dd ?
g_tx          dd ?
g_ty          dd ?
g_sx          dd ?
g_sy          dd ?
g_move_err    dd ?
g_hp          dd ?
g_maxhp       dd ?
g_mana        dd ?
g_lskill      dd ?
g_rskill      dd ?
g_town        dd ?
g_standstill  dd ?
g_altdown     dd ?
g_gold        dd ?
g_hk_sum      dd ?
g_scan_n      dd ?
g_r_ticks     dd ?
g_r_clicks    dd ?
g_r_busy      dd ?
g_r_maxgap    dd ?
g_r_seq       dd ?
g_hk_skill    rd 16
g_hk_left     rd 16
; main thread private
verified_base dd ?
bad_base      dd ?
hooked_base   dd ?
pMapToAbsScreen dd ?
pGetUnitStat  dd ?
pGoldLimit    dd ?
pIsTownByRoom dd ?
m_now         dd ?
m_base        dd ?
m_player      dd ?
m_path        dd ?
m_pmode       dd ?
m_entered     dd ?
m_town        dd ?
m_px          dd ?
m_py          dd ?
m_pfx         dd ?
m_pfy         dd ?
m_ui_block    dd ?
; --- UI whitelist (main thread) ---
m_ui_ign      rd 2                  ; UI slots ignored after the failsafe (bit per slot)
m_ui_ign_logged rd 2                ; non-panel slots already logged as ignored this game
m_lvl_player  dd ?
m_lvl_no      dd ?
m_lvl_old     dd ?
m_lvl_oldp    dd ?
m_lvl_sp      dd ?
m_lvl_sk      dd ?
g_level       dd ?
g_lvl_changes dd ?
m_combo_used  dd ?
m_combo_fired dd ?
m_combo_t     dd ?
m_buttons     dd ?
m_prev_buttons dd ?
m_pressed     dd ?
m_released    dd ?
m_moving      dd ?
m_last_click  dd ?
m_oldprot     dd ?
m_vk_lparam   dd ?
m_lb_down     dd ?
m_lb_time     dd ?
m_lb_holding  dd ?
m_lb_vk       dd ?
m_cast_active dd ?
m_cast_btn    dd ?
m_cast_slot   dd ?
m_cast_skill  dd ?
m_cast_cmd    dd ?
m_cast_left   dd ?
m_cast_phase  dd ?
m_cast_holds  dd ?
m_cast_t0     dd ?
m_cast_last   dd ?
m_cast_unit_id dd ?
m_cast_flags  dd ?
m_cast_type   dd ?
m_cast_label  dd ?                  ; 'A (left skill)' / 'X = F1' ... for the log
m_tl_txt      dd ?
m_tl_armed    dd ?
g_locks       dd ?
g_lock_retargets dd ?
m_tl_lost     dd ?                  ; a lock was just lost, the next pick logs "-> new lock / no target"
m_tl_lost_id  dd ?
m_tl_lost_txt dd ?
m_tl_lost_why dd ?
m_tl_idle     dd ?                  ; "no target: holding in place" logged for this hold
pBeltBoxes    dd ?
m_belt_hires  dd ?
m_belt_n      dd ?
m_belt_rows   dd ?
m_belt_open   dd ?
m_belt_open_prev dd ?
m_belt_bycmd  dd ?
m_belt_hidden dd ?
m_bp_l        dd ?
m_bp_t        dd ?
m_bp_r        dd ?
m_bp_b        dd ?
belt_buf      rd BELT_BUF_SIZE/4
m_t_unit      dd ?
m_t_x         dd ?
m_t_y         dd ?
m_t_kind      dd ?
m_face_set    dd ?
m_face_x      dd ?
m_face_y      dd ?
m_aim_active  dd ?
m_aim_x       dd ?
m_aim_y       dd ?
m_aim_mag     dd ?
m_sx          dd ?
m_sy          dd ?
m_best        dd ?
m_bestd2      dd ?
m_scan_n      dd ?
m_scan_logged dd ?
m_scan_last_log dd ?
m_cu_why      dd ?
m_cu_flags    dd ?
m_cu_align    dd ?
m_cu_d2       dd ?
m_cu_vx       dd ?
m_cu_vy       dd ?
m_ti_x        dd ?
m_ti_y        dd ?
m_best_x      dd ?
m_best_y      dd ?
m_tr_x        dd ?
m_tr_y        dd ?
m_last_tick_time dd ?
m_win_start   dd ?
m_win_ticks   dd ?
m_win_maxgap  dd ?
m_win_clicks0 dd ?
m_win_busy0   dd ?
ahead_f       dd ?
f_tx          dd ?
f_ty          dd ?
f_tmag        dd ?
f_dx          dd ?
f_dy          dd ?
f_dmin        dd ?
f_dmax        dd ?
f_cur         dd ?
f_err         dd ?
f_wx          dd ?
f_wy          dd ?
f_px          dd ?
f_py          dd ?
f_vx          dd ?
f_vy          dd ?
m_fpu_saved   dw ?
align 4
; --- UI navigation (main thread unless noted) ---
ui_dump       dd ?                  ; worker writes at start
m_real_mm     dd ?
g_mm_dropped  dd ?
g_ui_freemoves dd ?
m_ui_prev     rd UI_COUNT
m_ui_prev_ok  dd ?
m_ui_active   dd ?
m_ui_esc      dd ?
m_ui_nav_slot dd ?
; shop pacing state (main thread)
m_go_active   dd ?                  ; failsafe is closing panels
m_go_step     dd ?
m_go_t        dd ?
m_go_lo       dd ?
m_go_hi       dd ?
m_go_chat     dd ?
m_go_x        dd ?
m_go_y        dd ?
m_rel_swallow dd ?                  ; button bits whose release does nothing (chat close)
m_chat_prev   dd ?
m_enter_armed dd ?                  ; an Enter was sent at m_enter_t
m_enter_t     dd ?
m_echo        dd ?                  ; ui_move_echo pending (cursor_to)
m_echo_t      dd ?
m_hire_bad    dd ?                  ; hire list pick callback signature mismatch logged
m_rep_t       rd 4                  ; last accepted press of A X Y B (ui_turbo_filter)
m_turbo_logged dd ?
m_sp_busy     dd ?                  ; a shop/stash click is in flight
m_sp_arm      dd ?
m_sp_seen     dd ?
m_sp_logged   dd ?
m_sp_t        dd ?
m_sp_age      dd ?
m_sp_ci       dd ?
m_sp_gold     dd ?
g_turbo_drops dd ?
g_cp_held     dd ?
m_ui_mod_vk   dd ?
m_ci_warned   dd ?
m_cx          dd ?
m_cy          dd ?
m_fcx         dd ?
m_fcy         dd ?
m_tmp         dd ?
m_tmp2        dd ?                              ; dev_diff mode
m_snap        dd ?
m_nav_dir     dd ?
m_nav_next    dd ?
m_nav_from    dd ?
m_nav_dirv    dd ?
m_nav_best    dd ?
m_nav_score   dd ?
m_r_x0        dd ?
m_r_y0        dd ?
m_r_x1        dd ?
m_r_y1        dd ?
m_ci          dd ?
m_ci_prev     dd ?
m_ciu         dd ?
m_esc_parked  dd ?                  ; Esc menu open: the cursor was parked off its entries                  ; Tome/Scroll of Identify behind the identify cursor, else 0
m_ci_w        dd ?
m_ci_h        dd ?
m_origin_ok   dd ?
m_origin_x    dd ?
m_origin_y    dd ?
m_click_time  dd ?
m_click_x     dd ?
m_click_y     dd ?
m_dim_w       dd ?
m_dim_h       dd ?
pGetItemDims  dd ?
tg_n          dd ?
m_tg_n_logged dd ?
m_tg_ngrid    dd ?
m_tg_nitem    dd ?
m_tg_ncomp    dd ?
m_tg_nfixed   dd ?
tg_lay        rd TG_GRIDS
m_lay_logged  rd TG_GRIDS+2
m_ag_guard    dd ?
m_ag_x        dd ?
m_ag_y        dd ?
m_ag_w        dd ?
m_ag_h        dd ?
m_ag_x1       dd ?
m_ag_y0       dd ?
m_at_item     dd ?
m_tab_idx     rd 16
m_qt_phase    dd ?
m_qt_item     dd ?
m_qt_dest     dd ?
m_qt_c        dd ?
m_qt_r        dd ?
m_qt_w        dd ?
m_qt_h        dd ?
m_qt_t0       dd ?
m_qf_c        dd ?
m_qf_r        dd ?
m_ti_best     dd ?
; --- interact (main thread) ---
m_mv_dx       dd ?
m_stop_type   dd ?
m_mv_flags    dd ?
m_sw_active   dd ?
m_sw_t        dd ?
m_sw_x        dd ?
m_sw_y        dd ?
m_sw_lx       dd ?
m_sw_ly       dd ?
m_sw_vx       dd ?
m_sw_vy       dd ?
m_sw_n        dd ?
m_sw_tmp      dd ?
m_sw_lim2     dd ?
m_sw_cursub   dd ?
m_sw_prevsub  dd ?
m_mv_dy       dd ?
m_cu_nocone   dd ?
m_pad_t       dd ?
m_real_mouse_t dd ?
m_cur_hide    dd ?                  ; 1 = cursor_draw_hook skips the draw
m_cur_reason  dd ?                  ; last logged CR_* (-1 = none yet)
cur_cfg_hide  dd ?                  ; feature on (HIDE_CURSOR_DEFAULT / D2PAD_SHOWCURSOR)
cur_patched   dd ?
cur_flagptr   dd ?                  ; base+11C4F0
cur_resume    dd ?                  ; base+16A98
cur_oldprot   dd ?
cur_probed    dd ?
g_cur_skips   dd ?                  ; draws skipped (main thread only)
g_setcursor_n dd ?                  ; WM_SETCURSOR answered with SetCursor(NULL)
m_it_unit     dd ?
m_it_type     dd ?
m_it_id       dd ?
m_it_x        dd ?
m_it_y        dd ?
m_it_explicit dd ?
m_it_range    dd ?
m_it_ctype    dd ?
m_it_s        dd ?
m_it_best     dd ?
m_it_bests    dd ?
m_it_prevu    dd ?
m_it_prevs    dd ?
m_it_locku    dd ?
m_it_logtype  dd ?
m_it_logid    dd ?
m_sel_dx      dd ?
m_sel_dy      dd ?
m_lock_type   dd ?
m_lock_id     dd ?
m_danger_unit dd ?
m_danger_logon dd ?
m_park_active dd ?
m_park_x      dd ?
m_park_y      dd ?
m_hov_type    dd ?
m_hov_id      dd ?
m_hov_state   dd ?
m_hov_ticks   dd ?
m_hp_x        dd ?
m_hp_y        dd ?
m_hp_tx       dd ?
m_hp_ty       dd ?
m_hp_hit      dd ?
m_hp_ox       dd ?
m_hp_oy       dd ?
m_hp_ymax     dd ?
m_ia_req      dd ?
m_cp_active   dd ?                 ; own-corpse retrieval watch (interact.inc)
m_it_corpse   dd ?                 ; the interact target is the own corpse (no combat priority)
m_cp_id       dd ?
m_cp_t        dd ?
m_ia_type     dd ?
m_ia_id       dd ?
m_ia_x        dd ?
m_ia_y        dd ?
m_ia_tries    dd ?
m_ia_time     dd ?
; --- interact pause (main thread): state-driven stick pause after an interact click ---
m_ia_pause    dd ?                  ; 1 while the stick is paused for a walk-to-target
m_ia_hold     dd ?                  ; this tick: stick paused (handle_move)
m_ia_ptype    dd ?                  ; clicked unit type / id / mode at the click
m_ia_pid      dd ?
m_ia_omode    dd ?
m_ia_rel      dd ?                  ; the stick was in the deadzone at some point since the click
m_ia_stand    dd ?                  ; consecutive ticks the player stood (mode 1/5) after IA_STAND_MIN_MS
m_ia_el       dd ?
m_ia_left     dd ?                  ; clicked item left the ground ...
m_ia_left_t   dd ?                  ; ... at this time
m_ia_endt     dd ?
m_mv_measure  dd ?                  ; log the first stick click after the pause ended
m_mv_left_t   dd ?                  ; item-left time for that log (0 = none)
m_mv_left_ok  dd ?
m_wp_open     dd ?                  ; waypoint panel seen open (default cursor once per open)
m_wp_row      dd ?
m_wp_tries    dd ?
m_wp_label    dd ?
m_wp_hold     dd ?
m_wp_resnaps  dd ?
pGetLocaleText dd ?
m_name_slot   dd ?
m_npcskip     rd NPCSKIP_N
m_npcskip_next dd ?
m_npc_talk    dd ?
m_npc_talk_t  dd ?
m_speech_prev dd ?                  ; the game's speech flag last tick (0 / 1)
m_ms_p1       dd ?
m_ms_t1       dd ?
m_ms_p2       dd ?
m_ms_t2       dd ?
m_ms_fake     rb 100h
m_ms_fakedata rd 4
m_name_buf    rb 32*NAME_SLOTS
m_wp_act      dd ?
m_pk_active   dd ?
m_pk_id       dd ?
m_pk_t        dd ?
m_pk_gold     dd ?
m_skip_next   dd ?
m_skip_id     rd IT_SKIP_N
m_skip_t      rd IT_SKIP_N
m_ti_bestd2   dd ?
m_ti_type     dd ?
m_ci_was      dd ?
m_hires_logged dd ?
m_tab_tries   dd ?
m_tab_start   dd ?
m_tab_mask    dd ?
m_anv_item    dd ?                  ; the item on the anvil (slot 0Eh), 0 = none (anvil_b)
m_anv_ok      dd ?                  ; its inventory cell is known
m_anv_ox      dd ?
m_anv_oy      dd ?
m_anv_ph      dd ?                  ; B's return: 1 = box clicked, 2 = cell clicked
m_anv_t       dd ?
m_anv_rt      dd ?
m_gd_open     dd ?                  ; gold dialog (ui_gold): open as seen last tick
m_gd_bad      dd ?                  ; vtable mismatch logged
m_gd_step     dd ?                  ; step = 10^m_gd_step
m_gd_max      dd ?
m_gd_val      dd ?
m_gd_act      dd ?
m_gd_hold_t   dd ?                  ; Up / Down held since
m_gd_rx       dd ?                  ; cursor before the dialog (put back when it closes)
m_gd_ry       dd ?
m_gd_how      dd ?                  ; how it closed (log)
m_item_dump   dd ?
m_item_dump_now dd ?
m_sk_class    dd ?
m_sk_n        dd ?
m_sk_id       dd ?
pClassSkillCount dd ?
pClassSkillId dd ?
pInvRecord    dd ?
pInvRect      dd ?
pInvGrid      dd ?
m_hr_rect     rd 4
m_hr_grid     rd 6
m_trade_lay   rd 6                  ; our trade offer grid (trade_layout)
s_mouse_xy    dd ?                  ; worker -> main (script 'mouse')
s_peek_rva    dd ?                  ; worker -> main (script 'peek')
s_peek_off    rd 2
snap_mem      dd ?
tg_occ        rb TG_GRIDS*256
tg_buf        rd MAX_TARGETS*TG_SIZE/4

align 8
q_tmp         dq ?
systime       SYSTEMTIME
include 'inc/menu_data.inc'               ; menus data (end of .data)
include 'inc/picker_data.inc'               ; refill / picker data
include 'inc/cfg_data.inc'                ; config data
include 'inc/feature_data.inc'               ; shop prompt data
include 'inc/patch_data.inc'                 ; runtime patch check data
xstate        rb XINPUT_STATE_SIZE
xcaps         rb XINPUT_CAPS_SIZE
joyinfo       rd JOYINFOEX_SIZE/4
if DEV                                  ; dev build only
script_steps  rd MAX_SCRIPT_STEPS_P2*4
script_fad    rb 40
end if
ev_ring       rb EV_COUNT*32
kr_ring       rd KR_COUNT
vk_state      rb 256
if DEV                                  ; dev build only
tok_buf       rb 16
env_buf       rb 16
end if
orig_path     rb MAX_PATH+16
log_path      rb MAX_PATH+16
if DEV                                  ; dev build only
script_path   rb MAX_PATH+16
script_buf    rb SCRIPT_BUF_SIZE
end if
line_buf      rb 1100

; ===========================================================================
; Hand-built export directory: fasm's 'export' macro numbers ordinals in
; alphabetical order, but D2Win imports by ordinal, so ours must match the
; original exactly (1 GetLibVersion .. 6 ErrorStr).

section '.edata' export data readable

        dd 0, 0                         ; Characteristics, TimeDateStamp
        dw 0, 0                         ; Major/MinorVersion
        dd RVA dll_name
        dd 1                            ; ordinal base
        dd 6, 6                         ; NumberOfFunctions, NumberOfNames
        dd RVA exp_addr, RVA exp_names, RVA exp_ords
exp_addr:                               ; index = ordinal - 1
        dd RVA ijlGetLibVersion, RVA ijlInit, RVA ijlFree
        dd RVA ijlRead, RVA ijlWrite, RVA ijlErrorStr
exp_names:                              ; must be sorted (loader binary-searches)
        dd RVA n6, RVA n3, RVA n1, RVA n2, RVA n4, RVA n5
exp_ords:
        dw 5, 2, 0, 1, 3, 4
dll_name db 'ijl11.dll',0
n1 db 'ijlGetLibVersion',0
n2 db 'ijlInit',0
n3 db 'ijlFree',0
n4 db 'ijlRead',0
n5 db 'ijlWrite',0
n6 db 'ijlErrorStr',0

; ===========================================================================
section '.idata' import data readable writeable

library kernel32,'KERNEL32.DLL',\
        user32,'USER32.DLL'

import kernel32,\
       CloseHandle,'CloseHandle',\
       CreateFileA,'CreateFileA',\
       CreateThread,'CreateThread',\
       DisableThreadLibraryCalls,'DisableThreadLibraryCalls',\
       DuplicateHandle,'DuplicateHandle',\
       GetCurrentProcess,'GetCurrentProcess',\
       GetCurrentThread,'GetCurrentThread',\
       GetCurrentThreadId,'GetCurrentThreadId',\
       GetExitCodeThread,'GetExitCodeThread',\
       TerminateProcess,'TerminateProcess',\
       OpenThread,'OpenThread',\
       WaitForSingleObject,'WaitForSingleObject',\
       GetEnvironmentVariableA,'GetEnvironmentVariableA',       GetFileAttributesA,'GetFileAttributesA',       GetFileSize,'GetFileSize',       GetPrivateProfileStringA,'GetPrivateProfileStringA',       MoveFileExA,'MoveFileExA',       GetFileAttributesExA,'GetFileAttributesExA',\
       FindResourceA,'FindResourceA',       LoadResource,'LoadResource',       LockResource,'LockResource',       SizeofResource,'SizeofResource',       GetLastError,'GetLastError',\
       GetLocalTime,'GetLocalTime',\
       GetModuleFileNameA,'GetModuleFileNameA',\
       GetModuleHandleA,'GetModuleHandleA',\
       GetModuleHandleExA,'GetModuleHandleExA',\
       GetProcAddress,'GetProcAddress',\
       FlushInstructionCache,'FlushInstructionCache',       GetTickCount,'GetTickCount',       IsBadReadPtr,'IsBadReadPtr',\
       LoadLibraryA,'LoadLibraryA',\
       ReadFile,'ReadFile',\
       Sleep,'Sleep',\
       VirtualAlloc,'VirtualAlloc',\
       VirtualProtect,'VirtualProtect',\
       WriteFile,'WriteFile'

import user32,\
       CallWindowProcA,'CallWindowProcA',\
       GetClassLongA,'GetClassLongA',       GetSystemMetrics,'GetSystemMetrics',       GetClientRect,'GetClientRect',       GetWindowLongA,'GetWindowLongA',       GetWindowThreadProcessId,'GetWindowThreadProcessId',       IsWindow,'IsWindow',       MapVirtualKeyA,'MapVirtualKeyA',\
       PeekMessageA,'PeekMessageA',       TranslateMessage,'TranslateMessage',       DispatchMessageA,'DispatchMessageA',       PostQuitMessage,'PostQuitMessage',\
       PostMessageA,'PostMessageA',       PostThreadMessageA,'PostThreadMessageA',\
       SetCursor,'SetCursor',       SetWindowLongA,'SetWindowLongA',       ShowCursor,'ShowCursor',\
       wsprintfA,'wsprintfA',\
       wvsprintfA,'wvsprintfA'

; ===========================================================================
; Patch table: the rows of the supported patches, the recorded patch-value sites,
; the version string. Last before .reloc, so that its size (which differs between
; the all-patches and the one-patch builds) moves nothing else (patchval.inc).
section '.d2pt' data readable
        pt_section

; ===========================================================================
section '.reloc' fixups data readable discardable
