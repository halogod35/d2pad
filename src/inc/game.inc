; game.inc - d2pad main-thread logic (movement + combat/hotkeys;
; UI navigation lives in ui.inc, included at the end of this file).
; Included into ijl11.asm's code section. EVERYTHING HERE RUNS ON THE GAME'S
; MAIN THREAD (inside our subclassed WndProc, called from the game's own message
; pump), except the two IAT hook functions, which run on whatever thread calls
; D2Client's GetKeyState/GetAsyncKeyState and only read shared state.
;
; Main thread never logs directly: it pushes records into ev_ring, the worker
; formats them into d2pad.log (single producer / single consumer).

; ---------------------------------------------------------------------------
; ev(fmt, a1..a6): queue one log line for the worker. MAIN THREAD ONLY.
proc ev fmt, a1, a2, a3, a4, a5, a6
        mov     eax, [fmt]                      ; not queued when the level drops it
        cmp     byte [eax], LV
        jne     @f
        cmp     [log_level], LOGLV_VERBOSE
        jb      .ret
    @@: cmp     [log_level], LOGLV_OFF
        je      .ret
        mov     eax, [ev_head]
        mov     ecx, eax
        sub     ecx, [ev_tail]
        cmp     ecx, EV_COUNT
        jae     .full
        and     eax, EV_COUNT-1
        shl     eax, 5
        lea     edx, [ev_ring+eax]
        mov     eax, [fmt]
        mov     [edx], eax
        mov     eax, [a1]
        mov     [edx+4], eax
        mov     eax, [a2]
        mov     [edx+8], eax
        mov     eax, [a3]
        mov     [edx+12], eax
        mov     eax, [a4]
        mov     [edx+16], eax
        mov     eax, [a5]
        mov     [edx+20], eax
        mov     eax, [a6]
        mov     [edx+24], eax
        inc     [ev_head]                       ; publish after the entry is complete
        ret
  .full:
        inc     [ev_dropped]
  .ret: ret
endp

; ---------------------------------------------------------------------------
; game_tick: MAIN THREAD ONLY. One call per WM_D2PAD_TICK.
proc game_tick uses ebx esi edi
        inc     [g_ticks]
        invoke  GetTickCount
        mov     [m_now], eax
        call    rate_window
        fnstcw  [m_fpu_saved]                   ; the game may run the x87 in 24-bit mode
        fldcw   [fpu_cw_ours]                   ; 53-bit, round-to-nearest, all masked
        cmp     [mv_active], 0                  ; a movie plays (its loop dispatched this
        je      @f                              ; tick): no game or menu action; buttons
        mov     eax, [pad_buttons]              ; held now are not new presses afterwards
        mov     [m_prev_buttons], eax           ; (movie.inc skips it from the worker)
        mov     [mn_prev], eax
        jmp     .ret
    @@: gm_module sz_d2client                   ; main thread owns (un)loading: stable below
        mov     [g_d2client], eax
        test    eax, eax
        jz      .noplayer
        mov     ebx, eax                        ; ebx = D2Client base

        ; patch identity, checked once per base: D2Client and D2Common PE timestamp +
        ; image size (src/patch/<PATCH>.inc, see patch.inc), then the code signatures
        ; (relocation-proof): ClickMap starts 'mov eax,[base+FADA4]', GetPlayerUnit
        ; 'mov eax,[base+11BBFC]' (1.13c)
        cmp     ebx, [verified_base]
        je      .verified
        cmp     ebx, [bad_base]
        je      .noplayer
        stdcall pe_ident, ebx
pv      cmp     eax, D2CLIENT_TIMESTAMP
        jne     .badver
pv      cmp     edx, D2CLIENT_IMAGESIZE
        jne     .badver
        gm_module sz_d2common                   ; imported by D2Client: loaded with it
        stdcall pe_ident, eax
pv      cmp     eax, D2COMMON_TIMESTAMP
        jne     .badver
pv      cmp     edx, D2COMMON_IMAGESIZE
        jne     .badver
        cmp     [pc_one_exe], 0                 ; one-exe patch (1.14d) here, 1.13 at .c113
        je      .c113_1
        ; 1.14d: ClickMap 462D00 '55 8B EC 83 EC 24 56 8B F1 B9 09 00 00 00' (GetUIVar(9)
        ; = Esc menu) and +23h 'cmp dword [busy],0'; GetPlayerUnit 'mov eax,[PlayerUnit]'
pv      cmp     dword [ebx+D2C_CLICKMAP], 83EC8B55h
        jne     .badver
pv      cmp     dword [ebx+D2C_CLICKMAP+9], 9B9h
        jne     .badver
pv      cmp     word [ebx+D2C_CLICKMAP+23h], 3D83h
        jne     .badver
pv      lea     eax, [ebx+D2C_CLICKMAP_BUSY]
pv      cmp     [ebx+D2C_CLICKMAP+25h], eax
        jne     .badver
        jmp     .cend_1
  .c113_1:
pv      lea     eax, [ebx+D2C_UI_ESCMENU]
pv      cmp     byte [ebx+D2C_CLICKMAP], 0A1h
        jne     .badver
pv      cmp     [ebx+D2C_CLICKMAP+1], eax
        jne     .badver
  .cend_1:
pv      lea     eax, [ebx+D2C_PLAYERUNIT]
pv      cmp     byte [ebx+D2C_GETPLAYERUNIT], 0A1h
        jne     .badver
pv      cmp     [ebx+D2C_GETPLAYERUNIT+1], eax
        jne     .badver
        mov     [verified_base], ebx
        jmp     .verified
  .badver:
        mov     [bad_base], ebx
        mov     [g_badver], ebx
        jmp     .noplayer

  .verified:
        mov     [m_base], ebx
        call    install_hooks
pv      mov     esi, [ebx+D2C_PLAYERUNIT]
        mov     [g_player], esi
        test    esi, esi
        jz      .noplayer2
        mov     [m_player], esi
        call    menu_leave                      ; menu mode off (once, logged)
        mov     edi, [esi+UNIT_PPATH]
        test    edi, edi
        jz      .ret
        mov     [m_path], edi
        movzx   eax, word [edi+PATH_X]
        movzx   ecx, word [edi+PATH_Y]
        mov     [m_px], eax
        mov     [m_py], ecx
        shl     ecx, 16
        or      ecx, eax
        mov     [g_pos], ecx
        mov     eax, [edi+PATH_FIXX]
        mov     [m_pfx], eax
        mov     eax, [edi+PATH_FIXY]
        mov     [m_pfy], eax
        cmp     [m_entered], 0
        jne     @f
        mov     [m_entered], 1
        mov     eax, [pad_buttons]              ; no edges for buttons already held at entry
        mov     [m_prev_buttons], eax
    @@:
        call    read_player_info

        call    check_level                     ; area change / player swap -> reset

        ; --- UI panels: no stick movement / casting while one is open ---
        ; one whitelist (UI_NAV_LO/HI) decides UI mode AND the movement
        ; pause; any other UI-table slot is ignored (ui_update_mode).
        call    ui_mode_refresh                 ; UI navigation mode on/off
        call    gate_watch                      ; game keyboard mode / chat box
        call    go_tick                         ; failsafe closing panels

        ; --- pad edges (main thread keeps its own previous state) ---
        mov     eax, [pad_buttons]
        mov     edx, [m_prev_buttons]
        mov     [m_prev_buttons], eax
        mov     [m_buttons], eax
        mov     ecx, edx
        not     ecx
        and     ecx, eax
        mov     [m_pressed], ecx                ; now & ~prev
        not     eax
        and     eax, edx
        mov     [m_released], eax               ; prev & ~now
        or      eax, ecx
        jz      @f
        stdcall ev, fmt_ev_buttons, [m_pressed], [m_released], [m_buttons], 0, 0, 0
    @@:
        call    handle_kreq
        call    key_hold_tick                   ; deferred key-up
        call    map_pan_tick                    ; Select + right stick pans the automap
        call    interact_update                 ; pick + highlight the interact target
        call    handle_buttons
        call    ui_handle
        call    update_aim
        call    handle_cast
        call    handle_move
        call    interact_after                  ; pending interact click, pickup watch
        call    refill_tick                     ; automatic belt refill
        call    item_use_watch                  ; town_portal / merc_belt result
        call    picker_tick                     ; left-skill check of the picker
        call    cursor_vis_update               ; hide / show the game cursor
        call    trace_pos
        jmp     .ret

  .noplayer:
        mov     [g_player], 0
  .noplayer2:
        mov     [g_pos], 0
        call    reset_session
        call    menu_tick                       ; out-of-game menus (no player unit)
  .ret:
        fldcw   [m_fpu_saved]
        ret
endp

; reset_session: no player (menu / loading / left game). Forget all held state.
reset_session:
        mov     [m_moving], 0
        mov     [m_cur_hide], 0                 ; out of game the cursor is always drawn
        mov     [m_cur_reason], -1
        mov     [m_ui_active], 0
        mov     [m_ui_prev_ok], 0
        mov     [m_qt_phase], 0
        mov     [m_ui_mod_vk], 0
        mov     [m_ci_warned], 0
        mov     [m_cast_active], 0
        mov     [m_tl_id], -1                   ; target lock
        mov     [m_tl_armed], 0
        mov     [m_lb_down], 0
        mov     [m_lb_holding], 0
        mov     [m_entered], 0
        mov     [m_player], 0
        call    interact_reset
        mov     eax, [pad_buttons]
        mov     [m_prev_buttons], eax
        mov     edi, vk_state                   ; virtual keys are dropped, not "released"
        xor     eax, eax
        mov     ecx, 256/4
        rep     stosd
        xor     eax, eax
        mov     [m_ui_ign], eax
        mov     [m_ui_ign+4], eax
        mov     [m_ui_ign_logged], eax
        mov     [m_ui_ign_logged+4], eax
        mov     [m_lvl_player], eax
        mov     [m_lvl_no], eax
        mov     [m_combo_used], eax
        mov     [m_combo_fired], eax
        mov     [m_lb_btn], eax                 ; no button owns show items
        mov     [m_go_active], eax
        mov     [m_rel_swallow], eax
        mov     [m_chat_prev], eax
        mov     [m_enter_armed], eax
        mov     [m_sp_busy], eax
        mov     [m_gate_prev], -1
        call    refill_reset
        call    picker_reset
        ret

; ---------------------------------------------------------------------------
; check_level - every in-game tick. When the player's area number
; (Path -> Room1 -> Room2 -> Level -> dwLevelNo) changes, or the player unit
; pointer is swapped, log it and reset all transient state (reset_transient).
; The area reads 0 while the player has no room (loading): the old one is kept.
check_level:
        push    esi
        xor     eax, eax
        mov     ecx, [m_path]
        mov     ecx, [ecx+PATH_ROOM1]
        test    ecx, ecx
        jz      .have
        mov     ecx, [ecx+ROOM1_ROOM2]
        test    ecx, ecx
        jz      .have
        mov     ecx, [ecx+ROOM2_LEVEL]
        test    ecx, ecx
        jz      .have
        mov     eax, [ecx+LEVEL_NO]
  .have:
        mov     [g_level], eax
        mov     esi, [m_player]
        cmp     [m_lvl_player], 0
        jne     .cmp
        test    eax, eax                        ; first tick in this game: baseline only
        jz      .ret
        mov     [m_lvl_player], esi
        mov     [m_lvl_no], eax
        call    .points
        stdcall ev, fmt_ev_lvl_first, [m_lvl_no], esi, [m_lvl_sp], [m_lvl_sk], 0, 0
        call    log_skill_flags                 ; aura / passive bits of reference skills
        jmp     .ret
  .cmp: cmp     esi, [m_lvl_player]
        jne     .changed
        test    eax, eax
        jz      .ret
        cmp     eax, [m_lvl_no]
        je      .ret
  .changed:
        mov     ecx, [m_lvl_no]
        mov     edx, [m_lvl_player]
        mov     [m_lvl_no], eax
        mov     [m_lvl_player], esi
        mov     [m_lvl_old], ecx
        mov     [m_lvl_oldp], edx
        inc     [g_lvl_changes]
        call    .points
        stdcall ev, fmt_ev_lvl_change, [m_lvl_old], [m_lvl_no], [m_lvl_oldp], esi, [m_lvl_sp], [m_lvl_sk]
        stdcall ev, fmt_ev_lvl_state, [m_ui_active], [m_moving], [m_ia_req], [m_cast_active], [m_sw_active], [g_clicks]
        push    [m_cast_active]
        call    reset_transient
        call    ui_open_mask
        stdcall ev, fmt_ev_lvl_ui, eax, edx, [g_busy], 0, 0, 0
        ; an open area seam (Blood Moor / Cold Plains ...) crossed in a
        ; fight reset a held cast, and the still-held button then did nothing
        ; (no retarget) until it was pressed again. Re-arm it with the same hand
        ; and skill: the next tick picks a target as at a press.
        pop     eax
        test    eax, eax
        jz      .ret
        mov     eax, [m_cast_btn]
        test    [pad_buttons], eax
        jz      .ret
        cmp     [m_pmode], PMODE_DEAD
        je      .ret
        call    cast_arm
        stdcall ev, fmt_ev_cast_rearm, [m_cast_label], [m_lvl_no], 0, 0, 0, 0
  .ret: pop     esi
        ret
  .points:
        stdcall get_stat, esi, STAT_STATPTS
        mov     [m_lvl_sp], eax
        stdcall get_stat, esi, STAT_NEWSKILLS
        mov     [m_lvl_sk], eax
        ret

