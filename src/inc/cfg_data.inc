; cfg_data.inc - config data: version string, d2pad.ini tables, bindings, log state.
; Included into ijl11.asm's .data section.

; --- version: "d2pad 1.1.0 for 1.13c, 1.13d, 1.14d (release build 2026-12-06)" ---
; The installers read the patch list after ' for ' from the DLL file. It lives in the
; patch table section (.d2pt, pt_section), as its length depends on the build mode.
macro version_string {
sz_version    db 'd2pad ', D2PAD_VERSION, ' for ', PT_SUPPORTED
if DEV
              db ' (dev build '
else
              db ' (release build '
end if
              db '0'+(BUILD_YMD/10000000) mod 10, '0'+(BUILD_YMD/1000000) mod 10
              db '0'+(BUILD_YMD/100000) mod 10, '0'+(BUILD_YMD/10000) mod 10, '-'
              db '0'+(BUILD_YMD/1000) mod 10, '0'+(BUILD_YMD/100) mod 10, '-'
              db '0'+(BUILD_YMD/10) mod 10, '0'+BUILD_YMD mod 10, ')',0 }

sz_ininame    db INI_FILE_NAME,0
sz_oldlogname db OLD_LOG_NAME,0
sz_ltplus     db 'LT+',0
CFG_TOK_MAX   = 31
CFG_VAL_MAX   = 128
CFG_NAMES_MAX = 2048

; --- sections / keys (keys lower case; the API itself is case-insensitive) ---
sz_sec_bind   db 'Bindings',0
sz_sec_move   db 'Movement',0
sz_sec_tgt    db 'Targeting',0
sz_sec_feat   db 'Features',0
sz_sec_log    db 'Log',0
sz_sec_ui     db 'UI',0
align 4
sec_names     dd sz_sec_bind, sz_sec_move, sz_sec_tgt, sz_sec_feat, sz_sec_ui, sz_sec_log, 0
sk_deadzone   db 'deadzone',0
sk_walkpct    db 'walk_threshold',0
sk_runlook    db 'run_look_ahead',0
sk_walklook   db 'walk_look_ahead',0
sk_reissue    db 'reissue_ms',0
sk_trange     db 'auto_target_range',0
sk_cone       db 'cone_degrees',0
sk_lockf      db 'lock_range_factor',0
sk_irange     db 'interact_range',0
sk_danger     db 'combat_priority_range',0
sk_hidecur    db 'hide_cursor',0
sk_refill     db 'auto_refill',0
sk_bhold      db 'b_hold_binds_f2',0
sk_mappan     db 'map_pan',0
sk_level      db 'level',0
sk_maxkb      db 'max_kb',0
sk_repmin     db 'repeat_min_ms',0
align 4
; dd section, key, variable, default, min, max, kind  (default/min/max in ini units)
macro cfge sec, key, var, def, mn, mx, kind { dd sec, key, var, def, mn, mx, kind }
cfg_table:
        cfge sz_sec_move, sk_deadzone,  cfg_deadzone, 8000, 1000, 30000, CK_INT
        cfge sz_sec_move, sk_walkpct,   dv_walkpct,     50,    0,   100, CK_INT
        cfge sz_sec_move, sk_runlook,   dv_amax,         7,    3,    15, CK_QUARTER
        cfge sz_sec_move, sk_walklook,  dv_wlook,        3,    2,     8, CK_QUARTER
        cfge sz_sec_move, sk_reissue,   dv_repeat,      80,   40,   500, CK_INT
        cfge sz_sec_tgt,  sk_trange,    cfg_trange,     15,    5,    40, CK_INT
        cfge sz_sec_tgt,  sk_cone,      cfg_cone,       45,   10,    90, CK_INT
        cfge sz_sec_tgt,  sk_lockf,     cfg_lockpct,   150,  100,   300, CK_FACTOR
        cfge sz_sec_tgt,  sk_irange,    dv_irange,       5,    2,    12, CK_INT
        cfge sz_sec_tgt,  sk_danger,    dv_danger,       5,    0,    15, CK_INT
        cfge sz_sec_feat, sk_hidecur,   cur_cfg_hide,    1,    0,     1, CK_BOOL
        cfge sz_sec_feat, sk_refill,    rf_cfg,          1,    0,     1, CK_BOOL
        cfge sz_sec_feat, sk_bhold,     cfg_bhold,       1,    0,     1, CK_BOOL
        cfge sz_sec_feat, sk_mappan,    cfg_mappan,      1,    0,     1, CK_BOOL
        cfge sz_sec_ui,   sk_repmin,    cfg_repmin, REPEAT_MIN_DEF, 0,  2000, CK_INT
