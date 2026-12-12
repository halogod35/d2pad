; interact.inc - D2R-style world interaction. MAIN THREAD ONLY.
;
; Every in-game tick in world mode (no navigable panel open):
;   1. danger scan (outside town): nearest live hostile monster within
;      dv_danger subtiles, any direction (the target filter, no cone);
;   2. candidate scan: ground items (type 4, mode 3), selectable objects (type 2:
;      chests, barrels, shrines, doors, portals, wells, stash, waypoint...), tiles
;      (type 5: stairs / cave and dungeon entrances) and, in town, NPCs (type 1,
;      MonStats npc flag). "Selectable" = the game's own UnitTestSelect(unit,0,0,0)
;      (opened chests, used shrines, torches... are rejected by the game itself).
;      Range dv_irange (5) subtiles; score = distance * (2 - cos(angle to the
;      facing direction)), so in front and near wins; the current target is kept
;      unless a new one scores 30% better (no flicker between neighbours).
;      LB held (item labels shown) + right stick: label navigation - the
;      right stick works like a D-pad over the item LABELS the game draws (its
;      own label layout, D2Client +11FEF8): a flick moves the highlight to the
;      nearest label in that direction (screen space, label rectangles), the
;      cursor is parked on that label so the game hovers it itself, and A picks
;      up exactly that item (label_nav). With no labels on screen: the
;      pick (right stick direction, score = 100*(1-cos) + distance, range 8).
;      Either pick stays locked while LB is held.
;   3. highlight, the game's own way: the game's cursor (MouseX/Y, via a
;      synchronous WM_MOUSEMOVE like UI mode) is parked on a point where the game's
;      own hit test UnitTestSelect(unit, x, y, 1) - what its hover code calls -
;      accepts the unit, so the game itself shows the item name / chest outline /
;      NPC name. Hostile within dv_danger: the cursor parks on that monster
;      instead (the game shows its life bar). Nothing: the cursor rests on the
;      player. The pad only owns the cursor while it is the most recently used
;      input device (a real mouse move hands it back until the next pad input).
; A (no LT, world mode): interact_press. Target and no hostile within
; dv_danger (or an explicit LB+right-stick pick): left click on the target
; through ClickMap with the unit hovered (click_world), exactly like a mouse
; click: the game walks there and picks up / opens / talks / takes the exit.
; Otherwise A casts the LEFT skill (combat priority).
; Items that are still on the ground 2.5 s after A while the player stands next
; to them (inventory full) are not offered again for 10 s.

; ---------------------------------------------------------------------------
interact_reset:
        xor     eax, eax
        mov     [m_cp_active], eax
        mov     [m_it_corpse], eax
        mov     [m_it_unit], eax
        mov     [m_it_explicit], eax
        mov     [m_danger_unit], eax
        mov     [m_danger_logon], eax
        mov     [m_park_active], eax
        mov     [m_ia_req], eax
        mov     [m_pk_active], eax
        mov     [m_ia_pause], eax
        mov     [m_ia_hold], eax
        mov     [m_mv_measure], eax
        mov     [m_npc_talk], eax
        mov     [m_npcskip_next], eax
        mov     edi, m_npcskip                  ; NPC skip log: once per unit per area
        mov     ecx, NPCSKIP_N
        dec     eax
        rep     stosd
        mov     [m_it_type], eax
        mov     [m_it_id], eax
        mov     [m_it_logtype], eax
        mov     [m_it_logid], eax
        mov     [m_lock_type], eax
        mov     [m_lock_id], eax
        mov     [m_hov_type], eax
        mov     [m_hov_id], eax
        ret

; note_pad_activity: remember when the pad (or the test script) was last used
note_pad_activity:
        cmp     [pad_buttons], 0
        jne     .act
        movsx   eax, word [pad_lstick]
        call    .big
        jc      .act
        movsx   eax, word [pad_lstick+2]
        call    .big
        jc      .act
        movsx   eax, word [pad_rstick]
        call    .big
        jc      .act
        movsx   eax, word [pad_rstick+2]
        call    .big
        jc      .act
        ret
  .act: mov     eax, [m_now]
        mov     [m_pad_t], eax
        ret
  .big: cdq                                     ; CF=1 if |eax| > deadzone
        xor     eax, edx
        sub     eax, edx
        cmp     [cfg_deadzone], eax             ; CF=1 if |eax| > [Movement] deadzone
        ret

; ---------------------------------------------------------------------------
; interact_update: every in-game tick, before handle_buttons.
interact_update:
        push    ebx esi edi ebp
        mov     ebp, [m_base]
        mov     [m_it_unit], 0
        mov     [m_it_corpse], 0
        mov     [m_danger_unit], 0
        mov     [m_it_explicit], 0
        call    note_pad_activity
        call    corpse_watch
        cmp     [m_ui_active], 0                ; UI mode: owns the cursor
        jne     .off
        cmp     [m_ui_block], 0
        jne     .off
        cmp     [m_pmode], PMODE_DEAD
        je      .off
        cmp     [m_pmode], 0
        je      .off
        call    ci_held                         ; (the identify cursor does not count)
        test    eax, eax
        jnz     .off

        ; --- selection direction: facing, or the right stick while LB is held ---
        call    face_vector
        mov     eax, [dv_irange]
        mov     [m_it_range], eax
        cmp     [m_lb_holding], 0
        jne     .lb
        mov     [m_lock_type], -1
        mov     [m_lock_id], -1
        call    label_reset                     ; LB released ends the label mode
        jmp     .dir
  .lb:  mov     [m_it_range], IT_RANGE_LB
        call    label_nav                       ; eax = 1 while labels are on screen
        test    eax, eax
        jnz     .dir                            ; (the right stick moves the label highlight)
        cmp     [m_pan_active], 0               ; the stick pans the automap
        jne     .dir
        mov     eax, [pad_rstick]
        call    stick_dir
        jc      .dir
        fld     [f_tx]
        fstp    [f_dx]
        fld     [f_ty]
        fstp    [f_dy]
        mov     [m_it_explicit], 1
  .dir: fld     [f_dx]
        fstp    [m_sel_dx]
        fld     [f_dy]
        fstp    [m_sel_dy]

        ; --- danger: nearest live hostile within dv_danger, any direction ---
        cmp     [m_town], 0
        jne     .dlog
        mov     [m_cu_nocone], 1
        mov     [m_bestd2], 7FFFFFFFh
pv      lea     ebx, [ebp+D2C_UNIT_TABLE+200h]
        xor     edi, edi
  .db:  mov     esi, [ebx+edi*4]
        mov     [m_scan_n], 0
  .dc:  test    esi, esi
        jz      .dn
        inc     [m_scan_n]
        cmp     [m_scan_n], 2048
        ja      .dn
        call    check_unit                      ; eax = dist^2 or -1
        cmp     eax, [m_bestd2]
        jae     @f
        mov     [m_bestd2], eax
        mov     [m_danger_unit], esi
    @@: mov     esi, [esi+UNIT_HASHNEXT]
        jmp     .dc
  .dn:  inc     edi
        cmp     edi, 128
        jb      .db
        mov     [m_cu_nocone], 0
        mov     eax, [dv_danger]
        imul    eax, eax
        cmp     [m_bestd2], eax
        jbe     .dlog
        mov     [m_danger_unit], 0
  .dlog:
        mov     eax, [m_danger_unit]
        xor     ecx, ecx
        test    eax, eax
        setnz   cl
        cmp     ecx, [m_danger_logon]
        je      .cands
        mov     [m_danger_logon], ecx
        test    eax, eax
        jz      .doff
        stdcall ev, fmt_ev_danger_on, [eax+UNIT_ID], [eax+UNIT_TXT], [m_bestd2], [dv_danger], 0, 0
        jmp     .cands
  .doff:
        stdcall ev, fmt_ev_danger_off, [dv_danger], 0, 0, 0, 0, 0

        ; --- candidates ---
  .cands:
        mov     [m_it_best], 0
        fld     [f_big]
        fstp    [m_it_bests]
        mov     [m_it_prevu], 0
        mov     [m_it_locku], 0
        mov     [m_it_ctype], 4
        call    .scan
        mov     [m_it_ctype], 0                 ; the player's own corpse (a type-0 unit)
        call    .scan
        mov     [m_it_ctype], 2
        call    .scan
        mov     [m_it_ctype], 5
        call    .scan
        mov     [m_it_ctype], 1                 ; talkable NPCs in town AND outside
        call    .scan                           ; (Flavie, Tyrael, Anya, Cain, Hadriel, ...)
        ; hysteresis: keep the previous target unless the new one is 30% better
        cmp     [m_it_explicit], 0
        jne     .lock
        mov     esi, [m_it_prevu]
        test    esi, esi
        jz      .lock
        cmp     esi, [m_it_best]
        je      .lock
        fld     [m_it_bests]
        fmul    [f_hyst]
        fcomp   [m_it_prevs]
        fnstsw  ax
        sahf
        jb      .lock                           ; best*1.3 < previous: switch
        mov     [m_it_best], esi
  .lock:   ; a label picked with the right stick wins (any distance on screen)
        mov     eax, [m_lbl_unit]
        test    eax, eax
        jz      .lock2
        mov     [m_it_best], eax
        mov     [m_it_explicit], 1
        jmp     .publish
  .lock2:  ; LB held: a right-stick pick is locked until LB is released
        cmp     [m_lb_holding], 0
        je      .publish
        cmp     [m_it_explicit], 0
        je      .uselock
        mov     esi, [m_it_best]
        test    esi, esi
        jz      .publish
        mov     eax, [esi+UNIT_TYPE]
        mov     [m_lock_type], eax
        mov     eax, [esi+UNIT_ID]
        mov     [m_lock_id], eax
        jmp     .publish
  .uselock:
        mov     esi, [m_it_locku]
        test    esi, esi
        jz      .publish
        mov     [m_it_best], esi
        mov     [m_it_explicit], 1

  .publish:
        mov     esi, [m_it_best]
        mov     [m_it_unit], esi
        mov     [m_it_corpse], 0
        test    esi, esi
        jz      .none
        cmp     dword [esi+UNIT_TYPE], 0        ; the own corpse beats combat priority:
        jne     @f                              ; highlight and A go to it even with a
        cmp     dword [esi+UNIT_MODE], PMODE_DEAD ; hostile near (the gear is on it);
        jne     @f                              ; a living player (town) is a trade request
        mov     [m_it_corpse], 1
    @@:
        mov     eax, [esi+UNIT_TYPE]
        mov     [m_it_type], eax
        mov     eax, [esi+UNIT_ID]
        mov     [m_it_id], eax
        mov     ecx, esi
