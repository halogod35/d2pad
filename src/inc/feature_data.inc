; feature_data.inc - data for the shop prompt (trade prompt, label navigation, run into reach,
; town_portal, merc potions). Included into ijl11.asm's .data section.

; --- (0) the shop's Yes/No prompt (ui.inc trade_prompt_watch / ui_prompt) ---
fmt_ev_tp_open  db 'ui: shop Yes/No prompt open (the game asks to confirm a left-click buy / sell; trade state 5) at (%d,%d), gold %u, #%u - the pad drives the prompt only: D-pad Up/Down = highlight, A = the highlighted answer (Enter), B = No (Esc)',0
fmt_ev_tp_close db 'ui: shop Yes/No prompt closed (trade state now %u, gold %u -> %u, after %u ms, answered by %s)',0
fmt_ev_tp_key   db LV,'ui: prompt key %s',0
fmt_ev_tp_a     db LV,'ui: prompt A = Enter (the highlighted answer; gold %u)',0
fmt_ev_tp_b     db LV,'ui: prompt B = Esc (No)',0
fmt_ev_tp_other db LV,'ui: prompt open - buttons %05X do nothing here (A = answer, B = No)',0
sz_tp_how_game  db 'the game / mouse',0
sz_tp_how_a     db 'A (Enter)',0
fmt_ev_anv_box  db LV,'ui: anvil: the D-pad comes to the window at its item box (%d,%d); OK and Cancel are below it',0
fmt_ev_anv_take db 'ui: anvil: B with item %08X on the anvil -> taking it back to its inventory cell (%d,%d), then closing (Esc / Cancel would leave it on the cursor)',0
fmt_ev_anv_ret  db 'ui: anvil: B with item %08X (taken off the anvil) on the cursor -> back to its inventory cell (%d,%d); the window stays open',0
fmt_ev_anv_done db 'ui: anvil: item %08X is back at (%d,%d) - window closed',0
fmt_ev_anv_tmo  db 'ui: anvil: the return of the item stopped at step %u (item %08X, cursor item %08X): no answer from the game - nothing more is clicked',0
fmt_ev_speech_seen db 'interact: an NPC speech started (the game''s speech flag 0 -> 1) without A on an NPC - B ends it, as after A on an NPC',0
fmt_ev_gd_open  db 'gold: the game''s gold dialog is open (%s, action %u): amount %u, max %u (the game''s limit; withdraw: what fits in the inventory) - pad: Left/Right = step (now %u), Up/Down = +/- step, X = half, Y = all, A = OK, B = Cancel',0
fmt_ev_gd_close db 'gold: dialog closed (%s); the game''s amount %u, gold %u, stash %u',0
fmt_ev_gd_set   db LV,'gold: %s -> amount %u (max %u, step %u)',0
fmt_ev_gd_step  db 'gold: step %u (amount %u; the cursor points at that digit)',0
fmt_ev_gd_bad   db 'gold: the gold dialog''s edit control %08X has vtable %08X, expected %08X - the pad leaves the dialog alone (mouse / keyboard)',0
sz_gd_k0        db 'drop',0
sz_gd_k2        db 'trade',0
sz_gd_k3        db 'deposit',0
sz_gd_k4        db 'withdraw',0
sz_gd_up        db 'Up',0
sz_gd_down      db 'Down',0
sz_gd_half      db 'X = half',0
sz_gd_all       db 'Y = all',0
sz_gd_a         db 'A = OK',0
sz_gd_b         db 'B = Cancel',0
sz_gd_game      db 'by the game / mouse / keyboard',0
align 4
gd_kinds        dd sz_gd_k0, sz_gd_k0, sz_gd_k2, sz_gd_k3, sz_gd_k4
gd_pow10        dd 1, 10, 100, 1000, 10000, 100000, 1000000, 10000000, 100000000, 1000000000
sz_tp_how_b     db 'B (Esc = No)',0
align 4
m_tp_open       dd 0
m_tp_gold       dd 0
m_tp_t          dd 0
m_tp_how        dd sz_tp_how_game
g_tp_count      dd 0

