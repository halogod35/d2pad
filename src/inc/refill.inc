; refill.inc - automatic belt refill from inventory potions.
; MAIN THREAD (game_tick), included into ijl11.asm's code section.
;
; When a belt column has a free box and the inventory (storage page 0 only - never
; the stash or the cube) holds a potion of the column's type (the txt of its bottom
; potion, else the last potion seen in it; an empty column that never held one takes
; any potion), d2pad does exactly what D2Client's LeftClickItem (+96AA0) does for a
; Shift+left-click on that inventory potion (+96DAC), without the inventory panel and
; without touching the cursor:
;   +81CB0(item) == 0          no click on that item is pending (generic test)
;   #10792(item) != 0          ItemTypes 'Beltable'          } rf_is_potion (plus a
;   #10020(item) == 0          storage page 0 = inventory    } potion type code)
;   +14940(al=63h, ecx=id)     packet 63h 'item to belt' (5 bytes, +143E0 SendPacket)
;   +88A70(ebx=0EBh; 0,0,0,0)  the same sound
;   +81CE0(item)               mark the item pending (client state 36h)
; The server picks the belt box (as for the Shift+click); d2pad only picks WHICH
; potion and WHEN, and logs where it landed.
;   - one item per RF_RATE_MS (150 ms), and never while an earlier one is unconfirmed
;     (it must show up in the belt within RF_CONFIRM_MS, else it is skipped for 10 s)
;   - never with an item on the cursor, with a trade / vendor / stash / cube / anvil /
;     NPC menu / Esc menu open, while dead, or out of game
;   - a column is refilled only after one of its potions was USED (gone from the
;     player's items). A potion the player takes out by hand (to the cursor or the
;     inventory) disarms that column until a potion is used from it again, so d2pad
;     never fights the player. At game entry every column is armed.
;   - AUTOREFILL_DEFAULT (build) / D2PAD_AUTOREFILL=0 (env) turns it off.

; refill_reset: no player (reset_session) - start every game fresh.
refill_reset:
        xor     eax, eax
        mov     [rf_ok], eax
        mov     [rf_pend_id], eax
        mov     [rf_gate], eax
        mov     [rf_dumped], eax
        mov     [rf_sig], -1
        mov     ecx, 3
    @@: mov     [rf_last_txt+ecx*4], -1
        mov     [rf_armed+ecx*4], 1
        dec     ecx
        jns     @b
        ret

; refill_tick: every in-game tick (after read_player_info).
proc refill_tick uses ebx esi edi
        cmp     [rf_cfg], 0
        je      .ret
        mov     ebx, [m_base]
        call    rf_resolve
        jc      .ret
        call    belt_layout                     ; belts.txt rows of the equipped belt
        mov     eax, 0
        jc      @f
        mov     eax, [m_belt_rows]
    @@: mov     [rf_rows], eax
        call    rf_scan
        cmp     [rf_dumped], 0
        jne     @f
        mov     [rf_dumped], 1
        call    rf_dump
    @@: call    rf_changes
        call    rf_last_types
        call    rf_log_counts
        cmp     [rf_pend_id], 0
        je      .want
        call    rf_pending                      ; eax = 1: still waiting for the last one
        test    eax, eax
        jnz     .save
  .want:
        call    rf_pick                         ; eax = item, edx = column, ecx = column txt
        test    eax, eax
        jz      .nowant
        mov     esi, eax
        mov     edi, edx
        push    ecx
        call    rf_gate_check                   ; eax = reason (string) or 0
        pop     ecx
        test    eax, eax
        jz      .go
        cmp     eax, [rf_gate]
        je      .save
        mov     [rf_gate], eax
        stdcall ev, fmt_rf_gate, edi, eax, 0, 0, 0, 0
        jmp     .save
  .go:  mov     [rf_gate], 0
        mov     eax, [m_now]
        sub     eax, [rf_last_send]
        cmp     eax, RF_RATE_MS
        jb      .save
        stdcall rf_send, esi, edi, ecx
        jmp     .save
  .nowant:
        mov     [rf_gate], 0
  .save:
        mov     esi, rf_cur_id
        mov     edi, rf_prev_id
        mov     ecx, 32                         ; ids + txts
        rep     movsd
        mov     [rf_ok], 1
  .ret: ret