cfg_log_entries:
        cfge sz_sec_log,  sk_level,     log_level,       1,    0,     2, CK_LEVEL
        cfge sz_sec_log,  sk_maxkb,     log_cap_kb,   1024,   64, 102400, CK_INT
        dd 0

sz_lv0        db 'off',0
sz_lv1        db 'normal',0
sz_lv2        db 'verbose',0
align 4
lvl_names     dd sz_lv0, sz_lv1, sz_lv2
kind_hints    dd sz_kh0, sz_kh1, sz_kh0, sz_kh3, sz_kh4
sz_kh0        db 'a whole number',0
sz_kh1        db '0 or 1',0
sz_kh3        db 'a number such as 1.5',0
sz_kh4        db 'off, normal or verbose',0

; --- actions (d2pad.ini value names), index = ACT_* ---
sz_a0  db 'none',0
sz_a1  db 'skill_1',0
sz_a2  db 'skill_2',0
sz_a3  db 'skill_3',0
sz_a4  db 'skill_4',0
sz_a5  db 'skill_5',0
sz_a6  db 'skill_6',0
sz_a7  db 'skill_7',0
sz_a8  db 'skill_8',0
sz_a9  db 'skill_9',0
sz_a10 db 'skill_10',0
sz_a11 db 'left_skill',0
sz_a12 db 'inventory',0
sz_a13 db 'character',0
sz_a14 db 'skill_tree',0
sz_a15 db 'merc',0
sz_a16 db 'automap',0
sz_a17 db 'menu',0
sz_a18 db 'swap_weapons',0
sz_a19 db 'show_items',0
sz_a20 db 'swap_or_show_items',0
sz_a21 db 'belt_1',0
sz_a22 db 'belt_2',0
sz_a23 db 'belt_3',0
sz_a24 db 'belt_4',0
sz_a25 db 'skill_picker',0
sz_a26 db 'town_portal',0
sz_a27 db 'merc_belt_1',0
sz_a28 db 'merc_belt_2',0
sz_a29 db 'merc_belt_3',0
sz_a30 db 'merc_belt_4',0
sz_a31 db 'skill_11',0
align 4
act_names     dd sz_a0, sz_a1, sz_a2, sz_a3, sz_a4, sz_a5, sz_a6, sz_a7, sz_a8, sz_a9, sz_a10
              dd sz_a11, sz_a12, sz_a13, sz_a14, sz_a15, sz_a16, sz_a17, sz_a18, sz_a19, sz_a20
              dd sz_a21, sz_a22, sz_a23, sz_a24, sz_a25
              dd sz_a26, sz_a27, sz_a28, sz_a29, sz_a30, sz_a31

; --- bindable buttons, index = BI_* ---
sz_bd0  db 'A',0
sz_bd1  db 'B',0
sz_bd2  db 'X',0
sz_bd3  db 'Y',0
sz_bd4  db 'LB',0
sz_bd5  db 'RB',0
sz_bd6  db 'RT',0
sz_bd7  db 'L3',0
sz_bd8  db 'R3',0
sz_bd9  db 'Select',0
sz_bd10 db 'Start',0
sz_bd11 db 'Up',0
sz_bd12 db 'Down',0
sz_bd13 db 'Left',0
sz_bd14 db 'Right',0
sz_bi0  db 'a',0
sz_bi1  db 'b',0
sz_bi2  db 'x',0
sz_bi3  db 'y',0
sz_bi4  db 'lb',0
sz_bi5  db 'rb',0
sz_bi6  db 'rt',0
sz_bi7  db 'l3',0
sz_bi8  db 'r3',0
sz_bi9  db 'select',0
sz_bi9b db 'back',0
sz_bi10 db 'start',0
sz_bi11 db 'up',0
sz_bi12 db 'down',0
sz_bi13 db 'left',0
sz_bi14 db 'right',0
align 4
btn_disp_names dd sz_bd0, sz_bd1, sz_bd2, sz_bd3, sz_bd4, sz_bd5, sz_bd6, sz_bd7
               dd sz_bd8, sz_bd9, sz_bd10, sz_bd11, sz_bd12, sz_bd13, sz_bd14