pv      lea     eax, [ebp+D2C_GETUNITX]
        call    eax
        mov     [m_it_x], eax
        mov     ecx, esi
pv      lea     eax, [ebp+D2C_GETUNITY]
        call    eax
        mov     [m_it_y], eax
        jmp     .tlog
  .none:
        mov     [m_it_type], -1
        mov     [m_it_id], -1
  .tlog:   ; log target changes
        mov     eax, [m_it_type]
        mov     ecx, [m_it_id]
        cmp     eax, [m_it_logtype]
        jne     .chg
        cmp     ecx, [m_it_logid]
        je      .park
  .chg: mov     [m_it_logtype], eax
        mov     [m_it_logid], ecx
        test    esi, esi
        jz      .lnone
        mov     eax, [m_it_x]
        sub     eax, [m_px]
        imul    eax, eax
        mov     ecx, [m_it_y]
        sub     ecx, [m_py]
        imul    ecx, ecx
        add     eax, ecx
        mov     ecx, [esi+UNIT_TYPE]
        mov     edx, sz_it_facing
        cmp     [m_it_explicit], 0
        je      @f
        mov     edx, sz_it_picked
    @@: push    edx
        mov     edx, [esi+UNIT_MODE]
        shl     edx, 16
        or      edx, [esi+UNIT_TXT]
        stdcall ev, fmt_ev_it_target, [it_kind_names+ecx*4], [esi+UNIT_ID], edx, [m_it_x], [m_it_y], eax
        call    unit_name
        pop     edx
        stdcall ev, fmt_ev_it_target2, edx, [m_px], [m_py], eax, 0, 0
        cmp     [m_it_corpse], 0
        je      .park
        call    unit_name
        stdcall ev, fmt_ev_corpse_target, [esi+UNIT_ID], eax, [m_it_x], [m_it_y], 0, 0
        jmp     .park
  .lnone:
        stdcall ev, fmt_ev_it_none, [m_it_range], 0, 0, 0, 0, 0
  .park:
        call    park_cursor
        pop     ebp edi esi ebx
        ret
  .off:
        mov     [m_park_active], 0
        mov     [m_it_type], -1
        mov     [m_it_id], -1
        call    label_reset
        pop     ebp edi esi ebx
        ret

  .scan:   ; candidates of type m_it_ctype -> m_it_best / m_it_bests, prev, lock
        mov     eax, [m_it_ctype]
        shl     eax, 9
pv      lea     ebx, [ebp+D2C_UNIT_TABLE+eax]
        xor     edi, edi
  .sb:  mov     esi, [ebx+edi*4]
        mov     [m_scan_n], 0
  .sc:  test    esi, esi
        jz      .sn
        inc     [m_scan_n]
        cmp     [m_scan_n], 2048
        ja      .sn
        call    it_check                        ; CF=1 rejected, else m_it_s = score
        jc      .snext
        mov     eax, [esi+UNIT_TYPE]
        mov     ecx, [esi+UNIT_ID]
        cmp     eax, [m_it_type]                ; still last tick's target
        jne     @f
        cmp     ecx, [m_it_id]
        jne     @f
        mov     [m_it_prevu], esi
        fld     [m_it_s]
        fstp    [m_it_prevs]
    @@: cmp     eax, [m_lock_type]
        jne     @f
        cmp     ecx, [m_lock_id]
        jne     @f
        mov     [m_it_locku], esi
    @@: fld     [m_it_s]
        fcomp   [m_it_bests]
        fnstsw  ax
        sahf
        jae     .snext
        fld     [m_it_s]
        fstp    [m_it_bests]
        mov     [m_it_best], esi
  .snext:
        mov     esi, [esi+UNIT_HASHNEXT]
        jmp     .sc
  .sn:  inc     edi
        cmp     edi, 128
        jb      .sb
        ret

; it_check: esi = unit, ebp = D2Client base. CF=1 if not a candidate, else
; m_it_s = distance * (2 - cos(angle between the unit and m_sel_dx/dy)).
it_check:
        push    ebx edi
        mov     eax, [esi+UNIT_TYPE]
        cmp     eax, [m_it_ctype]
        jne     .no
        cmp     eax, 4
        jne     .notitem
        cmp     dword [esi+UNIT_MODE], ITEMMODE_GROUND
        jne     .no
        mov     ecx, IT_SKIP_N-1                ; items the game refused (no room)
  .sk:  mov     edx, [m_skip_id+ecx*4]
        cmp     edx, [esi+UNIT_ID]
        jne     .skn
        mov     edx, [m_now]
        sub     edx, [m_skip_t+ecx*4]
        cmp     edx, IT_SKIP_MS
        jb      .no
  .skn: dec     ecx
        jns     .sk
        jmp     .sel
  .notitem:
        test    eax, eax                        ; type 0: the player's own corpse, or
        jnz     .notplr                         ; in town another living player (A =
        call    is_own_corpse                   ; the game's click on a player: it
        jnc     .sel                            ; asks that player to trade)
        cmp     [m_town], 0
        je      .no
        cmp     esi, [m_player]
        je      .no
        mov     eax, [esi+UNIT_MODE]
        cmp     eax, PMODE_DEAD
        je      .no
        test    eax, eax                        ; mode 0 = dying
        jz      .no
        jmp     .sel
  .notplr:
        cmp     eax, 1
        jne     .sel
        mov     eax, [esi+UNIT_MODE]            ; NPCs: alive, and talkable by game data
        cmp     eax, MODE_DEATH
        je      .no
        cmp     eax, MODE_DEAD
        je      .no
        mov     eax, [esi+UNIT_DATA]
        test    eax, eax
        jz      .no
        mov     eax, [eax+MONDATA_TXT]
        test    eax, eax
        jz      .no
        ; the MonStats 'interact' column (bit 200h), not the 'npc' column
        ; (100h): every NPC the game lets you talk to has it (Akara ... Qual-Kehk,
        ; Flavie, Tyrael, Cain, Kaelan, Izual's ghost, Hadriel...), and the npc-only
        ; rows are scenery: the camp's gate guards (152 "an evil force", which the
        ; game itself makes unselectable), Rogue Scouts, camels, town guards. Those
        ; are logged once (why A does nothing there) and skipped.
        test    dword [eax+MONTXT_FLAGS], MONFLAG_INTERACT
        jnz     .sel
        test    dword [eax+MONTXT_FLAGS], MONFLAG_NPC
        jz      .no
        call    npc_skip_log
        jmp     .no
  .sel: pv lea     eax, [ebp+D2C_UNITTESTSELECT]
        gc_uts  eax, esi, 0, 0, 0
        test    eax, eax
        jz      .no
        mov     ecx, esi
