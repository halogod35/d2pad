; menu.inc - controller support at the OUT-OF-GAME menus (main thread).
; Included into ijl11.asm's code section after game.inc.
;
; Runs from game_tick whenever there is no player unit (intro movies, main menu,
; character select / create, difficulty, Battle.net / TCP-IP screens, loading).
; The snap targets come from the game's own D2Win control list, rebuilt every tick:
;   head  = [D2Win+214B8] (modal subset, e.g. a Yes/No dialog) if set, else
;           [D2Win+214A0] (FirstControl, D2BS 1.13c; verified: every constructor
;           appends through Control+3C)
;   Control: +00 type, +08 flag mask, +0C x, +10 y = BOTTOM edge, +14 width,
;            +18 height, +3C next. Hit test (D2Win+FEB0): x <= mx < x+w,
;            y-h <= my < y. A control takes input only if flags has gdwBitMasks[0]
;            AND gdwBitMasks[2] (button mouse-down handler D2Win+F4E0).
;   Button (type 6, D2Win #10068): +40 style (2 = toggle), +44 down/checked,
;            +64 wchar text. Edit box (type 1, #10057): +5C wchar text[256],
;            +25C cursor. Focus = [D2Win+214B0].
; Everything is clicked with the same synchronous mouse messages a real mouse
; sends, through the D2Win WndProc (CallWindowProcA on chain_proc).
; Where the screen draws clickable things that are NOT D2Win controls (the
; character-select slots, the class figures), measured rectangles are added
; (menu_fixed), recognised by the control set of that screen.

; ---------------------------------------------------------------------------
; menu_tick: main thread, no player unit.
menu_tick:
        cmp     [subclassed], 0
        je      .ret
        push    ebx esi edi ebp
        mov     eax, [d2win_base]
        test    eax, eax
        jnz     @f
        gm_module sz_d2win
        mov     [d2win_base], eax
        test    eax, eax
        jz      .out
    @@: cmp     [mn_active], 0
        jne     @f
        call    menu_enter
    @@: mov     eax, [pad_buttons]              ; own edges (reset_session owns the game's)
        mov     edx, [mn_prev]
        mov     [mn_prev], eax
        mov     [m_buttons], eax
        mov     ecx, edx
        not     ecx
        and     ecx, eax
        mov     [mn_pressed], ecx
        not     eax
        and     eax, edx
        mov     [mn_released], eax
        or      eax, ecx
        jz      @f
        stdcall ev, fmt_mn_buttons, [mn_pressed], [mn_released], [m_buttons], 0, 0, 0
    @@: call    handle_kreq                     ; script key ops (plain keys only here)
        call    key_hold_tick                   ; deferred key-up
        call    menu_build
        call    menu_input
  .out: pop     ebp edi esi ebx
  .ret: ret

; menu_enter / menu_leave: mode switch (logged once each way)
menu_enter:
        mov     [mn_active], 1
        mov     [mn_sig], 0
        mov     [mn_snap], 0
        mov     [ne_pending], 0
        mov     [ne_dir], -1
        mov     [m_nav_dir], -1
        mov     [mn_combo], 0
        mov     [mn_start_armed], 0
        mov     eax, [pad_buttons]              ; no edges for buttons held at the switch
        mov     [mn_prev], eax
        mov     eax, [m_now]
        mov     [mn_enter_t], eax
        stdcall ev, fmt_mn_enter, [d2win_base], 0, 0, 0, 0, 0
        ret
menu_leave:
        cmp     [mn_active], 0
        je      .ret
        mov     [mn_active], 0
        mov     [g_menu_targets], 0
        mov     [mn_cur_screen], 0
        stdcall ev, fmt_mn_leave, 0, 0, 0, 0, 0, 0
  .ret: ret

; ---------------------------------------------------------------------------
; menu_build: walk the control list -> mt_buf targets; detect screen changes.
menu_build:
        push    ebx esi edi ebp
        mov     ebx, [d2win_base]
pv      mov     eax, [ebx+D2W_FOCUSCTL]
        mov     [mn_focus], eax
pv      mov     esi, [ebx+D2W_MODALCTL]
        mov     [mn_modal], esi
        test    esi, esi
        jnz     @f
pv      mov     esi, [ebx+D2W_FIRSTCTL]
    @@: mov     [mn_head], esi
        gm_bitmasks eax, ebx                    ; -> Fog gdwBitMasks
        mov     ecx, [eax]
        mov     [mn_m0], ecx
        mov     ecx, [eax+8]
        mov     [mn_m2], ecx
        mov     [mt_n], 0
        mov     [mn_ftmp], 0
        mov     [mn_has_smack], 0
        mov     [mn_btn_ok], 0
        xor     edi, edi
        mov     ebp, esi
  .c:   test    esi, esi
        jz      .end
        cmp     edi, MENU_MAX_CTL
        jae     .end
        mov     [mn_ctl+edi*4], esi
        imul    ebp, ebp, 31
        add     ebp, esi
        mov     eax, [esi+CTL_FLAGS]            ; flags: a separate signature (an OK
        add     [mn_ftmp], eax                  ; button enabling is not a new screen)
        rol     [mn_ftmp], 3
        cmp     dword [esi+CTL_TYPE], CTL_SMACK
        jne     @f
        mov     [mn_has_smack], 1
    @@: call    menu_is_target
        test    eax, eax
        jnz     .add
        call    menu_add_image                  ; clickable image (class figures)
        jmp     .n
  .add:
        call    menu_add_ctl
  .n:   inc     edi
        mov     esi, [esi+CTL_NEXT]
        jmp     .c
  .end: mov     [mn_count], edi
        call    menu_add_fixed                  ; measured extras for known screens
        mov     eax, [mt_n]
        mov     [g_menu_targets], eax
        mov     eax, [mn_ftmp]
        add     eax, [mn_focus]
        mov     ecx, [mt_n]
        imul    ecx, ecx, 7
        add     eax, ecx
        cmp     ebp, [mn_sig]
        je      .same_set
        mov     [mn_sig], ebp
        mov     [mn_fsig], eax
        call    menu_newscreen
        jmp     .same
  .same_set:
        cmp     eax, [mn_fsig]
        je      .same
        mov     [mn_fsig], eax
        call    menu_update
  .same:
        call    menu_reqcheck
        pop     ebp edi esi ebx
        ret

; menu_is_target: esi = control -> eax = 1 if it is navigable
menu_is_target:
        mov     eax, [esi+CTL_FLAGS]
        test    eax, [mn_m0]
        jz      .no
        test    eax, [mn_m2]
        jz      .no
        mov     eax, [esi+CTL_TYPE]
        cmp     eax, CTL_BUTTON
        je      .geo
        cmp     eax, CTL_EDIT
        je      .geo
        cmp     eax, CTL_LIST
        je      .geo
        jmp     .no
  .geo: cmp     dword [esi+CTL_SX], 2
        jl      .no
        cmp     dword [esi+CTL_SY], 2
        jl      .no
        mov     eax, [esi+CTL_X]
        cmp     eax, -50
        jl      .no
        cmp     eax, MENU_W
        jge     .no
        mov     eax, [esi+CTL_Y]
        cmp     eax, 0
        jle     .no
        cmp     eax, MENU_H+50
        jg      .no
        mov     eax, 1
        ret
  .no:  xor     eax, eax
        ret

; menu_add_ctl: esi = control -> one target (rect from the D2Win hit test)
menu_add_ctl:
        push    ebx
        mov     ebx, [mt_n]
        cmp     ebx, MENU_MAX_T
        jae     .full
        shl     ebx, 5
        add     ebx, mt_buf
        mov     eax, [esi+CTL_X]
        mov     [ebx], eax                      ; x0
        add     eax, [esi+CTL_SX]
        mov     [ebx+8], eax                    ; x1
        mov     eax, [esi+CTL_Y]
        mov     [ebx+12], eax                   ; y1 (bottom)
        sub     eax, [esi+CTL_SY]
        mov     [ebx+4], eax                    ; y0
        mov     [ebx+24], esi                   ; label = control pointer
        mov     eax, [esi+CTL_TYPE]
        mov     [ebx+28], eax
        call    mt_centre
        cmp     dword [esi+CTL_TYPE], CTL_BUTTON
        jne     .ok
        push    esi                             ; remember the OK button for Start
        call    ctl_is_ok
        pop     esi
        test    eax, eax
        jz      .ok
        mov     [mn_btn_ok], esi
  .ok:  inc     [mt_n]
  .full:
        pop     ebx
        ret

; menu_add_image: esi = control. The 7 class figures on Create New Character are
; D2Win images (type 2, 88x184) that D2Launch hit-tests itself (their +48 is not
; a D2Win hotspot list). Target = 88x184 centred on x, bottom = y (a pad click
; at its centre selected the Barbarian, run 6).
menu_add_image:
        cmp     dword [esi+CTL_TYPE], CTL_IMAGE
        jne     .ret
        cmp     dword [esi+CTL_SX], FIGURE_W
        jne     .ret
        cmp     dword [esi+CTL_SY], FIGURE_H
        jne     .ret
        mov     eax, [esi+CTL_FLAGS]
        test    eax, [mn_m0]
        jz      .ret
        test    eax, [mn_m2]
        jz      .ret
        push    ebx
        mov     ebx, [mt_n]
        cmp     ebx, MENU_MAX_T
        jae     .full
        shl     ebx, 5
        add     ebx, mt_buf
        mov     eax, [esi+CTL_X]                ; x is the figure's CENTRE (measured:
        sub     eax, FIGURE_W/2                 ; a click at x-5 picked it)
        mov     [ebx], eax
        add     eax, FIGURE_W
        mov     [ebx+8], eax
        mov     eax, [esi+CTL_Y]
        mov     [ebx+12], eax
        sub     eax, FIGURE_H
        mov     [ebx+4], eax
        mov     [ebx+24], esi
        mov     dword [ebx+28], MT_FIGURE
        call    mt_centre
        inc     [mt_n]
  .full:
        pop     ebx
  .ret: ret

; mt_centre: ebx = target -> centre fields
mt_centre:
        mov     eax, [ebx]
        add     eax, [ebx+8]
        sar     eax, 1
        mov     [ebx+16], eax
        mov     eax, [ebx+4]
        add     eax, [ebx+12]
        sar     eax, 1
        mov     [ebx+20], eax
        ret

; menu_add_fixed: measured rectangles for clickable things that are not D2Win
; controls. menu_fixed records: dd screen id, x0, y0, x1, y1, label. The screen
; id comes from menu_screen_id (control-set fingerprint).
menu_add_fixed:
        push    ebx esi
        call    menu_screen_id
        mov     [mn_cur_screen], eax
        test    eax, eax
        jz      .ret
        cmp     eax, SCR_CHARSEL
        jne     @f
        call    menu_add_slots
        mov     eax, [mn_cur_screen]
    @@: mov     esi, menu_fixed
  .r:   mov     ecx, [esi]
        cmp     ecx, -1
        je      .ret
        cmp     ecx, eax
        jne     .nx
        mov     ebx, [mt_n]
        cmp     ebx, MENU_MAX_T
        jae     .ret
        shl     ebx, 5
        add     ebx, mt_buf
        mov     ecx, [esi+4]
        mov     [ebx], ecx
        mov     ecx, [esi+8]
        mov     [ebx+4], ecx
        mov     ecx, [esi+12]
        mov     [ebx+8], ecx
        mov     ecx, [esi+16]
        mov     [ebx+12], ecx
        mov     ecx, [esi+20]
        mov     [ebx+24], ecx                   ; label: small number (< 10000h), not a pointer
        mov     dword [ebx+28], MT_FIXED
        push    eax
        call    mt_centre
        pop     eax
        inc     [mt_n]
  .nx:  add     esi, 24
        jmp     .r
  .ret: pop     esi ebx
        ret

; menu_add_slots: character select. Each of the 8 visible slots is a pair of
; D2Win textboxes (type 4): a 200x92 portrait/text box (style 4C) and a 72x93 box
; right of it. A slot with a character has text lines (+48 first line != 0).
; Target = both boxes (272 x 93), label = the 200x92 control, type MT_SLOT.
menu_add_slots:
        push    ebx esi edi
        xor     edi, edi
  .l:   cmp     edi, [mn_count]
        jae     .ret
        mov     esi, [mn_ctl+edi*4]
        cmp     dword [esi+CTL_TYPE], CTL_TEXTBOX
        jne     .n
        cmp     dword [esi+CTL_SX], SLOT_W
        jne     .n
        cmp     dword [esi+CTL_SY], SLOT_H
        jne     .n
        cmp     dword [esi+TB_FIRSTLINE], 0
        je      .n
        mov     ebx, [mt_n]
        cmp     ebx, MENU_MAX_T
        jae     .ret
        shl     ebx, 5
        add     ebx, mt_buf
        mov     eax, [esi+CTL_X]
        mov     [ebx], eax
        add     eax, SLOT_FULL_W
        mov     [ebx+8], eax
        mov     eax, [esi+CTL_Y]
        mov     [ebx+12], eax
        sub     eax, SLOT_FULL_H
        mov     [ebx+4], eax
        mov     [ebx+24], esi
        mov     dword [ebx+28], MT_SLOT
        call    mt_centre
        inc     [mt_n]
  .n:   inc     edi
        jmp     .l
  .ret: pop     edi esi ebx
        ret

; slot_name(ctl) -> eax = ascii copy of the textbox's first text line ('' if none)
proc slot_name uses ebx esi edi, ctl
        mov     eax, [mn_strslot]
        inc     [mn_strslot]
        and     eax, STRPOOL_N-1
        imul    eax, eax, STRPOOL_LEN
        lea     edi, [mn_strpool+eax]
        push    edi
        mov     esi, [ctl]
        mov     ebx, [esi+TB_FIRSTLINE]         ; walk the lines: first non-empty one
        mov     [sn_cnt], 8
  .ln:  test    ebx, ebx
        jz      .end
        invoke  IsBadReadPtr, ebx, 20h
        test    eax, eax
        jnz     .end
        mov     esi, [ebx]                      ; ControlText.wText
        test    esi, esi
        jz      .nl
        invoke  IsBadReadPtr, esi, STRPOOL_LEN*2
        test    eax, eax
        jnz     .end
        cmp     word [esi], 0
        jne     .got
  .nl:  mov     ebx, [ebx+CTXT_NEXT]            ; ControlText.pNext
        dec     [sn_cnt]
        jnz     .ln
        jmp     .end
  .got:
        mov     ecx, STRPOOL_LEN-1
  .c:   movzx   eax, word [esi]
        test    eax, eax
        jz      .end
        cmp     eax, 7Eh
        jbe     @f
        mov     eax, '?'
    @@: mov     [edi], al
        inc     edi
        add     esi, 2
        dec     ecx
        jnz     .c
  .end: mov     byte [edi], 0
        pop     eax
        ret
endp

; menu_screen_id -> eax: 0 unknown, else SCR_* (from the button texts on screen)
menu_screen_id:
        push    ebx esi edi
        xor     edi, edi                        ; bit set of the key texts seen
        xor     ecx, ecx
  .t:   cmp     ecx, [mn_count]
        jae     .eval
        mov     esi, [mn_ctl+ecx*4]
        cmp     dword [esi+CTL_TYPE], CTL_BUTTON
        jne     .n
        push    ecx
        mov     ebx, scr_words
  .w:   mov     eax, [ebx]
        test    eax, eax
        jz      .wd
        lea     edx, [esi+CTL_BTN_TEXT]
        stdcall wtext_is, edx, eax
        jnz     @f
        or      edi, [ebx+4]
    @@: add     ebx, 8
        jmp     .w
  .wd:  pop     ecx
  .n:   inc     ecx
        jmp     .t
  .eval:  ; first rule whose required bits are all present
        mov     [mn_words], edi
        mov     ebx, scr_rules
  .r:   mov     eax, [ebx]
        test    eax, eax
        jz      .none
        mov     ecx, edi
        and     ecx, eax
        cmp     ecx, eax
        je      .hit
        add     ebx, 8
        jmp     .r
  .hit: mov     eax, [ebx+4]
        jmp     .ret
  .none:
        xor     eax, eax
  .ret: pop     edi esi ebx
        ret

; proc wtext_is(wtext, asciiUpper) -> ZF=1 if the wide text (case-insensitive)
; starts with the ascii string
proc wtext_is uses esi edi, wtext, astr
        mov     esi, [wtext]
        mov     edi, [astr]
  .l:   mov     al, [edi]
        test    al, al
        jz      .yes
        movzx   ecx, word [esi]
        cmp     ecx, 'a'
        jb      @f
        cmp     ecx, 'z'
        ja      @f
        sub     ecx, 20h
    @@: cmp     cl, al
        jne     .no
        test    ch, ch
        jnz     .no
        add     esi, 2
        inc     edi
        jmp     .l
  .yes: xor     eax, eax                        ; ZF = 1
        ret
  .no:  or      eax, 1                          ; ZF = 0
        ret
endp

; ctl_is_ok: esi = button -> eax = 1 if its text is exactly "OK"
ctl_is_ok:
        movzx   eax, word [esi+CTL_BTN_TEXT]
        or      eax, 20h
        cmp     eax, 'o'
        jne     .no
        movzx   eax, word [esi+CTL_BTN_TEXT+2]
        or      eax, 20h
        cmp     eax, 'k'
        jne     .no
        cmp     word [esi+CTL_BTN_TEXT+4], 0
        jne     .no
        mov     eax, 1
        ret
  .no:  xor     eax, eax
        ret

; ctl_text(ctl) -> eax = ascii copy (pool slot) of a button / edit text, '' otherwise
proc ctl_text uses esi edi, ctl
        mov     eax, [mn_strslot]
        inc     [mn_strslot]
        and     eax, STRPOOL_N-1
        imul    eax, eax, STRPOOL_LEN
        lea     edi, [mn_strpool+eax]
        push    edi
        mov     esi, [ctl]
        cmp     esi, 10000h
        jb      .empty
        mov     eax, [esi+CTL_TYPE]
        cmp     eax, CTL_BUTTON
        jne     @f
        add     esi, CTL_BTN_TEXT
        jmp     .copy
    @@: cmp     eax, CTL_EDIT
        jne     .empty
        add     esi, CTL_EDIT_TEXT
  .copy:
        mov     ecx, STRPOOL_LEN-1
  .c:   movzx   eax, word [esi]
        test    eax, eax
        jz      .empty
        cmp     eax, 20h
        jb      .q
        cmp     eax, 7Eh
        jbe     @f
  .q:   mov     eax, '?'
    @@: mov     [edi], al
        inc     edi
        add     esi, 2
        dec     ecx
        jnz     .c
  .empty:
        mov     byte [edi], 0
        pop     eax
        ret
endp

; target_text(index) -> eax = label text for logs
proc target_text idx
        mov     eax, [idx]
        shl     eax, 5
        cmp     dword [mt_buf+eax+28], MT_SLOT
        je      .slot
        mov     eax, [mt_buf+eax+24]
        cmp     eax, 10000h
        jae     @f
        mov     eax, [menu_fixed_names+eax*4]
        ret
    @@: stdcall ctl_text, eax
        ret
  .slot:
        stdcall slot_name, [mt_buf+eax+24]
        ret
endp

; ---------------------------------------------------------------------------
; menu_newscreen: log the control list, pick the default target.
; menu_update: same controls, but flags / focus / target count changed (a class
; picked, OK enabled, a toggle). One short line; re-pick only when the focus moved
; or the snapped target is gone - never pull a free cursor back.
menu_update:
        push    ebx esi edi
        stdcall ev, fmt_mn_update, [mn_screen_n], [mt_n], [mn_focus], 0, 0, 0
        mov     eax, [mn_focus]
        cmp     eax, [mn_last_focus]
        je      .nf
        mov     [mn_last_focus], eax
        jmp     menu_newscreen.pick
  .nf:  mov     eax, [mn_snap]
        test    eax, eax
        jz      .ret
        call    mt_find
        cmp     eax, -1
        je      menu_newscreen.pick
  .ret: pop     edi esi ebx
        ret

menu_newscreen:
        push    ebx esi edi
        inc     [mn_screen_n]
        mov     [ne_pending], 0
        stdcall ev, fmt_mn_screen, [mn_screen_n], [mn_count], [mt_n], [mn_head], [mn_modal], [mn_focus]
        mov     eax, [mn_focus]
        mov     [mn_last_focus], eax
        cmp     [mn_dump], 0
        je      .pick
        xor     edi, edi
  .d:   cmp     edi, [mn_count]
        jae     .pick
        mov     esi, [mn_ctl+edi*4]
        stdcall ev, fmt_mn_ctl1, edi, [esi+CTL_TYPE], [esi+CTL_FLAGS], esi, [esi+CTL_BTN_STYLE], [esi+CTL_BTN_STATE]
        stdcall ctl_text, esi
        stdcall ev, fmt_mn_ctl2, edi, [esi+CTL_X], [esi+CTL_Y], [esi+CTL_SX], [esi+CTL_SY], eax
        cmp     dword [esi+CTL_TYPE], CTL_TEXTBOX
        jne     @f
        stdcall slot_name, esi
        stdcall ev, fmt_mn_ctl3, edi, [esi+TB_FIRSTLINE], [esi+TB_FIRSTLINE+4], eax, 0, 0
    @@:
        cmp     dword [esi+CTL_TYPE], CTL_IMAGE
        jne     @f
        cmp     dword [esi+CTL_SX], FIGURE_W
        jne     @f
        cmp     dword [esi+CTL_SY], FIGURE_H
        jne     @f
        stdcall ev, fmt_mn_ctl5, edi, [esi+CTL_DUMP], [esi+CTL_DUMP+4], [esi+CTL_DUMP+8], [esi+CTL_DUMP+0Ch], [esi+CTL_DUMP+10h]
    @@:
        inc     edi
        jmp     .d
  .pick:
        cmp     [mn_cur_screen], 0
        je      @f
        stdcall ev, fmt_mn_screenid, [mn_cur_screen], 0, 0, 0, 0, 0
    @@: ; 1. the focused edit box  2. the snapped target if still there  3. top-left most
        mov     eax, [mn_focus]
        call    mt_find
        cmp     eax, -1
        je      @f
        mov     ecx, eax
        shl     ecx, 5
        cmp     dword [mt_buf+ecx+28], CTL_EDIT
        je      .snap
    @@: mov     eax, [mn_ret_tok]               ; a Delete / Convert dialog closed with No:
        test    eax, eax                        ; back onto that button
        jz      .nrt
        cmp     [mn_modal], 0
        jne     .nrt                            ; (the dialog itself is still open)
        mov     [mn_ret_tok], 0
        stdcall mt_find_btn, eax
        cmp     eax, -1
        je      .nrt
        push    eax
        stdcall ev, fmt_mn_retbtn, 0, 0, 0, 0, 0, 0
        pop     eax
        jmp     .snap
  .nrt: mov     eax, [mn_snap]
        test    eax, eax
        jz      @f
        call    mt_find
        cmp     eax, -1
        jne     .keep
    @@: call    mt_topleft
        cmp     eax, -1
        je      .none
  .snap:
        mov     ecx, 4                          ; 'snap'
        call    menu_snap
        jmp     .ret
  .keep:
        mov     ecx, eax                        ; still there: re-hover it (same place)
        shl     ecx, 5
        stdcall menu_move, [mt_buf+ecx+16], [mt_buf+ecx+20]
        jmp     .ret
  .none:
        mov     [mn_snap], 0
  .ret: pop     edi esi ebx
        ret

; proc mt_btn_is(idx, token) -> ZF=1 if target idx is a D2Win button whose text
; starts with token (ascii upper case)
proc mt_btn_is idx, tok
        mov     eax, [idx]
        shl     eax, 5
        mov     eax, [mt_buf+eax+24]
        cmp     eax, 10000h
        jb      .no
        cmp     dword [eax+CTL_TYPE], CTL_BUTTON
        jne     .no
        add     eax, CTL_BTN_TEXT
        stdcall wtext_is, eax, [tok]
        ret
  .no:  or      eax, 1                          ; ZF = 0
        ret
endp

; proc mt_find_btn(token) -> eax = index of the button target whose text starts
; with token, or -1
proc mt_find_btn uses ebx, tok
        xor     ebx, ebx
  .l:   cmp     ebx, [mt_n]
        jae     .no
        stdcall mt_btn_is, ebx, [tok]
        jz      .yes
        inc     ebx
        jmp     .l
  .yes: mov     eax, ebx
        ret
  .no:  or      eax, -1
        ret
endp

; mt_find: eax = label -> eax = target index or -1
mt_find:
        xor     ecx, ecx
  .l:   cmp     ecx, [mt_n]
        jae     .no
        mov     edx, ecx
        shl     edx, 5
        cmp     [mt_buf+edx+24], eax
        je      .yes
        inc     ecx
        jmp     .l
  .yes: mov     eax, ecx
        ret
  .no:  or      eax, -1
        ret

; mt_topleft -> eax = index of the top-most (then left-most) target, or -1
mt_topleft:
        push    ebx esi
        or      eax, -1
        mov     esi, 7FFFFFFFh
        xor     ecx, ecx
  .l:   cmp     ecx, [mt_n]
        jae     .r
        mov     edx, ecx
        shl     edx, 5
        mov     ebx, [mt_buf+edx+4]             ; y0 * 1024 + x0
        shl     ebx, 10
        add     ebx, [mt_buf+edx]
        cmp     ebx, esi
        jge     @f
        mov     esi, ebx
        mov     eax, ecx
    @@: inc     ecx
        jmp     .l
  .r:   pop     esi ebx
        ret

; menu_snap: eax = target index, ecx = direction name index (0..3, 4 = snap)
menu_snap:
        push    ebx esi
        mov     esi, eax
        mov     ebx, eax
        shl     ebx, 5
        add     ebx, mt_buf
        mov     eax, [ebx+24]
        mov     [mn_snap], eax
        push    ecx
        stdcall menu_move, [ebx+16], [ebx+20]
        stdcall target_text, esi
        pop     ecx
        stdcall ev, fmt_mn_nav, [dir_names+ecx*4], esi, [ebx+28], [ebx+16], [ebx+20], eax
        pop     esi ebx
        ret

; ---------------------------------------------------------------------------
; mouse primitives for the menus (no D2Client: our own cursor copy mn_mx/mn_my)
proc menu_move x, y
        mov     eax, [x]
        mov     [mn_mx], eax
        mov     eax, [y]
        mov     [mn_my], eax
        stdcall menu_mouse, WM_MOUSEMOVE, 0
        ret
endp

proc menu_mouse msg, wparam
        stdcall xf_update, MENU_W, MENU_H       ; scaled window (D2DX): game -> client pixels
        mov     eax, [mn_my]
        shl     eax, 16
        mov     ecx, [mn_mx]
        and     ecx, 0FFFFh
        or      eax, ecx
        call    xf_lparam
        mov     [m_real_mm], -1                 ; a real repeat afterwards is not 'ours'
        invoke  CallWindowProcA, [m_mouse_proc], [hwnd_game], [msg], [wparam], eax
        ret
endp

; menu_click_at(x, y): move, left down, left up (atomic, like the UI-mode click)
proc menu_click_at x, y
        stdcall menu_move, [x], [y]
        mov     byte [vk_state+VK_LBUTTON], 1
        stdcall menu_mouse, WM_LBUTTONDOWN, MK_LBUTTON
        mov     byte [vk_state+VK_LBUTTON], 0
        stdcall menu_mouse, WM_LBUTTONUP, 0
        ret
endp

; menu_key(vk): key down + up through the game WndProc (vkey primitive)
proc menu_key vk
        stdcall vkey, [vk], 1
        stdcall vkey, [vk], 0
        ret
endp

; ---------------------------------------------------------------------------
; menu_input: pad -> menu actions
menu_input:
        push    ebx esi edi
        call    menu_free_cursor
        call    menu_combo                      ; Back + Start
        ; name entry owns the D-pad while the focused control is an edit box
        call    ne_active
        mov     [ne_on], eax
        test    eax, eax
        jz      .nav
        call    ne_input
        mov     eax, [m_buttons]                ; the left stick still navigates
        and     eax, not (BTN_DUP or BTN_DDOWN or BTN_DLEFT or BTN_DRIGHT)
        mov     [m_buttons], eax
        jmp     .nav2
  .nav: mov     [ne_pending], 0
  .nav2:
        call    nav_dir_edge
        cmp     eax, -1
        je      .btn
        stdcall menu_nav, eax
  .btn: mov     ebx, [mn_pressed]
        ; nothing navigable on screen (intro movies, splash, loading): A/B/Start skip
        cmp     [mt_n], 0
        jne     .normal
        test    ebx, BTN_A or BTN_B or BTN_START
        jz      .ret
        mov     eax, [m_now]                    ; not during the first 300 ms after a change
        sub     eax, [mn_enter_t]
        cmp     eax, 300
        jb      .ret
        stdcall ev, fmt_mn_skip, [mn_count], [mn_has_smack], 0, 0, 0, 0
        stdcall menu_key, VK_ESCAPE
        jmp     .ret
  .normal:
        test    ebx, BTN_A
        jz      @f
        call    menu_a
    @@: test    ebx, BTN_B
        jz      @f
        cmp     [mn_cur_screen], SCR_MAIN
        jne     .besc
        stdcall ev, fmt_mn_b_main, 0, 0, 0, 0, 0, 0
        jmp     @f
  .besc:
        stdcall ev, fmt_mn_b, 0, 0, 0, 0, 0, 0
        stdcall menu_key, VK_ESCAPE
    @@: mov     eax, [mn_released]              ; Start acts on release (failsafe combo)
        test    eax, BTN_START
        jz      @f
        cmp     [mn_combo_used], 0
        jne     @f
        call    menu_ok
    @@: mov     eax, [mn_released]
        test    eax, BTN_BACK
        jz      @f
        cmp     [mn_combo_used], 0
        jne     @f
        stdcall ev, fmt_mn_back, 0, 0, 0, 0, 0, 0
    @@: test    ebx, BTN_LB
        jz      @f
        stdcall menu_page, -1
    @@: test    ebx, BTN_RB
        jz      @f
        stdcall menu_page, 1
    @@:
  .ret: mov     eax, [m_buttons]
        test    eax, BTN_BACK or BTN_START
        jnz     @f
        mov     [mn_combo_used], 0
    @@: pop     edi esi ebx
        ret

; menu_combo: Back + Start held FAILSAFE_MS -> reset the menu state (the in-game
; failsafe's counterpart; nothing is clicked, no key is sent).
menu_combo:
        mov     eax, [m_buttons]
        and     eax, BTN_BACK or BTN_START
        cmp     eax, BTN_BACK or BTN_START
        jne     .ret
        cmp     [mn_combo_used], 0
        jne     .held
        mov     [mn_combo_used], 1
        mov     [mn_combo_fired], 0
        mov     eax, [m_now]
        mov     [mn_combo_t], eax
  .held:
        cmp     [mn_combo_fired], 0
        jne     .ret
        mov     eax, [m_now]
        sub     eax, [mn_combo_t]
        cmp     eax, FAILSAFE_MS
        jb      .ret
        mov     [mn_combo_fired], 1
        mov     [mn_snap], 0
        mov     [ne_pending], 0
        mov     [mn_sig], 0                     ; re-pick the default target
        stdcall ev, fmt_mn_failsafe, [mn_screen_n], [mt_n], 0, 0, 0, 0
  .ret: ret

; proc menu_nav(dir 0..3): spatial move from the snapped target (or the cursor)
proc menu_nav uses ebx esi edi, dir
        mov     eax, [dir]
        mov     [m_nav_dirv], eax
        mov     eax, [mn_snap]
        test    eax, eax
        jz      .pt
        call    mt_find
        cmp     eax, -1
        je      .pt
        mov     [mn_from], eax
        shl     eax, 5
        lea     esi, [mt_buf+eax]
        mov     eax, [esi]
        mov     [m_r_x0], eax
        mov     eax, [esi+4]
        mov     [m_r_y0], eax
        mov     eax, [esi+8]
        mov     [m_r_x1], eax
        mov     eax, [esi+12]
        mov     [m_r_y1], eax
        jmp     .scan
  .pt:  mov     [mn_from], -1
        mov     eax, [mn_mx]
        mov     [m_r_x0], eax
        mov     [m_r_x1], eax
        mov     eax, [mn_my]
        mov     [m_r_y0], eax
        mov     [m_r_y1], eax
  .scan:
        or      ebx, -1                         ; best
        mov     [mn_best], 7FFFFFFFh
        xor     esi, esi
  .t:   cmp     esi, [mt_n]
        jae     .picked
        cmp     esi, [mn_from]
        je      .tn
        mov     edi, esi
        shl     edi, 5
        add     edi, mt_buf
        call    nav_score
        cmp     eax, -1
        je      .tn
        cmp     eax, [mn_best]
        jge     .tn
        mov     [mn_best], eax
        mov     ebx, esi
  .tn:  inc     esi
        jmp     .t
  .picked:
        ; character select: Left / Right in the button row Create New - Convert to
        ; Expansion - Delete go to the row's next button (Convert only when it is
        ; enabled), not to the nearest character slot above
        cmp     [mn_cur_screen], SCR_CHARSEL
        jne     .nodl
        mov     eax, [mn_from]
        cmp     eax, -1
        je      .nodl
        cmp     [dir], 3
        je      .rowl
        cmp     [dir], 1
        jne     .nodl
        stdcall mt_btn_is, [mn_from], sz_mtok_create   ; Right from Create New
        jnz     .nodl
        stdcall mt_find_btn, sz_mtok_convert
        cmp     eax, -1
        jne     .row
        stdcall mt_find_btn, sz_mtok_delete
        jmp     .rowc
  .rowl:
        stdcall mt_btn_is, eax, sz_mtok_delete         ; Left from Delete
        jnz     .nodl
        stdcall mt_find_btn, sz_mtok_convert
        cmp     eax, -1
        jne     .row
        stdcall mt_find_btn, sz_mtok_create
  .rowc:
        cmp     eax, -1
        je      .nodl
  .row: mov     ebx, eax
        jmp     .go
  .nodl:
        cmp     ebx, -1
        je      .edge
        ; character list: Up / Down from a character to something that is not a
        ; character (Down from the last visible row went to Create New, and the
        ; characters below it could only be reached with LB / RB) scrolls the
        ; list one row first; only at its end does the cursor leave the list
        cmp     [mn_cur_screen], SCR_CHARSEL
        jne     .go
        mov     eax, ebx
        shl     eax, 5
        cmp     dword [mt_buf+eax+28], MT_SLOT
        je      .go
        call    menu_edge_scroll
        test    eax, eax
        jnz     .ret
  .go:  mov     eax, ebx
        mov     ecx, [dir]
        call    menu_snap
        ret
  .edge:
        call    menu_edge_scroll                ; list edges scroll the character list
        test    eax, eax
        jnz     .ret
        mov     eax, [dir]
        stdcall ev, fmt_mn_navedge, [dir_names+eax*4], [mn_snap], 0, 0, 0, 0
  .ret: ret
endp

; menu_edge_scroll: nothing further up/down from a character slot -> scroll the
; character list one row (the scrollbar's own arrow). eax = 1 if it scrolled.
menu_edge_scroll:
        xor     eax, eax
        cmp     [mn_cur_screen], SCR_CHARSEL
        jne     .ret
        mov     eax, [mn_snap]
        call    mt_find
        cmp     eax, -1
        je      .no
        shl     eax, 5
        cmp     dword [mt_buf+eax+28], MT_SLOT
        jne     .no
        mov     ecx, [m_nav_dirv]
        mov     edx, -1
        cmp     ecx, 0
        je      .go
        mov     edx, 1
        cmp     ecx, 2
        jne     .no
  .go:  stdcall menu_scroll, edx, 1
        ret
  .no:  xor     eax, eax
  .ret: ret

; proc menu_page(step -1/+1): LB / RB = 4 rows (one screen of the character list)
proc menu_page step
        cmp     [mn_cur_screen], SCR_CHARSEL
        jne     .other
        stdcall menu_scroll, [step], 4
        test    eax, eax
        jnz     .ret
        stdcall ev, fmt_mn_page_none, [step], 0, 0, 0, 0, 0
  .ret: ret
  .other:
        stdcall ev, fmt_mn_page_none, [step], 0, 0, 0, 0, 0
        ret
endp

; proc menu_scroll(step -1/+1, rows) -> eax = 1 if the list position changed.
; Clicks the scrollbar's up arrow (top 11 px) or down arrow (bottom 10 px) -
; D2Win scrollbar mouse-down +AD60: +48 = max position, +4C = position.
proc menu_scroll uses ebx esi edi, step, rows
        xor     ecx, ecx
  .f:   cmp     ecx, [mn_count]
        jae     .none
        mov     esi, [mn_ctl+ecx*4]
        cmp     dword [esi+CTL_TYPE], CTL_SCROLL
        je      .have
        inc     ecx
        jmp     .f
  .have:
        mov     edi, [esi+SB_POS]
        cmp     dword [esi+SB_MAX], 0
        je      .none
        mov     ebx, [rows]
  .click:
        mov     eax, [esi+CTL_X]
        mov     ecx, [esi+CTL_SX]
        shr     ecx, 1
        add     eax, ecx
        mov     edx, [esi+CTL_Y]
        cmp     [step], 0
        jl      .up
        sub     edx, 5                          ; down arrow
        jmp     .c2
  .up:  sub     edx, [esi+CTL_SY]
        add     edx, 5                          ; up arrow
  .c2:  push    dword [mn_mx] dword [mn_my]
        stdcall menu_click_at, eax, edx
        pop     dword [mn_my] dword [mn_mx]
        dec     ebx
        jnz     .click
        stdcall menu_move, [mn_mx], [mn_my]     ; back onto the snapped slot
        stdcall ev, fmt_mn_scroll, [step], edi, [esi+SB_POS], [esi+SB_MAX], 0, 0
        xor     eax, eax
        cmp     edi, [esi+SB_POS]
        setne   al
        ret
  .none:
        xor     eax, eax
        ret
endp

; menu_a: A = left click on the snapped target (centre) or at the cursor
menu_a:
        push    ebx esi
        or      esi, -1
        mov     eax, [mn_snap]
        test    eax, eax
        jz      .cur
        call    mt_find
        cmp     eax, -1
        je      .cur
        mov     esi, eax
        mov     ebx, eax
        shl     ebx, 5
        add     ebx, mt_buf
        mov     eax, [ebx+16]
        mov     [mn_mx], eax
        mov     eax, [ebx+20]
        mov     [mn_my], eax
        stdcall target_text, esi            ; log BEFORE the click (the click may free it)
        stdcall ev, fmt_mn_a, [mn_mx], [mn_my], esi, [ebx+28], eax, 0
        ; Delete / Convert to Expansion open a Yes / No: after No the cursor comes
        ; back to that button (menu_newscreen); Yes is a real answer (forget it)
        stdcall mt_btn_is, esi, sz_mtok_delete
        jnz     @f
        mov     [mn_ret_tok], sz_mtok_delete
        jmp     .click
    @@: stdcall mt_btn_is, esi, sz_mtok_convert
        jnz     @f
        mov     [mn_ret_tok], sz_mtok_convert
        jmp     .click
    @@: stdcall mt_btn_is, esi, sz_mtok_yes
        jnz     .click
        mov     [mn_ret_tok], 0
        jmp     .click
  .cur: stdcall ev, fmt_mn_a, [mn_mx], [mn_my], -1, 0, sz_cursor, 0
  .click:
        stdcall menu_click_at, [mn_mx], [mn_my]
        pop     esi ebx
        ret

; menu_ok: Start = the screen's OK button if there is one, else Enter
menu_ok:
        mov     eax, [mn_btn_ok]
        test    eax, eax
        jz      .enter
        call    mt_find
        cmp     eax, -1
        je      .enter
        mov     [mn_snap], 0
        shl     eax, 5
        push    dword [mt_buf+eax+20] dword [mt_buf+eax+16]
        mov     ecx, [esp]
        mov     edx, [esp+4]
        stdcall ev, fmt_mn_ok, ecx, edx, 0, 0, 0, 0
        call    menu_click_at                   ; args already pushed (x, y)
        ret
  .enter:
        stdcall ev, fmt_mn_enter_key, 0, 0, 0, 0, 0, 0
        stdcall menu_key, VK_RETURN
        ret

; menu_free_cursor: right stick moves the cursor freely (deflection^2, 13 px/tick)
menu_free_cursor:
        mov     eax, [pad_rstick]
        movsx   ecx, ax
        sar     eax, 16
        mov     edx, eax
        ; radial-ish deadzone: both axes inside -> nothing
        mov     eax, ecx
        cdq
        xor     eax, edx
        sub     eax, edx
        cmp     eax, [cfg_deadzone]             ; [Movement] deadzone
        jge     .go
        mov     eax, [pad_rstick]
        sar     eax, 16
        cdq
        xor     eax, edx
        sub     eax, edx
        cmp     eax, [cfg_deadzone]
        jl      .ret
  .go:  ; resync the fixed-point cursor if someone else moved it
        mov     eax, [mn_fx]
        sar     eax, 4
        cmp     eax, [mn_mx]
        jne     .rs
        mov     eax, [mn_fy]
        sar     eax, 4
        cmp     eax, [mn_my]
        je      .mv
  .rs:  mov     eax, [mn_mx]
        shl     eax, 4
        mov     [mn_fx], eax
        mov     eax, [mn_my]
        shl     eax, 4
        mov     [mn_fy], eax
  .mv:  movsx   eax, word [pad_rstick]
        call    .axis
        add     [mn_fx], eax
        movsx   eax, word [pad_rstick+2]
        call    .axis
        sub     [mn_fy], eax                    ; stick up = screen up
        ; clamp
        mov     eax, [mn_fx]
        cmp     eax, 0
        jge     @f
        xor     eax, eax
    @@: cmp     eax, (MENU_W-1)*16
        jle     @f
        mov     eax, (MENU_W-1)*16
    @@: mov     [mn_fx], eax
        mov     eax, [mn_fy]
        cmp     eax, 0
        jge     @f
        xor     eax, eax
    @@: cmp     eax, (MENU_H-1)*16
        jle     @f
        mov     eax, (MENU_H-1)*16
    @@: mov     [mn_fy], eax
        mov     eax, [mn_fx]
        sar     eax, 4
        mov     ecx, [mn_fy]
        sar     ecx, 4
        cmp     eax, [mn_mx]
        jne     .send
        cmp     ecx, [mn_my]
        je      .ret
  .send:
        mov     [mn_snap], 0
        push    ecx eax
        mov     [mn_mx], eax
        mov     [mn_my], ecx
        stdcall menu_mouse, WM_MOUSEMOVE, 0
        pop     eax ecx
        inc     [mn_freemoves]
  .ret: ret
  .axis:  ; eax = axis value -> eax = movement in 1/16 px (sign kept, ~ v^2 * 13)
        mov     ecx, eax
        cdq
        xor     eax, edx
        sub     eax, edx                        ; |v|
        imul    eax, ecx                        ; v*|v| (fits: < 2^31)
        sar     eax, 15                         ; +-32768
        imul    eax, eax, CURSOR_SPEED*16
        sar     eax, 15
        test    eax, eax
        jnz     @f
        mov     eax, ecx                        ; at least 1/16 px... (sign only)
        sar     eax, 31
        or      eax, 1
    @@: ret

; menu_reqcheck: script 'waitbtn WORD' - publish when a target's text starts with it
menu_reqcheck:
if DEV                                  ; script waitbtn / waitsnap only
        mov     edx, [mn_req_tok]
        test    edx, edx
        jz      .ret
        cmp     edx, [mn_req_found]
        je      .ret
        cmp     [mn_req_mode], 0                ; waitsnap: the SNAPPED target's text
        je      .btn
        push    esi edi
        mov     eax, [mn_snap]
        test    eax, eax
        jz      .sd
        call    mt_find
        cmp     eax, -1
        je      .sd
        stdcall target_text, eax
        mov     esi, eax
        mov     edi, [mn_req_tok]
  .sc:  mov     al, [edi]
        test    al, al
        jz      .smatch
        mov     cl, [esi]
        cmp     cl, 'a'
        jb      @f
        cmp     cl, 'z'
        ja      @f
        sub     cl, 20h
    @@: cmp     cl, al
        jne     .sd
        inc     esi
        inc     edi
        jmp     .sc
  .smatch:
        mov     eax, [mn_req_tok]
        mov     [mn_req_found], eax
  .sd:  pop     edi esi
        ret
  .btn: push    esi edi
        xor     edi, edi
  .l:   cmp     edi, [mt_n]
        jae     .done
        mov     eax, edi
        shl     eax, 5
        mov     esi, [mt_buf+eax+24]
        cmp     esi, 10000h
        jb      .n
        cmp     dword [esi+CTL_TYPE], CTL_BUTTON
        jne     .n
        lea     eax, [esi+CTL_BTN_TEXT]
        push    edx
        stdcall wtext_is, eax, edx
        pop     edx
        jnz     .n
        mov     [mn_req_found], edx
        jmp     .done
  .n:   inc     edi
        jmp     .l
  .done:
        pop     edi esi
end if
  .ret: ret

; ===========================================================================
; Name entry (create character). Active while the focused control is an edit
; box on screen. D-pad up/down cycle the current letter (A-Z, '-', '_'), right
; accepts it, left = backspace, Y = upper/lower case, X = random name, Start = OK.
; Every letter is typed with WM_CHAR, so the game's own edit box shows it.

; ne_active -> eax = edit control or 0
ne_active:
        mov     eax, [mn_focus]
        test    eax, eax
        jz      .no
        call    mt_find
        cmp     eax, -1
        je      .no
        shl     eax, 5
        cmp     dword [mt_buf+eax+28], CTL_EDIT
        jne     .no
        mov     eax, [mt_buf+eax+24]
        ret
  .no:  xor     eax, eax
        ret

; ne_len -> eax = current text length of the edit box [ne_on]
ne_len:
        push    esi
        mov     esi, [ne_on]
        add     esi, CTL_EDIT_TEXT
        xor     eax, eax
  .l:   cmp     word [esi+eax*2], 0
        je      .r
        inc     eax
        cmp     eax, 255
        jb      .l
  .r:   pop     esi
        ret

; ne_char(c): type one character (WM_CHAR) -> eax = 1 if the box took it
proc ne_char chr
        call    ne_len
        mov     [ne_before], eax
        invoke  CallWindowProcA, [chain_proc], [hwnd_game], WM_CHAR, [chr], 1
        call    ne_len
        cmp     eax, [ne_before]
        seta    al
        movzx   eax, al
        ret
endp

; ne_bksp: delete the last character. Tries WM_KEYDOWN VK_BACK first (what the
; keyboard sends), then WM_CHAR 8 if the text did not change. Logs the method once.
ne_bksp:
        call    ne_len
        test    eax, eax
        jz      .ret
        mov     [ne_before], eax
        stdcall menu_key, VK_BACK
        call    ne_len
        cmp     eax, [ne_before]
        jb      .k
        invoke  CallWindowProcA, [chain_proc], [hwnd_game], WM_CHAR, 8, 1
        call    ne_len
        cmp     eax, [ne_before]
        jae     .fail
        cmp     [ne_bk_logged], 2
        je      .ret
        mov     [ne_bk_logged], 2
        stdcall ev, fmt_ne_bkmethod, sz_bk_char, 0, 0, 0, 0, 0
        ret
  .k:   cmp     [ne_bk_logged], 1
        je      .ret
        mov     [ne_bk_logged], 1
        stdcall ev, fmt_ne_bkmethod, sz_bk_key, 0, 0, 0, 0, 0
        ret
  .fail:
        stdcall ev, fmt_ne_bkfail, eax, 0, 0, 0, 0, 0
  .ret: ret

; ne_cur_char -> eax = character for ne_idx in the current case
ne_cur_char:
        mov     ecx, [ne_idx]
        movzx   eax, byte [ne_charset+ecx]
        cmp     ecx, 26
        jae     .r
        cmp     [ne_upper], 0
        jne     .r
        or      eax, 20h
  .r:   ret

; ne_dir_edge -> eax = 0 up / 1 right / 2 down / 3 left from the D-pad only, or -1
; (first press, then auto-repeat; own state, independent of the nav repeat)
ne_dir_edge:
        mov     eax, [m_buttons]
        mov     ecx, 0
        test    eax, BTN_DUP
        jnz     .have
        mov     ecx, 1
        test    eax, BTN_DRIGHT
        jnz     .have
        mov     ecx, 2
        test    eax, BTN_DDOWN
        jnz     .have
        mov     ecx, 3
        test    eax, BTN_DLEFT
        jnz     .have
        mov     [ne_dir], -1
        or      eax, -1
        ret
  .have:
        cmp     ecx, [ne_dir]
        je      .held
        mov     [ne_dir], ecx
        mov     eax, [m_now]
        add     eax, NAV_FIRST_MS
        mov     [ne_next], eax
        mov     eax, ecx
        ret
  .held:
        mov     eax, [m_now]
        cmp     eax, [ne_next]
        js      .wait
        add     eax, NAV_REPEAT_MS + 40
        mov     [ne_next], eax
        mov     eax, ecx
        ret
  .wait:
        or      eax, -1
        ret

; ne_input: the D-pad / X / Y while the name box has focus
ne_input:
        push    ebx esi
        call    ne_dir_edge
        cmp     eax, -1
        je      .btns
        cmp     eax, 1
        je      .right
        cmp     eax, 3
        je      .left
        ; up (0) / down (2): cycle the pending letter, or start a new one
        mov     ebx, 1
        cmp     eax, 0
        je      @f
        mov     ebx, -1
    @@: cmp     [ne_pending], 0
        je      .new
        call    ne_bksp
        mov     eax, [ne_idx]
        add     eax, ebx
        add     eax, NE_CHARS
        xor     edx, edx
        mov     ecx, NE_CHARS
        div     ecx
        mov     [ne_idx], edx
        jmp     .type
  .new: call    ne_len
        cmp     eax, NAME_MAX
        jb      @f
        stdcall ev, fmt_ne_full, eax, 0, 0, 0, 0, 0
        jmp     .btns
    @@: xor     ecx, ecx                        ; up starts at 'A', down at 'Z'
        cmp     ebx, 1
        je      @f
        mov     ecx, 25
    @@: mov     [ne_idx], ecx
        xor     ecx, ecx                        ; first letter upper case, the rest lower
        test    eax, eax
        setz    cl
        mov     [ne_upper], ecx
  .type:
        call    ne_cur_char
        mov     esi, eax
        stdcall ne_char, eax
        test    eax, eax
        jnz     .typed
        mov     [ne_pending], 0
        stdcall ev, fmt_ne_refused, esi, 0, 0, 0, 0, 0
        jmp     .log
  .typed:
        mov     [ne_pending], 1
        jmp     .log
  .right:
        cmp     [ne_pending], 0
        je      @f
        mov     [ne_pending], 0
        call    ne_cur_char
        stdcall ev, fmt_ne_accept, eax, 0, 0, 0, 0, 0
        jmp     .log
    @@: stdcall ev, fmt_ne_nothing, 0, 0, 0, 0, 0, 0
        jmp     .btns
  .left:
        mov     [ne_pending], 0
        call    ne_bksp
        jmp     .log
  .btns:
        mov     eax, [mn_pressed]
        test    eax, BTN_Y
        jz      .x
        xor     [ne_upper], 1
        cmp     [ne_pending], 0
        je      .ylast
        call    ne_bksp
        call    ne_cur_char
        stdcall ne_char, eax
        jmp     .ylog
  .ylast:  ; no pending letter: flip the case of the last letter typed
        call    ne_len
        test    eax, eax
        jz      .ylog
        mov     ecx, [ne_on]
        movzx   esi, word [ecx+CTL_EDIT_TEXT+eax*2-2]
        mov     eax, esi
        or      eax, 20h
        cmp     eax, 'a'
        jb      .ylog
        cmp     eax, 'z'
        ja      .ylog
        call    ne_bksp
        xor     esi, 20h
        stdcall ne_char, esi
  .ylog:
        stdcall ev, fmt_ne_case, [ne_upper], 0, 0, 0, 0, 0
        jmp     .log
  .x:   test    eax, BTN_X
        jz      .ret
        call    ne_random
  .log: call    ne_len
        mov     [ne_tmp_len], eax
        mov     eax, '.'
        cmp     [ne_pending], 0
        je      @f
        call    ne_cur_char
    @@: mov     [ne_tmp_c], eax
        stdcall ctl_text, [ne_on]
        stdcall ev, fmt_ne_name, eax, [ne_tmp_len], [ne_tmp_c], 0, 0, 0
  .ret: pop     esi ebx
        ret

; ne_random: X = clear the box and type a random pronounceable name (6-7 letters)
ne_random:
        push    ebx esi edi
        mov     [ne_pending], 0
        call    ne_len
        mov     ebx, eax
  .clr: test    ebx, ebx
        jz      .gen
        call    ne_bksp
        dec     ebx
        jmp     .clr
  .gen: invoke  GetTickCount
        add     eax, [ne_seed]
        mov     [ne_seed], eax
        mov     edi, 3                          ; 3 consonant-vowel syllables
        xor     esi, esi                        ; letters typed
  .syl: call    ne_rand
        xor     edx, edx
        mov     ecx, 12
        div     ecx
        movzx   eax, byte [ne_cons+edx]
        call    .put
        call    ne_rand
        xor     edx, edx
        mov     ecx, 5
        div     ecx
        movzx   eax, byte [ne_vow+edx]
        call    .put
        dec     edi
        jnz     .syl
        call    ne_rand                         ; half of the names get a final consonant
        test    eax, 100h
        jz      .done
        call    ne_rand
        xor     edx, edx
        mov     ecx, 12
        div     ecx
        movzx   eax, byte [ne_cons+edx]
        call    .put
  .done:
        stdcall ev, fmt_ne_random, esi, 0, 0, 0, 0, 0
        pop     edi esi ebx
        ret
  .put: test    esi, esi                        ; first letter upper, the rest lower
        jz      @f
        or      eax, 20h
    @@: inc     esi
        stdcall ne_char, eax
        ret

ne_rand:   ; LCG -> eax
        mov     eax, [ne_seed]
        imul    eax, eax, 1103515245
        add     eax, 12345
        mov     [ne_seed], eax
        shr     eax, 8
        ret