endp

; rf_resolve: D2Common functions once. CF=1 if missing.
rf_resolve:
        cmp     [pGetItemType], 0
        jne     .ok
        push    esi
        gm_module sz_d2common
        mov     esi, eax
        test    eax, eax
        jz      .no
        gm_func esi, ORD_ITEMBELTABLE
        mov     [pItemBeltable], eax
        gm_func esi, ORD_ITEMPAGE
        mov     [pItemPage], eax
        cmp     [pItemBeltable], 0
        je      .no
        test    eax, eax
        jz      .no
        gm_func esi, ORD_GETITEMTYPE
        mov     [pGetItemType], eax
        test    eax, eax
        jz      .no
        pop     esi
  .ok:  clc
        ret
  .no:  pop     esi
        stc
        ret

; rf_scan: belt boxes (ItemData+69 node 2, ItemPath x = box 0..15, column = box & 3)
; and the inventory potions (node 1, page 0; rf_is_potion) of the player.
rf_scan:
        push    esi edi
        mov     edi, rf_cur_id
        xor     eax, eax
        mov     ecx, 32+4                       ; rf_cur_id, rf_cur_txt, rf_cnt
        rep     stosd
        mov     [rf_inv_n], eax
        mov     edi, rf_cur_item
        mov     ecx, 16
        rep     stosd
        mov     eax, [m_player]
        mov     eax, [eax+UNIT_INVENTORY]
        test    eax, eax
        jz      .ret
        mov     esi, [eax+INV_FIRSTITEM]
        xor     edi, edi
  .it:  test    esi, esi
        jz      .ret
        inc     edi
        cmp     edi, 400
        ja      .ret
        cmp     dword [esi+UNIT_TYPE], 4
        jne     .next
        mov     eax, [esi+UNIT_DATA]
        test    eax, eax
        jz      .ret
        mov     cl, [eax+ITEMDATA_NODE]
        cmp     cl, 2
        je      .belt
        cmp     cl, 1
        jne     .next
        stdcall [pItemPage], esi                ; the game's own page test (#10020)
        test    al, al
        jnz     .next
        stdcall rf_is_potion, esi
        test    eax, eax
        jz      .next
        mov     ecx, [rf_inv_n]
        cmp     ecx, RF_INV_MAX
        jae     .next
        mov     [rf_inv+ecx*4], esi
        inc     [rf_inv_n]
        jmp     .next
  .belt:
        mov     eax, [esi+UNIT_PPATH]
        test    eax, eax
        jz      .next
        mov     ecx, [eax+ITEMPATH_X]
        cmp     ecx, 16
        jae     .next
        mov     eax, [esi+UNIT_ID]
        mov     [rf_cur_id+ecx*4], eax
        mov     eax, [esi+UNIT_TXT]
        mov     [rf_cur_txt+ecx*4], eax
        mov     [rf_cur_item+ecx*4], esi
        and     ecx, 3
        inc     [rf_cnt+ecx*4]
  .next:
        mov     eax, [esi+UNIT_DATA]
        test    eax, eax
        jz      .ret
        mov     esi, [eax+ITEMDATA_NEXT]
        jmp     .it
  .ret: pop     edi esi
        ret