pv      lea     eax, [ebp+D2C_GETUNITX]
        call    eax
        sub     eax, [m_px]
        mov     ebx, eax
        mov     ecx, esi
pv      lea     eax, [ebp+D2C_GETUNITY]
        call    eax
        sub     eax, [m_py]
        mov     edi, eax
        mov     eax, ebx
        imul    eax, eax
        mov     ecx, edi
        imul    ecx, ecx
        add     eax, ecx
        mov     [m_cu_d2], eax
        mov     ecx, [m_it_range]
        imul    ecx, ecx
        cmp     eax, ecx
        ja      .no
        ; screen-space vector from the player's fractional position to the
        ; unit's subtile centre (8.8 fixed): v = (16(dx-dy), 8(dx+dy))
        mov     eax, [m_px]
        add     eax, ebx
        shl     eax, 8
        add     eax, 128
        mov     edx, [m_pfx]
        shr     edx, 8
        sub     eax, edx                        ; dx (8.8)
        mov     ecx, [m_py]
        add     ecx, edi
        shl     ecx, 8
        add     ecx, 128
        mov     edx, [m_pfy]
        shr     edx, 8
        sub     ecx, edx                        ; dy (8.8)
        mov     edx, eax
        sub     edx, ecx
        shl     edx, 4
        mov     [m_cu_vx], edx
        add     eax, ecx
        shl     eax, 3
        mov     [m_cu_vy], eax
        fild    [m_cu_d2]
        fsqrt                                   ; st0 = dist
        fild    [m_cu_vx]
        fmul    st0, st0
        fild    [m_cu_vy]
        fmul    st0, st0
        faddp
        fsqrt                                   ; st0 = |v|, st1 = dist
        ftst
        fnstsw  ax
        sahf
        jne     .hasv
        fstp    st0                             ; under our feet: score 0
        fstp    [m_it_s]
        jmp     .yes
  .hasv:
        fild    [m_cu_vx]
        fmul    [m_sel_dx]
        fild    [m_cu_vy]
        fmul    [m_sel_dy]
        faddp                                   ; st0 = dot, st1 = |v|, st2 = dist
        fdivrp  st1, st0                        ; st0 = cos, st1 = dist
        cmp     [m_it_explicit], 0
        jne     .expl
        fsubr   [f_two]                         ; 2 - cos
        fmulp                                   ; dist * (2 - cos)
        fstp    [m_it_s]
        jmp     .yes
  .expl:   ; LB + right stick: the direction decides, distance only breaks ties
        fsubr   [f_one]                         ; 1 - cos
        fmul    [f_dirw]                        ; * 100
        faddp                                   ; + dist
        fstp    [m_it_s]
  .yes: clc
        pop     edi ebx
        ret
  .no:  stc
        pop     edi ebx
        ret

; corpse_watch: every in-game tick after A on the own corpse. Logs (normal level)
; when the corpse unit leaves the game (items retrieved), or that it is still
; there after CP_WATCH_MS (then stops watching).
corpse_watch:
        cmp     [m_cp_active], 0
        je      .ret
        stdcall find_unit, 0, [m_cp_id]
        mov     ecx, [m_now]
        sub     ecx, [m_cp_t]
        test    eax, eax
        jnz     .there
        mov     [m_cp_active], 0
        stdcall ev, fmt_ev_corpse_done, [m_cp_id], ecx, 0, 0, 0, 0
        ret
  .there:
        cmp     ecx, CP_WATCH_MS
        jb      .ret
        mov     [m_cp_active], 0
        stdcall ev, fmt_ev_corpse_wait, [m_cp_id], ecx, 0, 0, 0, 0
  .ret: ret

; is_own_corpse: esi = a type-0 (player) unit. CF=0 if it is the local player's
; own corpse. After a death the game leaves a CORPSE as a separate player unit
; (type 0, own unit id, mode 11h dead) that carries the items; the respawned
; player is a new unit. A left click with that unit hovered retrieves the items
; (the same click a mouse makes). The live local player, live players and other
; players' corpses are rejected (another corpse is only lootable with the party
; loot permission; A must not walk to it). Mercenary and monster corpses are
; type 1 in mode 0/12 and are rejected by the NPC branch of it_check.
is_own_corpse:
        cmp     esi, [m_player]
        je      .no
        cmp     dword [esi+UNIT_MODE], PMODE_DEAD
        jne     .no
        mov     eax, [esi+UNIT_DATA]            ; PlayerData: szName[16] at +0
        test    eax, eax
        jz      .no
        mov     edx, [m_player]
        mov     edx, [edx+UNIT_DATA]
        test    edx, edx
        jz      .no
        cmp     byte [edx], 0
        je      .no
        push    ebx
        xor     ecx, ecx
  .cmp: mov     bl, [eax+ecx]                   ; compare up to the NUL (max 16)
        cmp     bl, [edx+ecx]
        jne     .ne
        test    bl, bl
        jz      .eq
        inc     ecx
        cmp     ecx, PLAYERNAME_LEN
        jb      .cmp
  .eq:  pop     ebx
        clc
        ret
  .ne:  pop     ebx
        stc
        ret
  .no:  stc
        ret

; npc_skip_log: esi = an NPC-flagged monster without the 'interact' flag. Once
; per unit per area (8-entry list), if it is within interact range, log that it
; is not talkable - the answer to "A does nothing at that Rogue".
npc_skip_log:
        push    ebx edi
        mov     ecx, NPCSKIP_N-1
  .k:   mov     eax, [m_npcskip+ecx*4]
        cmp     eax, [esi+UNIT_ID]
        je      .ret
        dec     ecx
        jns     .k
        mov     ecx, esi
        mov     eax, [m_base]
pv      add     eax, D2C_GETUNITX
        call    eax
        sub     eax, [m_px]
        imul    eax, eax
        mov     ebx, eax
        mov     ecx, esi
        mov     eax, [m_base]
pv      add     eax, D2C_GETUNITY
        call    eax
        sub     eax, [m_py]
        imul    eax, eax
        add     ebx, eax
        mov     eax, [m_it_range]
        imul    eax, eax
        cmp     ebx, eax
        ja      .ret
        mov     ecx, [m_npcskip_next]
        inc     [m_npcskip_next]
        and     ecx, NPCSKIP_N-1
        mov     eax, [esi+UNIT_ID]
        mov     [m_npcskip+ecx*4], eax
        mov     eax, [m_base]
pv      add     eax, D2C_UNITTESTSELECT
        gc_uts  eax, esi, 0, 0, 0
        mov     edi, eax
        mov     eax, [esi+UNIT_DATA]
        mov     eax, [eax+MONDATA_TXT]
        push    dword [eax+MONTXT_FLAGS]
        call    unit_name
        pop     ecx
        stdcall ev, fmt_ev_npc_skip, eax, [esi+UNIT_TXT], [esi+UNIT_ID], ecx, edi, ebx
  .ret: pop     edi ebx
        ret

; ---------------------------------------------------------------------------
; world_to_view(wx, wy) -> eax, ecx = the game's cursor coordinates (MouseX/Y
; space) of a world subtile: the same transform click_world feeds ClickMap.
proc world_to_view uses ebx, wx, wy
        mov     ebx, [m_base]
        cmp     [pMapToAbsScreen], 0
        jne     @f
        gm_module sz_d2common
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
  .fail:
        mov     eax, [wx]
        mov     ecx, [wy]
        ret
endp

; unit_hover_point: esi = unit -> eax, ecx = a cursor point the game's own hit test
; accepts for that unit (UnitTestSelect(unit, x, y, 1), as its hover code calls
; it), CF=0; CF=1 if none of the tried offsets hit (eax, ecx = a fallback).
unit_hover_point:
        push    ebx edi
        mov     ecx, esi
        mov     eax, [m_base]
pv      add     eax, D2C_GETUNITX
        call    eax
        mov     edi, eax
        mov     ecx, esi
        mov     eax, [m_base]
pv      add     eax, D2C_GETUNITY
        call    eax
        stdcall world_to_view, edi, eax
        mov     [m_hp_x], eax
        mov     [m_hp_y], ecx
        ; the hover code (+51E80 -> +510F0) hit-tests in absolute screen space:
        ; (MouseX + GetMouseXOffset, MouseY + GetMouseYOffset - 8)
        mov     eax, [m_base]
pv      add     eax, D2C_GETMOUSEXOFF
        call    eax
        mov     [m_hp_ox], eax
        mov     eax, [m_base]
pv      add     eax, D2C_GETMOUSEYOFF
        call    eax
        sub     eax, 8
        mov     [m_hp_oy], eax
        mov     eax, [m_base]
