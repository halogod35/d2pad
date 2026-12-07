; items.inc - town_portal and merc_belt_1..4 actions. MAIN THREAD ONLY.
; Included into ijl11.asm's code section (after refill.inc: uses rf_resolve).
;
; town_portal (default LT+A): the game's own "use item" request for a Tome of
; Town Portal with charges in the inventory, else a Scroll of Town Portal in the
; belt, else one in the inventory. No panel, no cursor move:
;   inventory item: what RightClickItem (D2Client +98B60) sends after its checks:
;       packet 20h [item id][player x][player y] via +148E0 (al = 20h, ecx = id,
;       edx = x, push y), then +81CE0 marks the item pending (client state 36h)
;   belt item: what the belt-use path +29990 sends (the 'Use belt N' handlers
;       +3C9A0..): packet 26h [item id][0][0] via +148E0, then +81CE0
; Both start with the generic 'item busy' test +81CB0 (as LeftClickItem does).
; Gates: world mode, player alive, nothing on the cursor, not in town (the server
; never opens a portal in town - nothing is used there), 1 s between two uses.
; The result is logged ~1 s later (tome charges before -> after / scroll gone).
;
; merc_belt_N (default LT + D-pad up/right/down/left = N 1..4): give the potion in
; belt column N to the mercenary, exactly like the keyboard's Shift + belt key:
; the 'Use belt N' handler (+3C9A0 / +3C960 / ...) reads GetKeyState(VK_SHIFT)
; through D2Client's IAT (+CF104 = d2pad's hook) and passes the Shift bit to the
; belt-use path, which sends packet 26h [item][1][0] and checks the pet list for
; the hireling (type 7). d2pad holds a virtual Shift for the command only.
; No mercenary (pet list +11C4D4 has no type-7 entry of ours, or it is dead) or
; an empty belt column: a log line, nothing is sent.

; act_tp: the town_portal action
act_tp:
        push    ebx esi edi
        mov     ebx, [m_base]
        mov     eax, [m_now]                    ; one use per TPU_GAP_MS (turbo / repeats)
        sub     eax, [m_tpu_t]
        cmp     [m_tpu_t], 0
        je      @f
        cmp     eax, TPU_GAP_MS
        jb      .rate
    @@: cmp     [m_pmode], PMODE_DEAD
        je      .dead
        cmp     [m_pmode], 0
        je      .dead
pv      cmp     dword [ebx+D2C_CURSORITEM], 0
        jne     .cursor
        cmp     [m_town], 0
        jne     .town
        call    rf_resolve                      ; #10020 page (inventory = 0)
        jc      .noapi
        ; 1) a tome with charges in the inventory
        stdcall find_player_item, TXT_TP_TOME, ITEMNODE_STORAGE
        test    eax, eax
        jz      .scroll
        mov     esi, eax
        stdcall get_stat, esi, STAT_QUANTITY
        mov     edi, eax
        test    eax, eax
        jnz     .tome
        stdcall ev, fmt_ev_tpu_empty, [esi+UNIT_ID], 0, 0, 0, 0, 0
  .scroll:   ; 2) a scroll in the belt, 3) a scroll in the inventory
        stdcall find_player_item, TXT_TP_SCROLL, ITEMNODE_BELT
        test    eax, eax
        jnz     .belt
        stdcall find_player_item, TXT_TP_SCROLL, ITEMNODE_STORAGE
        test    eax, eax
        jz      .none
        mov     esi, eax
        mov     edi, 1
        mov     [m_tpu_kind], sz_tpu_scroll_inv
        jmp     .use_inv
  .tome:
        mov     [m_tpu_kind], sz_tpu_tome
  .use_inv:
        gc_item D2C_ITEM_BUSY, esi, ebx
        test    eax, eax
        jnz     .busy
        cmp     [pc_one_exe], 0                 ; 1.14d: cl id, edx, stack dword, dword
        je      .c113_9
        push    [m_py]
        push    [m_px]
        mov     edx, [esi+UNIT_ID]
        mov     cl, PKT_USE_ITEM
        jmp     .cend_9
  .c113_9:
        mov     ecx, [esi+UNIT_ID]
        mov     edx, [m_px]
        push    [m_py]
        mov     al, PKT_USE_ITEM
  .cend_9:
pv      lea     edi, [ebx+D2C_SEND_BYTE_3DW]
        call    edi                             ; packet 20h id, x, y
        jmp     .sent
  .belt:
        mov     esi, eax
        mov     [m_tpu_kind], sz_tpu_scroll_belt
        gc_item D2C_ITEM_BUSY, esi, ebx
        test    eax, eax
        jnz     .busy
        cmp     [pc_one_exe], 0                 ; one-exe patch (1.14d) here, 1.13 at .c113
        je      .c113_10
        push    0
        push    0                               ; 0 = the player (1 = the mercenary)
        mov     edx, [esi+UNIT_ID]
        mov     cl, PKT_USE_BELT
        jmp     .cend_10
  .c113_10:
        mov     ecx, [esi+UNIT_ID]
        xor     edx, edx                        ; 0 = the player (1 = the mercenary)
        push    0
        mov     al, PKT_USE_BELT
  .cend_10:
pv      lea     edi, [ebx+D2C_SEND_BYTE_3DW]
        call    edi                             ; packet 26h id, 0, 0
  .sent:
        gc_item D2C_ITEM_MARK, esi, ebx         ; pending, like the client's own path
        stdcall get_stat, esi, STAT_QUANTITY
        mov     [m_tpu_q0], eax
        mov     eax, [esi+UNIT_ID]
        mov     [m_tpu_id], eax
        mov     eax, [m_now]
        mov     [m_tpu_t], eax
        mov     [m_tpu_watch], 1
        mov     [m_tpu_merc], 0
        stdcall ev, fmt_ev_tpu_sent, [m_bind_label], [m_tpu_kind], [esi+UNIT_ID], [esi+UNIT_TXT], [m_tpu_q0], [m_lvl_no]
        jmp     .ret
  .rate:
        stdcall ev, fmt_ev_tpu_rate, [m_bind_label], eax, 0, 0, 0, 0
        jmp     .ret
  .dead:
        stdcall ev, fmt_ev_tpu_gate, [m_bind_label], sz_tpu_dead, 0, 0, 0, 0
        jmp     .ret
  .cursor:
        stdcall ev, fmt_ev_tpu_gate, [m_bind_label], sz_tpu_cursor, 0, 0, 0, 0
        jmp     .ret
  .town:
        stdcall ev, fmt_ev_tpu_gate, [m_bind_label], sz_tpu_town, 0, 0, 0, 0
        jmp     .ret
  .noapi:
        stdcall ev, fmt_ev_tpu_gate, [m_bind_label], sz_tpu_noapi, 0, 0, 0, 0
        jmp     .ret
  .busy:
        stdcall ev, fmt_ev_tpu_gate, [m_bind_label], sz_tpu_busy, 0, 0, 0, 0
        jmp     .ret
  .none:
        stdcall ev, fmt_ev_tpu_none, [m_bind_label], 0, 0, 0, 0, 0
  .ret: pop     edi esi ebx
        ret

; act_mercbelt: eax = ACT_MERC1..+3
act_mercbelt:
        push    ebx esi edi
        mov     ebx, [m_base]
        sub     eax, ACT_MERC1
        mov     edi, eax                        ; column 0..3
        lea     ecx, [eax+1]
        mov     [m_mb_n], ecx
        call    merc_id                         ; eax = hireling unit id, -1 = none
        cmp     eax, -1
        je      .nomerc
        mov     [m_mb_merc], eax
        stdcall find_unit, 1, eax
        test    eax, eax
        jz      .far
        mov     ecx, [eax+UNIT_MODE]
        cmp     ecx, MODE_DEATH
        je      .mdead
        cmp     ecx, MODE_DEAD
        je      .mdead
  .far: stdcall belt_item_at, edi               ; the bottom potion of column N (box N-1)
        test    eax, eax
        jz      .empty
        mov     esi, eax
        mov     byte [vk_state+VK_SHIFT], 1     ; the handler's GetKeyState(VK_SHIFT) -> down
        lea     eax, [edi+CMD_BELT1]
        stdcall run_cmd, eax, [m_bind_label]
        mov     byte [vk_state+VK_SHIFT], 0
        mov     eax, [esi+UNIT_ID]
        mov     [m_tpu_id], eax
        mov     eax, [m_now]
        mov     [m_tpu_t], eax
        mov     [m_tpu_watch], 1
        mov     [m_tpu_merc], 1
        mov     [m_tpu_kind], sz_tpu_mercpot
        stdcall ev, fmt_ev_mb_sent, [m_bind_label], [m_mb_n], [esi+UNIT_ID], [esi+UNIT_TXT], [m_mb_merc], 0
        jmp     .ret
  .nomerc:
