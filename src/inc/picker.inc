; picker.inc - skill-assignment picker = the game's own mini skill list
; (UI slot 03). MAIN THREAD, included into ijl11.asm's code section.
;
;   LT + Select (on release)  toggle the RIGHT-hand list: hotkey command 0Dh
;                             'Skill Speed Bar' (the S key), binding-independent
;   (Select alone still toggles the automap, on release)
; While slot 03 is set the pad is in UI mode (whitelist) and:
;   D-pad / left stick        snap between the icons (positions from the game's own
;                             per-frame list: x [+119968], bottom y [+119A58], 30h square)
;   X Y RB RT  (LT: X B Y RB RT)  bind the highlighted skill to F1 F3 F4 F5 (F6..F10):
;                             the cursor hovers the icon and d2pad runs the game's
;                             Skill N command - exactly what pressing that F-key does
;                             over the list (+3D180), so F9/F10 work without a key bound
;   B tap                     close the list (command 0Dh)
;   B held PK_BHOLD_MS        bind F2 (B is both 'close' and 'F2')
;   A                         set the highlighted skill as the LEFT skill. The right list
;                             cannot (its click sends packet 3Ch for the right hand), so
;                             d2pad closes it, clicks the HUD left-skill button (the
;                             game opens the LEFT list), finds the same skill there and
;                             clicks it. In the left list A is that click directly.
;   LB                        switch between the right and the left list
;   right stick               free cursor
; The game draws the hotkey labels (F1..F16) on the icons itself.

; picker_reset: no player (reset_session)
picker_reset:
        xor     eax, eax
        mov     [m_pk_open], eax
        mov     [m_pk_b], eax
        mov     [m_pk_lreq], -1
        mov     [m_pk_lverify], -1
        ret

; picker_toggle: LT + Select released (handle_buttons)
picker_toggle:
        mov     eax, [m_base]
pv      stdcall ev, fmt_pk_toggle, [eax+D2C_UITABLE+03h*4], [eax+D2C_PK_SIDE], 0, 0, 0, 0
        stdcall run_cmd, CMD_SKILLBAR, sz_pk_cmd
        ret

; add_picker_icons (ebx = D2Client): build_targets. One target per icon of the list
; the game built this frame. Label 0A idx side 00, item field = skill id.
add_picker_icons:
        mov     [m_pk_n], 0
pv      cmp     dword [ebx+D2C_UITABLE+03h*4], 0
        je      .ret
        push    esi edi
pv      movzx   ecx, byte [ebx+D2C_PK_COUNT]
        cmp     ecx, PK_MAX
        jbe     @f
        mov     ecx, PK_MAX
    @@: mov     [m_pk_n], ecx
        mov     [m_pk_i], 0
  .i:   mov     ecx, [m_pk_i]
        cmp     ecx, [m_pk_n]
        jae     .done
        mov     edi, ecx
        shl     edi, 16
pv      mov     eax, [ebx+D2C_PK_SIDE]
        and     eax, 1
        shl     eax, 8
        or      edi, eax
        or      edi, TG_PICK shl 24
pv      mov     eax, [ebx+D2C_PK_SKILL+ecx*4]
        mov     [m_at_item], eax
pv      mov     esi, [ebx+D2C_PK_Y+ecx*4]       ; bottom
pv      mov     eax, [ebx+D2C_PK_X+ecx*4]       ; left
        lea     edx, [eax+PK_ICON]
        lea     ecx, [esi-PK_ICON]
        call    add_target
        inc     [m_tg_nfixed]
        inc     [m_pk_i]
        jmp     .i
  .done:
        mov     [m_at_item], 0
        pop     edi esi
  .ret: ret

; pk_find_skill: ecx = skill id -> eax = icon index in the current list, or -1
pk_find_skill:
        xor     eax, eax
  .l:   cmp     eax, [m_pk_n]
        jae     .no
pv      cmp     [ebx+D2C_PK_SKILL+eax*4], ecx
        je      .r
        inc     eax
        jmp     .l
  .no:  or      eax, -1
  .r:   ret

; pk_snap: eax = icon index -> snap the cursor there (CF=1 if not a target)
pk_snap:
        push    edi
        mov     edi, eax
        shl     edi, 16