pv      mov     eax, [eax+D2C_SCREEN_H]
        sub     eax, 31h                        ; the hover code's own HUD limit (+51D31)
        mov     [m_hp_ymax], eax
        xor     edi, edi
  .try: movsx   eax, byte [hover_offsets+edi*2]
        cmp     eax, -128
        je      .miss
        movsx   ecx, byte [hover_offsets+edi*2+1]
        add     eax, [m_hp_x]
        add     ecx, [m_hp_y]
        mov     edx, [m_base]                   ; inside the play area (not the HUD)
        test    eax, eax
        jle     .next
pv      cmp     eax, [edx+D2C_SCREEN_W]
        jge     .next
        test    ecx, ecx
        jle     .next
        cmp     ecx, [m_hp_ymax]
        jg      .next
        mov     [m_hp_tx], eax
        mov     [m_hp_ty], ecx
        add     eax, [m_hp_ox]
        add     ecx, [m_hp_oy]
pv      lea     edx, [edx+D2C_UNITTESTSELECT]
        cmp     [pc_one_exe], 0                 ; 1.14d: ecx unit, edx x, stack y, 1
        je      .c113_8
        push    1
        push    ecx
        mov     ecx, esi
        xchg    eax, edx
        call    eax
        jmp     .cend_8
  .c113_8:
        stdcall edx, esi, eax, ecx, 1
  .cend_8:
        test    eax, eax
        jnz     .hit
  .next:
        inc     edi
        jmp     .try
  .hit: mov     [m_hp_hit], edi
        mov     eax, [m_hp_tx]
        mov     ecx, [m_hp_ty]
        clc
        pop     edi ebx
        ret
  .miss:   ; (with item labels shown - LB held - the game hit-tests items by their
        ; label in a separate routine, +51470: the fallback point may then hover a
        ; neighbouring label; the A click still uses the chosen unit)
        mov     [m_hp_hit], -1
        mov     eax, [m_hp_x]
        mov     ecx, [m_hp_y]
        sub     ecx, 16
        stc
        pop     edi ebx
        ret

; park_cursor: put the game's cursor on the highlighted unit (or the hostile in
; combat priority, or the player). Only while the pad is the last-used device.
park_cursor:
        push    esi
        mov     eax, [m_pad_t]
        test    eax, eax
        jz      .release                        ; pad not used yet this session
        mov     ecx, [m_now]
        sub     ecx, eax
        cmp     ecx, PARK_IDLE_MS
        ja      .release
        mov     ecx, [m_real_mouse_t]
        test    ecx, ecx
        jz      @f
        sub     ecx, eax
        jns     .mouse                          ; real mouse moved after the last pad input
    @@: mov     esi, [m_it_unit]
        cmp     [m_it_explicit], 0
        jne     @f
        cmp     [m_it_corpse], 0
        jne     @f
        mov     eax, [m_danger_unit]
        test    eax, eax
        jz      .tl
        mov     esi, eax
  .tl:  cmp     [m_tl_id], -1                   ; a locked cast target is what the
        je      @f                              ; held button hits - highlight that one
        stdcall find_unit, 1, [m_tl_id]
        test    eax, eax
        jz      @f
        mov     esi, eax
    @@: test    esi, esi
        jz      .self
        mov     eax, [esi+UNIT_TYPE]            ; new parked unit: verify the game's hover again
        mov     ecx, [esi+UNIT_ID]
        cmp     eax, [m_hov_type]
        jne     .newhov
        cmp     ecx, [m_hov_id]
        je      @f
  .newhov:
        mov     [m_hov_type], eax
        mov     [m_hov_id], ecx
        mov     [m_hov_state], 0
        mov     [m_hov_ticks], 0
    @@: call    park_point                      ; on its label while labels are shown
        jmp     .move
  .self:
        mov     [m_hov_type], -2
        mov     [m_hov_id], -2
        mov     [m_hov_state], 1
        stdcall world_to_view, [m_px], [m_py]
        sub     ecx, PARK_SELF_DY
  .move:
        mov     [m_park_x], eax
        mov     [m_park_y], ecx
        mov     [m_park_active], 1
        mov     edx, [m_base]
        ; a walk click locks the game's hover (+1B8F0 sets [+11C2F8]=1; its hover
        ; code +51E80 then does nothing) until the button is released (ClickMap
        ; L-up clears it). The pad's walk clicks hold no button: release the lock
        ; so the game keeps hovering the parked unit while the player moves.
pv      mov     dword [edx+D2C_SEL_FLAG_B], 0
pv      cmp     eax, [edx+D2C_MOUSEX]
        jne     .send
pv      cmp     ecx, [edx+D2C_MOUSEY]
        je      .verify
  .send:
        stdcall cursor_to, eax, ecx
  .verify:
        test    esi, esi
        jz      .ret
        call    hover_verify
  .ret: pop     esi
        ret
  .mouse:
        cmp     [m_park_active], 0
        je      .release
        movzx   eax, word [m_real_mm]
        movzx   ecx, word [m_real_mm+2]
        stdcall ev, fmt_ev_park_mouse, eax, ecx, 0, 0, 0, 0
  .release:
        mov     [m_park_active], 0
        pop     esi
        ret

; park_point: esi = unit -> eax, ecx = where to park the cursor. While the item
; labels are live (label_nav) and the unit has a label: the label's centre (the
; game's label hover, +58FB0, tests left..right / top..bottom+4 in MouseX/Y);
; otherwise unit_hover_point (UnitTestSelect - which refuses ground items while
; labels are shown, +A6BA3).
park_point:
        cmp     [m_lbl_live], 0
        je      unit_hover_point
        mov     eax, esi
        call    label_find_unit                 ; eax = index or -1
        cmp     eax, -1
        je      unit_hover_point
        call    label_centre                    ; eax, ecx
        mov     [m_hp_hit], -2                  ; (-2 = parked on the label)
        mov     [m_hp_x], eax
        mov     [m_hp_y], ecx
        ret

; ---------------------------------------------------------------------------
; label navigation (LB held = 'Show items' held, UI slot 0Dh).
; The game lays out the ground-item labels every frame while Alt is held
; (D2Client +58FB0, called from the draw +C3D5F): up to 32 entries of 120h bytes at
; +11FEF8 {+0 left, +4 top, +8 right, +C bottom, +10 UnitAny*, +14 wchar text},
; count at +117800 (reset at the start of each pass). The mouse hovers the first
; label with left <= MouseX <= right and top <= MouseY <= bottom+4
; (SetHoverUnitLocked +51E30). d2pad reads that list on the game's own thread
; between frames; only entries whose unit pointer is a ground item in the unit
; table are used (no stale pointer is ever dereferenced).

label_reset:
        mov     [m_lbl_live], 0
        mov     [m_lbl_unit], 0
        mov     [m_lbl_n], 0
        mov     [m_lbl_ticks], 0
        mov     [m_lbl_sel_id], -1
        mov     [m_lbl_armed], 1
        mov     [m_lbl_rdir], -1
        ret

; label_nav -> eax = 1 while the label list is live (ebp = D2Client)
label_nav:
        push    ebx esi edi
        mov     [m_lbl_live], 0
        mov     [m_lbl_unit], 0