; ui_open_mask -> eax = UI slots 00..1F that are non-zero, edx = slots 20..25
ui_open_mask:
        push    ebx
        mov     ebx, [m_base]
        xor     eax, eax
        xor     edx, edx
        xor     ecx, ecx
  .s:   pv cmp     dword [ebx+D2C_UITABLE+ecx*4], 0
        je      .n
        cmp     ecx, 32
        jae     .hi
        bts     eax, ecx
        jmp     .n
  .hi:  push    ecx
        sub     ecx, 32
        bts     edx, ecx
        pop     ecx
  .n:   inc     ecx
        cmp     ecx, UI_COUNT
        jb      .s
        pop     ebx
        ret

; reset_transient: forget everything that must not survive an area
; change or the Back+Start failsafe: UI mode, the walk's hover lock, a pending
; interact click and its stick pause, held (cast) clicks, the stop watch.
reset_transient:
        push    edi
        cmp     [m_ui_active], 0
        je      @f
        call    ui_release_all                  ; clobbers edi
    @@: xor     eax, eax
        mov     [m_ui_active], eax
        mov     [m_ui_block], eax
        mov     [g_ui_block], eax
        mov     [m_moving], eax
        mov     [m_sw_active], eax
        mov     [m_cast_active], eax
        mov     [m_cast_phase], eax
        mov     [m_ci_warned], eax
        call    lock_clear
        call    interact_reset                  ; target, lock, parked cursor, pending click stick pause
        mov     byte [vk_state+VK_LBUTTON], 0
        mov     byte [vk_state+VK_RBUTTON], 0
        mov     eax, [m_base]
        test    eax, eax
        jz      @f
pv      mov     dword [eax+D2C_SEL_FLAG_B], 0   ; the walk's hover lock (a mouse L-up clears it too)
    @@: pop     edi
        ret

; failsafe_combo: Back + Start held together for FAILSAFE_MS = force world mode.
; While both are (or were) held together, neither does its own action on release.
failsafe_combo:
        mov     eax, [m_buttons]
        and     eax, BTN_BACK or BTN_START
        cmp     eax, BTN_BACK or BTN_START
        jne     .notboth
        cmp     [m_combo_used], 0
        jne     .held
        mov     [m_combo_used], 1
        mov     [m_combo_fired], 0
        mov     eax, [m_now]
        mov     [m_combo_t], eax
  .held:
        cmp     [m_combo_fired], 0
        jne     .ret
        mov     eax, [m_now]
        sub     eax, [m_combo_t]
        cmp     eax, FAILSAFE_MS
        jb      .ret
        mov     [m_combo_fired], 1
        jmp     failsafe_fire
  .notboth:
        test    eax, eax                        ; one still held: the combo is not over
        jnz     .ret
        test    [m_released], BTN_BACK or BTN_START
        jnz     .ret                            ; released this tick: actions still check it
        mov     [m_combo_used], 0
  .ret: ret

; ui_mode_refresh: UI mode from the UI table (ui_update_mode), then the
; world block: the open whitelisted panel, or 0FFh while the failsafe is
; still closing panels. Casting, walking and interact all stop on m_ui_block.
ui_mode_refresh:
        call    ui_update_mode
        xor     eax, eax
        cmp     [m_ui_active], 0
        je      @f
        mov     eax, [m_ui_nav_slot]
        jmp     .s
    @@: cmp     [m_go_active], 0
        je      .s
        mov     eax, 0FFh
  .s:   mov     [m_ui_block], eax
        mov     [g_ui_block], eax
        ret

; failsafe_fire: forcing world mode at once is wrong - with the shop still
; on screen the stick would walk the character behind it and A would cast in
; town. Instead all of d2pad's own
; transient state is reset (held keys, clicks, casts, walk, interact, snap,
; shop pacing), and go_tick CLOSES what is open, step by step: the chat box
; (WM_CHAR Esc), real Esc keypresses, the panels' close buttons. World mode only
; comes back when the game itself shows no whitelisted panel; if something stays
; open d2pad stays in UI mode and logs it. It never walks or casts while a
; whitelisted panel is open.
failsafe_fire:
        push    ebx
        mov     ebx, [m_base]
        call    ui_open_mask
pv      stdcall ev, fmt_ev_failsafe, [m_ui_active], [m_ui_nav_slot], eax, edx, [ebx+D2C_CMD_GATE], [ebx+D2C_TRADE_STATE]
        call    key_hold_release                ; an Enter/Esc/arrow d2pad still holds
        cmp     [m_lb_holding], 0               ; show-items key (Alt) held by LB: up
        je      @f
        stdcall vkey, [m_lb_vk], 0
    @@: xor     eax, eax                        ; (button releases are skipped while
        mov     [m_lb_btn], eax                 ; the failsafe works)
        mov     [m_lb_down], eax
        mov     [m_lb_holding], eax
        call    reset_transient                 ; clears UI mode (ui_release_all) ...
        mov     [m_sp_busy], 0
        mov     [m_enter_armed], 0
        mov     [m_go_active], 1
        mov     [m_go_step], 0
        mov     eax, [m_now]
        sub     eax, GO_STEP_MS                 ; first step on this tick
        mov     [m_go_t], eax
        call    ui_mode_refresh                 ; ... so re-enter it now if a panel is open
        call    go_tick
        pop     ebx
        ret

; go_tick: every in-game tick while the failsafe works (m_go_active).
; Done when no whitelisted UI slot and no chat box is open. Else one step every
; GO_STEP_MS: chat box open -> close it (WM_CHAR 1Bh); odd steps -> a real Esc
; keypress (WM_KEYDOWN + WM_CHAR + WM_KEYUP, like the keyboard); even steps -> a
; click on the close button of an open panel (go_close_tab), else Esc again.
; After GO_MAX_STEPS: give up, stay in UI mode, log what is still open.
; Esc is never sent while nothing is open (it would open the game menu).
go_tick:
        cmp     [m_go_active], 0
        je      .ret0
        push    ebx
        mov     ebx, [m_base]
        call    ui_open_mask
        and     eax, [ui_nav_mask]
        and     edx, [ui_nav_mask+4]
        mov     [m_go_lo], eax
        mov     [m_go_hi], edx
pv      mov     ecx, [ebx+D2C_UITABLE+UI_CHAT*4]
        mov     [m_go_chat], ecx
        or      eax, edx
        or      eax, ecx
        jnz     .open
        mov     [m_go_active], 0
pv      stdcall ev, fmt_ev_go_done, [m_go_step], [ebx+D2C_CMD_GATE], 0, 0, 0, 0
        jmp     .out
  .open:
        mov     eax, [m_now]
        sub     eax, [m_go_t]
        cmp     eax, GO_STEP_MS
        jb      .out
        mov     eax, [m_now]
        mov     [m_go_t], eax
        cmp     [m_go_step], GO_MAX_STEPS
        jb      .step
        mov     [m_go_active], 0
pv      stdcall ev, fmt_ev_go_fail, [m_go_step], [m_go_lo], [m_go_hi], [m_go_chat], [ebx+D2C_CMD_GATE], [ebx+D2C_TRADE_STATE]
        jmp     .out
  .step:
        inc     [m_go_step]
        cmp     [m_go_chat], 0
        je      @f
        stdcall ev, fmt_ev_go_chat, [m_go_step], 0, 0, 0, 0, 0
        call    chat_close
        jmp     .out
    @@: test    [m_go_step], 1                  ; odd: Esc, even: a close button
        jnz     .esc
        call    go_close_click
        test    eax, eax
        jnz     .out
  .esc: pv stdcall ev, fmt_ev_go_esc, [m_go_step], [m_go_lo], [m_go_hi], [ebx+D2C_CMD_GATE], [ebx+D2C_TRADE_STATE], 0
        call    real_esc
  .out: pop     ebx
  .ret0:
        ret

; go_close_click (ebx = D2Client): left click on the close button of the first
; open panel in go_close_tab (measured rectangles, same anchors as
; ui_fixed). eax = 1 if it clicked.
go_close_click:
        push    esi
        mov     esi, go_close_tab
  .e:   movzx   eax, byte [esi]
        cmp     eax, 0FFh
        je      .none
pv      cmp     dword [ebx+D2C_UITABLE+eax*4], 0
        je      .n
        movzx   eax, byte [esi+1]
        call    anchor_xy                       ; eax/edx = panel origin
        mov     [m_go_x], eax
        mov     [m_go_y], edx
        movsx   eax, word [esi+4]
        movsx   ecx, word [esi+8]
        add     eax, ecx
        sar     eax, 1
        add     [m_go_x], eax
        movsx   eax, word [esi+6]
        movsx   ecx, word [esi+10]
        add     eax, ecx
        sar     eax, 1
        add     [m_go_y], eax
        movzx   eax, byte [esi]
        stdcall ev, fmt_ev_go_click, [m_go_step], eax, [ui_slot_names+eax*4], [m_go_x], [m_go_y], 0
        stdcall cursor_to, [m_go_x], [m_go_y]
        stdcall click, 0, 0
        mov     eax, 1
        pop     esi
        ret
  .n:   add     esi, 12
        jmp     .e
  .none:
        xor     eax, eax
        pop     esi
        ret

; real_esc: Esc exactly as the keyboard delivers it after TranslateMessage:
; WM_KEYDOWN, WM_CHAR 1Bh, WM_KEYUP, synchronously into the game's WndProc. The
; panels close on the key-down (their own Esc key handlers); the chat box reads
; only WM_CHAR (+70C40), so a key-down alone never closes it.
real_esc:
        stdcall vkey, VK_ESCAPE, 1
        invoke  CallWindowProcA, [chain_proc], [hwnd_game], WM_CHAR, 1Bh, [m_vk_lparam]
        stdcall vkey, VK_ESCAPE, 0
        ret

; chat_close: only the WM_CHAR Esc: closes the chat box (UI slot 05)
; without a key-down that could also close the panel under it.
chat_close:
        invoke  MapVirtualKeyA, VK_ESCAPE, 0
        and     eax, 0FFh
        shl     eax, 16
        or      eax, 1
        invoke  CallWindowProcA, [chain_proc], [hwnd_game], WM_CHAR, 1Bh, eax
        ret

; gate_watch (ebx = D2Client): every in-game tick. Logs changes of the
; game's keyboard mode [+11C434] (0 chat box, 1 normal, 2 trade/stash/cube) and
; notices the chat box (UI slot 05) opening: within ENTER_GUARD_MS of an Enter
; d2pad sent (A in the NPC / Esc menu) it was ours - it is closed at once.
gate_watch:
        push    ebx
        mov     ebx, [m_base]
        call    .body
        pop     ebx
        ret
  .body:
pv      mov     eax, [ebx+D2C_CMD_GATE]
        cmp     eax, [m_gate_prev]
        je      .chat
        mov     ecx, [m_gate_prev]
        mov     [m_gate_prev], eax
        cmp     ecx, -1
        je      .chat                           ; first value in this game: baseline
        mov     edx, sz_gate_x
        cmp     eax, 2
        ja      @f
        mov     edx, [gate_names+eax*4]
    @@: pv stdcall ev, fmt_ev_gate, ecx, eax, edx, [ebx+D2C_UITABLE+0Ch*4], [ebx+D2C_UITABLE+UI_CHAT*4], 0
  .chat:
pv      mov     eax, [ebx+D2C_UITABLE+UI_CHAT*4]
        cmp     eax, [m_chat_prev]
        je      .ret
        mov     [m_chat_prev], eax
        test    eax, eax
        jz      .ret
        cmp     [m_enter_armed], 0
        je      .user
        mov     ecx, [m_now]
        sub     ecx, [m_enter_t]
        cmp     ecx, ENTER_GUARD_MS
        jae     .user
        mov     [m_enter_armed], 0
        stdcall ev, fmt_ev_chat_ours, ecx, 0, 0, 0, 0, 0
        call    chat_close
        ret
  .user:
        stdcall ev, fmt_ev_chat_open, 0, 0, 0, 0, 0, 0
  .ret: ret

; chat_buttons (esi = pressed): while the chat box is open, B and Start
; close it (WM_CHAR Esc) whatever they are bound to; their release does nothing.
chat_buttons:
        mov     eax, [m_base]
pv      cmp     dword [eax+D2C_UITABLE+UI_CHAT*4], 0
        je      .r
        mov     eax, esi
        and     eax, BTN_B or BTN_START
        jz      .r
        or      [m_rel_swallow], eax
        not     eax
        and     esi, eax
        and     [m_pressed], eax                ; ui_handle must not see them either
        stdcall ev, fmt_ev_chat_btn, 0, 0, 0, 0, 0, 0
        call    chat_close
  .r:   ret

; rate_window: per-second tick/click statistics for the click-rate analysis.
rate_window:
        mov     eax, [m_now]
        mov     ecx, eax
        sub     ecx, [m_last_tick_time]
        mov     [m_last_tick_time], eax
        cmp     ecx, [m_win_maxgap]
        jbe     @f
        cmp     ecx, 5000                       ; ignore the first tick / long loading gaps
        jae     @f
        mov     [m_win_maxgap], ecx
    @@: inc     [m_win_ticks]
        mov     ecx, eax
        sub     ecx, [m_win_start]
        cmp     ecx, 1000
        jb      .ret
        mov     [m_win_start], eax
        mov     eax, [m_win_ticks]
        mov     [g_r_ticks], eax
        mov     eax, [g_clicks]
        mov     ecx, eax
        sub     eax, [m_win_clicks0]
        mov     [m_win_clicks0], ecx
        mov     [g_r_clicks], eax
        mov     eax, [g_busy]
        mov     ecx, eax
        sub     eax, [m_win_busy0]
        mov     [m_win_busy0], ecx
        mov     [g_r_busy], eax
        mov     eax, [m_win_maxgap]
        mov     [g_r_maxgap], eax
        mov     [m_win_ticks], 0
        mov     [m_win_maxgap], 0
        inc     [g_r_seq]
  .ret: ret