; rf_is_potion(item) -> eax = ItemTypes code (e.g. 'hpot') if the item is beltable
; (#10792, the client's own Shift+click test) and its type is a potion type, else 0.
proc rf_is_potion uses ebx, item
        stdcall [pItemBeltable], [item]
        test    eax, eax
        jz      .no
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
        mov     eax, [eax]                      ; ItemTypes.txt code
        mov     ecx, rf_potion_codes
  .l:   mov     edx, [ecx]
        test    edx, edx
        jz      .no
        cmp     eax, edx
        je      .yes
        add     ecx, 4
        jmp     .l
  .yes: ret
  .no:  xor     eax, eax
        ret
endp

; rf_dump: once per game - every belt box and inventory potion (evidence for the
; ItemPath-x = box index reading and the type codes).
rf_dump:
        push    esi edi
        xor     esi, esi
  .b:   mov     eax, [rf_cur_id+esi*4]
        test    eax, eax
        jz      @f
        mov     ecx, esi
        and     ecx, 3
        mov     edx, esi
        shr     edx, 2
        stdcall ev, fmt_rf_dbelt, esi, ecx, edx, eax, [rf_cur_txt+esi*4], 0
    @@: inc     esi
        cmp     esi, 16
        jb      .b
        xor     esi, esi
  .i:   cmp     esi, [rf_inv_n]
        jae     .d
        mov     edi, [rf_inv+esi*4]
        stdcall rf_is_potion, edi
        mov     ecx, [edi+UNIT_PPATH]
        mov     edx, [ecx+ITEMPATH_Y]
        mov     ecx, [ecx+ITEMPATH_X]
        stdcall ev, fmt_rf_dinv, [edi+UNIT_ID], [edi+UNIT_TXT], eax, ecx, edx, 0
        inc     esi
        jmp     .i
  .d:   stdcall ev, fmt_rf_drows, [rf_rows], [rf_inv_n], [m_belt_type], 0, 0, 0
        pop     edi esi
        ret

; rf_changes: a belt item that left the belt since the last tick was either USED
; (gone from the player's items -> its column is armed) or moved by hand (on the
; cursor / elsewhere in the player's items -> its column is disarmed).
rf_changes:
        cmp     [rf_ok], 0
        je      .ret
        push    esi edi
        xor     esi, esi
  .s:   mov     eax, [rf_prev_id+esi*4]
        test    eax, eax
        jz      .n
        xor     edi, edi
  .f:   cmp     eax, [rf_cur_id+edi*4]
        je      .n                              ; still in the belt (a column shifts down)
        inc     edi
        cmp     edi, 16
        jb      .f
        mov     edi, esi
        and     edi, 3
        push    eax
        call    rf_where                        ; eax = id -> string or 0 (gone)
        pop     ecx
        test    eax, eax
        jz      .gone
        mov     dword [rf_armed+edi*4], 0
        stdcall ev, fmt_rf_manual, ecx, [rf_prev_txt+esi*4], esi, edi, eax, edi
        jmp     .n
  .gone:
        mov     dword [rf_armed+edi*4], 1
        stdcall ev, fmt_rf_used, ecx, [rf_prev_txt+esi*4], esi, edi, 0, 0
  .n:   inc     esi
        cmp     esi, 16
        jb      .s
        pop     edi esi
  .ret: ret

; rf_where: eax = item id -> eax = where it went (string), or 0 if it is gone
rf_where:
        mov     ecx, [m_base]
pv      mov     ecx, [ecx+D2C_CURSORITEM]
        test    ecx, ecx
        jz      @f
        cmp     [ecx+UNIT_ID], eax
        jne     @f
        mov     eax, sz_rf_cursor
        ret
    @@: mov     ecx, [m_player]
        mov     ecx, [ecx+UNIT_INVENTORY]
        test    ecx, ecx
        jz      .gone
        mov     ecx, [ecx+INV_FIRSTITEM]
        xor     edx, edx
  .l:   test    ecx, ecx
        jz      .gone
        inc     edx
        cmp     edx, 400
        ja      .gone
        cmp     [ecx+UNIT_ID], eax
        je      .found
        mov     ecx, [ecx+UNIT_DATA]
        test    ecx, ecx
        jz      .gone
        mov     ecx, [ecx+ITEMDATA_NEXT]
        jmp     .l
  .found:
        mov     eax, sz_rf_moved
        ret
  .gone:
        xor     eax, eax
        ret

; rf_last_types: remember each column's bottom potion txt (its 'type' once empty)
rf_last_types:
        xor     ecx, ecx
  .c:   mov     edx, ecx
  .r:   cmp     dword [rf_cur_id+edx*4], 0
        jne     .have
        add     edx, 4
        cmp     edx, 16
        jb      .r
        jmp     .n
  .have:
        mov     eax, [rf_cur_txt+edx*4]
        mov     [rf_last_txt+ecx*4], eax
        push    ecx
        stdcall rf_is_potion, [rf_cur_item+edx*4]
        pop     ecx
        mov     [rf_last_code+ecx*4], eax
  .n:   inc     ecx
        cmp     ecx, 4
        jb      .c
        ret

; rf_col_txt: edi = column -> eax = its type (bottom potion txt, else the last one
; seen in it), -1 = never held a potion
rf_col_txt:
        mov     edx, edi
  .r:   cmp     dword [rf_cur_id+edx*4], 0
        jne     .have
        add     edx, 4
        cmp     edx, 16
        jb      .r
        mov     eax, [rf_last_code+edi*4]
        mov     [rf_col_code], eax
        mov     eax, [rf_last_txt+edi*4]
        ret
  .have:
        push    edx
        stdcall rf_is_potion, [rf_cur_item+edx*4]
        pop     edx
        mov     [rf_col_code], eax
        mov     eax, [rf_cur_txt+edx*4]
        ret

; rf_log_counts: one line whenever the belt fill / armed columns / potion count change
rf_log_counts:
        mov     eax, [rf_cnt+12]
        shl     eax, 8
        or      eax, [rf_cnt+8]
        shl     eax, 8
        or      eax, [rf_cnt+4]
        shl     eax, 8
        or      eax, [rf_cnt]
        mov     ecx, [rf_armed+12]
        shl     ecx, 1
        or      ecx, [rf_armed+8]
        shl     ecx, 1
        or      ecx, [rf_armed+4]
        shl     ecx, 1
        or      ecx, [rf_armed]
        mov     edx, [rf_inv_n]
        shl     edx, 4
        or      edx, ecx
        shl     edx, 4
        or      edx, [rf_rows]
        cmp     eax, [rf_sig]
        jne     .log
        cmp     edx, [rf_sig2]
        je      .ret
  .log: mov     [rf_sig], eax
        mov     [rf_sig2], edx
        stdcall ev, fmt_rf_counts, [rf_rows], eax, ecx, [rf_inv_n], [rf_last_txt], [rf_last_txt+4]
  .ret: ret

; rf_pick -> eax = inventory potion to move (0 = nothing to do), edx = column,
; ecx = the column's txt (-1 = any). Columns with a known type first.
rf_pick:
        push    esi edi
        mov     [rf_pick_class], 0
        cmp     [rf_rows], 0
        je      .none
        cmp     [rf_inv_n], 0
        je      .none
        xor     edi, edi
  .c:   cmp     [rf_armed+edi*4], 0
        je      .cn
        mov     eax, [rf_cnt+edi*4]
        cmp     eax, [rf_rows]
        jae     .cn                             ; full (or more than a smaller belt holds)
        call    rf_col_txt
        cmp     eax, -1
        je      .cn
        mov     ecx, eax
        call    rf_find_txt
        test    eax, eax
        jnz     .exact
        push    ecx                             ; same potion TYPE (e.g. a Light
        call    rf_find_code                    ; Healing for a Minor Healing column)
        pop     ecx
        test    eax, eax
        jz      .cn
        mov     edx, [rf_col_code]
        mov     [rf_pick_class], edx            ; logged by rf_send
        mov     edx, edi
        jmp     .out
  .exact:
        mov     edx, edi
        jmp     .out
  .cn:  inc     edi
        cmp     edi, 4
        jb      .c
        xor     edi, edi
  .u:   cmp     [rf_armed+edi*4], 0
        je      .un
        mov     eax, [rf_cnt+edi*4]
        cmp     eax, [rf_rows]
        jae     .un
        call    rf_col_txt
        cmp     eax, -1
        jne     .un
        or      ecx, -1
        call    rf_find_txt
        test    eax, eax
        jz      .un
        mov     edx, edi
        or      ecx, -1
        jmp     .out
  .un:  inc     edi
        cmp     edi, 4
        jb      .u
  .none:
        xor     eax, eax
  .out: pop     edi esi
        ret

; rf_find_txt: ecx = txt (-1 = any) -> eax = first inventory potion of it that is not
; on the skip list, or 0. Keeps ecx, edi.
rf_find_txt:
        push    esi
        xor     esi, esi
  .i:   cmp     esi, [rf_inv_n]
        jae     .no
        mov     eax, [rf_inv+esi*4]
        cmp     ecx, -1
        je      @f
        cmp     [eax+UNIT_TXT], ecx
        jne     .n
    @@: mov     edx, [eax+UNIT_ID]
        push    ecx
        call    rf_skipped                      ; edx = id -> CF=1 skipped
        pop     ecx
        jnc     .yes
  .n:   inc     esi
        jmp     .i
  .no:  xor     eax, eax
  .yes: pop     esi
        ret

; rf_find_code: [rf_col_code] -> eax = first inventory potion of that ItemTypes code
; (not skipped), or 0
rf_find_code:
        push    esi
        xor     esi, esi
        cmp     [rf_col_code], 0
        je      .no
  .i:   cmp     esi, [rf_inv_n]
        jae     .no
        stdcall rf_is_potion, [rf_inv+esi*4]
        cmp     eax, [rf_col_code]
        jne     .n
        mov     eax, [rf_inv+esi*4]
        mov     edx, [eax+UNIT_ID]
        call    rf_skipped
        jnc     .yes
  .n:   inc     esi
        jmp     .i
  .no:  xor     eax, eax
  .yes: pop     esi
        ret

; rf_skipped: edx = item id -> CF=1 if it is on the skip list (keeps eax)
rf_skipped:
        xor     ecx, ecx
  .k:   cmp     [rf_skip_id+ecx*4], edx
        jne     .n
        push    eax
        mov     eax, [m_now]
        sub     eax, [rf_skip_t+ecx*4]
        cmp     eax, RF_SKIP_MS
        pop     eax
        jae     .n
        stc
        ret
  .n:   inc     ecx
        cmp     ecx, RF_SKIP_N
        jb      .k
        clc
        ret

; rf_gate_check -> eax = why no item may be moved now (string), or 0
rf_gate_check:
        mov     edx, [m_base]
        mov     eax, sz_rg_cursor
pv      cmp     dword [edx+D2C_CURSORITEM], 0
        jne     .r
        mov     eax, sz_rg_panel
pv      mov     ecx, [edx+D2C_UITABLE+0Ch*4]    ; vendor
pv      or      ecx, [edx+D2C_UITABLE+19h*4]    ; stash
pv      or      ecx, [edx+D2C_UITABLE+17h*4]    ; trade
pv      or      ecx, [edx+D2C_UITABLE+1Ah*4]    ; cube
pv      or      ecx, [edx+D2C_UITABLE+0Eh*4]    ; anvil
pv      or      ecx, [edx+D2C_UITABLE+08h*4]    ; NPC menu
pv      or      ecx, [edx+D2C_UITABLE+09h*4]    ; Esc menu
        jnz     .r
        mov     eax, sz_rg_dead
        cmp     [m_pmode], MODE_DEATH
        je      .r
        cmp     [m_pmode], PMODE_DEAD
        je      .r
        xor     eax, eax
  .r:   ret

; rf_send(item, column, column txt): the client's Shift+click-to-belt sequence.
proc rf_send uses ebx esi edi, item, col, txt
        mov     esi, [item]
        mov     ebx, [m_base]
        gc_item D2C_ITEM_BUSY, esi, ebx         ; a click on it is still pending: next tick
        test    eax, eax
        jnz     .ret
        mov     edi, [col]
        mov     eax, [esi+UNIT_PPATH]
        mov     ecx, [eax+ITEMPATH_Y]
        shl     ecx, 16
        or      ecx, [eax+ITEMPATH_X]
        stdcall ev, fmt_rf_send, edi, [rf_cnt+edi*4], [rf_rows], [txt], [esi+UNIT_ID], [esi+UNIT_TXT]
        stdcall ev, fmt_rf_send2, ecx, [esi+UNIT_ID], 0, 0, 0, 0
        cmp     [rf_pick_class], 0
        je      @f
        stdcall ev, fmt_rf_class, edi, [txt], [rf_pick_class], 0, 0, 0
    @@:
        cmp     [pc_one_exe], 0                 ; 1.14d 478680: cl id, edx dword
        je      .c113_11
        mov     edx, [esi+UNIT_ID]              ; packet 63h [item id]
        mov     cl, PKT_ITEM_TO_BELT
pv      lea     eax, [ebx+D2C_SEND_BYTE_DWORD]
        call    eax
pv      lea     eax, [ebx+D2C_PLAYSOUND]        ; sound 0EBh (1.14d 4B9A00: ecx id, edx
        push    0                               ;  + 3 stack args, all 0)
        push    0
        push    0
        xor     edx, edx
        mov     ecx, SND_ITEM_TO_BELT
        call    eax
        jmp     .cend_11
  .c113_11:
        mov     ecx, [esi+UNIT_ID]              ; packet 63h [item id]
        mov     al, PKT_ITEM_TO_BELT
pv      lea     edx, [ebx+D2C_SEND_BYTE_DWORD]
        call    edx
pv      lea     eax, [ebx+D2C_PLAYSOUND]        ; sound 0EBh (ebx = id, 4 zero args)
        push    ebx
        push    0
        push    0
        push    0
        push    0
        mov     ebx, SND_ITEM_TO_BELT
        call    eax
        pop     ebx
  .cend_11:
        gc_item D2C_ITEM_MARK, esi, ebx         ; mark pending (state 36h)
        mov     eax, [m_now]
        mov     [rf_last_send], eax
        mov     [rf_pend_t], eax
        mov     eax, [esi+UNIT_ID]
        mov     [rf_pend_id], eax
        mov     [rf_pend_col], edi
        inc     [g_rf_sends]
  .ret: ret
endp

; rf_pending -> eax = 1 while the last sent potion is neither in the belt nor timed out
rf_pending:
        push    esi
        mov     eax, [rf_pend_id]
        xor     ecx, ecx
  .f:   cmp     eax, [rf_cur_id+ecx*4]
        je      .landed
        inc     ecx
        cmp     ecx, 16
        jb      .f
        mov     edx, [m_now]
        sub     edx, [rf_pend_t]
        cmp     edx, RF_CONFIRM_MS
        jb      .wait
        mov     ecx, [rf_skip_i]
        and     ecx, RF_SKIP_N-1
        mov     [rf_skip_id+ecx*4], eax
        mov     edx, [m_now]
        mov     [rf_skip_t+ecx*4], edx
        inc     [rf_skip_i]
        stdcall ev, fmt_rf_timeout, eax, RF_CONFIRM_MS, RF_SKIP_MS/1000, 0, 0, 0
        mov     [rf_pend_id], 0
        xor     eax, eax
        pop     esi
        ret
  .wait:
        mov     eax, 1
        pop     esi
        ret
  .landed:
        mov     edx, [m_now]
        sub     edx, [rf_pend_t]
        mov     esi, ecx
        and     esi, 3
        shr     ecx, 2
        lea     eax, [ecx*4+esi]
        stdcall ev, fmt_rf_ok, [rf_pend_id], eax, esi, ecx, edx, [rf_pend_col]
        mov     [rf_pend_id], 0
        xor     eax, eax
        pop     esi
        ret