pv      cmp     dword [ebp+D2C_UITABLE+UI_SHOWITEMS*4], 0
        je      .dead
        inc     [m_lbl_ticks]                   ; the first tick after Alt went down may
        cmp     [m_lbl_ticks], 2                ; still see the previous layout
        jb      .dead
        call    label_collect
        cmp     [m_lbl_n], 0
        je      .dead
        mov     [m_lbl_live], 1
        ; the highlighted label (by item id)
        or      ebx, -1
        mov     eax, [m_lbl_sel_id]
        cmp     eax, -1
        je      .flick
        call    label_find_id
        mov     ebx, eax
        cmp     eax, -1
        jne     .flick
        stdcall ev, fmt_ev_lbl_lost, [m_lbl_sel_id], 0, 0, 0, 0, 0
        mov     [m_lbl_sel_id], -1
  .flick:
        call    label_flick                     ; eax = 0 up 1 right 2 down 3 left, -1
        cmp     eax, -1
        je      .pub
        mov     [m_lbl_dir], eax
        ; origin: the highlighted label, else the item highlighted now, else the player
        mov     [m_lbl_from], sz_lbl_from_sel
        mov     eax, ebx
        cmp     eax, -1
        jne     .orect
        mov     [m_lbl_from], sz_lbl_from_tgt
        cmp     [m_it_type], 4
        jne     .oplayer
        mov     eax, [m_it_id]
        call    label_find_id
        cmp     eax, -1
        jne     .orect
  .oplayer:
        mov     [m_lbl_from], sz_lbl_from_player
        stdcall world_to_view, [m_px], [m_py]
        sub     ecx, LBL_PLAYER_DY
        mov     [m_lbl_ol], eax
        mov     [m_lbl_or], eax
        mov     [m_lbl_ot], ecx
        mov     [m_lbl_ob], ecx
        or      edi, -1                         ; nothing to exclude
        jmp     .pick
  .orect:
        mov     edi, eax                        ; exclude the origin itself
        shl     eax, 5
        lea     esi, [m_lbl_buf+eax]
        mov     eax, [esi+LB_L]
        mov     [m_lbl_ol], eax
        mov     eax, [esi+LB_T]
        mov     [m_lbl_ot], eax
        mov     eax, [esi+LB_R]
        mov     [m_lbl_or], eax
        mov     eax, [esi+LB_B]
        mov     [m_lbl_ob], eax
  .pick:
        call    label_best                      ; eax = index or -1 (edi = excluded)
        cmp     eax, -1
        jne     .got
        cmp     ebx, -1                         ; nothing that way and nothing highlighted
        jne     .nomore                         ; yet: the nearest label at all
        call    label_nearest
        cmp     eax, -1
        je      .pub
  .got: mov     ebx, eax
        shl     eax, 5
        lea     esi, [m_lbl_buf+eax]
        mov     eax, [esi+LB_ID]
        mov     [m_lbl_sel_id], eax
        inc     [g_lbl_moves]
        mov     eax, ebx
        call    label_centre
        push    eax ecx
        call    label_text                      ; esi = entry -> eax = ASCII name
        pop     ecx edx
        shl     ecx, 16
        or      ecx, edx                        ; y<<16 | x
        mov     edx, [m_lbl_dir]
        stdcall ev, fmt_ev_lbl_move, [lbl_dir_names+edx*4], [esi+LB_ID], eax, ecx, [m_lbl_n], [m_lbl_from]
        jmp     .pub
  .nomore:
        mov     edx, [m_lbl_dir]
        stdcall ev, fmt_ev_lbl_edge, [lbl_dir_names+edx*4], [m_lbl_sel_id], [m_lbl_n], 0, 0, 0
  .pub: cmp     ebx, -1
        je      .live
        mov     eax, ebx
        shl     eax, 5
        mov     eax, [m_lbl_buf+eax+LB_UNIT]
        mov     [m_lbl_unit], eax
  .live:
        mov     eax, 1
        pop     edi esi ebx
        ret
  .dead:
        mov     [m_lbl_n], 0
        xor     eax, eax
        pop     edi esi ebx
        ret

; label_collect: m_lbl_buf / m_lbl_n = the labels of ground items (unit table, type 4,
; mode 3) found in the game's label list. 32-byte entries (LB_*).
label_collect:
        push    ebx esi edi
        mov     [m_lbl_n], 0
pv      mov     eax, [ebp+D2C_LBL_COUNT]
        test    eax, eax
        jle     .ret
        cmp     eax, LBL_MAX
        jbe     @f
        mov     eax, LBL_MAX
    @@: mov     [m_lbl_gn], eax
        xor     edi, edi                        ; bucket
  .bk:  pv mov     esi, [ebp+D2C_UNIT_TABLE+4*200h+edi*4]
        mov     [m_scan_n], 0
  .ch:  test    esi, esi
        jz      .nb
        inc     [m_scan_n]
        cmp     [m_scan_n], 2048
        ja      .nb
        cmp     dword [esi+UNIT_MODE], ITEMMODE_GROUND
        jne     .nx
        xor     ecx, ecx                        ; is it in the label list?
pv      lea     ebx, [ebp+D2C_LBL_LIST]
  .lk:  cmp     [ebx+LBLG_UNIT], esi
        je      .add
        add     ebx, LBLG_SIZE
        inc     ecx
        cmp     ecx, [m_lbl_gn]
        jb      .lk
        jmp     .nx
  .add: mov     eax, [m_lbl_n]
        cmp     eax, LBL_MAX
        jae     .ret
        shl     eax, 5
        lea     edx, [m_lbl_buf+eax]
        mov     [edx+LB_UNIT], esi
        mov     eax, [ebx+LBLG_L]
        mov     [edx+LB_L], eax
        mov     eax, [ebx+LBLG_T]
        mov     [edx+LB_T], eax
        mov     eax, [ebx+LBLG_R]
        mov     [edx+LB_R], eax
        mov     eax, [ebx+LBLG_B]
        mov     [edx+LB_B], eax
        mov     eax, [esi+UNIT_ID]
        mov     [edx+LB_ID], eax
        mov     eax, [esi+UNIT_TXT]
        mov     [edx+LB_TXT], eax
        mov     [edx+LB_GAME], ebx
        inc     [m_lbl_n]
  .nx:  mov     esi, [esi+UNIT_HASHNEXT]
        jmp     .ch
  .nb:  inc     edi
        cmp     edi, 128
        jb      .bk
  .ret: pop     edi esi ebx
        ret

; label_find_id: eax = item id -> eax = index in m_lbl_buf or -1
label_find_id:
        xor     ecx, ecx
  .l:   cmp     ecx, [m_lbl_n]
        jae     .no
        mov     edx, ecx
        shl     edx, 5
        cmp     [m_lbl_buf+edx+LB_ID], eax
        je      .yes
        inc     ecx
        jmp     .l
  .yes: mov     eax, ecx
        ret
  .no:  or      eax, -1
        ret

; label_find_unit: eax = UnitAny* -> eax = index or -1
label_find_unit:
        xor     ecx, ecx
  .l:   cmp     ecx, [m_lbl_n]
        jae     .no
        mov     edx, ecx
        shl     edx, 5
        cmp     [m_lbl_buf+edx+LB_UNIT], eax
        je      .yes
        inc     ecx
        jmp     .l
  .yes: mov     eax, ecx
        ret
  .no:  or      eax, -1
        ret

