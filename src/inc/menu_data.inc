; menu_data.inc - menus data (included into ijl11.asm's .data section)
sz_d2win        db DLL_D2WIN,0          ; 1.13 module model only (gm_module)
sz_cursor       db '(cursor)',0
sz_w_create     db 'CREATE',0
sz_w_delete     db 'DELETE',0
sz_bk_key       db 'WM_KEYDOWN VK_BACK',0
sz_bk_char      db 'WM_CHAR 8',0
if DEV                                  ; dev build only
sz_t_waitgame   db 'WAITGAME',0
sz_t_waitmenu   db 'WAITMENU',0
sz_t_waitbtn    db 'WAITBTN',0
sz_op9          db 'waitgame (timeout)',0
sz_op10         db 'waitmenu (timeout)',0
sz_op11         db 'waitbtn (token ptr, timeout)',0
end if
sz_esc_left     db 'Left',0
sz_esc_right    db 'Right',0
sz_fx_none      db '?',0
ne_charset      db 'ABCDEFGHIJKLMNOPQRSTUVWXYZ-_'
ne_cons         db 'BDGKLMNRSTVZ'
ne_vow          db 'AEIOU'

fmt_mn_enter    db 'menu: MENU MODE ON - no player unit; the pad drives the out-of-game screens (', TXT_WIN, ' %08X)',0
fmt_mn_leave    db 'menu: menu mode off - player unit present (in game)',0
fmt_mn_buttons  db LV,'menu: buttons pressed %04X released %04X held %04X',0
fmt_mn_screen   db 'menu: screen #%d: %d controls, %d targets (list head %08X, modal start %08X, focus %08X)',0
fmt_mn_ctl1     db LV,'menu:   [%d] type %d flags %X ctl %08X style %X state %d',0
fmt_mn_ctl2     db LV,'menu:   [%d] x %d bottom %d size %dx%d text "%s"',0
fmt_mn_screenid db 'menu: screen recognised as %d (1 character select, 2 main menu)',0
fmt_mn_nav      db LV,'menu: nav %s -> target %d (type %d) at (%d,%d) "%s"',0
fmt_mn_navedge  db LV,'menu: nav %s - nothing further that way (snap %08X)',0
fmt_mn_a        db LV,'menu: A = left click at (%d,%d) on target %d (type %d) "%s"',0
fmt_mn_b        db LV,'menu: B = Esc (back / cancel)',0
fmt_mn_back     db LV,'menu: Back - no action at the menu',0
fmt_mn_ok       db LV,'menu: Start = click the OK button at (%d,%d)',0
fmt_mn_enter_key db LV,'menu: Start = Enter (no OK button on this screen)',0
fmt_mn_skip     db LV,'menu: nothing to navigate (%d controls, movie %d): A/B/Start = Esc (skip)',0
fmt_mn_failsafe db 'menu: FAILSAFE: Back + Start held 1 s - menu state reset (screen #%d, %d targets); nothing clicked',0
fmt_mn_scroll   db LV,'menu: scroll %d (scrollbar arrow): list position %d -> %d (max %d)',0
fmt_mn_page     db LV,'menu: LB/RB -> key %02X (page the character list)',0
fmt_mn_page_none db LV,'menu: LB/RB (%d) - nothing to page on this screen',0
fmt_ne_name     db LV,'name: "%s" (%d chars, pending letter %c)',0
fmt_ne_accept   db LV,'name: Right - letter %c accepted',0
fmt_ne_nothing  db LV,'name: Right - no pending letter (press up/down to start the next one)',0
fmt_ne_full     db 'name: already %d characters (max 15) - not starting a new letter',0
fmt_ne_refused  db 'name: the game refused the character %c (name rule) - try another',0
fmt_ne_case     db LV,'name: Y - case now %d (1 = upper)',0
fmt_ne_random   db LV,'name: X - random name of %d letters typed',0
fmt_ne_bkmethod db LV,'name: backspace works via %s',0
fmt_ne_bkfail   db 'name: backspace had no effect (length %d)',0
if DEV                                  ; dev build only
fmt_script_condok db '*** TEST SCRIPT *** condition step %d met after %u ms',0
fmt_script_timeout db '*** TEST SCRIPT *** TIMEOUT waiting for condition %d - script stopped',0
fmt_script_waitbtn db '*** TEST SCRIPT *** waiting for a button (waitbtn) or the snapped target (waitsnap) whose text starts with "%s"',0
end if

align 4
menu_fixed_names dd sz_fx_none
; measured targets for non-control clickables: dd screen, x0, y0, x1, y1, label (< 10000h)
menu_fixed:
        dd -1

mn_dump         dd 1            ; log every control on every new screen
d2win_base      dd ?
mn_active       dd ?
mn_prev         dd ?
mn_pressed      dd ?
mn_released     dd ?
mn_enter_t      dd ?
mn_sig          dd ?
mn_head         dd ?
mn_modal        dd ?
mn_focus        dd ?
mn_m0           dd ?
mn_m2           dd ?
mn_count        dd ?
mn_has_smack    dd ?
mn_btn_ok       dd ?
mn_cur_screen   dd ?
mn_screen_n     dd ?
mn_snap         dd ?
mn_from         dd ?
mn_ret_tok      dd ?                ; Delete / Convert pressed: back to it after No (menu_newscreen)
mn_best         dd ?
mn_mx           dd ?
mn_my           dd ?
mn_fx           dd ?
mn_fy           dd ?
mn_freemoves    dd ?
mn_combo_used   dd ?
mn_combo_fired  dd ?
mn_combo_t      dd ?
mn_combo        dd ?
mn_start_armed  dd ?
mn_strslot      dd ?
mn_req_tok      dd ?
mn_req_found    dd ?
g_menu_targets  dd ?
if DEV                                  ; dev build only
script_started  dd ?
script_cond     dd ?
script_cond_t0  dd ?
script_ntok     dd ?
end if
ne_on           dd ?
ne_pending      dd ?
ne_idx          dd ?
ne_upper        dd ?
ne_before       dd ?
ne_dir          dd ?
ne_next         dd ?
ne_bk_logged    dd ?
ne_seed         dd ?
ne_tmp_len      dd ?
ne_tmp_c        dd ?
mt_n            dd ?
mn_ctl          rd MENU_MAX_CTL
mt_buf          rd MENU_MAX_T*8
mn_strpool      rb STRPOOL_N*STRPOOL_LEN
sz_mtok_delete  db 'DELETE',0
sz_mtok_convert db 'CONVERT',0
sz_mtok_create  db 'CREATE',0
sz_mtok_yes     db 'YES',0
fmt_mn_retbtn   db 'menu: the Yes / No closed without Yes - cursor back on the button that opened it',0
if DEV                                  ; dev build only
script_toks     rb SCRIPT_MAX_TOK*16
end if

; screen recognition by button text (prefix, upper case): word table
; {string, bit} and rules {required bits, SCR_*} - first matching rule wins.
sz_w_single     db 'SINGLE PLAYER',0
sz_w_exitd2     db 'EXIT DIABLO',0
align 4
scr_words       dd sz_w_create, 1, sz_w_delete, 2, sz_w_single, 4, sz_w_exitd2, 8
                dd 0, 0
scr_rules       dd 4 or 8, SCR_MAIN
                dd 1, SCR_CHARSEL
                dd 0, 0
mn_words        dd ?
fmt_mn_b_main   db LV,'menu: B ignored on the main menu (Esc there quits Diablo II; use EXIT DIABLO II)',0
fmt_mn_ctl3     db LV,'menu:   [%d] textbox lines first %08X last %08X, first line "%s"',0
sn_cnt          dd ?
fmt_mn_ctl4     db LV,'menu:   [%d] image hotspot x %d bottom %d size %dx%d (%X)',0
fmt_mn_ctl5     db LV,'menu:   [%d] figure raw +40 %08X +44 %08X +48 %08X +4C %08X +50 %08X',0
fmt_mn_update   db LV,'menu: screen #%d updated (flags / focus / slots): %d targets, focus %08X',0
mn_ftmp         dd ?
mn_fsig         dd ?
mn_last_focus   dd ?
if DEV                                  ; dev build only
sz_t_waitsnap   db 'WAITSNAP',0
sz_op12         db 'waitsnap (token ptr, timeout)',0
end if
mn_req_mode     dd ?
align 4
esc_vk_tab      dd VK_UP, VK_RIGHT, VK_DOWN, VK_LEFT
esc_name_tab    dd sz_esc_up, sz_esc_right, sz_esc_down, sz_esc_left
kh_vk           dd ?
kh_t            dd ?