; ---------------------------------------------------------------------------
; read_player_info: hp/mana, current hand skills, hotkey table copy, town flag.
read_player_info:
        push    esi edi
        mov     esi, [m_player]
        stdcall get_stat, esi, STAT_HP
        shr     eax, 8
        mov     [g_hp], eax
        stdcall get_stat, esi, STAT_MAXHP
        shr     eax, 8
        mov     [g_maxhp], eax
        stdcall get_stat, esi, STAT_MANA
        shr     eax, 8
        mov     [g_mana], eax
        stdcall get_stat, esi, STAT_GOLD
        mov     [g_gold], eax
        ; hand skills: Info -> Left/Right Skill -> SkillsTxt -> word id
        mov     [g_lskill], -1
        mov     [g_rskill], -1
        mov     eax, [esi+UNIT_INFO]
        test    eax, eax
        jz      .hk
        mov     ecx, [eax+INFO_LEFT]
        call    .skid
        mov     [g_lskill], edx
        mov     ecx, [eax+INFO_RIGHT]
        call    .skid
        mov     [g_rskill], edx
  .hk:  ; hotkey table copy + checksum (worker logs it when it changes)
        mov     ebx, [m_base]
        xor     edx, edx
        xor     ecx, ecx
    @@: pv mov     eax, [ebx+D2C_HOTKEY_SKILL+ecx*4]
        mov     [g_hk_skill+ecx*4], eax
        add     edx, eax
        rol     edx, 3
pv      mov     eax, [ebx+D2C_HOTKEY_LEFT+ecx*4]
        mov     [g_hk_left+ecx*4], eax
        add     edx, eax
        rol     edx, 1
        inc     ecx
        cmp     ecx, 16
        jb      @b
        mov     [g_hk_sum], edx
        ; town?
        mov     [m_town], 0
        mov     eax, [m_path]
        mov     eax, [eax+PATH_ROOM1]
        test    eax, eax
        jz      .done
        cmp     [pIsTownByRoom], 0
        jne     @f
        push    eax
        gm_module sz_d2common
        gm_func eax, ORD_ISTOWNBYROOM
        mov     [pIsTownByRoom], eax
        pop     eax
        cmp     [pIsTownByRoom], 0
        je      .done
    @@: stdcall [pIsTownByRoom], eax
        neg     eax
        sbb     eax, eax
        neg     eax
        mov     [m_town], eax
  .done:
        mov     eax, [m_town]
        mov     [g_town], eax
pv      mov     eax, [ebx+D2C_STANDSTILL]
        mov     [g_standstill], eax
pv      mov     eax, [ebx+D2C_UITABLE+0Dh*4]
        mov     [g_altdown], eax
        mov     eax, [esi+UNIT_MODE]
        mov     [m_pmode], eax
        pop     edi esi
        ret
  .skid:                                        ; ecx = Skill* -> edx = id or -1
        or      edx, -1
        test    ecx, ecx
        jz      @f
        mov     ecx, [ecx]
        test    ecx, ecx
        jz      @f
        movzx   edx, word [ecx]
    @@: ret

; get_stat(unit, stat) -> eax (D2Common #10973, layer 0)
proc get_stat unit, stat
        cmp     [pGetUnitStat], 0
        jne     .have
        gm_module sz_d2common
        test    eax, eax
        jz      .zero
        gm_func eax, ORD_GETUNITSTAT
        mov     [pGetUnitStat], eax
        test    eax, eax
        jz      .zero
  .have:
        stdcall [pGetUnitStat], [unit], [stat], 0
        ret
  .zero:
        xor     eax, eax
        ret
endp

; ---------------------------------------------------------------------------
; IAT hooks on D2Client's GetKeyState / GetAsyncKeyState. Installed once per
; D2Client base. Only D2Client's view of the keyboard changes; the global
; keyboard state (and every other module) is untouched.
install_hooks:
        mov     ebx, [m_base]
        cmp     ebx, [hooked_base]
        je      .ret
        mov     [hooked_base], ebx
pv      lea     esi, [ebx+D2C_IAT_GETKEYSTATE]
        mov     eax, [esi]
        cmp     eax, hook_GetKeyState
        je      @f
        mov     [orig_GetKeyState], eax
        stdcall patch_dword, esi, hook_GetKeyState
    @@: pv lea     esi, [ebx+D2C_IAT_GETASYNCKEYSTATE]
        mov     eax, [esi]
        cmp     eax, hook_GetAsyncKeyState
        je      @f
        mov     [orig_GetAsyncKeyState], eax
        stdcall patch_dword, esi, hook_GetAsyncKeyState
    @@: pv lea     eax, [ebx+D2C_IAT_GETKEYSTATE]
pv      lea     ecx, [ebx+D2C_IAT_GETASYNCKEYSTATE]
        stdcall ev, fmt_ev_hooks, eax, [orig_GetKeyState], hook_GetKeyState, ecx, [orig_GetAsyncKeyState], hook_GetAsyncKeyState
        call    cursor_install                  ; game-cursor draw patch (cursor.inc)
  .ret: ret

proc patch_dword uses ebx, addr, value
        invoke  VirtualProtect, [addr], 4, PAGE_READWRITE, m_oldprot
        test    eax, eax
        jz      .fail
        mov     eax, [addr]
        mov     ecx, [value]
        mov     [eax], ecx
        invoke  VirtualProtect, [addr], 4, [m_oldprot], m_oldprot
        ret
  .fail:
        invoke  GetLastError
        stdcall ev, fmt_ev_patch_fail, [addr], eax, 0, 0, 0, 0
        ret
endp

; SHORT WINAPI GetKeyState(int vk) - any thread; reads vk_state only.
hook_GetKeyState:
        push    dword [esp+4]
        call    [orig_GetKeyState]
        inc     [hk_calls_gks]
        mov     ecx, [esp+4]
        call    vk_is_down
        jz      @f
        or      eax, 0FFFF8000h                 ; "down" bit of the SHORT, sign-extended
        inc     [hk_hits]
    @@: ret     4

hook_GetAsyncKeyState:
        push    dword [esp+4]
        call    [orig_GetAsyncKeyState]
        inc     [hk_calls_gaks]
        mov     ecx, [esp+4]
        call    vk_is_down
        jz      @f
        or      eax, 0FFFF8000h
        inc     [hk_hits]
    @@: ret     4

; vk_is_down: ecx = vk -> ZF clear if virtually held. Generic Shift/Ctrl/Alt and
; their left/right variants are merged both ways. Preserves eax.
vk_is_down:
        and     ecx, 0FFh
        cmp     byte [vk_state+ecx], 0
        jne     .yes
        cmp     ecx, 10h
        jb      .no
        cmp     ecx, 12h
        jbe     .generic
        cmp     ecx, 0A0h
        jb      .no
        cmp     ecx, 0A5h
        ja      .no
        sub     ecx, 0A0h                       ; A0..A5 -> 10h + (vk-A0)/2
        shr     ecx, 1
        cmp     byte [vk_state+10h+ecx], 0
        jne     .yes
  .no:  cmp     ecx, ecx                        ; ZF=1
        ret
  .generic:
        lea     ecx, [ecx*2-20h+0A0h]           ; 10h..12h -> A0h/A2h/A4h
        cmp     word [vk_state+ecx], 0
        jne     .yes
        cmp     ecx, ecx
        ret
  .yes: or      ecx, 1                          ; ZF=0
        ret

; ---------------------------------------------------------------------------
; vkey(vk, down): synthesise WM_(SYS)KEYDOWN/UP and dispatch it SYNCHRONOUSLY
; into the game's window procedure (D2Win WndProc -> Storm SMsgDispatchMessage
; -> D2Client key handlers), with a real-keyboard lParam. vk_state is updated
; first, so the game's GetKeyState/GetAsyncKeyState (hooked) agree with the
; message while it is being handled and for as long as the key is held.
proc vkey uses ebx esi edi, vk, down
        mov     ebx, [vk]
        and     ebx, 0FFh
        invoke  MapVirtualKeyA, ebx, 0          ; MAPVK_VK_TO_VSC
        and     eax, 0FFh
        shl     eax, 16
        or      eax, 1                          ; repeat count 1
        mov     esi, eax
        ; extended keys (arrows, ins/del/home/end/pgup/pgdn, right ctrl/alt, numpad /)
        cmp     ebx, 21h
        jb      @f
        cmp     ebx, 2Eh
        ja      @f
        cmp     ebx, 2Ch                        ; PrintScreen is not extended in VK terms here
        je      @f
        or      esi, 1 shl 24
    @@: cmp     ebx, 0A3h
        je      .ext
        cmp     ebx, 0A5h
        je      .ext
        cmp     ebx, 6Fh
        jne     @f
  .ext: or      esi, 1 shl 24
    @@: mov     edi, WM_KEYDOWN
        cmp     [down], 0
        je      .up
        cmp     byte [vk_state+ebx], 0
        je      @f
        or      esi, 1 shl 30                   ; previous state down = auto-repeat
    @@: mov     byte [vk_state+ebx], 1
        jmp     .sys
  .up:  mov     edi, WM_KEYUP
        or      esi, 0C0000000h                 ; previous down + transition
        mov     byte [vk_state+ebx], 0
  .sys: ; Alt itself, F10, or any key while Alt is held -> WM_SYS* (context bit 29 for Alt)
        mov     ecx, 12h
        call    vk_is_down
        jnz     .issys
        cmp     ebx, 12h
        je      .issys
        cmp     ebx, 0A4h
        je      .issys
        cmp     ebx, 0A5h
        je      .issys
        cmp     ebx, 79h                        ; F10
        jne     .send
        add     edi, 4
        jmp     .send
  .issys:
        add     edi, 4                          ; 100h->104h, 101h->105h
        cmp     [down], 0
        je      .send                           ; Alt released: context bit clear
        or      esi, 1 shl 29
  .send:
        mov     [m_vk_lparam], esi
        invoke  CallWindowProcA, [chain_proc], [hwnd_game], edi, ebx, esi
        mov     eax, sz_down
        cmp     [down], 0
        jne     @f
        mov     eax, sz_up
    @@: stdcall ev, fmt_ev_vkey, eax, ebx, edi, esi, 0, 0
        ret
endp

; handle_kreq: virtual-key requests queued by the worker (test script 'key' op).
handle_kreq:
        push    esi
  .next:
        mov     eax, [kr_tail]
        cmp     eax, [kr_head]
        je      .done
        and     eax, KR_COUNT-1
        mov     esi, [kr_ring+eax*4]
        inc     [kr_tail]
        movzx   eax, si                         ; vk
        shr     esi, 16                         ; 0 up, 1 down, 2 tap, 3 snap, 4 diff
if DEV
        cmp     esi, KOP_MOVIE                  ; menu or game
        je      .movie
end if
        cmp     [m_player], 0                   ; at the menu only plain keys
        jne     @f                              ; (the dev ops read D2Client / the player)
        cmp     esi, 2
        ja      .next
    @@:
if DEV
        cmp     esi, KOP_SNAP
        je      .snap
        cmp     esi, KOP_DIFF
        je      .diff
        cmp     esi, KOP_UNITS
        je      .units
        cmp     esi, KOP_MOUSE
        je      .mouse
        cmp     esi, KOP_PEEK
        je      .peek
        cmp     esi, KOP_CHAR
        je      .char
end if
        cmp     esi, 2
        je      .tap
        stdcall vkey, eax, esi
        jmp     .next
  .tap: push    eax
        stdcall vkey, eax, 1
        pop     eax
        stdcall vkey, eax, 0
        jmp     .next
if DEV
  .snap:
        stdcall dev_snap, eax
        jmp     .next
  .units:
        call    dev_units
        jmp     .next
  .movie:
        stdcall dev_movie, eax
        jmp     .next
  .mouse:
        mov     eax, [s_mouse_xy]
        movzx   ecx, ax
        shr     eax, 16
        mov     [m_snap], 0
        stdcall cursor_to, ecx, eax
        stdcall ev, fmt_ev_mouse, [m_cx], [m_cy], 0, 0, 0, 0
        jmp     .next
  .diff:
        call    dev_diff                        ; eax = mode (0 all distinct, 1 = 0==2!=1)
        jmp     .next
  .char:
        invoke  CallWindowProcA, [chain_proc], [hwnd_game], WM_CHAR, eax, 1
        jmp     .next
  .peek:                                        ; [base+rva], then [x+off1], [y+off2]
        push    ebx edi
        mov     ecx, [m_base]
        add     ecx, [s_peek_rva]
        mov     eax, [ecx]
        or      ebx, -1
        or      edi, -1
        cmp     [s_peek_off], -1
        je      .pk
        test    eax, eax
        jz      .pk
        mov     ecx, [s_peek_off]
        mov     ebx, [eax+ecx]
        cmp     [s_peek_off+4], -1
        je      .pk
        test    ebx, ebx
        jz      .pk
        mov     ecx, [s_peek_off+4]
        mov     edi, [ebx+ecx]
  .pk:  stdcall ev, fmt_ev_peek, [s_peek_rva], eax, [s_peek_off], ebx, [s_peek_off+4], edi
        pop     edi ebx
        jmp     .next
end if
  .done:
        pop     esi
        ret

; key_for_cmd(cmd) -> eax = first vk bound to that hotkey command, or 0
proc key_for_cmd cmd
        mov     edx, [m_base]
pv      lea     ecx, [edx+D2C_KEYTABLE]
pv      add     edx, D2C_KEYTABLE_END
  .loop:
        mov     eax, [cmd]
        cmp     [ecx], eax
        jne     .next
        movzx   eax, word [ecx+KEYT_VK]
        cmp     eax, 0FFFFh
        je      .next
        test    eax, eax
        jnz     .ret
  .next:
        add     ecx, KEYT_SIZE
        cmp     ecx, edx
        jb      .loop
        xor     eax, eax
  .ret: ret
endp