; label_centre: eax = index -> eax = x, ecx = y (inside the game's hit box)
label_centre:
        shl     eax, 5
        lea     edx, [m_lbl_buf+eax]
        mov     eax, [edx+LB_L]
        add     eax, [edx+LB_R]
        sar     eax, 1
        mov     ecx, [edx+LB_T]
        add     ecx, [edx+LB_B]
        add     ecx, 4                          ; the hit box reaches bottom+4
        sar     ecx, 1
        ret

; label_flick -> eax = direction 0 up 1 right 2 down 3 left on a right-stick flick
; (past LBL_FLICK after being back under LBL_REARM), auto-repeat while held
; (LBL_REPEAT1 then every LBL_REPEAT ms), else -1
label_flick:
        cmp     [m_pan_active], 0               ; the stick pans the automap
        je      @f
        or      eax, -1
        ret
    @@:
        movsx   eax, word [pad_rstick]          ; x
        movsx   ecx, word [pad_rstick+2]        ; y (+ up)
        mov     [m_lbl_sx], eax
        mov     [m_lbl_sy], ecx
        cdq
        xor     eax, edx
        sub     eax, edx                        ; |x|
        xchg    eax, ecx
        cdq
        xor     eax, edx
        sub     eax, edx                        ; eax = |y|, ecx = |x|
        mov     edx, ecx
        cmp     edx, eax
        jae     @f
        mov     edx, eax                        ; edx = max
    @@: cmp     edx, LBL_REARM
        jae     @f
        mov     [m_lbl_armed], 1
        mov     [m_lbl_rdir], -1
        or      eax, -1
        ret
    @@: cmp     edx, LBL_FLICK
        jae     @f
        or      eax, -1
        ret
    @@: cmp     ecx, eax                        ; |x| > |y|: right / left
        jbe     .vert
        mov     eax, 1
        cmp     [m_lbl_sx], 0
        jg      .have
        mov     eax, 3
        jmp     .have
  .vert:
        xor     eax, eax
        cmp     [m_lbl_sy], 0
        jg      .have
        mov     eax, 2
  .have:
        cmp     [m_lbl_armed], 0
        jne     .new
        cmp     eax, [m_lbl_rdir]
        jne     .new
        mov     ecx, [m_now]
        cmp     ecx, [m_lbl_rt]
        js      .none
        add     ecx, LBL_REPEAT
        mov     [m_lbl_rt], ecx
        ret
  .new: mov     [m_lbl_armed], 0
        mov     [m_lbl_rdir], eax
        mov     ecx, [m_now]
        add     ecx, LBL_REPEAT1
        mov     [m_lbl_rt], ecx
        ret
  .none:
        or      eax, -1
        ret

; label_best: m_lbl_dir, origin rect m_lbl_ol/ot/or/ob, edi = excluded index ->
; eax = the nearest label in that direction, or -1. Like the panel snap (ui.inc
; nav_score): the candidate's centre must lie ahead; score = distance along the
; direction + 3 x the gap across it (0 when the rectangles overlap across it) +
; a quarter of the centre offset across it.
label_best:
        push    ebx esi
        or      ebx, -1
        mov     [m_lbl_bs], 7FFFFFFFh
        mov     eax, [m_lbl_ol]
        add     eax, [m_lbl_or]
        sar     eax, 1
        mov     [m_lbl_ocx], eax
        mov     eax, [m_lbl_ot]
        add     eax, [m_lbl_ob]
        sar     eax, 1
        mov     [m_lbl_ocy], eax
        xor     esi, esi
  .l:   cmp     esi, [m_lbl_n]
        jae     .d
        cmp     esi, edi
        je      .n
        mov     eax, esi
        call    label_centre                    ; eax = cx, ecx = cy
        mov     edx, esi
        shl     edx, 5
        add     edx, m_lbl_buf
        push    edx
        mov     edx, [m_lbl_dir]
        test    edx, 1
        pop     edx
        jnz     .horiz
        ; up / down: along = y, across = x
        sub     ecx, [m_lbl_ocy]                ; dy
        cmp     [m_lbl_dir], 0
        jne     @f
        neg     ecx                             ; up: ahead = negative dy
    @@: cmp     ecx, LBL_AHEAD
        jl      .n
        mov     [m_lbl_t1], ecx                 ; along
        sub     eax, [m_lbl_ocx]
        cdq
        xor     eax, edx
        sub     eax, edx
        mov     [m_lbl_t2], eax                 ; |centre offset across|
        mov     edx, esi
        shl     edx, 5
        xor     ecx, ecx                        ; gap across: x ranges
        mov     eax, [m_lbl_buf+edx+LB_L]
        sub     eax, [m_lbl_or]
        jle     @f
        mov     ecx, eax
    @@: mov     eax, [m_lbl_ol]
        sub     eax, [m_lbl_buf+edx+LB_R]
        jle     .sc
        cmp     eax, ecx
        jbe     .sc
        mov     ecx, eax
        jmp     .sc
  .horiz:  ; right / left: along = x, across = y
        sub     eax, [m_lbl_ocx]
        cmp     [m_lbl_dir], 3
        jne     @f
        neg     eax
    @@: cmp     eax, LBL_AHEAD
        jl      .n
        mov     [m_lbl_t1], eax
        mov     eax, ecx
        sub     eax, [m_lbl_ocy]
        cdq
        xor     eax, edx
        sub     eax, edx
        mov     [m_lbl_t2], eax
        mov     edx, esi
        shl     edx, 5
        xor     ecx, ecx                        ; gap across: y ranges
        mov     eax, [m_lbl_buf+edx+LB_T]
        sub     eax, [m_lbl_ob]
        jle     @f
        mov     ecx, eax
    @@: mov     eax, [m_lbl_ot]
        sub     eax, [m_lbl_buf+edx+LB_B]
        jle     .sc
        cmp     eax, ecx
        jbe     .sc
        mov     ecx, eax
  .sc:  lea     eax, [ecx+ecx*2]                ; 3 x gap across
        add     eax, [m_lbl_t1]
        mov     ecx, [m_lbl_t2]
        shr     ecx, 2
        add     eax, ecx
        cmp     eax, [m_lbl_bs]
        jge     .n
        mov     [m_lbl_bs], eax
        mov     ebx, esi
  .n:   inc     esi
        jmp     .l
  .d:   mov     eax, ebx
        pop     esi ebx
        ret

; label_nearest -> eax = the label whose centre is nearest the origin centre, or -1
label_nearest:
        push    ebx esi
        or      ebx, -1
        mov     [m_lbl_bs], 7FFFFFFFh
        xor     esi, esi
  .l:   cmp     esi, [m_lbl_n]
        jae     .d
        mov     eax, esi
        call    label_centre
        sub     eax, [m_lbl_ocx]
        imul    eax, eax
        sub     ecx, [m_lbl_ocy]
        imul    ecx, ecx
        add     eax, ecx
        cmp     eax, [m_lbl_bs]
        jae     .n
        mov     [m_lbl_bs], eax
        mov     ebx, esi
  .n:   inc     esi
        jmp     .l
  .d:   mov     eax, ebx
        pop     esi ebx
        ret

; label_text: esi = m_lbl_buf entry -> eax = the label's text in ASCII (the game's
; own label string, colour codes removed) in a rotating name slot
label_text:
        push    ebx esi edi
        mov     esi, [esi+LB_GAME]
        add     esi, LBLG_TEXT
        mov     edi, [m_name_slot]
        inc     [m_name_slot]
        and     edi, NAME_SLOTS-1
        shl     edi, 5
        add     edi, m_name_buf
        mov     ebx, edi
        mov     ecx, 31
  .c:   movzx   eax, word [esi]
        test    eax, eax
        jz      .z
        add     esi, 2
        cmp     eax, 0FFh                       ; colour code: FF 'c' <digit>
        jne     @f
        add     esi, 4
        jmp     .c
    @@: cmp     eax, 0Ah                        ; a 2-line label (e.g. a stack): one line
        jne     @f
        mov     eax, '/'
    @@: cmp     eax, 7Fh
        jb      @f
        mov     eax, '?'
    @@: cmp     eax, 20h
        jae     @f
        mov     eax, ' '
    @@: mov     [edi], al
        inc     edi
        dec     ecx
        jnz     .c
  .z:   mov     byte [edi], 0
        mov     eax, ebx
        pop     edi esi ebx
        ret

; hover_verify: esi = parked unit. Logs once per parked unit whether the game's
; own hover state (+11C2F4 flag, +11964C type, +119638 id) shows it.
hover_verify:
        cmp     [m_hov_state], 0
        jne     .ret
        inc     [m_hov_ticks]
        mov     edx, [m_base]
pv      cmp     dword [edx+D2C_SEL_FLAG_A], 0
        je      .notyet
pv      mov     eax, [edx+D2C_HOVER_TYPE]
        cmp     eax, [esi+UNIT_TYPE]
        jne     .notyet
pv      mov     eax, [edx+D2C_HOVER_ID]
        cmp     eax, [esi+UNIT_ID]
        jne     .notyet
        mov     [m_hov_state], 1
        mov     eax, [esi+UNIT_TYPE]
        stdcall ev, fmt_ev_hov_ok, [it_kind_names+eax*4], [esi+UNIT_ID], [m_park_x], [m_park_y], [m_hp_hit], [m_hov_ticks]
        ret
  .notyet:
        cmp     [m_hov_ticks], 30
        jb      .ret
        mov     [m_hov_state], 2
pv      mov     eax, [edx+D2C_HOVER_TYPE]
        shl     eax, 16
pv      or      eax, [edx+D2C_SEL_FLAG_A]
        mov     ecx, [esi+UNIT_TYPE]
pv      stdcall ev, fmt_ev_hov_fail, [it_kind_names+ecx*4], [esi+UNIT_ID], [m_park_x], [m_park_y], eax, [edx+D2C_HOVER_ID]
        mov     edx, [m_base]
pv      stdcall ev, fmt_ev_hov_fail2, [m_hp_x], [m_hp_y], [m_hp_hit], [edx+D2C_MOUSEX], [edx+D2C_MOUSEY], [edx+D2C_SEL_FLAG_B]
  .ret: ret