; --- (1) label navigation (interact.inc label_nav) ---
fmt_ev_lbl_move db 'labels: %s -> item id %u "%s" (label centre y<<16|x %08X; %u labels on screen; from %s)',0
fmt_ev_lbl_edge db LV,'labels: %s - no label further that way (highlight stays on item id %d; %u labels)',0
fmt_ev_lbl_lost db LV,'labels: the highlighted item id %u has no label any more (picked up / out of view)',0
sz_lbl_from_sel    db 'the highlighted label',0
sz_lbl_from_tgt    db 'the item highlighted by interact',0
sz_lbl_from_player db 'the player',0
sz_lbl_up       db 'up',0
sz_lbl_right    db 'right',0
sz_lbl_down     db 'down',0
sz_lbl_left     db 'left',0
align 4
lbl_dir_names   dd sz_lbl_up, sz_lbl_right, sz_lbl_down, sz_lbl_left
m_lbl_live      dd 0
m_lbl_unit      dd 0
m_lbl_n         dd 0
m_lbl_gn        dd 0
m_lbl_ticks     dd 0
m_lbl_sel_id    dd -1
m_lbl_armed     dd 1
m_lbl_rdir      dd -1
m_lbl_rt        dd 0
m_lbl_dir       dd 0
m_lbl_from      dd 0
m_lbl_ol        dd 0
m_lbl_ot        dd 0
m_lbl_or        dd 0
m_lbl_ob        dd 0
m_lbl_ocx       dd 0
m_lbl_ocy       dd 0
m_lbl_bs        dd 0
m_lbl_t1        dd 0
m_lbl_t2        dd 0
m_lbl_sx        dd 0
m_lbl_sy        dd 0
g_lbl_moves     dd 0
m_lbl_buf       rd LBL_MAX*8

; --- (2) run into reach (game.inc run_approach / cast_reach_mode) ---
fmt_ev_reach    db LV,'cast %s: skill %d range type %d (0 none 1 h2h 2 rng 3 both 4 loc), bow/crossbow %08X -> %s (%u)',0
sz_reach_melee  db 'MELEE: out of reach d2pad RUNS to the target itself',0
sz_reach_ranged db 'ranged / self: cast from where the player stands',0
fmt_ev_appr     db 'cast %s: target id %u txt %u is out of melee reach (dist2 %u) - RUNNING to it (run-move clicks with the run flag; the game''s own walk-to-attack would walk)',0
fmt_ev_appr_click db LV,'cast: run-approach click to (%u,%u) dist2 %u (ClickMap %u)',0
align 4
ranged_codes    dd 'bow ', 'xbow', 'abow', 'bow'+0, 0   ; ItemTypes codes (space or NUL padded)
m_cast_melee    dd 0
m_cast_rngt     dd -1
m_cast_wpn      dd 0
m_cast_appr     dd 0
m_appr_logged   dd 0
m_appr_d2       dd 0
g_run_apprs     dd 0