pv      stdcall ev, fmt_ev_mb_nomerc, [m_bind_label], [ebx+D2C_EXPANSION], 0, 0, 0, 0
        jmp     .ret
  .mdead:
        stdcall ev, fmt_ev_mb_mdead, [m_bind_label], [m_mb_merc], 0, 0, 0, 0
        jmp     .ret
  .empty:
        stdcall ev, fmt_ev_mb_empty, [m_bind_label], [m_mb_n], 0, 0, 0, 0
  .ret: pop     edi esi ebx
        ret

; merc_id -> eax = unit id of the player's hireling (pet list, type 7), or -1
merc_id:
        mov     edx, [m_base]
pv      cmp     dword [edx+D2C_EXPANSION], 0
        je      .no
        mov     ecx, [m_player]
        test    ecx, ecx
        jz      .no
        mov     ecx, [ecx+UNIT_ID]
pv      mov     eax, [edx+D2C_PETLIST]
  .walk:
        test    eax, eax
        jz      .no
        cmp     dword [eax+PET_TYPE], PET_HIRELING
        jne     .next
        cmp     [eax+PET_OWNER], ecx
        jne     .next
        cmp     dword [eax+PET_FLAG20], 0
        jne     .next
        mov     eax, [eax+PET_UNITID]
        ret
  .next:
        mov     eax, [eax+PET_NEXT]
        jmp     .walk
  .no:  or      eax, -1
        ret

; find_player_item(txt, node) -> eax = the first item of the player with that
; ItemsTxt id in that node (1 storage: inventory page 0 only; 2 belt), or 0
proc find_player_item uses esi edi, txt, node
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
        mov     ecx, [txt]
        cmp     [esi+UNIT_TXT], ecx
        jne     .next
        movzx   ecx, byte [eax+ITEMDATA_NODE]
        cmp     ecx, [node]
        jne     .next
        cmp     ecx, ITEMNODE_STORAGE
        jne     .yes
        stdcall [pItemPage], esi                ; storage: the inventory page only
        test    al, al
        jnz     .next
  .yes: mov     eax, esi
        ret
  .next:
        mov     eax, [esi+UNIT_DATA]
        mov     esi, [eax+ITEMDATA_NEXT]
        jmp     .it
  .no:  xor     eax, eax
        ret
endp

; belt_item_at(column 0..3) -> eax = the item in belt box `column` (the bottom row,
; the one 'Use belt N' uses), or 0
proc belt_item_at uses esi edi, col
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
        cmp     byte [eax+ITEMDATA_NODE], ITEMNODE_BELT
        jne     .next
        mov     ecx, [esi+UNIT_PPATH]
        test    ecx, ecx
        jz      .next
        mov     ecx, [ecx+ITEMPATH_X]
        cmp     ecx, [col]
        jne     .next
        mov     eax, esi
        ret
  .next:
        mov     eax, [esi+UNIT_DATA]
        mov     esi, [eax+ITEMDATA_NEXT]
        jmp     .it
  .no:  xor     eax, eax
        ret
endp

; item_use_watch: every in-game tick. ~1 s after a town_portal / merc_belt use,
; log what happened to the item (charges before -> after, or gone = used).
item_use_watch:
        cmp     [m_tpu_watch], 0
        je      .ret
        mov     eax, [m_now]
        sub     eax, [m_tpu_t]
        cmp     eax, TPU_WATCH_MS
        jb      .ret
        mov     [m_tpu_watch], 0
        push    esi
        stdcall find_player_item_id, [m_tpu_id]
        test    eax, eax
        jz      .gone
        mov     esi, eax
        cmp     [m_tpu_merc], 0                 ; merc_belt: the potion is still there
        je      @f
        stdcall ev, fmt_ev_mb_refused, [m_tpu_id], [esi+UNIT_TXT], [m_mb_n], 0, 0, 0
        pop     esi
        ret
    @@: stdcall get_stat, esi, STAT_QUANTITY
        stdcall ev, fmt_ev_tpu_res, [m_tpu_kind], [m_tpu_id], [m_tpu_q0], eax, [m_lvl_no], 0
        pop     esi
        ret
  .gone:
        stdcall ev, fmt_ev_tpu_gone, [m_tpu_kind], [m_tpu_id], [m_lvl_no], 0, 0, 0
        pop     esi
  .ret: ret

; find_player_item_id(id) -> eax = the player's item with that unit id, or 0
proc find_player_item_id uses esi edi, id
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
        mov     eax, [esi+UNIT_ID]
        cmp     eax, [id]
        je      .yes
        mov     eax, [esi+UNIT_DATA]
        test    eax, eax
        jz      .no
        mov     esi, [eax+ITEMDATA_NEXT]
        jmp     .it
  .yes: mov     eax, esi
        ret
  .no:  xor     eax, eax
        ret
endp