; ---------------------------------------------------------------------------
; interact_press: A (no LT) pressed in world mode -> eax = 1 if A interacts
; (the cast is then skipped), 0 = A casts the left skill.
interact_press:
        push    esi
        call    ci_held                         ; (the identify cursor does not count)
        test    eax, eax
        jnz     .no
        mov     eax, [m_base]
        cmp     [m_ui_block], 0
        jne     .no
        mov     esi, [m_it_unit]
        test    esi, esi
        jz      .none
        cmp     [m_it_explicit], 0
        jne     .go
        cmp     [m_it_corpse], 0                ; own corpse: no combat priority
        jne     .go
        mov     eax, [m_danger_unit]
        test    eax, eax
        jnz     .combat
  .go:  mov     eax, [esi+UNIT_TYPE]
        mov     [m_ia_type], eax
        mov     ecx, [esi+UNIT_ID]
        mov     [m_ia_id], ecx
        mov     edx, [m_it_x]
        mov     [m_ia_x], edx
        mov     edx, [m_it_y]
        mov     [m_ia_y], edx
        mov     [m_ia_tries], 0
        mov     [m_ia_req], 1
        mov     edx, [esi+UNIT_MODE]
        shl     edx, 16
        or      edx, [esi+UNIT_TXT]
        stdcall ev, fmt_ev_ia_press, [it_kind_names+eax*4], ecx, edx, [m_it_x], [m_it_y], [m_it_explicit]
        cmp     [m_it_corpse], 0
        je      @f
        stdcall ev, fmt_ev_corpse_press, [m_ia_id], [m_it_x], [m_it_y], 0, 0, 0
    @@: call    interact_click
        mov     eax, 1
        pop     esi
        ret
  .combat:
        mov     ecx, [esi+UNIT_TYPE]
        stdcall ev, fmt_ev_ia_combat, [eax+UNIT_ID], [eax+UNIT_TXT], [dv_danger], [it_kind_names+ecx*4], [esi+UNIT_ID], 0
        xor     eax, eax
        pop     esi
        ret
  .none:
        stdcall ev, fmt_ev_ia_none, [m_it_range], 0, 0, 0, 0, 0
  .no:  xor     eax, eax
        pop     esi
        ret

; interact_click: deliver the pending interact click (retried while ClickMap is
; busy this frame). The unit is looked up again by type/id: no stale pointers.
interact_click:
        cmp     [m_ia_req], 0
        je      .ret
        stdcall find_unit, [m_ia_type], [m_ia_id]
        test    eax, eax
        jz      .gone
        mov     ecx, [eax+UNIT_MODE]
        mov     [m_ia_omode], ecx
        stdcall click_world, CLICK_LEFT_DOWN, [m_ia_x], [m_ia_y], CLICK_FLAGS_NORMAL, eax
        test    eax, eax
        jnz     .done
        inc     [m_ia_tries]
        cmp     [m_ia_tries], 10
        jb      .ret
        mov     [m_ia_req], 0
        stdcall ev, fmt_ev_ia_busy, [m_ia_type], [m_ia_id], 0, 0, 0, 0
        ret
  .done:
        mov     [m_ia_req], 0
        mov     eax, [m_now]
        mov     [m_ia_time], eax
        stdcall ev, fmt_ev_ia_click, [g_sx], [g_sy], [m_ia_type], [m_ia_id], [m_ia_tries], 0
        ; pause the stick for the walk to the target, until the state says
        ; it is over (ia_pause_tick). A stick that is still deflected now must not
        ; cancel the walk; one that is released (or released later) and pushed
        ; again overrides at once.
        mov     eax, [m_ia_type]
        mov     [m_ia_ptype], eax
        mov     eax, [m_ia_id]
        mov     [m_ia_pid], eax
        xor     eax, eax
        mov     [m_ia_stand], eax
        mov     [m_ia_left], eax
        mov     [m_mv_measure], eax
        mov     [m_ia_pause], 1
        call    lstick_dz                       ; CF=1: in the deadzone
        sbb     eax, eax
        neg     eax
        mov     [m_ia_rel], eax
        mov     ecx, sz_st_held
        test    eax, eax
        jz      @f
        mov     ecx, sz_st_rel
    @@: cmp     [m_ia_ptype], 1                 ; an NPC: it may talk first (npc_speech_b)
        jne     @f
        mov     [m_npc_talk], 1
        mov     eax, [m_now]
        mov     [m_npc_talk_t], eax
    @@: mov     eax, [m_ia_ptype]
        stdcall ev, fmt_ev_ia_pstart, [it_kind_names+eax*4], [m_ia_pid], [m_ia_omode], ecx, [dv_iagrace], [dv_iamode]
        cmp     [m_ia_type], 0                  ; own corpse: watch until it is gone
        jne     @f
        cmp     [m_ia_omode], PMODE_DEAD        ; (a living player: a trade request)
        jne     @f
        mov     eax, [m_ia_id]
        mov     [m_cp_id], eax
        mov     eax, [m_now]
        mov     [m_cp_t], eax
        mov     [m_cp_active], 1
    @@: cmp     [m_ia_type], 4
        jne     .ret
        mov     eax, [m_ia_id]                  ; watch the item: picked up or refused?
        mov     [m_pk_id], eax
        mov     eax, [m_now]
        mov     [m_pk_t], eax
        mov     [m_pk_active], 1
        mov     eax, [m_base]
pv      mov     eax, [eax+D2C_PLAYERUNIT]
        stdcall get_stat, eax, STAT_GOLD
        mov     [m_pk_gold], eax
  .ret: ret
  .gone:
        mov     [m_ia_req], 0
        stdcall ev, fmt_ev_ia_gone, [m_ia_type], [m_ia_id], 0, 0, 0, 0
        ret

; ---------------------------------------------------------------------------
; ia_pause_tick: first thing in handle_move every tick. While an
; interact click's walk is under way the stick is paused (m_ia_hold = 1), so a
; stick that is still deflected from before A does not cancel it. The pause
; ends on state, not on a timer:
;   - the stick is pushed again after it was released (always wins at once),
;   - a whitelisted panel opened (stash, waypoint, NPC menu, vendor...),
;   - the clicked item left the ground (picked up) or the unit is gone,
;   - the clicked object changed mode (opened / used),
;   - the player stands (mode 1/5) for IA_STAND_TICKS ticks once IA_STAND_MIN_MS
;     have passed (target reached - an NPC greeting, a refused pickup - or the
;     click did nothing),
;   - safety cap dv_iagrace (IA_CAP_MS).
; Dev mode dv_iamode = 0: the original fixed IA_LEGACY_MS pause (for the measurement).
ia_pause_tick:
        mov     [m_ia_hold], 0
        ; a speech that starts without an A on an NPC (Anya frozen in the Frozen
        ; River: her speech follows the click on the ice; a mouse click; a speech
        ; the game starts by itself) arms the NPC talk state too, when the game's
        ; speech flag goes 0 -> 1. The ends below are unchanged (stick walk, area
        ; change, NPC menu, NPC_TALK_MS), so B is F2 again once you walk on.
        mov     eax, [m_base]
pv      mov     eax, [eax+D2C_NPC_SPEECH]
        neg     eax
        sbb     eax, eax
        neg     eax                             ; 0 / 1
        cmp     eax, [m_speech_prev]
        je      .sp
        mov     [m_speech_prev], eax
        test    eax, eax
        jz      .sp
        cmp     [m_npc_talk], 0
        jne     .sp                             ; already armed by A on an NPC
        mov     [m_npc_talk], 1
        mov     eax, [m_now]
        mov     [m_npc_talk_t], eax
        stdcall ev, fmt_ev_speech_seen, 0, 0, 0, 0, 0, 0
  .sp:  cmp     [m_npc_talk], 0                 ; NPC talk state (npc_speech_b): over once
        je      .nt                             ; the NPC menu shows, or after NPC_TALK_MS
        mov     eax, [m_base]