; --- (3) town_portal / (4) merc_belt_N (items.inc) ---
fmt_ev_tpu_sent db 'town_portal: %s -> %s id %u (txt %u, charges/stack %u) used in area %u (the game''s own use-item request)',0
fmt_ev_tpu_res  db 'town_portal: result: %s id %u charges %u -> %u (area %u)',0
fmt_ev_tpu_gone db '%s: result: item id %u is gone = used (area %u)',0
fmt_ev_tpu_none db 'town_portal: %s - no Tome of Town Portal with charges and no Scroll of Town Portal in the belt or inventory - nothing used',0
fmt_ev_tpu_empty db 'town_portal: the Tome of Town Portal id %u is empty (0 charges) - looking for a scroll',0
fmt_ev_tpu_gate db 'town_portal: %s - %s - nothing used',0
fmt_ev_tpu_rate db LV,'town_portal: %s pressed again after %u ms - ignored (one use per second)',0
sz_tpu_tome        db 'Tome of Town Portal (inventory)',0
sz_tpu_scroll_inv  db 'Scroll of Town Portal (inventory)',0
sz_tpu_scroll_belt db 'Scroll of Town Portal (belt)',0
sz_tpu_mercpot     db 'merc_belt',0
sz_tpu_dead     db 'the player is dead / not ready',0
sz_tpu_cursor   db 'an item is on the cursor',0
sz_tpu_town     db 'in town (the game opens no town portal here)',0
sz_tpu_noapi    db 'D2Common item functions not found',0
sz_tpu_busy     db 'the item is busy (a request for it is still pending)',0
fmt_ev_mb_sent  db 'merc_belt: %s -> belt %u potion id %u (txt %u) offered to the mercenary id %u (Shift + belt key, the game''s own path; result ~1 s later)',0
fmt_ev_mb_nomerc db 'merc_belt: %s - no mercenary (expansion %u) - nothing given',0
fmt_ev_mb_mdead db 'merc_belt: %s - the mercenary id %u is dead - nothing given',0
fmt_ev_mb_refused db 'merc_belt: result: potion id %u (txt %u) is still in belt %u - the game did not give it (a mercenary only drinks healing and rejuvenation potions; or it is dead / too far away)',0
fmt_ev_mb_empty db 'merc_belt: %s - belt %u is empty - nothing given',0
align 4
m_tpu_t         dd 0
m_tpu_kind      dd sz_tpu_tome
m_tpu_q0        dd 0
m_tpu_id        dd 0
m_tpu_watch     dd 0
m_tpu_merc      dd 0
m_mb_n          dd 0
m_mb_merc       dd 0
; automap panning (mappan.inc)
fmt_ev_pan_start db 'automap: pan start (Select + right stick; map shown %u, shift %d,%d) - this Select release does not toggle the map',0
fmt_ev_pan_stop db 'automap: pan end (moved %d,%d px; map shown %u, shift now %d,%d)',0
sz_pan_open     db 'automap (opened for a Select + right stick pan)',0
align 4
i_pan_speed     dd PAN_SPEED
m_pan_active    dd 0
m_pan_used      dd 0
m_pan_logged    dd 0
m_pan_sumx      dd 0
m_pan_sumy      dd 0
m_pan_fx        dd 0
m_pan_fy        dd 0
; scaled window mapping (xform.inc)
fmt_ev_xf_on    db 'window: client %ux%u, game %ux%u -> scaled renderer (D2DX) below d2pad (x offset %u): %s',0
sz_xf_mapped    db 'pad mouse points are mapped to client pixels',0
sz_xf_classp    db 'pad mouse points go in game pixels to the class WndProc; the real mouse is mapped back for the echo check',0
fmt_ev_xf_above db 'window: client %ux%u, game %ux%u -> scaled renderer (D2DX) above d2pad (it converts the real mouse itself); pad mouse points stay in game pixels',0
fmt_mp_procs    db 'window: next WndProc %08X (%s, module %08X), class WndProc %08X (%s, module %08X)',0
fmt_mp_case     db 'window: pad mouse messages -> %08X: %s%s',0
sz_mp_a         db 'case a, next WndProc in ', TXT_WIN, ' (any wrapper is above d2pad): game pixels, no mapping',0
sz_mp_b         db 'case b, class WndProc in ', TXT_WIN, ' (a wrapper below d2pad is bypassed): game pixels, no mapping',0
sz_mp_c         db 'case c, neither in ', TXT_WIN, ': next WndProc, game pixels mapped to client pixels when the window is scaled',0
sz_mp_auto      db 0
sz_mp_forced    db ' [forced by D2PAD_MOUSE_PROC, dev build]',0
fmt_ev_xf_off   db 'window: client area = game size %ux%u -> no mouse mapping',0
align 4
xf_rect         dd 0,0,0,0
xf_on           dd 0
MP_CHAIN_D2WIN  = 1
MP_CLASS        = 2
MP_MAP          = 3
GCL_WNDPROC     = -24
SM_CXSCREEN     = 0
SM_CYSCREEN     = 1
mp_case_names   dd 0, sz_mp_a, sz_mp_b, sz_mp_c
m_mouse_proc    dd 0
mp_case         dd MP_CHAIN_D2WIN
mp_class        dd 0
mp_d2win        dd 0
mp_mod_chain    dd 0
mp_mod_class    dd 0
mp_tmpmod       dd 0
mp_name1        rb 264
mp_name2        rb 264
xf_cw           dd 0
xf_ch           dd 1
xf_gh           dd 1
xf_ox           dd 0
xf_last_c       dd -1
xf_last_g       dd -1