; ini key name (lower case) -> button index
btn_ini_names  dd sz_bi0, BI_A, sz_bi1, BI_B, sz_bi2, BI_X, sz_bi3, BI_Y
               dd sz_bi4, BI_LB, sz_bi5, BI_RB, sz_bi6, BI_RT, sz_bi7, BI_L3
               dd sz_bi8, BI_R3, sz_bi9, BI_SELECT, sz_bi9b, BI_SELECT, sz_bi10, BI_START
               dd sz_bi11, BI_UP, sz_bi12, BI_DOWN, sz_bi13, BI_LEFT, sz_bi14, BI_RIGHT, 0, 0
; button index -> XInput bit (+ d2pad's RT bit)
bind_mask      dd BTN_A, BTN_B, BTN_X, BTN_Y, BTN_LB, BTN_RB, BTN_RT, BTN_L3
               dd BTN_R3, BTN_BACK, BTN_START, BTN_DUP, BTN_DDOWN, BTN_DLEFT, BTN_DRIGHT, 0
; built-in layout (the defaults without an ini), entry = button + 16 with LT
bind_def:
        db ACT_LEFT, ACT_SKILL1+1, ACT_SKILL1, ACT_SKILL1+2          ; A B X Y
        db ACT_SWAPSHOW, ACT_SKILL1+3, ACT_SKILL1+4                  ; LB RB RT
        db ACT_CHAR, ACT_INV, ACT_AUTOMAP, ACT_MENU                  ; L3 R3 Select Start
        db ACT_BELT1, ACT_BELT1+2, ACT_BELT1+3, ACT_BELT1+1, 0       ; Up Down Left Right
        db ACT_SKILL11, ACT_SKILL1+6, ACT_SKILL1+5, ACT_SKILL1+7     ; LT+ A B X Y (LT+A = skill_11 = F11)
        db ACT_SWAPSHOW, ACT_SKILL1+8, ACT_SKILL1+9                  ; LT+ LB RB RT
        db ACT_MERC, ACT_TREE, ACT_PICKER, ACT_MENU                  ; LT+ L3 R3 Select Start
        db ACT_MERC1, ACT_MERC1+2, ACT_MERC1+3, ACT_MERC1+1, 0       ; LT+ Up Down Left Right (merc potions)
bind_act      rb BIND_ENTRIES
fmt_bind_label db '%s%s = %s',0
fmt_bind_item db '%s=%s  ',0
sz_bind_plain db 'buttons',0
sz_bind_lt    db 'LT + buttons',0
fmt_bind_line db 'bindings (%s): %s',0

; --- log lines ---
fmt_ini_none    db 'ini: %s not found - built-in defaults (the same behaviour as without an ini)',0
fmt_ini_read    db 'ini: reading %s',0
fmt_ini_summary db 'ini: %s applied: %u setting(s) differ from the built-in defaults, %u error(s)',0
fmt_ini_set     db 'ini: [%s] %s = %u (built-in default %u)',0
fmt_ini_sets    db 'ini: [%s] %s = %s (built-in default %s)',0
fmt_ini_setf    db 'ini: [%s] %s = %u.%02u (built-in default %u.%02u)',0
fmt_ini_clamp   db 'ini: ERROR [%s] %s = "%s" is outside %u..%u - clamped to %u',0
fmt_ini_clampf  db 'ini: ERROR [%s] %s = "%s" is out of range - clamped to %u.%02u',0
fmt_ini_bad     db 'ini: ERROR [%s] %s = "%s" is not valid (expected %s) - built-in default kept',0
fmt_ini_badsec  db 'ini: ERROR unknown section [%s] - ignored',0
fmt_ini_badkey  db 'ini: ERROR [%s] unknown key "%s" - ignored',0
fmt_ini_badbtn  db 'ini: ERROR [Bindings] "%s" is not a pad input (A B X Y LB RB RT L3 R3 Select Start Up Down Left Right, optionally with LT+) - ignored',0
fmt_ini_badact  db 'ini: ERROR [Bindings] %s = "%s" is not an action - built-in %s kept',0
fmt_ini_bind    db 'ini: [Bindings] %s = %s (built-in default %s)',0
fmt_cfg_feat    db 'features: hide_cursor %u, auto_refill %u, b_hold_binds_f2 %u, map_pan %u',0
fmt_cfg_ui      db 'ui: repeat_min_ms %u (A/X/Y/B in panels; 0 = off); shop/stash/cube clicks one at a time (quiet %u ms, timeout %u ms); in-game Enter at most every %u ms',0
fmt_cfg_log     db 'log: level %s, max %u KB, then rotated to %s',0
fmt_log_rotated db 'log: the previous log passed %u KB and was moved to %s',0
fmt_log_rotfail db 'log: could not rename the log to %s (error %u) - continuing in the same file',0
fmt_summary     db 'summary: area %u, hp %u/%u, mana %u, gold %u | last minute: %u ticks, %u map clicks, %u target locks, %u refills; UI mode %u; log %u KB',0
if DEV
sz_ini_env      db 'D2PAD_INI',0
sz_loglevel_env db 'D2PAD_LOGLEVEL',0
sz_showcur_env  db SHOWCURSOR_ENV_NAME,0
sz_autorefill_env db AUTOREFILL_ENV_NAME,0
fmt_env_over    db 'env: %s = %d overrides d2pad.ini (dev build)',0
fmt_cfg_dev     db 'dev: trace=%u scanlog=%u uidump=%u (D2PAD_TRACE / D2PAD_SCANLOG / D2PAD_UIDUMP)',0
end if
align 4
i_180           dd 180
log_level       dd LOGLV_NORMAL
log_cap_kb      dd 1024
cfg_deadzone    dd STICK_DEADZONE
cfg_dz2         dd STICK_DEADZONE*STICK_DEADZONE
cfg_trange      dd TARGET_RANGE
cfg_trange2     dd TARGET_RANGE*TARGET_RANGE
cfg_cone        dd 45
cfg_lockpct     dd 150
cfg_lock2       dd LOCK_RANGE2
cfg_bhold       dd 1
cfg_mappan      dd 1
cfg_repmin      dd REPEAT_MIN_DEF   ; [UI] repeat_min_ms
cfg_found       dd ?
cfg_quiet       dd ?
cfg_n_set       dd ?
cfg_n_err       dd ?
cfg_env_lv      dd ?
cfg_tmp         dd ?
cfg_tmp2        dd ?
log_cap         dd ?
log_bytes       dd ?
log_rot_ok      dd ?
log_rot_start   dd ?
log_rotations   dd ?
last_summary    dd ?
sum_ticks0      dd ?
sum_clicks0     dd ?
sum_locks0      dd ?
sum_refills0    dd ?
; main-thread binding state
m_bind_pent     rd 16               ; entry chosen at the press (LT held then) per button
m_bind_label    dd ?
m_hb_esc        dd ?
m_lb_btn        dd ?                ; button holding show_items / swap_or_show_items
cfg_tok         rb CFG_TOK_MAX+1
cfg_tok2        rb CFG_TOK_MAX+1
cfg_val         rb CFG_VAL_MAX
cfg_names       rb CFG_NAMES_MAX
cfg_line        rb 512
cfg_path        rb MAX_PATH+16
log_old_path    rb MAX_PATH+16
bind_labels     rb BIND_ENTRIES*LABEL_LEN
; --- main-thread action dispatch (game.inc act_run), index = action - ACT_LEFT ---
act_jump        dd act_left, act_inv, act_char, act_tree, act_merc, act_automap, act_menu
                dd act_swap, act_show, act_swapshow, act_belt, act_belt, act_belt, act_belt
                dd act_picker, act_tp, act_mercbelt, act_mercbelt, act_mercbelt, act_mercbelt
                dd act_skill11
fmt_ev_act_none db LV,'action: %s - no action bound',0
fmt_ev_act_menu db LV,'action: %s -> Esc (game menu / close the panel)',0