pv      mov     eax, [ebx+D2C_PK_SIDE]
        and     eax, 1
        shl     eax, 8
        or      edi, eax
        or      edi, TG_PICK shl 24
        call    snap_label
        pop     edi
        ret

; picker_default (ebx = D2Client): every UI-mode tick after build_targets. When the
; list opens (or switches side) the cursor snaps to the hand's current skill; a
; pending A from the right list is completed here once the LEFT list is built.
picker_default:
pv      cmp     dword [ebx+D2C_UITABLE+03h*4], 0
        jne     .open
        mov     [m_pk_open], 0
        mov     [m_pk_b], 0
        ret
  .open:
        mov     [m_pk_ready], 0
        cmp     [m_pk_n], 0
        je      .ret                            ; built by the next frame
        ; the arrays are rebuilt by the next frame's draw: after a side change they
        ; still hold the other list. Left list grows from x 50h, right from W-80h.
pv      mov     eax, [ebx+D2C_SCREEN_W]
        shr     eax, 1
pv      cmp     dword [ebx+D2C_PK_SIDE], 0
        je      @f
pv      cmp     [ebx+D2C_PK_X], eax
        jge     .ret                            ; left side, but still the right list
        jmp     .built
    @@: pv cmp     [ebx+D2C_PK_X], eax
        jl      .ret                            ; right side, but still the left list
  .built:
        mov     [m_pk_ready], 1
pv      mov     eax, [ebx+D2C_PK_SIDE]
        cmp     [m_pk_open], 0
        je      .first
        cmp     eax, [m_pk_side]
        je      .ret
  .first:
        mov     [m_pk_open], 1
        mov     [m_pk_side], eax
        mov     ecx, [g_rskill]
        mov     edx, sz_pk_right
        test    eax, eax
        jz      @f
        mov     ecx, [g_lskill]
        mov     edx, sz_pk_left
    @@: push    ecx edx
        call    pk_find_skill
        pop     edx ecx
        cmp     eax, -1
        jne     @f
        xor     eax, eax
    @@: push    eax
        push    ecx edx
        call    pk_snap
        pop     edx ecx
        pop     eax
        stdcall ev, fmt_pk_open, edx, [m_pk_n], ecx, eax, [m_cx], [m_cy]
        call    pk_log_list
        ; A pressed in the right list: finish it in the left list
        cmp     [m_pk_lreq], -1
        je      .ret
        cmp     [m_pk_side], 0
        je      .ret
        mov     ecx, [m_pk_lreq]
        mov     [m_pk_lreq], -1
        mov     [m_pk_skill], ecx
        call    pk_find_skill
        cmp     eax, -1
        je      .notleft
        push    eax
        call    pk_snap
        pop     eax
        stdcall ev, fmt_pk_lclick, [m_pk_skill], eax, [m_cx], [m_cy], 0, 0
        stdcall click, 0, 0                     ; the game's own click: packet 3Ch | left
        mov     eax, [m_pk_skill]
        mov     [m_pk_lverify], eax
        mov     eax, [m_now]
        mov     [m_pk_lverify_t], eax
        ret
  .notleft:
        stdcall ev, fmt_pk_notleft, [m_pk_skill], [m_pk_n], 0, 0, 0, 0
  .ret: ret

; pk_log_list: the icons of the list once per opening (skill id, x, bottom, hotkey)
pk_log_list:
        push    esi
        xor     esi, esi
  .l:   cmp     esi, [m_pk_n]
        jae     .d
        cmp     esi, 24
        jae     .d
pv      stdcall ev, fmt_pk_icon, esi, [ebx+D2C_PK_SKILL+esi*4], [ebx+D2C_PK_X+esi*4], [ebx+D2C_PK_Y+esi*4], [ebx+D2C_PK_ITEM+esi*4], 0
        inc     esi
        jmp     .l
  .d:   pop     esi
        ret