; run_cmd(cmd, name): run D2Client's own handler for a hotkey command, exactly
; as its WM_KEYDOWN handler (+38BB0) does after looking the key up: same gate
; ([+11C434]==2 = trade/stash/cube panel open lets only flagged commands through;
; while the chat box is open the game has no hotkeys at all - skipped too),
; same table, no args.
proc run_cmd uses ebx esi edi, cmd, name
        mov     ebx, [m_base]
        mov     eax, [cmd]
        cmp     eax, CMD_COUNT
        jae     .bad
        lea     esi, [eax*3]
pv      lea     esi, [ebx+D2C_CMDTABLE+esi*4]   ; {down, up, flag}
pv      cmp     dword [ebx+D2C_UITABLE+UI_CHAT*4], 0 ; chat box open - the game
        jne     .chat                           ; has its hotkeys off (gate 0) too
pv      cmp     dword [ebx+D2C_CMD_GATE], 2
        jne     @f
        cmp     dword [esi+CMDT_FLAG], 0
        je      .gated
    @@: mov     edi, [esi]
        test    edi, edi
        jz      .bad
        mov     eax, edi                        ; handler must lie inside D2Client .text
        sub     eax, ebx
        cmp     eax, D2C_TEXT_LO
        jb      .bad
pv      cmp     eax, D2C_TEXT_HI
        jae     .bad
        stdcall ev, fmt_ev_cmd, [name], [cmd], edi, 0, 0, 0
        call    edi
        ret
  .gated:
        stdcall ev, fmt_ev_cmd_skip, [name], [cmd], sz_gated, 0, 0, 0
        ret
  .chat:
        stdcall ev, fmt_ev_cmd_skip, [name], [cmd], sz_chatopen, 0, 0, 0
        ret
  .bad: stdcall ev, fmt_ev_cmd_skip, [name], [cmd], sz_nohandler, 0, 0, 0
        ret
endp

; ---------------------------------------------------------------------------
; handle_buttons - every bindable button goes through the d2pad.ini
; binding table (bind_act; entry = button index, + BIND_LT when LT is held at the
; press). Fixed (not remappable): LT is the modifier; Back + Start held 1 s = the
; failsafe; B without LT ends an NPC's speech first; in UI mode (a panel, the Esc
; menu or the skill picker is open) A B X Y LB RB, the D-pad and the sticks keep
; their panel meanings (ui.inc / picker.inc) - only L3, R3, Select and Start run
; their bindings there, and only panel actions (inventory, character, skill_tree,
; merc, automap, menu, skill_picker). Select and Start run tap actions on RELEASE
; (so the Back + Start failsafe does not also fire them); hold actions on the press.
handle_buttons:
        push    ebx esi edi
        mov     esi, [m_pressed]
        mov     edi, [m_released]
        call    failsafe_combo                  ; Back + Start held 1 s
        cmp     [m_go_active], 0                ; the failsafe is closing panels:
        jne     .out                            ; no button does anything meanwhile
        call    chat_buttons                    ; chat box open: B / Start close it
        mov     eax, [m_rel_swallow]            ; ... and their release is swallowed
        and     eax, edi
        xor     [m_rel_swallow], eax
        not     eax
        and     edi, eax
        call    lb_hold_tick                    ; swap_or_show_items: tap / hold timer
        mov     eax, [m_base]
pv      mov     eax, [eax+D2C_UI_ESCMENU]
        mov     [m_hb_esc], eax
        test    eax, eax
        jz      @f
        cmp     [m_cast_active], 0              ; Esc menu: a held cast ends (ClickMap
        je      @f                              ; refuses clicks under it anyway)
        mov     [m_cast_active], 0
        call    lock_clear
    @@: xor     ebx, ebx
  .b:   mov     eax, [bind_mask+ebx*4]
        test    esi, eax
        jz      .r
        mov     ecx, ebx
        test    [m_buttons], BTN_LT
        jz      @f
        add     ecx, BIND_LT
    @@: mov     [m_bind_pent+ebx*4], ecx
        call    bind_press
  .r:   mov     eax, [bind_mask+ebx*4]
        test    edi, eax
        jz      .n
        call    bind_release
  .n:   inc     ebx
        cmp     ebx, BIND_BTNS
        jb      .b
  .out: pop     edi esi ebx
        ret

; bind_entry (ecx = entry) -> eax = action, [m_bind_label] = "LT+R3 = skill_tree"
bind_entry:
        movzx   eax, byte [bind_act+ecx]
        mov     edx, ecx
        shl     edx, 5                          ; LABEL_LEN
        add     edx, bind_labels
        mov     [m_bind_label], edx
        ret

; act_is_hold (eax = action): CF=1 for actions that last while the button is held
act_is_hold:
        cmp     eax, ACT_NONE
        je      .tap
        cmp     eax, ACT_LEFT
        jbe     .hold                           ; skill_1..10, left_skill
        cmp     eax, ACT_SKILL11
        je      .hold
        cmp     eax, ACT_SHOW
        je      .hold
        cmp     eax, ACT_SWAPSHOW
        je      .hold
  .tap: clc
        ret
  .hold:
        stc
        ret

; bind_gate (eax = action, ebx = button): CF=1 if the action may not run now
bind_gate:
        cmp     [m_hb_esc], 0                   ; Esc menu: only 'menu' (closes it)
        je      @f
        cmp     eax, ACT_MENU
        jne     .no
    @@: cmp     [m_ui_active], 0
        je      .ok
        cmp     ebx, BI_L3                      ; UI mode: system buttons ...
        je      .sys
        cmp     ebx, BI_R3
        je      .sys
        cmp     ebx, BI_SELECT
        je      .sys
        cmp     ebx, BI_START
        jne     .no
  .sys: cmp     eax, ACT_PICKER                 ; ... with panel actions only
        je      .ok
        cmp     eax, ACT_INV
        jb      .no
        cmp     eax, ACT_MENU
        ja      .no
  .ok:  clc
        ret
  .no:  stc
        ret

; bind_press: ebx = button index, ecx = entry
bind_press:
        call    bind_entry
        cmp     ebx, BI_SELECT                  ; Select / Start: tap actions on release
        je      @f
        cmp     ebx, BI_START
        jne     .go
    @@: call    act_is_hold
        jnc     .ret
  .go:  call    bind_gate
        jc      .ret
        cmp     ebx, BI_B                       ; B (no LT) first ends an NPC speech
        jne     .run
        test    [m_buttons], BTN_LT
        jnz     .run
        cmp     [m_ui_active], 0
        jne     .run
        push    eax
        call    npc_speech_b
        test    eax, eax
        pop     eax
        jnz     .ret
  .run: jmp     act_run
  .ret: ret

; bind_release: ebx = button index
bind_release:
        mov     eax, [bind_mask+ebx*4]
        cmp     [m_cast_active], 0              ; release of the button that holds the cast
        je      @f
        cmp     [m_cast_btn], eax
        jne     @f
        push    eax
        call    cast_stop
        pop     eax
    @@: cmp     [m_lb_btn], eax                 ; show items / swap-or-show held by it
        jne     @f
        call    lb_release
    @@: cmp     ebx, BI_SELECT
        jne     @f
        cmp     [m_pan_used], 0                 ; Select held for an automap pan:
        jne     .ret                            ; not a tap
        jmp     .tap
    @@: cmp     ebx, BI_START
        jne     .ret
  .tap: cmp     [m_combo_used], 0               ; part of the Back + Start failsafe
        jne     .ret
        mov     ecx, [m_bind_pent+ebx*4]        ; LT held at the press ...
        test    [m_buttons], BTN_LT             ; ... or at the release
        jz      @f
        or      ecx, BIND_LT
    @@: call    bind_entry
        call    act_is_hold
        jc      .ret                            ; hold actions ran on the press
        call    bind_gate
        jc      .ret
        jmp     act_run
  .ret: ret

; act_run: eax = action, ebx = button index, [m_bind_label]
act_run:
        cmp     eax, ACT_NONE
        je      .none
        cmp     eax, ACT_SKILL1+9
        ja      @f
        dec     eax                             ; skill_N = the game's skill hotkey N
        stdcall cast_start, eax, [bind_mask+ebx*4], [m_bind_label]
        ret
    @@: cmp     eax, ACT_COUNT
        jae     .none
        jmp     dword [act_jump-ACT_LEFT*4+eax*4]
  .none:
        stdcall ev, fmt_ev_act_none, [m_bind_label], 0, 0, 0, 0, 0
        ret
act_skill11:                                    ; F11 = the game's Skill 11 (cmd 30h)
        stdcall cast_start, FKEY_COUNT, [bind_mask+ebx*4], [m_bind_label]
        ret
act_left:
        call    interact_press                  ; interact with the highlighted
        test    eax, eax                        ; item / object / NPC / exit first
        jnz     @f
        stdcall cast_left_start, [bind_mask+ebx*4], [m_bind_label]
    @@: ret
act_inv:
        stdcall run_cmd, CMD_INVENTORY, [m_bind_label]
        ret
act_char:
        stdcall run_cmd, CMD_CHARACTER, [m_bind_label]
        ret
act_tree:
        stdcall run_cmd, CMD_SKILLTREE, [m_bind_label]
        ret
act_merc:
        jmp     merc_panel
act_automap:
        stdcall run_cmd, CMD_AUTOMAP, [m_bind_label]
        ret
act_menu:                                       ; Esc: game menu, or close the panel
        stdcall ev, fmt_ev_act_menu, [m_bind_label], 0, 0, 0, 0, 0
        jmp     real_esc                        ; key-down + WM_CHAR + key-up
act_swap:
        stdcall run_cmd, CMD_SWAP, [m_bind_label]
        ret
act_show:                                       ; show items while held
        cmp     [m_lb_btn], 0
        jne     .r
        mov     eax, [bind_mask+ebx*4]
        mov     [m_lb_btn], eax
        mov     [m_lb_down], 1
        call    lb_start_hold
  .r:   ret
act_swapshow:                                   ; tap = swap, held LB_HOLD_MS = show items
        cmp     [m_lb_btn], 0
        jne     .r
        mov     eax, [bind_mask+ebx*4]
        mov     [m_lb_btn], eax
        mov     eax, [m_now]
        mov     [m_lb_time], eax
        mov     [m_lb_down], 1
        mov     [m_lb_holding], 0
  .r:   ret
act_belt:                                       ; eax = ACT_BELT1..+3
        sub     eax, ACT_BELT1
        lea     ecx, [eax+CMD_BELT1]
        stdcall run_cmd, ecx, [m_bind_label]
        ret
act_picker:
        jmp     picker_toggle

; lb_hold_tick: a swap_or_show_items button held LB_HOLD_MS (world mode) = show items
lb_hold_tick:
        cmp     [m_lb_down], 0
        je      .r
        cmp     [m_lb_holding], 0
        jne     .r
        cmp     [m_ui_active], 0
        jne     .r
        mov     eax, [m_now]
        sub     eax, [m_lb_time]
        cmp     eax, LB_HOLD_MS
        jb      .r
        call    lb_start_hold
  .r:   ret

; lb_start_hold: hold the key bound to 'Show items' (Alt by default) - the game
; shows the item labels; with the right stick it is also the explicit pick
lb_start_hold:
        mov     [m_lb_holding], 1
        stdcall key_for_cmd, CMD_SHOWITEMS
        test    eax, eax
        jnz     @f
        mov     eax, VK_MENU
    @@: mov     [m_lb_vk], eax
        stdcall ev, fmt_ev_lbhold, eax, 0, 0, 0, 0, 0
        stdcall vkey, [m_lb_vk], 1
        ret

; lb_release: the button that owns show items / swap-or-show was released
lb_release:
        mov     [m_lb_btn], 0
        cmp     [m_lb_down], 0
        je      .r
        mov     [m_lb_down], 0
        cmp     [m_lb_holding], 0
        je      .tap
        mov     [m_lb_holding], 0
        stdcall vkey, [m_lb_vk], 0
        ret
  .tap: cmp     [m_ui_active], 0                ; tap in world mode = swap weapons
        jne     .r
        stdcall run_cmd, CMD_SWAP, sz_swap
  .r:   ret

