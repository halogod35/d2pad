; picker_data.inc - refill / picker data (refill.inc, picker.inc). Included into .data.

; --- (5) automatic belt refill ---
fmt_rf_dbelt  db LV,'refill: belt box %u (column %u row %u) item id %u txt %u',0
fmt_rf_dinv   db LV,'refill: inventory potion id %u txt %u (ItemTypes code %08X) at cell (%u,%u)',0
fmt_rf_drows  db LV,'refill: belt rows %u, %u potions in the inventory (belts.txt type %u)',0
fmt_rf_counts db LV,'refill: belt %u rows; column fill c3..c0 %08X; armed columns c3..c0 %X; %u inventory potions; last txt c0 %d c1 %d',0
fmt_rf_used   db LV,'refill: belt item id %u txt %u (box %u, column %u) was USED -> column armed',0
fmt_rf_manual db 'refill: belt item id %u txt %u (box %u, column %u) was moved by hand (%s) -> column %u not refilled until a potion from it is used',0
fmt_rf_gate   db 'refill: column %u wants a potion, waiting: %s',0
fmt_rf_send   db LV,'refill: column %u (%u of %u rows filled, type txt %d) <- inventory potion id %u txt %u',0
fmt_rf_class  db LV,'refill: column %u: no inventory potion with txt %d - taking the same potion type (ItemTypes %08X) instead',0
fmt_rf_send2  db LV,'    cell y<<16|x %08X: packet 63h [id %u] via +'
              dbhex D2C_SEND_BYTE_DWORD, 5
              db ', sound 0EBh, item marked pending (the client Shift+click path, no panel, no cursor move)',0
fmt_rf_ok     db 'refill: OK id %u is in belt box %u (column %u row %u) after %u ms (wanted column %u)',0
fmt_rf_timeout db 'refill: id %u did not reach the belt within %u ms - not tried again for %u s',0
sz_rf_cursor  db 'it is on the cursor',0
sz_rf_moved   db 'still among the player''s items',0
sz_rg_cursor  db 'an item is on the cursor',0
sz_rg_panel   db 'a trade / vendor / stash / cube / NPC / Esc panel is open',0
sz_rg_dead    db 'the player is dead',0
align 4
rf_potion_codes dd 'hpot', 'mpot', 'rpot', 'spot', 'apot', 'wpot', 0
rf_cfg        dd ?
rf_ok         dd ?
rf_rows       dd ?
rf_dumped     dd ?
rf_sig        dd ?
rf_sig2       dd ?
rf_gate       dd ?
rf_inv_n      dd ?
rf_pend_id    dd ?
rf_pend_t     dd ?
rf_pend_col   dd ?
rf_last_send  dd ?
rf_skip_i     dd ?
g_rf_sends    dd ?
pItemBeltable dd ?
pItemPage     dd ?
pGetItemType  dd ?
rf_cur_id     rd 16                     ; } rf_scan clears these 36 dwords in one go
rf_cur_txt    rd 16                     ; }
rf_cnt        rd 4                      ; }
rf_prev_id    rd 16                     ; } copied from rf_cur_id/_txt (32 dwords)
rf_prev_txt   rd 16                     ; }
rf_last_txt   rd 4
rf_last_code  rd 4
rf_cur_item   rd 16
rf_col_code   dd ?
rf_pick_class dd ?
rf_armed      rd 4
rf_inv        rd RF_INV_MAX
rf_skip_id    rd RF_SKIP_N
rf_skip_t     rd RF_SKIP_N

; --- (6) skill picker ---
fmt_pk_toggle db LV,'picker: LT+Select -> Skill Speed Bar (slot 03 was %u, list side %u)',0
sz_pk_cmd     db 'LT+Select = skill picker (Skill Speed Bar, right-hand list)',0
sz_pk_close   db 'picker: close the list (Skill Speed Bar)',0
sz_pk_left    db 'LEFT',0
sz_pk_right   db 'RIGHT',0
sz_pk_a       db 'A (left skill)',0
fmt_pk_open   db 'picker: %s-hand list shown, %u icons; cursor on the current skill %d (icon %u) at (%d,%d)',0
fmt_pk_icon   db LV,'picker:   icon %u skill %d at x %d bottom %d (item %d)',0
fmt_pk_bind   db 'picker: %s binds skill %d (icon %u): hotkey now skill %d, %s hand (was %d)',0
fmt_pk_bindfail db 'picker: %s - the hotkey table did not take skill %d (it holds %d)',0
fmt_pk_noicon db LV,'picker: %s ignored - the cursor at (%d,%d) is not on a skill icon',0
fmt_pk_close  db LV,'picker: B = close (list side %u)',0
fmt_pk_aleft  db LV,'picker: A = skill %d (icon %u) as the LEFT skill: left click at (%d,%d) in the left-hand list',0
fmt_pk_aswitch db LV,'picker: A = skill %d as the LEFT skill: the right-hand list cannot set the left hand - closing it and opening the left-hand list',0
fmt_pk_hudleft db LV,'picker: HUD left-skill button clicked at (%d,%d): slot 03 = %u, list side %u',0
fmt_pk_lclick db LV,'picker: left-hand list: skill %d is icon %u - left click at (%d,%d)',0
fmt_pk_notleft db 'picker: skill %d is not in the left-hand list (%u icons) - it cannot be a left skill; the left list stays open',0
fmt_pk_lok    db 'picker: LEFT skill is now %d (verified; right skill %d unchanged)',0
fmt_pk_lfail  db 'picker: the left skill did not become %d (it is %d)',0
fmt_pk_ltimeout db 'picker: A for skill %d: the left-hand list did not open in time',0
fmt_pk_nobind db LV,'picker: that button is bound to %s, not to a skill_N hotkey - nothing to bind',0
fmt_pk_switch db LV,'picker: LB = switch list (side was %u)',0
align 4
pk_bidx       dd BI_X, BI_Y, BI_RB, BI_RT, BI_B, BI_A   ; picker bind buttons (binding table); + LT+A
m_pk_open     dd ?
m_pk_side     dd ?
m_pk_n        dd ?
m_pk_i        dd ?
m_pk_b        dd ?
m_pk_b_t      dd ?
m_pk_lreq     dd ?
m_pk_lreq_t   dd ?
m_pk_lverify  dd ?
m_pk_lverify_t dd ?
m_pk_icon     dd ?
m_pk_was      dd ?
m_pk_skill    dd ?
m_pk_ready    dd ?
m_back_lt     dd ?