; picker_tick: every in-game tick - verify a left-skill change, expire a pending A
picker_tick:
        cmp     [m_pk_lverify], -1
        je      .lreq
        mov     eax, [g_lskill]
        cmp     eax, [m_pk_lverify]
        jne     @f
        stdcall ev, fmt_pk_lok, eax, [g_rskill], 0, 0, 0, 0
        mov     [m_pk_lverify], -1
        jmp     .lreq
    @@: mov     eax, [m_now]
        sub     eax, [m_pk_lverify_t]
        cmp     eax, PK_LREQ_MS
        jb      .lreq
        stdcall ev, fmt_pk_lfail, [m_pk_lverify], [g_lskill], 0, 0, 0, 0
        mov     [m_pk_lverify], -1
  .lreq:
        cmp     [m_pk_lreq], -1
        je      .ret
        mov     eax, [m_now]
        sub     eax, [m_pk_lreq_t]
        cmp     eax, PK_LREQ_MS
        jb      .ret
        stdcall ev, fmt_pk_ltimeout, [m_pk_lreq], 0, 0, 0, 0, 0
        mov     [m_pk_lreq], -1
  .ret: ret

; pk_icon_under_cursor -> eax = icon index or -1, ecx = its skill id
pk_icon_under_cursor:
        call    target_under_cursor
        cmp     eax, -1
        je      .r
        shl     eax, 5
        mov     ecx, [tg_buf+eax+24]
        shr     ecx, 24
        cmp     ecx, TG_PICK
        jne     .no
        mov     eax, [tg_buf+eax+24]
        shr     eax, 16
        and     eax, 0FFh
pv      mov     ecx, [ebx+D2C_PK_SKILL+eax*4]
        ret
  .no:  or      eax, -1
  .r:   ret

; pk_bind(hotkey index 0..9): the game's Skill N command over the hovered icon
proc pk_bind uses esi edi, fidx
        call    pk_icon_under_cursor
        cmp     eax, -1
        je      .none
        mov     esi, ecx                        ; skill id
        mov     [m_pk_icon], eax
        mov     edi, [fidx]
pv      mov     eax, [ebx+D2C_HOTKEY_SKILL+edi*4]
        mov     [m_pk_was], eax
        lea     eax, [edi+CMD_SKILL1]
        cmp     edi, 8
        jb      @f
        lea     eax, [edi+CMD_SKILL9-8]
    @@: stdcall run_cmd, eax, [fkey_labels+edi*4]
        mov     eax, sz_pk_right
pv      cmp     dword [ebx+D2C_HOTKEY_LEFT+edi*4], 0
        je      @f
        mov     eax, sz_pk_left
    @@: pv stdcall ev, fmt_pk_bind, [fkey_labels+edi*4], esi, [m_pk_icon], [ebx+D2C_HOTKEY_SKILL+edi*4], eax, [m_pk_was]
pv      mov     eax, [ebx+D2C_HOTKEY_SKILL+edi*4]
        cmp     eax, esi
        je      .ret
        stdcall ev, fmt_pk_bindfail, [fkey_labels+edi*4], esi, eax, 0, 0, 0
  .ret: ret
  .none:
        mov     edi, [fidx]
        stdcall ev, fmt_pk_noicon, [fkey_labels+edi*4], [m_cx], [m_cy], 0, 0, 0
        ret
endp