pv      cmp     dword [eax+D2C_UITABLE+08h*4], 0
        jne     .ntoff
        mov     eax, [m_now]
        sub     eax, [m_npc_talk_t]
        cmp     eax, NPC_TALK_MS
        jb      .nt
  .ntoff:
        mov     [m_npc_talk], 0
  .nt:
        cmp     [m_ia_pause], 0
        je      .ret
        push    esi
        mov     eax, [m_now]
        sub     eax, [m_ia_time]
        mov     [m_ia_el], eax
        ; the clicked item: note when it leaves the ground (both modes)
        cmp     [m_ia_ptype], 4
        jne     .mode
        cmp     [m_ia_left], 0
        jne     .mode
        stdcall find_unit, 4, [m_ia_pid]
        or      ecx, -1
        test    eax, eax
        jz      .left
        mov     ecx, [eax+UNIT_MODE]
        cmp     ecx, ITEMMODE_GROUND
        je      .mode
  .left:
        mov     [m_ia_left], 1
        mov     eax, [m_now]
        mov     [m_ia_left_t], eax
        stdcall ev, fmt_ev_ia_left, [m_ia_pid], [m_ia_el], ecx, 0, 0, 0
  .mode:
        cmp     [dv_iamode], 0
        jne     .state
        mov     esi, sz_pe_legacy
        cmp     [m_ia_el], IA_LEGACY_MS
        jae     .end
        jmp     .hold
  .state:
        ; 1. the stick: released at some point, then pushed again -> the player wins
        call    lstick_dz
        jnc     .defl
        mov     [m_ia_rel], 1
        jmp     .panel
  .defl:
        mov     esi, sz_pe_stick
        cmp     [m_ia_rel], 0
        jne     .end
  .panel:
        mov     esi, sz_pe_panel
        cmp     [m_ui_block], 0
        jne     .end
        mov     esi, sz_pe_item
        cmp     [m_ia_left], 0
        jne     .end
        stdcall find_unit, [m_ia_ptype], [m_ia_pid]
        mov     esi, sz_pe_gone
        test    eax, eax
        jz      .end
        cmp     [m_ia_ptype], 2
        jne     .stand
        mov     ecx, [eax+UNIT_MODE]
        mov     esi, sz_pe_obj
        cmp     ecx, [m_ia_omode]
        jne     .end
  .stand:
        cmp     [m_ia_el], IA_STAND_MIN_MS
        jb      .cap
        mov     eax, [m_pmode]
        cmp     eax, PMODE_NEUTRAL
        je      .st
        cmp     eax, PMODE_TNEUTRAL
        je      .st
        mov     [m_ia_stand], 0
        jmp     .cap
  .st:  inc     [m_ia_stand]
        mov     esi, sz_pe_stand
        cmp     [m_ia_stand], IA_STAND_TICKS
        jae     .end
  .cap: mov     esi, sz_pe_cap
        mov     eax, [m_ia_el]
        cmp     eax, [dv_iagrace]
        jae     .end
  .hold:
        mov     [m_ia_hold], 1
        pop     esi
  .ret: ret
  .end:
        mov     [m_ia_pause], 0
        mov     eax, [m_now]
        mov     [m_ia_endt], eax
        or      ecx, -1
        mov     [m_mv_left_ok], 0
        cmp     [m_ia_left], 0
        je      @f
        mov     ecx, [m_ia_left_t]
        mov     [m_mv_left_t], ecx
        mov     [m_mv_left_ok], 1
        sub     ecx, [m_ia_time]
    @@: mov     [m_mv_measure], 1
        stdcall ev, fmt_ev_ia_pend, [m_ia_el], esi, ecx, 0, 0, 0
        pop     esi
        ret

; lstick_dz: CF=1 if the left stick is inside the (radial) deadzone. eax, ecx only.
lstick_dz:
        movsx   eax, word [pad_lstick]
        movsx   ecx, word [pad_lstick+2]
        imul    eax, eax
        imul    ecx, ecx
        add     eax, ecx
        cmp     eax, [cfg_dz2]                  ; CF=1 if eax <= deadzone^2 (inside)
        jbe     @f
        clc
        ret
    @@: stc
        ret

; mv_first_click: after a stick walk click went out. Logs the latency of
; the first one after an interact pause (the pickup -> movement measurement).
mv_first_click:
        cmp     [m_mv_measure], 0
        je      .ret
        mov     [m_mv_measure], 0
        mov     eax, [m_now]
        sub     eax, [m_ia_endt]
        cmp     eax, MEASURE_MS
        ja      .ret
        or      ecx, -1
        cmp     [m_mv_left_ok], 0
        je      @f
        mov     ecx, [m_now]
        sub     ecx, [m_mv_left_t]
    @@: stdcall ev, fmt_ev_mv_first, eax, ecx, 0, 0, 0, 0
  .ret: ret

; interact_after: every in-game tick after handle_move
interact_after:
        cmp     [m_player], 0
        je      .ret
        call    interact_click
        call    pickup_watch
  .ret: ret

; pickup_watch: PK_WATCH_MS after A on an item, check where it went.
pickup_watch:
        cmp     [m_pk_active], 0
        je      .ret
        mov     eax, [m_now]
        sub     eax, [m_pk_t]
        cmp     eax, PK_WATCH_MS
        jb      .ret
        mov     [m_pk_active], 0
        push    esi
        stdcall find_unit, 4, [m_pk_id]
        mov     esi, eax
        test    esi, esi
        jz      .picked
        cmp     dword [esi+UNIT_MODE], ITEMMODE_GROUND
        jne     .picked
        mov     ecx, esi                        ; still on the ground: next to it?
        mov     eax, [m_base]
pv      add     eax, D2C_GETUNITX
        call    eax
        sub     eax, [m_px]
        imul    eax, eax
        push    eax
        mov     ecx, esi
        mov     eax, [m_base]
pv      add     eax, D2C_GETUNITY
        call    eax
        sub     eax, [m_py]
        imul    eax, eax
        pop     ecx
        add     eax, ecx
        cmp     eax, PK_NEAR*PK_NEAR
        ja      .far
        mov     ecx, [m_skip_next]              ; refused while standing next to it:
        and     ecx, IT_SKIP_N-1                ; inventory full - don't offer it for a while
        inc     [m_skip_next]
        mov     edx, [m_pk_id]
        mov     [m_skip_id+ecx*4], edx
        mov     edx, [m_now]
        mov     [m_skip_t+ecx*4], edx
        stdcall ev, fmt_ev_pk_refused, [m_pk_id], [esi+UNIT_TXT], PK_WATCH_MS, IT_SKIP_MS, 0, 0
        pop     esi
        ret
  .far: stdcall ev, fmt_ev_pk_far, [m_pk_id], eax, 0, 0, 0, 0
        pop     esi
        ret
  .picked:
        mov     eax, [m_base]
pv      mov     eax, [eax+D2C_PLAYERUNIT]
        stdcall get_stat, eax, STAT_GOLD
        stdcall ev, fmt_ev_pk_ok, [m_pk_id], [m_pk_gold], eax, 0, 0, 0
        pop     esi
  .ret: ret

;
; unit_name: esi = unit -> eax = ASCII copy of a monster's / NPC's display name
; (MonStatsTxt+6 name string -> D2Lang #10003 GetLocaleText, fastcall cx), in a
; rotating buffer (the log line is formatted later by the worker); other unit
; types / no data -> "". Shows which NPC a target is (log evidence).
unit_name:
        push    ebx esi edi
        mov     eax, sz_empty
        cmp     dword [esi+UNIT_TYPE], 0        ; player / corpse: PlayerData szName
        je      .plr
        cmp     dword [esi+UNIT_TYPE], 1
        jne     .ret
        mov     ebx, [esi+UNIT_DATA]
        test    ebx, ebx
        jz      .ret
        mov     ebx, [ebx+MONDATA_TXT]
        test    ebx, ebx
        jz      .ret
        cmp     [pGetLocaleText], 0
        jne     @f
        gm_module sz_d2lang
        test    eax, eax
        jz      .none
        gm_func eax, ORD_GETLOCALETEXT
        mov     [pGetLocaleText], eax
        test    eax, eax
        jz      .none
    @@: movzx   ecx, word [ebx+MONTXT_NAMESTR]
        call    [pGetLocaleText]
        test    eax, eax
        jz      .none
        mov     esi, eax
        mov     edi, [m_name_slot]
        inc     [m_name_slot]
        and     edi, NAME_SLOTS-1
        shl     edi, 5
        add     edi, m_name_buf
        mov     ebx, edi
        mov     ecx, 31
  .c:   movzx   eax, word [esi]
        test    eax, eax
        jz      .z
        cmp     eax, 7Fh
        jb      @f
        mov     eax, '?'
    @@: cmp     eax, 20h
        jae     @f
        mov     eax, ' '
    @@: mov     [edi], al
        inc     edi
        add     esi, 2
        dec     ecx
        jnz     .c
  .z:   mov     byte [edi], 0
        mov     eax, ebx
        jmp     .ret
  .none:
        mov     eax, sz_empty
  .ret: pop     edi esi ebx
        ret
  .plr: mov     esi, [esi+UNIT_DATA]
        test    esi, esi
        jz      .ret
        mov     edi, [m_name_slot]
        inc     [m_name_slot]
        and     edi, NAME_SLOTS-1
        shl     edi, 5
        add     edi, m_name_buf
        mov     ebx, edi
        mov     ecx, PLAYERNAME_LEN
  .pc:  mov     al, [esi]
        test    al, al
        jz      .z
        mov     [edi], al
        inc     esi
        inc     edi
        dec     ecx
        jnz     .pc
        jmp     .z

; find_unit(type, id) -> eax = UnitAny* from D2Client's unit hash table, or 0
proc find_unit type, id
        mov     eax, [type]
        shl     eax, 9
        add     eax, [m_base]
        mov     ecx, [id]
        and     ecx, 7Fh
pv      mov     eax, [eax+D2C_UNIT_TABLE+ecx*4]
        mov     ecx, [id]
  .l:   test    eax, eax
        jz      .r
        cmp     [eax+UNIT_ID], ecx
        jne     .n
        mov     edx, [type]
        cmp     [eax+UNIT_TYPE], edx
        je      .r
  .n:   mov     eax, [eax+UNIT_HASHNEXT]
        jmp     .l
  .r:   ret
endp