; npc_speech_b (B = F2 without LT): eax = 1 if B was used to end an NPC speech. An NPC's
; speech that comes before its menu (first meeting, quest news) sets no UI slot,
; so the pad is in world mode and B would be F2 (skill hotkey 2). d2pad knows
; it talks to an NPC (m_npc_talk: set by the interact click on an NPC, cleared
; when the NPC menu (slot 08) opens, by a stick walk, an area change or after
; NPC_TALK_MS), and the game's own NPC speech flag D2C_NPC_SPEECH (1 while the
; speech text shows; the flag the game's Esc skip reads) must be set. Then B sends
; Esc, which ends the speech exactly like the keyboard. An NPC may have several
; speeches queued (Tyrael: Mephisto's defeat, then Izual): the next one starts and
; the next B ends it too (m_npc_talk stays set); after the last one the NPC menu
; (slot 08) opens and the next B closes it in UI mode.
npc_speech_b:
        mov     edx, [m_base]
        xor     eax, eax
        cmp     [m_npc_talk], 0
        je      .r
pv      cmp     dword [edx+D2C_UITABLE+08h*4], 0
        jne     .r
pv      mov     ecx, [edx+D2C_NPC_SPEECH]
        test    ecx, ecx
        jz      .r
        push    ecx
        call    real_esc
        pop     ecx
        stdcall ev, fmt_ev_npc_speech, ecx, 0, 0, 0, 0, 0
        mov     eax, 1
  .r:   ret

; ---------------------------------------------------------------------------
; cast_start(hotkey index 0..9 = F1..F10, button bit): select the skill bound to
; that skill hotkey (game command Skill N, i.e. exactly what its key does, on the
; hand the hotkey was assigned to), then cast with that hand's click - unless the
; skill is select-only (aura / passive, SkillsTxt flags): then it is only selected.
proc cast_start uses ebx esi edi, slot, btn, label
        mov     ebx, [m_base]
        mov     esi, [slot]
        mov     eax, [label]                    ; "X = skill_1" (d2pad.ini binding)
        mov     [m_cast_label], eax
        call    cast_gate                       ; UI / dead / item on the cursor
        jc      .ret
pv      mov     edi, [ebx+D2C_HOTKEY_SKILL+esi*4]
        cmp     edi, -1
        je      .unassigned
        call    cast_preempt                    ; newest button wins
        lea     eax, [esi+CMD_SKILL1]
        cmp     esi, 8
        jb      @f
        lea     eax, [esi+CMD_SKILL9-8]
    @@: mov     [m_cast_cmd], eax
pv      mov     ecx, [ebx+D2C_HOTKEY_LEFT+esi*4]
        neg     ecx
        sbb     ecx, ecx
        neg     ecx
        mov     [m_cast_left], ecx
        mov     eax, sz_right
        test    ecx, ecx
        jz      @f
        mov     eax, sz_left
    @@: stdcall ev, fmt_ev_slot, [m_cast_label], edi, eax, [m_cast_cmd], [g_lskill], [g_rskill]
        stdcall run_cmd, [m_cast_cmd], sz_selectskill
        stdcall skill_flags, edi                ; aura / passive: selecting is all it takes
        test    eax, SKF_SELECTONLY
        jz      .cast
        mov     ecx, sz_sk_passive              ; (masteries carry both bits: passive first)
        test    eax, SKF_PASSIVE
        jnz     @f
        mov     ecx, sz_sk_aura
    @@: stdcall ev, fmt_ev_selonly, [m_cast_label], edi, ecx, eax, 0, 0
        ret
  .cast:
        mov     [m_cast_slot], esi
        mov     [m_cast_skill], edi
        mov     eax, [btn]
        call    cast_arm
        ret
  .unassigned:
        stdcall ev, fmt_ev_unassigned, [m_cast_label], 0, 0, 0, 0, 0
  .ret: ret
endp

; cast_left_start(button bit): A casts whatever skill is on the LEFT hand
; right now with a left click; no skill command runs, so neither hand changes
; (an aura or any skill on the right hand stays).
proc cast_left_start uses ebx esi edi, btn, label
        mov     ebx, [m_base]
        mov     eax, [label]
        mov     [m_cast_label], eax
        call    cast_gate
        jc      .ret
        call    cast_preempt
        mov     [m_cast_left], 1
        mov     [m_cast_cmd], -1
        mov     [m_cast_slot], -1
        mov     eax, [g_lskill]
        mov     [m_cast_skill], eax
        stdcall ev, fmt_ev_aleft, [g_lskill], [g_rskill], 0, 0, 0, 0
        mov     eax, [btn]
        call    cast_arm
        ret
  .ret: ret
endp

; ci_held -> eax = the item HELD on the cursor, else 0. The identify cursor (a
; Tome / Scroll of Identify in the cursor item with cursor mode >= CURMODE_USE,
; see ui_cursor_item) is not held: a map click only ends it, nothing drops.
ci_held:
        mov     eax, [m_base]
pv      cmp     dword [eax+D2C_CURSORMODE], CURMODE_USE
        jge     .use
pv      mov     eax, [eax+D2C_CURSORITEM]
        ret
  .use: xor     eax, eax
        ret

; cast_gate (ebx = D2Client): CF=1 (logged) if no cast may start now.
cast_gate:
        cmp     [m_ui_block], 0
        jne     .blocked
        cmp     [m_pmode], PMODE_DEAD
        je      .blocked
        cmp     [m_pmode], 0
        je      .blocked
        call    ci_held                         ; a click on the map would drop it
        test    eax, eax
        jnz     .cursoritem
        clc
        ret
  .blocked:
        stdcall ev, fmt_ev_skillblocked, [m_cast_label], [m_ui_block], [m_pmode], 0, 0, 0
        stc
        ret
  .cursoritem:
pv      stdcall ev, fmt_ev_ci_world, sz_cast, [ebx+D2C_CURSORITEM], 0, 0, 0, 0
        stc
        ret

; cast_preempt: a cast that is still held is released first (newest button wins).
cast_preempt:
        cmp     [m_cast_active], 0
        je      .ret
        call    cast_stop
        cmp     [m_cast_active], 0
        je      .ret
        call    cast_send_up                    ; try the pending release right now
        mov     [m_cast_active], 0
        call    lock_clear
  .ret: ret

; cast_arm (eax = button bit): the cast goes out from handle_cast this tick.
cast_arm:
        mov     [m_cast_btn], eax
        mov     [m_cast_phase], 0               ; 0 = down pending, 1 = held, 2 = up pending
        mov     [m_cast_holds], 0
        mov     eax, [m_now]
        mov     [m_cast_t0], eax
        mov     [m_cast_unit_id], -1
        mov     [m_cast_active], 1
        mov     [m_tl_id], -1                   ; the lock is chosen by the first click
        mov     [m_tl_armed], 1
        mov     [m_tl_alt], -1
        mov     [m_tl_lost], 0
        mov     [m_tl_idle], 0
        mov     [m_cast_appr], 0                ; run-approach state
        mov     [m_appr_logged], 0
        call    cast_reach_mode                 ; melee (run into reach) or not
        ; the cast's own clicks now own the player's motion. handle_move is
        ; off during a cast and used to keep m_moving = 1 from a stick walk before
        ; the press, so the end of the cast (stick idle) sent a stale stop
        ; L-up one subtile ahead in the OLD walk direction (a step forward) and
        ; armed the stop watch (its retry can back-step: a step back). A stick
        ; still deflected after the cast simply starts a new walk.
        cmp     [m_moving], 0
        je      @f
        stdcall ev, fmt_ev_cast_walkoff, [m_cast_label], [m_sw_active], 0, 0, 0, 0
    @@: mov     [m_moving], 0
        mov     [m_sw_active], 0
        ret

cast_stop:
        cmp     [m_cast_phase], 0
        jne     @f
        mov     [m_cast_active], 0              ; down never went out: nothing to release
        jmp     lock_clear
    @@: mov     [m_cast_phase], 2
        ret

; skill_flags(skill id) -> eax = SkillsTxt flags dword (+4), or 0 if unknown.
; SkillsTxt = [sgptDataTables]+B98, count +BA0, 0x23C per record (D2Client +17F0).
proc skill_flags id
        mov     ecx, [m_base]
        gm_dtvar ecx                            ; -> D2Common's sgptDataTables variable
        test    ecx, ecx
        jz      .zero
        mov     ecx, [ecx]
        test    ecx, ecx
        jz      .zero
        mov     eax, [id]
        test    eax, eax
        js      .zero
        cmp     eax, [ecx+DT_SKILLSCOUNT]
        jge     .zero
        imul    eax, eax, SKILLSTXT_SIZE
        add     eax, [ecx+DT_SKILLSTXT]
        mov     eax, [eax+SKT_FLAGS]
        ret
  .zero:
        xor     eax, eax
        ret
endp

; skill_range(skill id) -> eax = skills.txt 'range' (SkillsTxt +14h byte: 0 none, 1 h2h,
; 2 rng, 3 both, 4 loc; D2MOO layout, verified in game), or -1 if unknown.
proc skill_range id
        mov     ecx, [m_base]
        gm_dtvar ecx
        test    ecx, ecx
        jz      .unk
        mov     ecx, [ecx]
        test    ecx, ecx
        jz      .unk
        mov     eax, [id]
        test    eax, eax
        js      .unk
        cmp     eax, [ecx+DT_SKILLSCOUNT]
        jge     .unk
        imul    eax, eax, SKILLSTXT_SIZE
        add     eax, [ecx+DT_SKILLSTXT]
        movzx   eax, byte [eax+SKT_RANGE]
        ret
  .unk: or      eax, -1
        ret
endp

; cast_reach_mode: at every cast press. m_cast_rngt = the skill's range type,
; m_cast_melee = 1 for melee reach (h2h, or 'both' with no bow / crossbow equipped).
cast_reach_mode:
        push    esi
        mov     [m_cast_melee], 0
        mov     [m_cast_wpn], 0
        stdcall skill_range, [m_cast_skill]
        mov     [m_cast_rngt], eax
        cmp     eax, SKR_H2H
        je      .melee
        cmp     eax, SKR_BOTH
        jne     .log
        call    ranged_weapon                   ; eax = ItemTypes code of a bow / crossbow, or 0
        mov     [m_cast_wpn], eax
        test    eax, eax
        jnz     .log
  .melee:
        mov     [m_cast_melee], 1
  .log: mov     esi, sz_reach_ranged
        cmp     [m_cast_melee], 0
        je      @f
        mov     esi, sz_reach_melee
    @@: stdcall ev, fmt_ev_reach, [m_cast_label], [m_cast_skill], [m_cast_rngt], [m_cast_wpn], esi, 0
        pop     esi
        ret

; ranged_weapon -> eax = ItemTypes code of an equipped bow / crossbow (weapon hand
; body locations 4 / 5, item node 3 = equipped), else 0.
ranged_weapon:
        push    esi edi
        call    rf_resolve                      ; D2Common #11088 GetItemType
        jc      .no
        mov     eax, [m_player]
        test    eax, eax
        jz      .no
        mov     eax, [eax+UNIT_INVENTORY]
        test    eax, eax
        jz      .no
        mov     esi, [eax+INV_FIRSTITEM]
        xor     edi, edi
  .it:  test    esi, esi
        jz      .no
        inc     edi
        cmp     edi, 400
        ja      .no
        mov     eax, [esi+UNIT_DATA]
        test    eax, eax
        jz      .no
        cmp     dword [esi+UNIT_TYPE], 4
        jne     .next
        cmp     byte [eax+ITEMDATA_NODE], 3
        jne     .next
        mov     cl, [eax+ITEMDATA_BODYLOC]
        cmp     cl, 4
        je      .chk
        cmp     cl, 5
        jne     .next
  .chk: stdcall item_type_code, esi
        mov     ecx, ranged_codes
  .c:   mov     edx, [ecx]
        test    edx, edx
        jz      .next
        cmp     eax, edx
        je      .yes
        add     ecx, 4
        jmp     .c
  .next:
        mov     eax, [esi+UNIT_DATA]
        mov     esi, [eax+ITEMDATA_NEXT]
        jmp     .it
  .yes: pop     edi esi
        ret
  .no:  xor     eax, eax
        pop     edi esi
        ret

; item_type_code(item) -> eax = ItemTypes.txt code (4 chars) of the item's type, or 0
proc item_type_code item
        stdcall [pGetItemType], [item]
        mov     ecx, [m_base]
        gm_dtvar ecx
        test    ecx, ecx
        jz      .no
        mov     ecx, [ecx]
        test    ecx, ecx
        jz      .no
        test    eax, eax
        js      .no
        cmp     eax, [ecx+DT_ITEMTYPESCOUNT]
        jge     .no
        imul    eax, eax, ITEMTYPES_SIZE
        add     eax, [ecx+DT_ITEMTYPES]
        mov     eax, [eax]
        ret
  .no:  xor     eax, eax
        ret
endp

; log_skill_flags: once per game - the SkillsTxt flags of reference skills, so the
; aura / passive bits are visible in the log.
log_skill_flags:
        push    esi
        xor     esi, esi
  .l:   movzx   eax, word [skf_ref_ids+esi*2]
        test    eax, eax
        jz      .d
        push    eax
        stdcall skill_flags, eax
        pop     ecx
        mov     edx, eax
        and     edx, SKF_SELECTONLY
        stdcall ev, fmt_ev_skf, ecx, eax, edx, 0, 0, 0
        inc     esi
        jmp     .l
  .d:   pop     esi
        ret

; ---------------------------------------------------------------------------
; target lock. While a cast button is held, the unit chosen by the first
; click (auto-target) stays the target while it is alive, selectable and within
; LOCK_RANGE2 (1.5 x the auto-target range) - a closer monster does not steal it.
; Only when it dies / vanishes / leaves that range is a new one picked (and locked).
; The right stick (manual aim) still overrides without touching the lock; the
; release of the button clears it (lock_clear).
; lock_target -> eax = target unit or 0 (ground). ebp is preserved.
lock_target:
        push    esi ebp
        mov     ebp, [m_base]
        cmp     [m_tl_id], -1
        je      .new
        stdcall find_unit, 1, [m_tl_id]
        test    eax, eax
        jz      .gone
        mov     esi, eax
        mov     [m_cu_nocone], 1                ; any direction ...
        mov     eax, [cfg_lock2]                ; ... out to lock_range_factor x the range
        mov     [m_cu_range2], eax
        call    check_unit                      ; eax = dist^2 or -1 (m_cu_why = reason)
        mov     [m_cu_nocone], 0
        ; Do not restore the range through eax here: that would
        ; overwrite the check result, so 'cmp eax,-1' never matched: a dead
        ; locked monster (its corpse stays in the unit table) would never be "lost".
        ; Every hold click would then go to the corpse as a UNIT target (no
        ; stand-still flag) and the game would walk the player to / around it.
        mov     ecx, [cfg_trange2]              ; restore the range WITHOUT touching eax
        mov     [m_cu_range2], ecx
        cmp     eax, -1
        je      .lost
        mov     [m_tl_d2], eax
        ; evidence / debugging: would the plain pick (nearest in the cone or
        ; the melee bubble) be another unit now? Logged once per other unit.
        call    scan_targets
        test    eax, eax
        jz      .keep
        cmp     eax, esi
        je      .keep
        mov     ecx, [eax+UNIT_ID]
        cmp     ecx, [m_tl_alt]
        je      .keep
        mov     [m_tl_alt], ecx
        inc     [g_lock_kept]
        stdcall ev, fmt_ev_lock_kept, [m_tl_id], [m_tl_d2], ecx, [eax+UNIT_TXT], [m_bestd2], [m_cast_label]
  .keep:
        mov     eax, esi
        pop     ebp esi
        ret
  .gone:
        mov     [m_cu_why], sz_why_gone
        mov     esi, 0
  .lost:
        mov     eax, [m_cu_d2]
        stdcall ev, fmt_ev_lock_lost, [m_tl_id], [m_tl_txt], [m_cu_why], eax, [m_cast_label], 0
        mov     eax, [m_tl_id]                  ; remembered for the normal-level
        mov     [m_tl_lost_id], eax             ; "lost -> new lock / no target" line
        mov     eax, [m_tl_txt]
        mov     [m_tl_lost_txt], eax
        mov     eax, [m_cu_why]
        mov     [m_tl_lost_why], eax
        mov     [m_tl_lost], 1
        mov     [m_tl_id], -1
        inc     [g_lock_retargets]
        ; the facing used by the cone is the LAST stick direction - stale
        ; while the button is held with the stick idle, so the next monster of the
        ; pack (beside or behind, 3..15 subtiles) was never picked; the hold fell
        ; back to the facing point, or locked a far monster ahead and walked to it.
        ; Retarget = the nearest live hostile in ANY direction within the range,
        ; unless the left stick is aimed right now (then the cone first).
        call    lstick_dz                       ; CF=1 = stick idle
        jnc     .new
        call    scan_any
        test    eax, eax
        jnz     .got
        jmp     .none
  .new: call    scan_targets                    ; the pick: cone + melee bubble
        test    eax, eax
        jnz     .got
        call    scan_any                        ; nothing there: nearest anywhere in range
        test    eax, eax
        jz      .none
  .got: mov     esi, eax
        mov     ecx, [esi+UNIT_ID]
        mov     [m_tl_id], ecx
        mov     edx, [esi+UNIT_TXT]
        mov     [m_tl_txt], edx
        inc     [g_locks]
        mov     [m_tl_alt], -1
        stdcall ev, fmt_ev_lock_on, ecx, edx, [m_bestd2], [m_cast_label], [m_tl_armed], 0
        mov     [m_tl_armed], 0
        cmp     [m_tl_lost], 0
        jne     .gotlost
        cmp     [m_tl_idle], 0                  ; the hold was idle (no target) and
        je      .gotret                         ; a monster just came into range
        mov     [m_tl_idle], 0
        stdcall ev, fmt_ev_appeared, [m_cast_label], [m_tl_id], [m_tl_txt], [m_bestd2], 0, 0
        jmp     .gotret
  .gotlost:
        mov     [m_tl_idle], 0
        mov     [m_tl_lost], 0
        stdcall ev, fmt_ev_relock, [m_tl_lost_id], [m_tl_lost_why], [m_cast_label], [m_tl_id], [m_tl_txt], [m_bestd2]
  .gotret:
        mov     eax, esi
        pop     ebp esi
        ret
  .none:
        ; truly no valid target: the hold clicks go to the facing point with
        ; the stand-still flag (cast_click), so the character casts in place and
        ; never walks. Logged once per hold until a target is locked again.
        cmp     [m_tl_lost], 0
        je      .idle
        mov     [m_tl_lost], 0
        mov     [m_tl_idle], 1
        stdcall ev, fmt_ev_relock_none, [m_tl_lost_id], [m_tl_lost_txt], [m_tl_lost_why], [m_cast_label], 0, 0
        jmp     .zero
  .idle:
        cmp     [m_tl_idle], 0
        jne     .zero
        mov     [m_tl_idle], 1
        stdcall ev, fmt_ev_notarget, [m_cast_label], 0, 0, 0, 0, 0
  .zero:
        xor     eax, eax
        pop     ebp esi
        ret

; scan_any -> eax = nearest live hostile selectable monster within the
; auto-target range in ANY direction (no cone), or 0.
scan_any:
        mov     [m_cu_nocone], 1
        call    scan_targets
        mov     [m_cu_nocone], 0
        ret

; lock_clear: drop the lock (button released / cast pre-empted / reset), logged.
lock_clear:
        mov     [m_tl_armed], 0
        cmp     [m_tl_id], -1
        je      .ret
        stdcall ev, fmt_ev_lock_off, [m_tl_id], [m_tl_txt], [m_cast_label], 0, 0, 0
        mov     [m_tl_id], -1
  .ret: ret

; handle_cast: issue the pending down, the hold repeats, the pending up.
handle_cast:
        cmp     [m_cast_active], 0
        je      .ret
        cmp     [m_ui_block], 0
        je      @f
        cmp     [m_cast_phase], 0
        je      .drop
        mov     [m_cast_phase], 2
    @@: mov     eax, [m_cast_phase]
        cmp     eax, 2
        je      cast_send_up
        cmp     eax, 1
        je      .hold
        ; phase 0: first click
        call    compute_target
        call    run_approach                    ; out of melee reach -> RUN there
        jnc     .apdown
        mov     eax, CLICK_RIGHT_DOWN
        cmp     [m_cast_left], 0
        je      @f
        mov     eax, CLICK_LEFT_DOWN
    @@: call    cast_click
        test    eax, eax
        jz      .ret
        mov     [m_cast_phase], 1
        mov     eax, [m_now]
        mov     [m_cast_last], eax
        call    log_cast_down
        ret
  .hold:
        mov     eax, [m_now]
        sub     eax, [m_cast_last]
        cmp     eax, [cast_ms]
        jb      .ret
        call    compute_target
        call    run_approach
        jnc     .aphold
        mov     eax, CLICK_RIGHT_HOLD
        cmp     [m_cast_appr], 0                ; just arrived from a run-approach:
        je      .hk                             ; the attack starts with a fresh down
        mov     [m_cast_appr], 0
        mov     eax, CLICK_RIGHT_DOWN
        cmp     [m_cast_left], 0
        je      @f
        mov     eax, CLICK_LEFT_DOWN
    @@: jmp     .hc
  .hk:
        cmp     [m_cast_left], 0
        je      @f
        mov     eax, CLICK_LEFT_HOLD
    @@:
  .hc:  call    cast_click
        test    eax, eax
        jz      .ret
        inc     [m_cast_holds]
        mov     eax, [m_now]
        mov     [m_cast_last], eax
        mov     eax, [m_t_unit]                 ; log target changes during a hold
        xor     ecx, ecx
        dec     ecx
        test    eax, eax
        jz      @f
        mov     ecx, [eax+UNIT_ID]
    @@: cmp     ecx, [m_cast_unit_id]
        je      .ret
        call    log_cast_down
  .ret: ret
  .drop:
        mov     [m_cast_active], 0
        jmp     lock_clear
  .apdown:                                      ; phase 0 went out as a run-approach click
        test    eax, eax
        jz      .ret
        mov     [m_cast_phase], 1
        mov     eax, [m_now]
        mov     [m_cast_last], eax
        ret
  .aphold:
        test    eax, eax
        jz      .ret
        inc     [m_cast_holds]
        mov     eax, [m_now]
        mov     [m_cast_last], eax
        ret

; run_approach: keeps the character RUNNING (not walking) while it approaches a
; locked target. For a melee skill on a unit (skills.txt range h2h, or
; 'both' without a bow), ClickMap's skill-on-unit path (+1BC40 -> +1A060) only sends
; the skill request and the GAME walks the player into reach, at walking speed
; whatever the run bit of the click (measured: 9.5 subtiles/s, the stick's run 13.9).
; So while the locked unit is farther than RUN_APPR_REACH2, d2pad sends its own RUN
; move instead - a ground L-down with the run flag 8 at the target's subtile, exactly
; like a running stick walk (verified 13.9 sub/s) - and attacks once in reach.
; The game's Run/Walk toggle is neither read nor changed.
; -> CF=1: no approach needed (cast normally); CF=0: handled, eax = click result.
run_approach:
        cmp     [m_cast_melee], 0
        je      .no
        mov     ecx, [m_t_unit]
        test    ecx, ecx
        jz      .no
        mov     eax, [m_t_x]
        sub     eax, [m_px]
        imul    eax, eax
        mov     edx, [m_t_y]
        sub     edx, [m_py]
        imul    edx, edx
        add     eax, edx
        cmp     eax, RUN_APPR_REACH2
        jbe     .no
        mov     [m_appr_d2], eax
        cmp     [m_appr_logged], 0
        jne     @f
        mov     [m_appr_logged], 1
        inc     [g_run_apprs]
        stdcall ev, fmt_ev_appr, [m_cast_label], [ecx+UNIT_ID], [ecx+UNIT_TXT], eax, 0, 0
    @@: mov     [m_cast_appr], 1
        mov     [m_cast_type], CLICK_LEFT_DOWN
        mov     [m_cast_flags], CLICK_FLAGS_NORMAL
        stdcall click_world, CLICK_LEFT_DOWN, [m_t_x], [m_t_y], CLICK_FLAGS_NORMAL, 0
        push    eax
        stdcall ev, fmt_ev_appr_click, [m_t_x], [m_t_y], [m_appr_d2], eax, 0, 0
        pop     eax
        clc
        ret
  .no:  stc
        ret

cast_send_up:
        ; the release is always a GROUND click at the last target point with
        ; the stand-still flag (cast_click adds it when m_t_unit = 0). An up-click
        ; (type 2 / 5) walks the player to the release point, and the last
        ; target unit may be dead or freed by now (its pointer is up to a tick old).
        mov     [m_t_unit], 0
        mov     eax, CLICK_RIGHT_UP
        cmp     [m_cast_left], 0
        je      @f
        mov     eax, CLICK_LEFT_UP
    @@: call    cast_click                      ; at the last target
        test    eax, eax
        jz      .ret
        mov     [m_cast_active], 0
        mov     eax, [m_now]
        sub     eax, [m_cast_t0]
        stdcall ev, fmt_ev_castup, [m_cast_label], [m_cast_holds], eax, [g_lskill], [g_rskill], 0
        call    lock_clear                      ; releasing the button ends the lock
  .ret: ret

; cast_click: eax = ClickMap type. Uses m_t_unit / m_t_x / m_t_y.
cast_click:
        push    ebx
        mov     ebx, eax
        mov     [m_cast_type], eax
        mov     eax, [m_base]
pv      add     eax, D2C_CLICKFLAGS             ; the flags the game itself would pass (run / stand-still)
        call    eax
        ; always RUN when a cast click moves the player (a melee skill on a unit
        ; out of reach - e.g. a fleeing Blood Raven): +427C0 above only sets the run bit 8
        ; while the game's Run key (command 22h, [+11C3E8]) is held or its Toggle
        ; Run/Walk (command 23h 'R', [+11C3EC]) is on, so with the game in walk mode the
        ; approach walked. Bit 8 is OR-ed into this click only; d2pad changes no game
        ; state, so the player's R toggle is untouched (it still governs the keyboard /
        ; mouse), and the stand-still bit 4 (Shift) passes through as before. The
        ; interact walk-to (interact_click) and stick runs already pass bit 8 themselves.
        or      eax, CLICK_FLAG_RUN
        cmp     [m_t_unit], 0
        jne     @f
        or      eax, CLICK_FLAG_SHIFT           ; ground target (either hand): stand still - verified in
    @@: mov     [m_cast_flags], eax             ; game: without it a held right-click Attack walks forward
        stdcall click_world, ebx, [m_t_x], [m_t_y], eax, [m_t_unit]
        pop     ebx
        ret

log_cast_down:
        push    esi edi
        mov     eax, [m_t_unit]
        or      esi, -1
        xor     edi, edi
        test    eax, eax
        jz      @f
        mov     esi, [eax+UNIT_ID]
        mov     edi, [eax+UNIT_TXT]
    @@: mov     [m_cast_unit_id], esi
        mov     eax, [m_t_kind]
        mov     eax, [target_kind_names+eax*4]
        stdcall ev, fmt_ev_cast, [m_cast_label], eax, [m_t_x], [m_t_y], esi, edi
        stdcall ev, fmt_ev_cast2, [m_cast_type], [g_sx], [g_sy], [m_cast_flags], [m_cast_holds], 0
        pop     edi esi
        ret

; ---------------------------------------------------------------------------
; update_aim: facing from the left stick (screen direction, unit vector), fine
; aim from the right stick.
update_aim:
        mov     eax, [pad_lstick]
        call    stick_dir
        jc      @f
        fld     [f_tx]
        fstp    [m_face_x]
        fld     [f_ty]
        fstp    [m_face_y]
        mov     [m_face_set], 1
    @@: mov     [m_aim_active], 0
        cmp     [m_pan_active], 0               ; the stick pans the automap
        jne     .ret
        mov     eax, [pad_rstick]
        call    stick_dir
        jc      .ret
        mov     [m_aim_active], 1
        fld     [f_tx]
        fstp    [m_aim_x]
        fld     [f_ty]
        fstp    [m_aim_y]
        fld     [f_tmag]
        fstp    [m_aim_mag]
  .ret: ret

; stick_dir: eax = packed X|Y<<16 (XInput, +Y up). CF=1 inside the deadzone.
; Out: f_tx, f_ty = unit SCREEN direction (x right, y down); f_tmag 0..1.
stick_dir:
        movsx   ecx, ax
        sar     eax, 16
        mov     [m_sx], ecx
        neg     eax
        mov     [m_sy], eax
        imul    ecx, ecx
        imul    eax, eax
        add     eax, ecx
        cmp     eax, [cfg_dz2]                  ; [Movement] deadzone
        jbe     .dz
        fild    [m_sx]
        fmul    st0, st0
        fild    [m_sy]
        fmul    st0, st0
        faddp
        fsqrt                                   ; |s|
        fild    [m_sx]
        fdiv    st0, st1
        fstp    [f_tx]
        fild    [m_sy]
        fdiv    st0, st1
        fstp    [f_ty]
        fisub   [i_deadzone]                    ; (|s| - DZ) / (32767 - DZ), clamped
        fidiv   [i_dzspan]
        fld1
        fcom    st1
        fnstsw  ax
        sahf
        jae     @f                              ; 1 >= m
        fxch
    @@: fstp    st0
        fstp    [f_tmag]
        clc
        ret
  .dz:  stc
        ret

; ---------------------------------------------------------------------------
; compute_target -> m_t_unit (0 = ground point), m_t_x, m_t_y (world subtiles),
; m_t_kind (0 facing point, 1 auto-target unit, 2 right-stick aim point).
compute_target:
        cmp     [m_aim_active], 0
        je      .auto
        fld     [m_aim_x]
        fstp    [f_dx]
        fld     [m_aim_y]
        fstp    [f_dy]
        fld     [m_aim_mag]                     ; 6..10 subtiles by deflection
        fmul    [f_four]
        fadd    [f_six]
        fst     [f_dmin]
        fadd    [f_one]
        fstp    [f_dmax]
        call    dir_target
        mov     [m_t_x], eax
        mov     [m_t_y], ecx
        mov     [m_t_unit], 0
        mov     [m_t_kind], 2
        ret
  .auto:
        mov     [m_t_unit], 0
        cmp     [m_town], 0
        jne     .point
        call    lock_target                     ; the locked unit, else a new pick
        test    eax, eax
        jz      .point
        mov     [m_t_unit], eax
        mov     [m_t_kind], 1
        mov     ecx, eax
        mov     eax, [m_base]
pv      add     eax, D2C_GETUNITX
        call    eax
        mov     [m_t_x], eax
        mov     ecx, [m_t_unit]
        mov     eax, [m_base]
pv      add     eax, D2C_GETUNITY
        call    eax
        mov     [m_t_y], eax
        ret
  .point:
        call    face_vector
        fild    [i_castmin]
        fst     [f_dmin]
        fadd    [f_two]
        fstp    [f_dmax]
        call    dir_target
        mov     [m_t_x], eax
        mov     [m_t_y], ecx
        mov     [m_t_kind], 0
        ret

; face_vector: f_dx/f_dy = facing (default: screen down until the stick is used)
face_vector:
        cmp     [m_face_set], 0
        jne     @f
        fldz
        fstp    [m_face_x]
        fld1
        fstp    [m_face_y]
    @@: fld     [m_face_x]
        fstp    [f_dx]
        fld     [m_face_y]
        fstp    [f_dy]
        ret

; ---------------------------------------------------------------------------
; scan_targets -> eax = nearest live, hostile, selectable monster within
; TARGET_RANGE subtiles inside a +-45 deg cone (screen space) around the facing
; direction, or 0. Walks the monster bucket table D2Client+10A608 + 1*200h.
scan_targets:
        push    ebx esi edi ebp
        call    face_vector
        mov     ebp, [m_base]
pv      lea     ebx, [ebp+D2C_UNIT_TABLE+200h]  ; type 1 = monsters
        mov     [m_best], 0
        mov     eax, [cfg_trange2]              ; [Targeting] auto_target_range
        inc     eax
        mov     [m_bestd2], eax
        mov     [m_scan_n], 0
        mov     [m_scan_logged], 0
        xor     edi, edi                        ; bucket
  .bucket:
        mov     esi, [ebx+edi*4]
  .chain:
        test    esi, esi
        jz      .nextbucket
        inc     [m_scan_n]
        cmp     [m_scan_n], 4096                ; corrupted chain guard
        ja      .done
        call    check_unit                      ; esi = unit -> eax = d2 or -1
        cmp     eax, [m_bestd2]
        jae     @f
        mov     [m_bestd2], eax
        mov     [m_best], esi
    @@: mov     esi, [esi+UNIT_HASHNEXT]
        jmp     .chain
  .nextbucket:
        inc     edi
        cmp     edi, 128
        jb      .bucket
  .done:
        call    scan_log_tick
        mov     eax, [m_scan_n]
        mov     [g_scan_n], eax
        mov     eax, [m_best]
        pop     ebp edi esi ebx
        ret

; check_unit: esi = UnitAny*, ebp = D2Client base. eax = world dist^2, or
; -1 if not a valid target. Optional debug log (D2PAD_SCANLOG=1).
check_unit:
        push    ebx edi
        mov     [m_cu_d2], 0FFFFh
        mov     [m_cu_align], 0
        mov     [m_cu_why], sz_why_type
        cmp     dword [esi+UNIT_TYPE], 1
        jne     .no
        cmp     esi, [m_player]
        je      .no
        mov     [m_cu_why], sz_why_dead
        mov     eax, [esi+UNIT_MODE]
        cmp     eax, MODE_DEATH
        je      .no
        cmp     eax, MODE_DEAD
        je      .no
        mov     [m_cu_flags], 0                 ; MonStats flags (npc bit)
        mov     eax, [esi+UNIT_DATA]
        test    eax, eax
        jz      @f
        mov     eax, [eax+MONDATA_TXT]
        test    eax, eax
        jz      @f
        mov     eax, [eax+MONTXT_FLAGS]
        mov     [m_cu_flags], eax
    @@: mov     [m_cu_why], sz_why_npc
        test    [m_cu_flags], MONFLAG_NPC
        jnz     .no
        mov     [m_cu_why], sz_why_owner        ; owned by our player (summons / mercenary)
        cmp     dword [esi+UNIT_OWNERTYPE], 0   ; verified in game: wild monsters have
        jne     @f                              ; owner type 0 / owner id 0
        mov     eax, [esi+UNIT_OWNERID]
        test    eax, eax
        jz      @f
        mov     ecx, [m_player]
        cmp     eax, [ecx+UNIT_ID]
        je      .no
    @@: mov     [m_cu_why], sz_why_ally
        stdcall get_stat, esi, STAT_ALIGNMENT
        mov     [m_cu_align], eax
        cmp     eax, 2                          ; 2 = ally (BH IsValidMonster)
        je      .no
        mov     [m_cu_why], sz_why_select
pv      lea     eax, [ebp+D2C_UNITTESTSELECT]
        gc_uts  eax, esi, 0, 0, 0
        test    eax, eax
        jz      .no
        ; distance
        mov     ecx, esi
pv      lea     eax, [ebp+D2C_GETUNITX]
        call    eax
        sub     eax, [m_px]
        mov     ebx, eax                        ; dx
        mov     ecx, esi
pv      lea     eax, [ebp+D2C_GETUNITY]
        call    eax
        sub     eax, [m_py]
        mov     edi, eax                        ; dy
        mov     [m_cu_why], sz_why_range
        mov     eax, ebx
        imul    eax, eax
        mov     ecx, edi
        imul    ecx, ecx
        add     eax, ecx
        mov     [m_cu_d2], eax
        cmp     eax, [m_cu_range2]              ; TARGET_RANGE^2, LOCK_RANGE2 for a lock check
        ja      .no
        cmp     [m_cu_nocone], 0                ; danger scan: any direction
        jne     .yes
        cmp     eax, MELEE_BUBBLE*MELEE_BUBBLE  ; adjacent enemies count from any side
        jbe     .yes                            ; (verified need: Fallen hitting from behind)
        ; cone, screen space: v = (16(dx-dy), 8(dx+dy)); dot(v, f) >= cos45 * |v|
        mov     [m_cu_why], sz_why_cone
        mov     eax, ebx
        sub     eax, edi
        shl     eax, 4
        mov     [m_cu_vx], eax
        lea     eax, [ebx+edi]
        shl     eax, 3
        mov     [m_cu_vy], eax
        fild    [m_cu_vx]
        fmul    [f_dx]
        fild    [m_cu_vy]
        fmul    [f_dy]
        faddp                                   ; dot
        fild    [m_cu_vx]
        fmul    st0, st0
        fild    [m_cu_vy]
        fmul    st0, st0
        faddp
        fsqrt
        fmul    [f_cos45]                       ; st0 = cos45*|v|, st1 = dot
        fcompp                                  ; compare st0 with st1
        fnstsw  ax
        sahf
        ja      .no                             ; cos45*|v| > dot -> outside the cone
  .yes: mov     [m_cu_why], sz_why_ok
        mov     eax, [m_cu_d2]
        call    .log
        pop     edi ebx
        ret
  .no:  call    .log
        or      eax, -1
        pop     edi ebx
        ret
  .log:
if DEV
        cmp     [scan_log], 0
        je      .lr
        mov     ecx, [m_now]
        sub     ecx, [m_scan_last_log]
        cmp     ecx, 1000
        jb      .lr
        cmp     dword [esi+UNIT_TYPE], 1
        jne     .lr
        inc     [m_scan_logged]
        cmp     [m_scan_logged], 16
        ja      .lr
        push    eax
        mov     ecx, [esi+UNIT_MODE]
        shl     ecx, 16
        or      ecx, [esi+UNIT_TXT]
        mov     edx, [esi+UNIT_OWNERTYPE]
        shl     edx, 16
        or      dx, word [esi+UNIT_OWNERID]
        push    ecx
        mov     ecx, [m_cu_d2]
        cmp     ecx, 0FFFFh
        jbe     @f
        mov     ecx, 0FFFFh
    @@: mov     eax, [m_cu_align]
        shl     eax, 16
        or      eax, ecx
        pop     ecx
        stdcall ev, fmt_ev_scan, [esi+UNIT_ID], ecx, [m_cu_flags], edx, eax, [m_cu_why]
        pop     eax
end if
  .lr:  ret

; called by the main tick after a scan pass to rate-limit the debug log
scan_log_tick:
if DEV
        cmp     [m_scan_logged], 0
        je      @f
        mov     eax, [m_now]
        mov     [m_scan_last_log], eax
        mov     [m_scan_logged], 0
    @@:
end if
        ret

; ---------------------------------------------------------------------------
; dir_target: in f_dx/f_dy (screen direction), f_dmin/f_dmax (subtiles), player
; m_pfx/m_pfy (16.16). Out: eax/ecx = integer world target whose direction from
; the player's FRACTIONAL position is closest to the requested one, trying
; distances dmin..dmax in 0.25 steps (ClickMap snaps targets to whole subtiles;
; picking the best-rounded candidate removes the original +-8 deg quantisation).
; f_err = sin(angle error) of the chosen target.
dir_target:
        ; world direction: x = sx/32 + sy/16, y = sy/16 - sx/32  (x32: sx+2sy, 2sy-sx)
        fld     [f_dy]
        fadd    st0, st0
        fld     st0
        fadd    [f_dx]
        fstp    [f_wx]
        fsub    [f_dx]
        fstp    [f_wy]
        fld     [f_wx]
        fmul    st0, st0
        fld     [f_wy]
        fmul    st0, st0
        faddp
        fsqrt
        fld     [f_wx]
        fdiv    st0, st1
        fstp    [f_wx]
        fld     [f_wy]
        fdivrp  st1, st0                        ; st0 = wy/|w|
        fstp    [f_wy]
        ; fractional player position
        mov     eax, [m_pfx]
        mov     dword [q_tmp], eax
        mov     dword [q_tmp+4], 0
        fild    qword [q_tmp]
        fmul    [f_inv65536]
        fstp    [f_px]
        mov     eax, [m_pfy]
        mov     dword [q_tmp], eax
        fild    qword [q_tmp]
        fmul    [f_inv65536]
        fstp    [f_py]
        fld     [f_two]
        fstp    [f_err]
        fld     [f_dmin]
        fstp    [f_cur]
  .loop:
        fld     [f_cur]
        fmul    [f_wx]
        fadd    [f_px]
        fistp   [m_ti_x]
        fld     [f_cur]
        fmul    [f_wy]
        fadd    [f_py]
        fistp   [m_ti_y]
        fild    [m_ti_x]
        fsub    [f_px]
        fstp    [f_vx]
        fild    [m_ti_y]
        fsub    [f_py]
        fstp    [f_vy]
        fld     [f_vx]
        fmul    st0, st0
        fld     [f_vy]
        fmul    st0, st0
        faddp
        fsqrt                                   ; |v|
        fld     [f_vx]
        fmul    [f_wy]
        fld     [f_vy]
        fmul    [f_wx]
        fsubp   st1, st0                        ; cross = vx*wy - vy*wx
        fabs
        fdivrp  st1, st0                        ; |cross| / |v|
        fcom    [f_err]
        fnstsw  ax
        sahf
        jae     .worse
        fstp    [f_err]
        mov     eax, [m_ti_x]
        mov     [m_best_x], eax
        mov     eax, [m_ti_y]
        mov     [m_best_y], eax
        jmp     .step
  .worse:
        fstp    st0
  .step:
        fld     [f_cur]
        fadd    [f_quarter]
        fst     [f_cur]
        fcomp   [f_dmax]
        fnstsw  ax
        sahf
        jbe     .loop
        mov     eax, [m_best_x]
        mov     ecx, [m_best_y]
        ret

; ---------------------------------------------------------------------------
; handle_move: stick walking, now with the precise direction and paused
; while a skill button is held (the stick then only aims).
handle_move:
        call    ia_pause_tick                   ; m_ia_hold = stick paused for an interact walk
        cmp     [m_ui_block], 0
        je      @f
        mov     [m_moving], 0
        ret
    @@: cmp     [m_cast_active], 0
        jne     .ret
        cmp     [m_pmode], PMODE_DEAD
        je      .ret
        cmp     [m_ia_hold], 0                  ; an interact click (A) went out -
        je      @f                              ; let the game walk there and pick up / open /
        mov     [m_moving], 0                   ; talk; a stick click (or a stop click) would
        ret                                     ; cancel it. State-driven end: ia_pause_tick
    @@: call    ci_held                         ; item on the cursor -> a map click
        test    eax, eax                        ; would drop it: no stick walking
        jz      .noci
        mov     [m_moving], 0
        cmp     [m_ci_warned], 0
        jne     .ret
        mov     [m_ci_warned], 1
        stdcall ev, fmt_ev_ci_world, sz_walk, eax, 0, 0, 0, 0
        ret
  .noci:
        mov     [m_ci_warned], 0
        mov     eax, [pad_lstick]
        call    stick_dir
        jc      .released
        mov     [m_sw_active], 0
        fld     [f_tx]                          ; remembered for the stop click on release
        fst     [m_mv_dx]
        fstp    [f_dx]
        fld     [f_ty]
        fst     [m_mv_dy]
        fstp    [f_dy]
        cmp     [m_moving], 0
        je      .issue
        mov     eax, [m_now]
        sub     eax, [m_last_click]
        cmp     eax, [dv_repeat]
        jb      .ret
  .issue:
        ; deflection -> walk / run and look-ahead. The game pushes walk
        ; targets closer than 3 (walking) / 5 (running) subtiles out to that
        ; minimum, measured from the integer subtile (+186A0) - which brings the
        ; +-8 deg rounding back - so targets stay at or beyond the minimum:
        ; light deflection (< dv_walkpct %) walks (no run flag) 3 subtiles ahead,
        ; more runs amin..amax ahead scaled by the deflection.
        mov     [m_mv_flags], CLICK_FLAGS_NORMAL
        fild    [dv_walkpct]
        fmul    [f_pct]
        fcomp   [f_tmag]
        fnstsw  ax
        sahf
        jbe     .run                            ; threshold <= mag: run
        mov     [m_mv_flags], 0
        fild    [dv_wlook]
        jmp     .look
  .run: fild    [dv_amax]
        fisub   [dv_amin]
        fmul    [f_tmag]
        fiadd   [dv_amin]
  .look:
        fmul    [f_quarter]
        fst     [f_dmin]
        fild    [dv_span]
        fmul    [f_quarter]
        faddp
        fstp    [f_dmax]
        call    dir_target
        mov     [g_tx], eax
        mov     [g_ty], ecx
        fld     [f_err]
        fmul    [f_thousand]
        fistp   [g_move_err]                    ; sin(error) x 1000 ~ milliradians
        stdcall click_world, CLICK_LEFT_DOWN, eax, ecx, [m_mv_flags], 0
        test    eax, eax
        jz      .ret                            ; busy this frame: retry next tick
        call    mv_first_click                  ; latency after an interact pause
        mov     [m_npc_talk], 0                 ; (walking away ends an NPC's speech)
        cmp     [m_moving], 0
        jne     @f
        inc     [g_starts]
    @@: mov     [m_moving], 1
        mov     eax, [m_now]
        mov     [m_last_click], eax
        ret
  .released:   ; stick back in the deadzone: stop.
        ; walk clicks (L-down / L-hold) go through D2Client +186A0, which
        ; drops a target on the player's own subtile and pushes any closer target
        ; out to 5 subtiles (running; 3 walking, 4-5 for holds) - the fixed tap
        ; step and the overshoot. Releasing a held left click (ClickMap type 2,
        ; L-up -> +1B620 -> +1AAA0) instead re-walks a walking/running player
        ; straight to the release point through the walk function +1A010, with no
        ; minimum. So the stop is an L-up on the subtile just ahead (mode 2,
        ; default). Dev A/B: 0 = L-down on our own subtile, 1 = no click,
        ; 3 = L-up on our own subtile, 4 = L-down just ahead.
        cmp     [m_moving], 0
        je      stop_watch
        mov     eax, [dv_stopmode]
        cmp     eax, 1
        je      .stopped
        mov     [m_stop_type], CLICK_LEFT_UP
        cmp     eax, 2
        je      .ahead
        cmp     eax, 3
        je      .own
        mov     [m_stop_type], CLICK_LEFT_DOWN
        cmp     eax, 4
        je      .ahead
  .own: mov     eax, [m_px]
        mov     ecx, [m_py]
        jmp     .stopclick
  .ahead:
        fld     [m_mv_dx]
        fstp    [f_dx]
        fld     [m_mv_dy]
        fstp    [f_dy]
        fild    [dv_stopq]
        fmul    [f_quarter]
        fst     [f_dmin]
        fadd    [f_one]
        fstp    [f_dmax]
        call    dir_target
  .stopclick:
        mov     [g_tx], eax
        mov     [g_ty], ecx
        stdcall click_world, [m_stop_type], eax, ecx, [m_mv_flags], 0
        test    eax, eax
        jz      .ret
  .stopped:
        mov     [m_moving], 0
        inc     [g_stops]
        stdcall ev, fmt_ev_stop, [dv_stopmode], [g_tx], [g_ty], [m_pfx], [m_pfy], 0
        mov     eax, [m_now]                    ; watch the stop for a while (stop_watch)
        mov     [m_sw_t], eax
        mov     eax, [m_pfx]
        mov     [m_sw_x], eax
        mov     [m_sw_lx], eax
        mov     eax, [m_pfy]
        mov     [m_sw_y], eax
        mov     [m_sw_ly], eax
        mov     [m_sw_n], 0
        mov     [m_sw_active], 1
        call    sw_set_limit
        mov     eax, [m_py]
        shl     eax, 16
        or      eax, [m_px]
        mov     [m_sw_cursub], eax
        mov     [m_sw_prevsub], eax
  .ret: ret

; sw_set_limit: m_sw_lim2 = (|stop target centre - player| + 1 subtile)^2 in
; 8.8 fixed point: the stop watch only acts once the player is past the target.
sw_set_limit:
        mov     eax, [g_tx]
        shl     eax, 16
        add     eax, 8000h
        sub     eax, [m_pfx]
        sar     eax, 8
        mov     [m_sw_tmp], eax
        fild    [m_sw_tmp]
        fmul    st0, st0
        mov     eax, [g_ty]
        shl     eax, 16
        add     eax, 8000h
        sub     eax, [m_pfy]
        sar     eax, 8
        mov     [m_sw_tmp], eax
        fild    [m_sw_tmp]
        fmul    st0, st0
        faddp
        fsqrt
        fadd    [f_256]
        fmul    st0, st0
        fistp   [m_sw_lim2]
        ret

; stop_watch: stick released, stop sent. The L-up stop only applies while the
; player is walking/running; if it was blocked for a moment (standing) at the
; release, the game later resumes the old walk. So for SW_MS after the stop:
; still moving and more than SW_DIST subtiles past the release point -> another
; L-up one subtile ahead in the current direction of motion (max SW_TRIES).
stop_watch:
        cmp     [m_sw_active], 0
        je      .ret
        mov     eax, [m_now]
        sub     eax, [m_sw_t]
        cmp     eax, SW_MS
        ja      .off
        cmp     [m_sw_n], SW_TRIES
        jae     .off
        mov     eax, [m_pfx]                    ; motion since the last tick
        sub     eax, [m_sw_lx]
        mov     [m_sw_vx], eax
        mov     ecx, [m_pfy]
        sub     ecx, [m_sw_ly]
        mov     [m_sw_vy], ecx
        mov     edx, [m_pfx]
        mov     [m_sw_lx], edx
        mov     edx, [m_pfy]
        mov     [m_sw_ly], edx
        mov     edx, [m_py]                     ; remember the subtile just left
        shl     edx, 16                         ; (walkable: the player was on it)
        or      edx, [m_px]
        cmp     edx, [m_sw_cursub]
        je      @f
        push    [m_sw_cursub]
        pop     [m_sw_prevsub]
        mov     [m_sw_cursub], edx
    @@: or      eax, ecx
        jz      .ret
        mov     eax, [m_pfx]                    ; distance from the stop point (8.8 fixed)
        sub     eax, [m_sw_x]
        sar     eax, 8
        imul    eax, eax
        mov     ecx, [m_pfy]
        sub     ecx, [m_sw_y]
        sar     ecx, 8
        imul    ecx, ecx
        add     eax, ecx
        cmp     eax, [m_sw_lim2]
        jb      .ret
        mov     eax, [m_sw_vx]                  ; world motion -> screen direction
        sub     eax, [m_sw_vy]                  ; (2(vx-vy), vx+vy) ~ (16(vx-vy), 8(vx+vy))
        sar     eax, 4
        mov     [m_sw_tmp], eax
        fild    [m_sw_tmp]
        fadd    st0, st0
        fstp    [f_dx]
        mov     eax, [m_sw_vx]
        add     eax, [m_sw_vy]
        sar     eax, 4
        mov     [m_sw_tmp], eax
        fild    [m_sw_tmp]
        fstp    [f_dy]
        fld1
        fst     [f_dmin]
        fadd    [f_one]
        fstp    [f_dmax]
        call    dir_target
        cmp     [m_sw_n], 0                     ; retry 1: ahead; retries 2+: the subtile
        je      @f                              ; just left (the ahead ones may be blocked:
        mov     ecx, [m_sw_prevsub]             ; a walk to a blocked subtile fails and the
        cmp     ecx, [m_sw_cursub]              ; old path goes on)
        je      @f
        movzx   eax, cx
        shr     ecx, 16
    @@: mov     [g_tx], eax
        mov     [g_ty], ecx
        stdcall click_world, CLICK_LEFT_UP, eax, ecx, [m_mv_flags], 0
        test    eax, eax
        jz      .ret
        inc     [m_sw_n]
        mov     eax, [m_now]
        mov     [m_sw_t], eax
        mov     eax, [m_pfx]
        mov     [m_sw_x], eax
        mov     eax, [m_pfy]
        mov     [m_sw_y], eax
        call    sw_set_limit
        stdcall ev, fmt_ev_stop2, [g_tx], [g_ty], [m_sw_n], [m_pfx], [m_pfy], 0
  .ret: ret
  .off: mov     [m_sw_active], 0
        ret

; trace_pos: D2PAD_TRACE=1 -> one line per tick when the 16.16 position changed
trace_pos:
if DEV
        cmp     [trace_on], 0
        je      .ret
        cmp     [m_player], 0
        je      .ret
        mov     eax, [m_pfx]
        mov     ecx, [m_pfy]
        cmp     eax, [m_tr_x]
        jne     @f
        cmp     ecx, [m_tr_y]
        je      .ret
    @@: mov     [m_tr_x], eax
        mov     [m_tr_y], ecx
        stdcall ev, fmt_ev_trace, [m_now], eax, ecx, [g_clicks], [pad_lstick], 0
  .ret:
end if
        ret

; ---------------------------------------------------------------------------
; click_world(type, wx, wy, flags, unit) -> eax = 1 if ClickMap was called.
; Same sequence as D2BS Core.cpp ClickMap(), re-implemented (no code copied):
;   MapToAbsScreen(&x,&y); x -= GetMouseXOffset(); y -= GetMouseYOffset();
;   save MouseX/Y, zero them, ClickMap(type, x, y, flags), restore MouseX/Y.
; A unit target is made "hovered" for the duration of the call by setting the
; three globals GetSelectedUnit (+51A80) reads; the old values are restored.
proc click_world uses ebx esi edi, type, wx, wy, flags, unit
        mov     ebx, [m_base]
pv      cmp     dword [ebx+D2C_CLICKMAP_BUSY], 0    ; already clicked this frame
        jne     .busy
        cmp     [pMapToAbsScreen], 0
        jne     @f
        gm_module sz_d2common
        test    eax, eax
        jz      .fail
        gm_func eax, ORD_MAPTOABSSCREEN
        mov     [pMapToAbsScreen], eax
        test    eax, eax
        jz      .fail
    @@: lea     ecx, [wy]
        lea     edx, [wx]
        stdcall [pMapToAbsScreen], edx, ecx
pv      lea     eax, [ebx+D2C_GETMOUSEXOFF]
        call    eax
        sub     [wx], eax
pv      lea     eax, [ebx+D2C_GETMOUSEYOFF]
        call    eax
        sub     [wy], eax

pv      mov     esi, [ebx+D2C_MOUSEX]
pv      mov     edi, [ebx+D2C_MOUSEY]
        xor     eax, eax
pv      mov     [ebx+D2C_MOUSEX], eax
pv      mov     [ebx+D2C_MOUSEY], eax
        mov     ecx, [unit]
        test    ecx, ecx
        jnz     .unit
pv      mov     [ebx+D2C_SEL_FLAG_A], eax       ; no hovered unit: plain ground click
pv      mov     [ebx+D2C_SEL_FLAG_B], eax
pv      lea     eax, [ebx+D2C_CLICKMAP]
        gc_clickmap eax, [type], [wx], [wy], [flags]
        jmp     .after
  .unit:
pv      push    dword [ebx+D2C_SEL_FLAG_A] dword [ebx+D2C_SEL_FLAG_B] dword [ebx+D2C_HOVER_ID] dword [ebx+D2C_HOVER_TYPE]
pv      mov     dword [ebx+D2C_SEL_FLAG_A], 1
pv      mov     dword [ebx+D2C_SEL_FLAG_B], 0
        mov     eax, [ecx+UNIT_ID]
pv      mov     [ebx+D2C_HOVER_ID], eax
        mov     eax, [ecx+UNIT_TYPE]
pv      mov     [ebx+D2C_HOVER_TYPE], eax
pv      lea     eax, [ebx+D2C_CLICKMAP]
        gc_clickmap eax, [type], [wx], [wy], [flags]
pv      pop     dword [ebx+D2C_HOVER_TYPE] dword [ebx+D2C_HOVER_ID] dword [ebx+D2C_SEL_FLAG_B] dword [ebx+D2C_SEL_FLAG_A]
  .after:
pv      mov     [ebx+D2C_MOUSEX], esi
pv      mov     [ebx+D2C_MOUSEY], edi
        mov     eax, [wx]
        mov     [g_sx], eax
        mov     eax, [wy]
        mov     [g_sy], eax
        inc     [g_clicks]
        mov     eax, 1
        ret
  .busy:
        inc     [g_busy]
  .fail:
        xor     eax, eax
        ret
endp