; pk_bind_act (eax = action of the pressed button's binding): skill_N -> bind F-N
pk_bind_act:
        cmp     eax, ACT_SKILL11                ; skill_11 -> F11
        jne     @f
        stdcall pk_bind, FKEY_COUNT
        ret
    @@: cmp     eax, ACT_SKILL1
        jb      .no
        cmp     eax, ACT_SKILL1+9
        ja      .no
        dec     eax
        stdcall pk_bind, eax
        ret
  .no:  stdcall ev, fmt_pk_nobind, [act_names+eax*4], 0, 0, 0, 0, 0
        ret

; pk_open_left: the game's HUD left-skill button (click) opens the LEFT list
pk_open_left:
pv      mov     eax, [ebx+D2C_SCREEN_H]
        sub     eax, HUD_SKILL_DY
        mov     [m_snap], 0
        stdcall cursor_to, HUD_LSKILL_CX, eax
        stdcall click, 0, 0
pv      stdcall ev, fmt_pk_hudleft, [m_cx], [m_cy], [ebx+D2C_UITABLE+03h*4], [ebx+D2C_PK_SIDE], 0, 0
        ret

; picker_buttons (ebx = D2Client): ui_handle calls this instead of ui_buttons while
; slot 03 is set.
picker_buttons:
        push    esi edi
        mov     esi, [m_pressed]
        cmp     [m_pk_ready], 0                 ; the list of this side is not drawn yet
        je      .ret
        ; --- X Y RB RT B (and with LT) bind the hotkey of THEIR binding: a
        ; button bound to skill_N in d2pad.ini binds F-N here (default X/Y/RB/RT =
        ; F1/F3/F4/F5, LT+X..RT = F6..F10). Plain B: [Features] b_hold_binds_f2 = 1:
        ; tap = close, held PK_BHOLD_MS = bind B's skill hotkey (F2 by default);
        ; = 0: B closes the list at once and never binds.
        xor     edi, edi
  .f:   mov     ecx, [pk_bidx+edi*4]            ; button index
        mov     eax, [bind_mask+ecx*4]
        test    esi, eax
        jz      .fn
        test    [m_buttons], BTN_LT
        jz      .nolt
        add     ecx, BIND_LT
        jmp     .bind
  .nolt:
        cmp     eax, BTN_A                      ; plain A = left skill (below),
        je      .fn                             ; only LT+A binds (F11 by default)
        cmp     eax, BTN_B
        je      .bpress
  .bind:
        movzx   eax, byte [bind_act+ecx]
        call    pk_bind_act
        jmp     .fn
  .bpress:
        cmp     [cfg_bhold], 0
        je      .bclose
        mov     [m_pk_b], 1
        mov     eax, [m_now]
        mov     [m_pk_b_t], eax
  .fn:  inc     edi
        cmp     edi, 6
        jb      .f
        ; plain B held = bind (b_hold_binds_f2 = 1)
        cmp     [m_pk_b], 1
        jne     .brel
        test    [m_buttons], BTN_B
        jz      .brel
        mov     eax, [m_now]
        sub     eax, [m_pk_b_t]
        cmp     eax, PK_BHOLD_MS
        jb      .brel
        mov     [m_pk_b], 2
        movzx   eax, byte [bind_act+BI_B]
        call    pk_bind_act
  .brel:
        test    [m_released], BTN_B
        jz      .a
        cmp     [m_pk_b], 1
        mov     [m_pk_b], 0
        jne     .a
  .bclose:
        mov     [m_pk_b], 0
pv      stdcall ev, fmt_pk_close, [ebx+D2C_PK_SIDE], 0, 0, 0, 0, 0
        stdcall run_cmd, CMD_SKILLBAR, sz_pk_close
        jmp     .ret
  .a:
        ; --- A: left skill (fixed)
        test    esi, BTN_A
        jz      .lb
        test    [m_buttons], BTN_LT
        jnz     .lb
        call    pk_icon_under_cursor
        cmp     eax, -1
        jne     @f
        stdcall ev, fmt_pk_noicon, sz_pk_a, [m_cx], [m_cy], 0, 0, 0
        jmp     .lb
    @@: pv cmp     dword [ebx+D2C_PK_SIDE], 0
        je      .a_right
        mov     [m_pk_skill], ecx
        stdcall ev, fmt_pk_aleft, ecx, eax, [m_cx], [m_cy], 0, 0
        stdcall click, 0, 0                     ; the left list: the game's own click
        mov     eax, [m_pk_skill]
        mov     [m_pk_lverify], eax
        mov     eax, [m_now]
        mov     [m_pk_lverify_t], eax
        jmp     .ret
  .a_right:
        mov     [m_pk_lreq], ecx
        mov     eax, [m_now]
        mov     [m_pk_lreq_t], eax
        stdcall ev, fmt_pk_aswitch, ecx, 0, 0, 0, 0, 0
        stdcall run_cmd, CMD_SKILLBAR, sz_pk_close
        call    pk_open_left
        jmp     .ret
  .lb:  ; --- LB: the other list
        test    esi, BTN_LB
        jz      .ret
pv      mov     edi, [ebx+D2C_PK_SIDE]          ; (closing may reset the side)
        stdcall ev, fmt_pk_switch, edi, 0, 0, 0, 0, 0
        stdcall run_cmd, CMD_SKILLBAR, sz_pk_close
        test    edi, edi
        jz      @f
        stdcall run_cmd, CMD_SKILLBAR, sz_pk_cmd ; left -> right
        jmp     .ret
    @@: call    pk_open_left                    ; right -> left
  .ret: pop     edi esi
        ret
