; ---------------------------------------------------------------------------
; Automap panning: Select held + right stick moves the automap view.
;
; D2Client keeps a user shift of the automap view in two dwords, D2C_AM_SHIFTX
; (+11C1E8) and D2C_AM_SHIFTY (+11C1EC). The automap offset that is computed for
; every drawn frame (+60C60..+60D4C, stored at +11C1F8 = BH / D2BS
; "D2CLIENT_Offset") adds them: Offset.x = shiftX + viewX/div - screenW/2 + 28h.
; The game's own key handlers for the arrow keys change them by 16 px
; (+5FB10 Right: x += 16, +5FB20 Left: x -= 16, +5FB30 Up: y -= 16, +5FB40 Down:
; y += 16; key table at +D0780 = {3, VK, handler}, registered by the automap
; toggle). The toggle (command 07 handler +3B8B0) flips D2C_AM_ON (+FADA8) and
; resets the shift (0, or the centre value of automap mode +11C1B0 = 1) every
; time it runs, so a closed and reopened map is centred on the player again
; without any help from us. Panning = adding whole pixels to the two dwords, like
; a finer arrow key; no code is patched.
;
; Select is a tap action on release (game.inc bind_release). Once the right
; stick has panned during a Select hold, that release does not toggle the map.
; Not while LT is held (LT+Select = skill picker) or Start is held (Back + Start =
; failsafe). If the map is closed when the stick moves, it is opened first. While
; a pan runs (m_pan_active) nothing else uses the right stick: no aim, no LB
; label pick, no free cursor in panels.

; map_pan_tick: main thread, every in-game tick, after the button edges.
map_pan_tick:
        push    ebx
        mov     [m_pan_active], 0
        mov     ebx, [m_base]
        test    [m_pressed], BTN_BACK           ; a new Select press: a new gesture
        jz      @f
        mov     [m_pan_used], 0
    @@: cmp     [cfg_mappan], 0
        je      .stop
        mov     eax, [m_buttons]
        test    eax, BTN_BACK
        jz      .stop
        test    eax, BTN_LT or BTN_START
        jnz     .stop
        cmp     [m_go_active], 0                ; the failsafe is closing panels
        jne     .stop
        mov     eax, [pad_rstick]
        call    stick_dir
        jc      .ret                            ; Select held, stick centred: wait
        cmp     [m_pan_used], 0
        jne     .on
        mov     [m_pan_used], 1                 ; this Select release is no tap any more
        fldz
        fst     [m_pan_fx]
        fstp    [m_pan_fy]
pv      cmp     dword [ebx+D2C_AM_ON], 0
        jne     .start
        stdcall run_cmd, CMD_AUTOMAP, sz_pan_open ; map closed: open it first
  .start:
pv      stdcall ev, fmt_ev_pan_start, [ebx+D2C_AM_ON], [ebx+D2C_AM_SHIFTX], [ebx+D2C_AM_SHIFTY], 0, 0, 0
        mov     [m_pan_logged], 1
  .on:  pv cmp     dword [ebx+D2C_AM_ON], 0        ; the game refused (shop / stash gate):
        je      .ret                            ; the stick keeps its normal meaning
        mov     [m_pan_active], 1
        fld     [f_tmag]                        ; speed ~ deflection^2, >= 0.5 px per tick
        fmul    st0, st0
        fimul   [i_pan_speed]
        fadd    [f_half]
        fld     st0
        fmul    [f_tx]
        fadd    [m_pan_fx]
        fstp    [m_pan_fx]
        fmul    [f_ty]                          ; screen y (stick up = map view up)
        fadd    [m_pan_fy]
        fstp    [m_pan_fy]
        fld     [m_pan_fx]                      ; whole pixels into the shift, keep the rest
        fistp   [m_tmp]
        mov     eax, [m_tmp]
pv      add     [ebx+D2C_AM_SHIFTX], eax
        add     [m_pan_sumx], eax
        fild    [m_tmp]
        fsubr   [m_pan_fx]
        fstp    [m_pan_fx]
        fld     [m_pan_fy]
        fistp   [m_tmp]
        mov     eax, [m_tmp]
pv      add     [ebx+D2C_AM_SHIFTY], eax
        add     [m_pan_sumy], eax
        fild    [m_tmp]
        fsubr   [m_pan_fy]
        fstp    [m_pan_fy]
        jmp     .ret
  .stop:                                        ; Select up (or pan not allowed): end
        cmp     [m_pan_logged], 0               ; of the gesture, one log line
        je      .ret
        mov     [m_pan_logged], 0
pv      stdcall ev, fmt_ev_pan_stop, [m_pan_sumx], [m_pan_sumy], [ebx+D2C_AM_ON], [ebx+D2C_AM_SHIFTX], [ebx+D2C_AM_SHIFTY], 0
        mov     [m_pan_sumx], 0
        mov     [m_pan_sumy], 0
  .ret: pop     ebx
        ret
