; ui.inc - UI navigation (MAIN THREAD, included into ijl11.asm via game.inc's file).
;
; While a navigable panel is open (UI table D2Client+FAD80, slots in ui_nav_mask)
; the pad drives the game's own cursor instead of the world:
;   D-pad / left stick  snap between logical targets (grid cells, items, body
;                       slots, fixed buttons), 4 directions, auto-repeat
;   right stick         free analog cursor
;   A / X / Y           left click / right click / Shift-click (Ctrl-click = sell
;                       at a vendor; d2pad quick-transfer with stash or cube open)
;   B                   Esc (close); never drops a held item - returns it instead
;                       (a real Esc keypress = WM_KEYDOWN + WM_CHAR + WM_KEYUP)
; A/X/Y/B presses closer than [UI] repeat_min_ms are dropped (turbo), and in
; the shop / trade / stash / cube only one click is in flight (click_pace_*).
;   LB / RB             tabs where the panel has them, else swap weapons
; Mouse input is synthesised exactly like a real mouse: WM_MOUSEMOVE /
; WM_xBUTTONDOWN/UP dispatched synchronously into the game's window procedure
; (D2Win WndProc -> Storm -> D2Client handlers), which store MouseX/Y
; (+11B828/+11B824) themselves - one source of truth for the cursor.
;
; Targets are rebuilt every tick from the game's own layout cache (filled from
; inventory.txt by D2Client +408C0, so 640x480 and 800x600 both come from data),
; the player's item list (item positions and ItemsTxt sizes) and a small table of
; fixed buttons (ui_fixed) positioned relative to the data-driven panel rects.

; ---------------------------------------------------------------------------
; ui_update_mode: every in-game tick, before handle_buttons. Logs UI table
; changes (slot index, old -> new) and switches UI mode on/off.
ui_update_mode:
        push    ebx esi edi
        mov     ebx, [m_base]
        xor     esi, esi
        xor     edi, edi                        ; edi = 1 if a navigable panel is open
  .slot:
        ; WHITELIST. Only slots in ui_nav_mask (confirmed real panels)
        ; take control; a slot the Back+Start failsafe snapshotted (m_ui_ign)
        ; is skipped until the game clears it. Everything else is ignored and
        ; logged once per game.
pv      mov     eax, [ebx+D2C_UITABLE+esi*4]
        test    eax, eax
        jnz     .set
        btr     dword [m_ui_ign], esi           ; closed: the failsafe's ignore ends
        jmp     .chg
  .set: bt      dword [ui_nav_mask], esi
        jnc     .chg
        bt      dword [m_ui_ign], esi
        jc      .chg
        test    edi, edi                        ; the first open panel names the block
        jnz     .chg
        mov     edi, 1
        mov     [m_ui_nav_slot], esi
  .chg: cmp     eax, [m_ui_prev+esi*4]
        je      .ign
        mov     ecx, [m_ui_prev+esi*4]
        mov     [m_ui_prev+esi*4], eax
        cmp     [m_ui_prev_ok], 0
        je      .ign
        push    eax ecx
        stdcall ev, fmt_ev_uislot, esi, ecx, eax, [ui_slot_names+esi*4], 0, 0
        pop     ecx eax
  .ign: test    eax, eax
        jz      .next
        test    esi, esi                        ; slot 0 = "in game", always set
        jz      .next
        bt      dword [ui_nav_mask], esi
        jc      .next
        bts     dword [m_ui_ign_logged], esi
        jc      .next
        stdcall ev, fmt_ev_uiignored, esi, [ui_slot_names+esi*4], 0, 0, 0, 0
  .next:
        inc     esi
        cmp     esi, UI_COUNT
        jb      .slot
        mov     [m_ui_prev_ok], 1
        ; Esc menu (9) and the NPC dialog menu (8) are navigated with the game's
        ; own menu keys (verified: arrows move the highlight, Enter activates)
pv      mov     eax, [ebx+D2C_UI_ESCMENU]
        test    eax, eax
        jnz     @f
        mov     [m_esc_parked], 0               ; closed (also across Save and Exit): park again
pv      mov     eax, [ebx+D2C_UITABLE+08h*4]
        test    eax, eax
        jz      @f
pv      mov     ecx, [ebx+D2C_UITABLE+0Ch*4]   ; trading: the grids take over
pv      or      ecx, [ebx+D2C_UITABLE+01h*4]
pv      or      ecx, [ebx+D2C_UITABLE+19h*4]
pv      or      ecx, [ebx+D2C_UITABLE+1Ah*4]
pv      or      ecx, [ebx+D2C_UITABLE+14h*4]
pv      or      ecx, [ebx+D2C_UITABLE+17h*4]
        jz      @f
        xor     eax, eax
    @@: mov     [m_ui_esc], eax
        cmp     edi, [m_ui_active]
        je      .ret
        mov     [m_ui_active], edi
        test    edi, edi
        jz      .leave
        ; enter UI mode: adopt the game's cursor, nothing snapped yet
pv      mov     eax, [ebx+D2C_MOUSEX]
        mov     [m_cx], eax
pv      mov     ecx, [ebx+D2C_MOUSEY]
        mov     [m_cy], ecx
        mov     [m_snap], 0
        mov     [m_nav_dir], -1
        mov     [m_qt_phase], 0
        mov     [m_ci_prev], -1                 ; log the cursor item state once
pv      stdcall ev, fmt_ev_uimode_on, eax, ecx, [ebx+D2C_SCREEN_W], [ebx+D2C_SCREEN_H], [ebx+D2C_HIRES], [ebx+D2C_EXPANSION]
        cmp     [m_hires_logged], 0
        jne     .ret
        mov     [m_hires_logged], 1
        call    log_hires_data
        jmp     .ret
  .leave:
        call    ui_release_all
pv      stdcall ev, fmt_ev_uimode_off, [ebx+D2C_MOUSEX], [ebx+D2C_MOUSEY], 0, 0, 0, 0
  .ret: pop     edi esi ebx
        ret

; ui_wp_default: every UI-mode tick after build_targets (ebx = D2Client).
; When the waypoint panel (slot 0x14) opens, snap the cursor to a waypoint ROW:
; the current area's row if the area has a waypoint, else the first row - never
; the act tabs. The panel opens on the current act, so d2pad's tracked act tab
; (LB/RB) is set to it as well. Up past the top row still reaches the tabs.
ui_wp_default:
pv      cmp     dword [ebx+D2C_UITABLE+14h*4], 0
        jne     @f
        mov     [m_wp_open], 0                  ; closed
        ret
    @@: cmp     [m_wp_open], 0
        jne     @f
        mov     [m_wp_open], 1                  ; just opened: snap (retried while the
        mov     [m_wp_tries], 0                 ; targets are not on screen yet)
    @@: cmp     [m_wp_open], 3
        je      .hold
        cmp     [m_wp_open], 1
        jne     .ret
        inc     [m_wp_tries]
        cmp     [m_wp_tries], 30
        jbe     @f
        mov     [m_wp_open], 2                  ; give up (logged below once)
        ret
    @@: push    esi edi
        mov     eax, [m_lvl_no]
        xor     ecx, ecx
  .f:   movzx   edx, byte [wp_levels+ecx]
        cmp     edx, eax
        je      .found
        inc     ecx
        cmp     ecx, WP_COUNT
        jb      .f
        xor     ecx, ecx                        ; no waypoint here: act from the level, row 1
  .a:   movzx   edx, byte [act_first_lvl+ecx+1]
        cmp     eax, edx
        jb      @f
        inc     ecx
        cmp     ecx, 4
        jb      .a
    @@: mov     [m_wp_act], ecx
        mov     [m_wp_row], 1
        jmp     .snap
  .found:
        xor     edx, edx                        ; act = last act whose first index <= ecx
  .b:   movzx   esi, byte [wp_act_first+edx+1]
        cmp     ecx, esi
        jb      @f
        inc     edx
        jmp     .b
    @@: mov     [m_wp_act], edx
        movzx   esi, byte [wp_act_first+edx]
        sub     ecx, esi
        inc     ecx
        mov     [m_wp_row], ecx
  .snap:
        mov     eax, [m_wp_act]
        mov     [m_tab_idx+3*4], eax            ; tab group 3 = waypoint acts (tracked by d2pad)
        mov     edi, [m_wp_row]
        shl     edi, 8
        or      edi, (TG_FIXED shl 24) or 14h   ; waypoint row label 07 00 row 14
        call    snap_label                      ; not there / not on screen yet: retry next tick
        jc      .nolabel
        mov     [m_wp_label], edi
        mov     [m_wp_open], 3                  ; hold it while the panel slides in
        mov     [m_wp_hold], 0
        mov     [m_wp_resnaps], 0
        mov     ecx, [m_wp_act]
        inc     ecx
        stdcall ev, fmt_ev_wp_def, [m_lvl_no], ecx, [m_wp_row], edi, eax, edx
        pop     edi esi
  .ret: ret
  .later:
        pop     edi esi
        ret
  .hold:   ; the game itself moves the cursor for a few frames while a side panel
        ; opens (it keeps it over the same world point as the view shifts) - that
        ; reads as an outside move and un-snaps (m_snap = 0). For WP_HOLD_TICKS
        ; after the snap, put it back; any pad press ends the hold at once.
        inc     [m_wp_hold]
        cmp     [m_pressed], 0
        jne     .hend
        cmp     [m_wp_hold], WP_HOLD_TICKS
        ja      .hend
        cmp     [m_snap], 0
        jne     .ret
        push    edi
        mov     edi, [m_wp_label]
        call    snap_label
        pop     edi
        jc      .ret
        inc     [m_wp_resnaps]
        ret
  .hend:
        mov     [m_wp_open], 2
        cmp     [m_wp_resnaps], 0
        je      .ret
        stdcall ev, fmt_ev_wp_resnap, [m_wp_resnaps], [m_wp_hold], [m_wp_label], 0, 0, 0
        ret
  .nolabel:
        cmp     [m_wp_tries], 30
        jb      .later
        stdcall ev, fmt_ev_wp_nolabel, [m_lvl_no], edi, 0, 0, 0, 0
        pop     edi esi
        ret

; ui_release_all: nothing of ours may stay held when UI mode ends (clicks are
; atomic, but clear the modifier/button virtual keys defensively).
ui_release_all:
        call    belt_cmd_close_force            ; a belt pop-up we opened closes too
        mov     byte [vk_state+VK_LBUTTON], 0
        mov     byte [vk_state+VK_RBUTTON], 0
        cmp     [m_ui_mod_vk], 0
        je      @f
        mov     eax, [m_ui_mod_vk]
        mov     byte [vk_state+eax], 0
        mov     [m_ui_mod_vk], 0
    @@: mov     [m_qt_phase], 0
        mov     [m_esc_parked], 0               ; next Esc menu parks the cursor again
        mov     [m_turbo_logged], 0             ; first drop / hold per panel
        mov     [m_sp_logged], 0                ; session is logged at normal level
        mov     [m_sp_busy], 0
        mov     [m_tp_open], 0                  ; trade prompt edge logged again
        mov     [m_nav_dir], -1
        mov     [m_snap], 0
        mov     [m_wp_open], 0                  ; next waypoint open snaps to its row again
        mov     edi, m_lay_logged               ; layouts are logged again next time
        xor     eax, eax
        mov     ecx, TG_GRIDS+2
        rep     stosd
        ret

; ---------------------------------------------------------------------------
; The anvil (UI slot 0Eh): Charsi's Imbue and Larzuk's Add Sockets. An item
; put on it stays there until OK (the game imbues / sockets it and puts it back
; in the inventory) or the window closes: Esc and the window's own Cancel close
; it and leave the item ON THE CURSOR in the world, where the next click would
; drop it. So B (and A on Cancel) first takes the item back to the inventory
; cell it came from - a click on the anvil's box (the item comes to the
; cursor), a click on its old cell - and then closes the window with Esc.
; B with the item on the cursor (taken off the anvil by hand) returns it to its
; inventory cell, not to the anvil. An item whose cell is not known (it came to
; the cursor some other way) is left for the player: B then closes as before.
; anvil_b (ebx = D2Client) -> eax = 1 if B was used for the anvil's item
anvil_b:
        xor     eax, eax
pv      cmp     dword [ebx+D2C_UITABLE+0Eh*4], 0
        je      .r
        cmp     [m_anv_ph], 0
        jne     .busy
        mov     ecx, [m_anv_item]
        test    ecx, ecx
        jz      .r
        cmp     [m_anv_ok], 0
        je      .r
        cmp     [m_ci], 0
        je      .take
        cmp     [m_ci], ecx                     ; on the cursor: straight back to its cell
        jne     .r
        stdcall ev, fmt_ev_anv_ret, ecx, [m_anv_ox], [m_anv_oy], 0, 0, 0
        stdcall cursor_to, [m_anv_ox], [m_anv_oy]
        mov     [m_snap], 0
        stdcall click, 0, 0
        mov     [m_anv_item], 0
        mov     eax, 1
        ret
  .take:
        stdcall ev, fmt_ev_anv_take, ecx, [m_anv_ox], [m_anv_oy], 0, 0, 0
        stdcall cursor_to, ANVIL_BOX_X, ANVIL_BOX_Y  ; the anvil's box
        mov     [m_snap], 0
        stdcall click, 0, 0
        mov     [m_anv_ph], 1
        mov     eax, [m_now]
        mov     [m_anv_t], eax
  .busy:
        mov     eax, 1
  .r:   ret

; anvil_tick (ebx = D2Client): every UI tick - the steps of anvil_b's return
anvil_tick:
pv      cmp     dword [ebx+D2C_UITABLE+0Eh*4], 0
        jne     @f
        mov     [m_anv_item], 0                 ; closed (OK, Esc, Cancel): nothing on it
        mov     [m_anv_ph], 0
        ret
    @@: cmp     [m_anv_ph], 0
        je      .r
        mov     eax, [m_now]
        sub     eax, [m_anv_t]
        cmp     eax, ANVIL_STEP_MS
        ja      .tmo
        mov     ecx, [m_anv_item]
        cmp     [m_anv_ph], 1
        jne     .ph2
        cmp     [m_ci], ecx                     ; the item came off the anvil: to its cell
        jne     .r
        mov     [m_anv_ph], 2
        mov     eax, [m_now]
        mov     [m_anv_t], eax
        sub     eax, ANVIL_RETRY_MS             ; first click on the next step
        mov     [m_anv_rt], eax
        ret
  .ph2: cmp     [m_ci], 0                       ; in the inventory again: close
        je      .back
        ; the game takes the click only once the server has confirmed the
        ; pick-up (seen in game: a click 2 ticks later was ignored), so it is
        ; repeated every ANVIL_RETRY_MS until the item is down
        mov     eax, [m_now]
        sub     eax, [m_anv_rt]
        cmp     eax, ANVIL_RETRY_MS
        jb      .r
        mov     eax, [m_now]
        mov     [m_anv_rt], eax
        stdcall cursor_to, [m_anv_ox], [m_anv_oy]
        mov     [m_snap], 0
        stdcall click, 0, 0
        ret
  .back:
        stdcall ev, fmt_ev_anv_done, ecx, [m_anv_ox], [m_anv_oy], 0, 0, 0
        mov     [m_anv_ph], 0
        mov     [m_anv_item], 0
        call    real_esc
  .r:   ret
  .tmo: stdcall ev, fmt_ev_anv_tmo, [m_anv_ph], [m_anv_item], [m_ci], 0, 0, 0
        mov     [m_anv_ph], 0
        ret

; ---------------------------------------------------------------------------
; ui_handle: every in-game tick while m_ui_active.
ui_handle:
        cmp     [m_ui_active], 0
        je      .ret
        cmp     [m_go_active], 0                ; the failsafe owns the panels
        jne     .ret
        push    ebx esi edi
        mov     ebx, [m_base]
        call    ui_turbo_filter                 ; [UI] repeat_min_ms
        call    click_pace_tick                 ; one shop/stash click in flight
        ; --- cursor: the game's MouseX/Y are the truth. A change we did not make
        ; (real mouse) is adopted and un-snaps.
pv      mov     eax, [ebx+D2C_MOUSEX]
pv      mov     ecx, [ebx+D2C_MOUSEY]
        cmp     eax, [m_cx]
        jne     .ext
        cmp     ecx, [m_cy]
        je      .cur_ok
  .ext: mov     [m_cx], eax
        mov     [m_cy], ecx
        cmp     [m_snap], 0
        je      .cur_ok
        mov     [m_snap], 0
        stdcall ev, fmt_ev_extmove, eax, ecx, 0, 0, 0, 0
  .cur_ok:
        call    ui_move_echo                    ; 2nd WM_MOUSEMOVE after a pad move
        call    ui_cursor_item
        call    anvil_tick                      ; B's return of the anvil's item
        call    build_targets
        call    ui_wp_default                   ; waypoint panel opens on the rows
        call    gold_dlg_watch                  ; the game's gold amount dialog
        test    eax, eax
        jnz     .gold
        call    trade_prompt_watch              ; the shop's Yes/No confirm
        test    eax, eax
        jnz     .prompt
        cmp     [m_ui_esc], 0
        jne     .escmenu
        call    ui_quick_transfer
        cmp     [m_qt_phase], 0
        jne     .done                           ; a transfer owns the cursor until it ends
        call    picker_default                  ; snap / finish a pending A (slot 03)
        call    ui_free_cursor
        call    ui_nav_input
pv      cmp     dword [ebx+D2C_UITABLE+03h*4], 0
        je      .plain
        call    picker_buttons                  ; the picker owns the face buttons
        jmp     .bdone
  .plain:
        call    ui_buttons
  .bdone:
        call    ui_rehover
        call    belt_cmd_close                  ; a pop-up we opened closes again
  .done:
        pop     edi esi ebx
  .ret: ret
  .escmenu:
        call    ui_escmenu
        jmp     .done
  .prompt:
        call    ui_prompt
        jmp     .done
  .gold:
        call    ui_gold
        jmp     .done

; ---------------------------------------------------------------------------
; Esc menu (UI slot 9): the game's own menu keys. Up/down move the selection,
; A = Enter, B = Esc (back / close).
ui_escmenu:
        ; the Esc menu reads its keys on a LATER frame - a key that goes down
        ; and up inside one message is lost (Enter on "Options" did nothing; held
        ; across frames it opened the submenu). So every menu key is held ~100 ms
        ; (key_hold: down now, up from key_hold_tick).
        ; The game also selects the entry under the mouse cursor on every frame,
        ; so a (hidden) cursor left over an entry pins the selection there and
        ; Up / Down do nothing (seen at 640x480: 'Save and Exit' could not be
        ; reached). Once per opening the cursor is parked in the screen corner,
        ; away from every entry (Esc menu and its submenus only, not the NPC menu).
pv      cmp     dword [ebx+D2C_UI_ESCMENU], 0
        je      .nopark
        cmp     [m_esc_parked], 0
        jne     .nav
        mov     [m_esc_parked], 1
        stdcall ev, fmt_ev_escpark, [m_cx], [m_cy], ESC_PARK_X, ESC_PARK_Y, 0, 0
        stdcall cursor_to, ESC_PARK_X, ESC_PARK_Y
        mov     [m_snap], 0
        jmp     .nav
  .nopark:
        mov     [m_esc_parked], 0
  .nav: call    nav_dir_edge                    ; eax = 0..3 or -1 (with auto-repeat)
        cmp     eax, -1
        je      .btn
        mov     ecx, [esc_vk_tab+eax*4]
        mov     edx, [esc_name_tab+eax*4]
        push    edx
        stdcall key_hold, ecx, KEY_HOLD_MS
        pop     edx
        stdcall ev, fmt_ev_esckey, edx, 0, 0, 0, 0, 0
  .btn: test    [m_pressed], BTN_A
        jz      @f
        call    hire_pick                       ; the mercenary hire list takes A itself
        test    eax, eax
        jnz     @f
        call    enter_allowed                   ; never a 2nd Enter that opens chat
        test    eax, eax
        jz      @f
        stdcall ev, fmt_ev_esckey, sz_esc_enter, 0, 0, 0, 0, 0
        stdcall key_hold, VK_RETURN, KEY_HOLD_MS
    @@: test    [m_pressed], BTN_B
        jz      @f
        stdcall ev, fmt_ev_esckey, sz_esc_esc, 0, 0, 0, 0, 0
        stdcall key_hold, VK_ESCAPE, KEY_HOLD_MS
    @@: ret

; ---------------------------------------------------------------------------
; hire_pick (ebx = D2Client) -> eax = 1 if A was used on the mercenary hire list.
; Greiz / Kashya / Asheara / Qual-Kehk's "Hire which Mercenary?" list is a list
; control of its own over the NPC menu (UI slot 08 stays set, so the pad drives it
; with the NPC-menu keys). Up / Down move its highlight, but Enter does not pick
; the highlighted row: it moves the highlight to Cancel (seen in game; a second
; Enter then closes the list), so A = Enter could never hire. A mouse click on a
; row calls the list's pick callback (D2C_HIRE_PICK), which reads the highlighted
; row from the list itself and then shows the game's "This Mercenary will replace
; your current one" Yes / No (answered with the NPC-menu keys: A = Enter, B = Esc
; = No) or hires at once. So A calls that callback on this (the game's main)
; thread, exactly what the click does. Before every call the callback's own
; reference to the list variable is compared with D2C_HIRE_LIST; on a mismatch A
; falls back to Enter (logged once).
hire_pick:
pv      cmp     dword [ebx+D2C_UI_ESCMENU], 0   ; the real Esc menu is on top: not here
        jne     .no
pv      mov     ecx, [ebx+D2C_HIRE_LIST]
        test    ecx, ecx
        jz      .no                             ; no hire list
pv      lea     edx, [ebx+D2C_HIRE_LIST]
pv      lea     eax, [ebx+D2C_HIRE_PICK_OP]
        cmp     [eax], edx
        jne     .bad
pv      lea     eax, [ebx+D2C_HIRE_PICK]
        push    eax
        stdcall ev, fmt_ev_hire_pick, ecx, 0, 0, 0, 0, 0
        pop     eax
        push    ebx esi edi ebp
        call    eax                             ; no arguments; eax / ecx / edx clobbered
        pop     ebp edi esi ebx
        mov     eax, [m_now]                    ; the Yes / No that may follow takes
        mov     [m_enter_t], eax                ; Enter only after ENTER_GAP_MS: a
        mov     [m_enter_armed], 1              ; turbo A must not answer it at once
        mov     eax, 1
        ret
  .bad: cmp     [m_hire_bad], 0
        jne     .no
        mov     [m_hire_bad], 1
        stdcall ev, fmt_ev_hire_bad, dword [eax], edx, 0, 0, 0, 0
  .no:  xor     eax, eax
        ret

; ---------------------------------------------------------------------------
; the game's in-game Yes/No confirm over the shop / trade screen.
; A LEFT click on a vendor item (or a left-click sale) does not trade at once:
; D2Client +95F80 -> +47D60 builds a small text menu ("Buy <item> / Gold: N /
; Yes / No", the NPC-menu style) at the cursor and sets the trade state
; [+11BC34] = 5; +3D300 (cancel) sets it back to 1. It is not a D2Win control
; (the D2Win modal list +214B8 stays empty in game) and its answers are not
; mouse targets d2pad can see, but it takes the same keys as the NPC menu
; (verified in game): Up / Down move the highlight (held across frames), Enter
; picks the highlighted answer, Esc = No. An earlier shop pacing held every A while
; the trade state was "busy" (> 4), i.e. exactly while this prompt waited for its
; answer, and the D-pad kept snapping to the grid under it.
; While the prompt is open the pad drives ONLY the prompt:
;   D-pad / left stick Up / Down = highlight (Left = Up, Right = Down)
;   A = Enter (the highlighted answer, Yes by default), B = Esc (No)
;   X / Y / LB / RB / right stick: nothing (logged at verbose level)
; trade_prompt_watch -> eax = 1 while the prompt is open (ebx = D2Client)
trade_prompt_watch:
        xor     eax, eax
pv      cmp     dword [ebx+D2C_TRADE_STATE], TRADE_PROMPT
        jne     @f
        call    cp_panels                       ; only over the shop / trade screen
        cmp     eax, 1
        sete    al
        movzx   eax, al
    @@: cmp     eax, [m_tp_open]
        je      .ret
        mov     [m_tp_open], eax
        push    eax
        test    eax, eax
        jz      .closed
        mov     eax, [g_gold]
        mov     [m_tp_gold], eax
        mov     eax, [m_now]
        mov     [m_tp_t], eax
        inc     [g_tp_count]
        stdcall ev, fmt_ev_tp_open, [m_cx], [m_cy], [g_gold], [g_tp_count], 0, 0
        pop     eax
        ret
  .closed:
        mov     eax, [m_now]
        sub     eax, [m_tp_t]
pv      stdcall ev, fmt_ev_tp_close, [ebx+D2C_TRADE_STATE], [m_tp_gold], [g_gold], eax, [m_tp_how], 0
        mov     [m_tp_how], sz_tp_how_game
        pop     eax
  .ret: ret

ui_prompt:
        call    nav_dir_edge                    ; 0 up 1 right 2 down 3 left, -1 none
        cmp     eax, -1
        je      .btn
        mov     ecx, VK_UP
        mov     edx, sz_esc_up
        test    eax, eax
        jz      .key
        cmp     eax, 3
        je      .key
        mov     ecx, VK_DOWN
        mov     edx, sz_esc_down
  .key: push    edx
        stdcall key_hold, ecx, KEY_HOLD_MS
        pop     edx
        stdcall ev, fmt_ev_tp_key, edx, 0, 0, 0, 0, 0
  .btn: test    [m_pressed], BTN_A
        jz      .b
        call    enter_allowed                   ; guard: never while the chat box is
        test    eax, eax                        ; open, at most one Enter per 500 ms
        jz      .b
        mov     [m_tp_how], sz_tp_how_a
        stdcall ev, fmt_ev_tp_a, [g_gold], 0, 0, 0, 0, 0
        stdcall key_hold, VK_RETURN, KEY_HOLD_MS
  .b:   test    [m_pressed], BTN_B
        jz      .other
        mov     [m_tp_how], sz_tp_how_b
        stdcall ev, fmt_ev_tp_b, 0, 0, 0, 0, 0, 0
        call    real_esc                        ; Esc = No (verified: trade state 5 -> 1)
  .other:
        test    [m_pressed], BTN_X or BTN_Y or BTN_LB or BTN_RB
        jz      .ret
        stdcall ev, fmt_ev_tp_other, [m_pressed], 0, 0, 0, 0, 0
  .ret: ret

; ---------------------------------------------------------------------------
; The game's gold dialog: "How much gold would you like to drop / deposit /
; withdraw?" (the inventory's gold button; with the stash open it deposits; the
; stash's Withdraw button). It is a dialog of its own: up / down arrows, a number
; edit, OK and Cancel; no UI slot changes. The game edits the amount with typed
; digits (WM_CHAR), Backspace, and the arrows (+1 / -1 per click, a held arrow
; repeats and speeds up, clamped to 0..max); Enter = OK, Esc = Cancel. The max is
; the game's own: the inventory gold (drop, deposit) or the stash gold (withdraw),
; kept in the edit control. While the dialog is open the pad drives only it:
;   Left / Right   step x10 / /10 (1 .. 100 000; it starts at the largest step not
;                  above the max), shown by the cursor pointing at that digit
;   Up / Down      + / - one step (held: repeats, faster after 1.5 s and 3 s),
;                  clamped to 0..max exactly like the game's arrows
;   X / Y          half of the max (rounded down) / all (the max)
;   A / B          OK / Cancel (clicks on the dialog's own buttons)
; d2pad sets the amount the way the game's arrows do: the edit's set-value
; (vtable +38h, which redraws the number) and the amount variable, so the number
; shown is the number OK sends.
; gold_dlg_watch (ebx = D2Client) -> eax = 1 while the dialog is open
gold_dlg_watch:
        xor     eax, eax
pv      mov     ecx, [ebx+D2C_GOLD_EDIT]
        test    ecx, ecx
        jz      .chg
pv      lea     edx, [ebx+D2C_GOLD_EDIT_VT]
        cmp     [ecx], edx
        jne     .bad
        inc     eax
  .chg: cmp     eax, [m_gd_open]
        je      .ret
        mov     [m_gd_open], eax
        test    eax, eax
        jz      .closed
        call    gd_opened
        mov     eax, 1
        ret
  .closed:
        stdcall get_stat, [m_player], STAT_GOLDBANK
        push    eax
        stdcall get_stat, [m_player], STAT_GOLD
        pop     ecx
pv      stdcall ev, fmt_ev_gd_close, [m_gd_how], [ebx+D2C_GOLD_AMOUNT], eax, ecx, 0, 0
        stdcall cursor_to, [m_gd_rx], [m_gd_ry]  ; back to the button that opened it
        mov     [m_snap], 0
        xor     eax, eax
  .ret: ret
  .bad: cmp     [m_gd_bad], 0
        jne     .badr
        mov     [m_gd_bad], 1
        stdcall ev, fmt_ev_gd_bad, ecx, dword [ecx], edx, 0, 0, 0
  .badr:
        xor     eax, eax
        jmp     .chg

; gd_opened: the dialog just opened - read it, pick the first step, point at it
gd_opened:
        mov     eax, [m_cx]
        mov     [m_gd_rx], eax
        mov     eax, [m_cy]
        mov     [m_gd_ry], eax
        mov     [m_gd_how], sz_gd_game
        mov     [m_gd_hold_t], 0
pv      mov     eax, [ebx+D2C_GOLD_ACTION]
        mov     [m_gd_act], eax
        call    gd_read                         ; m_gd_val, m_gd_max
        xor     ecx, ecx                        ; largest step not above the max
  .s:   cmp     ecx, GOLD_STEP_MAX
        jae     .sd
        mov     eax, [gd_pow10+ecx*4+4]
        cmp     eax, [m_gd_max]
        ja      .sd
        inc     ecx
        jmp     .s
  .sd:  mov     [m_gd_step], ecx
        mov     eax, [m_gd_act]
        mov     edx, sz_gd_k0
        cmp     eax, 4
        ja      @f
        mov     edx, [gd_kinds+eax*4]
    @@: stdcall ev, fmt_ev_gd_open, edx, eax, [m_gd_val], [m_gd_max], [gd_pow10+ecx*4], 0
        call    gd_point
        ret

; gd_read: m_gd_max = the edit's max, m_gd_val = its value (the game's own reading)
gd_read:
        push    ebx esi edi ebp
pv      mov     ecx, [ebx+D2C_GOLD_EDIT]
        mov     eax, [ecx+GOLD_EDIT_INNER]
        xor     edx, edx
        test    eax, eax
        jz      @f
        mov     edx, [eax+GOLD_EDIT_MAX]
    @@: mov     [m_gd_max], edx
        mov     eax, [ecx]
        call    dword [eax+GOLD_VT_GET]
        mov     [m_gd_val], eax
        ; withdraw: the game refuses (moves nothing) a withdraw larger than the
        ; free room in the inventory, so the pad's max is that room: the game's
        ; own inventory gold limit (D2Common, level * 10000) minus the gold carried
        cmp     [m_gd_act], 4
        jne     .r
        call    gold_room                       ; eax = free room
        cmp     eax, [m_gd_max]
        jae     .r
        mov     [m_gd_max], eax
  .r:   pop     ebp edi esi ebx
        ret

; gold_room -> eax = the inventory gold limit (the game's own) - the gold carried, >= 0
gold_room:
        cmp     [pGoldLimit], 0
        jne     .have
        gm_module sz_d2common
        test    eax, eax
        jz      .zero
        gm_func eax, ORD_GOLDLIMIT
        mov     [pGoldLimit], eax
        test    eax, eax
        jz      .zero
  .have:
        stdcall get_stat, [m_player], STAT_GOLD
        push    eax
        stdcall [pGoldLimit], [m_player]
        pop     ecx
        sub     eax, ecx
        jae     @f
  .zero:
        xor     eax, eax
    @@: ret

; gd_set(value): the edit shows value, and the amount variable holds it (as the
; game's arrow callback does)
proc gd_set uses ebx esi edi, value
        mov     ebx, [m_base]
pv      mov     ecx, [ebx+D2C_GOLD_EDIT]
        mov     eax, [ecx]
        push    [value]
        call    dword [eax+GOLD_VT_SET]         ; thiscall, ret 4
        mov     eax, [value]
pv      mov     [ebx+D2C_GOLD_AMOUNT], eax
        mov     [m_gd_val], eax
        ret
endp

; gd_point: the cursor points up at the digit of the current step (right-aligned
; on the amount as shown; left of it for a step above the amount's length)
gd_point:
        mov     eax, [m_gd_val]                 ; ecx = digits shown (0 shows '0')
        mov     ecx, 1
  .d:   cmp     ecx, 10
        jae     .dd
        cmp     eax, [gd_pow10+ecx*4]
        jb      .dd
        inc     ecx
        jmp     .d
  .dd:  dec     ecx
        sub     ecx, [m_gd_step]                ; digit index from the left
        imul    ecx, ecx, GOLD_DIGIT_W
        add     ecx, GOLD_TXT_X + GOLD_DIGIT_W/2
        cmp     ecx, GOLD_TXT_MINX
        jge     @f
        mov     ecx, GOLD_TXT_MINX
    @@: stdcall cursor_to, ecx, GOLD_TXT_Y
        mov     [m_snap], 0
        ret

; ui_gold: every UI tick while the dialog is open
ui_gold:
        push    esi
        mov     esi, [m_nav_dir]                ; before: a new direction or a repeat?
        call    nav_dir_edge
        cmp     eax, -1
        je      .btn
        cmp     eax, esi
        je      .rep
        mov     ecx, [m_now]
        mov     [m_gd_hold_t], ecx
        jmp     .dir
  .rep: mov     ecx, [m_now]                    ; held: faster repeats
        sub     ecx, [m_gd_hold_t]
        mov     edx, [m_now]
        cmp     ecx, GOLD_FAST2_MS
        jb      @f
        add     edx, GOLD_FAST2_REP
        mov     [m_nav_next], edx
        jmp     .dir
    @@: cmp     ecx, GOLD_FAST1_MS
        jb      .dir
        add     edx, GOLD_FAST1_REP
        mov     [m_nav_next], edx
  .dir: push    eax
        call    gd_read                         ; the game's value now (keyboard edits count)
        pop     eax
        mov     ecx, [m_gd_step]
        mov     edx, [gd_pow10+ecx*4]
        cmp     eax, 1
        je      .right
        cmp     eax, 3
        je      .left
        mov     ecx, [m_gd_val]
        test    eax, eax
        jnz     .down
        add     ecx, edx                        ; Up: + step, at most the max
        jc      .max
        cmp     ecx, [m_gd_max]
        jbe     .setu
  .max: mov     ecx, [m_gd_max]
  .setu:
        mov     edx, sz_gd_up
        jmp     .set
  .down:
        cmp     edx, ecx                        ; Down: - step, at least 0 (the game's rule)
        jbe     @f
        mov     edx, ecx
    @@: sub     ecx, edx
        mov     edx, sz_gd_down
  .set: push    edx
        stdcall gd_set, ecx
        pop     edx
        mov     ecx, [m_gd_step]
        stdcall ev, fmt_ev_gd_set, edx, [m_gd_val], [m_gd_max], [gd_pow10+ecx*4], 0, 0
        call    gd_point
        jmp     .btn
  .left:
        cmp     ecx, GOLD_STEP_MAX
        jae     .stepped
        mov     eax, [gd_pow10+ecx*4+4]
        cmp     eax, [m_gd_max]                 ; not above the max
        ja      .stepped
        inc     [m_gd_step]
        jmp     .stepped
  .right:
        test    ecx, ecx
        jz      .stepped
        dec     [m_gd_step]
  .stepped:
        mov     ecx, [m_gd_step]
        stdcall ev, fmt_ev_gd_step, [gd_pow10+ecx*4], [m_gd_val], 0, 0, 0, 0
        call    gd_point
  .btn: test    [m_pressed], BTN_X or BTN_Y
        jz      .ab
        call    gd_read
        mov     ecx, [m_gd_max]
        mov     edx, sz_gd_all
        test    [m_pressed], BTN_Y
        jnz     @f
        shr     ecx, 1
        mov     edx, sz_gd_half
    @@: push    edx
        stdcall gd_set, ecx
        pop     edx
        mov     ecx, [m_gd_step]
        stdcall ev, fmt_ev_gd_set, edx, [m_gd_val], [m_gd_max], [gd_pow10+ecx*4], 0, 0
        call    gd_point
  .ab:  test    [m_pressed], BTN_A
        jz      .b
        mov     [m_gd_how], sz_gd_a
        stdcall cursor_to, GOLD_OK_X, GOLD_OK_Y
        stdcall click, 0, 0
        jmp     .ret
  .b:   test    [m_pressed], BTN_B
        jz      .ret
        mov     [m_gd_how], sz_gd_b
        stdcall cursor_to, GOLD_CANCEL_X, GOLD_CANCEL_Y
        stdcall click, 0, 0
  .ret: pop     esi
        ret

; enter_allowed (ebx = D2Client): -> eax = 1 if A may send Enter in the Esc /
; NPC menu now. In game, Enter is hotkey command 05h = open the chat box (+3BC10),
; and command 05h passes the trade gate. After an NPC-menu choice the game blocks
; it for only 100 ms (+BE2E0 sets [+FAD50] = now+100, +3BC85 checks it); during
; the hand-over to the shop (menu gone, slot 08 still set, slot 0C not yet) a
; turbo A's next Enter would open the chat box over the shop. So: no Enter while
; the chat box is open, and at most one per ENTER_GAP_MS (and repeat_min_ms).
; gate_watch closes a chat box that still opens within ENTER_GUARD_MS.
enter_allowed:
pv      cmp     dword [ebx+D2C_UITABLE+UI_CHAT*4], 0
        jne     .no
        cmp     [m_enter_armed], 0
        je      .ok
        mov     eax, [m_now]
        sub     eax, [m_enter_t]
        cmp     eax, ENTER_GAP_MS
        jb      .gap
        cmp     eax, [cfg_repmin]
        jb      .gap
  .ok:  mov     eax, [m_now]
        mov     [m_enter_t], eax
        mov     [m_enter_armed], 1
        mov     eax, 1
        ret
  .gap: stdcall ev, fmt_ev_enter_gap, eax, 0, 0, 0, 0, 0
  .no:  xor     eax, eax
        ret

; ui_turbo_filter: A / X / Y / B presses in UI mode closer than
; repeat_min_ms ([UI] in d2pad.ini) to the last ACCEPTED press of the same button
; are dropped (8BitDo turbo = 10-20 edges a second). 0 = off.
ui_turbo_filter:
        cmp     [cfg_repmin], 0
        je      .ret
        push    esi
        xor     esi, esi
  .l:   mov     eax, [ui_rep_btns+esi*4]
        test    [m_pressed], eax
        jz      .n
        mov     edx, [m_now]
        sub     edx, [m_rep_t+esi*4]
        cmp     edx, [cfg_repmin]
        jae     .ok
        not     eax
        and     [m_pressed], eax
        inc     [g_turbo_drops]
        mov     eax, fmt_ev_turbo1              ; first one per panel session: normal level
        cmp     [m_turbo_logged], 0
        je      @f
        mov     eax, fmt_ev_turbo
    @@: mov     [m_turbo_logged], 1
        stdcall ev, eax, [ui_rep_names+esi*4], edx, [cfg_repmin], 0, 0, 0
        jmp     .n
  .ok:  mov     eax, [m_now]
        mov     [m_rep_t+esi*4], eax
  .n:   inc     esi
        cmp     esi, 4
        jb      .l
        pop     esi
  .ret: ret

; ---------------------------------------------------------------------------
; click pacing: in the NPC shop (0C), trade (17), stash (19) and cube (1A)
; only ONE click action (A / X / Y) is in flight. After a click, further clicks
; are held until the game shows a result: the cursor item changed, the gold
; changed, or - shop / trade - the trade state [+11BC34] went busy (not 0..4)
; and came back; a click that started nothing is free again after CP_QUIET_MS.
; No click is ever sent while the shop's trade state is busy (its own left-click
; handler +9BED0 ignores those, its Esc handler +972D0 too). No answer within
; CP_TIMEOUT_MS: logged, clicks allowed again.
cp_panels:      ; -> eax = 1 NPC shop, 2 stash/cube/anvil/player trade, 0 none (ebx = D2Client)
        mov     eax, 1                          ; (the player trade window keeps the
pv      cmp     dword [ebx+D2C_UITABLE+0Ch*4], 0 ; trade state at 11 the whole time, so
        jne     .r                              ; the shop's 'busy' rule cannot apply)
        inc     eax
pv      cmp     dword [ebx+D2C_UITABLE+17h*4], 0
        jne     .r
pv      cmp     dword [ebx+D2C_UITABLE+19h*4], 0
        jne     .r
pv      cmp     dword [ebx+D2C_UITABLE+1Ah*4], 0
        jne     .r
pv      cmp     dword [ebx+D2C_UITABLE+0Eh*4], 0
        jne     .r
        xor     eax, eax
  .r:   ret

click_pace_tick:
        cmp     [m_sp_busy], 0
        je      .ret
        mov     eax, [m_now]
        sub     eax, [m_sp_t]
        mov     [m_sp_age], eax
        call    cp_panels
        test    eax, eax
        jz      .free                           ; panel closed: nothing to wait for
        cmp     eax, 1
        jne     .idle
pv      mov     ecx, [ebx+D2C_TRADE_STATE]
        cmp     ecx, 4
        jbe     .idle
        mov     [m_sp_seen], 1                  ; a transaction is running
        cmp     ecx, TRADE_PROMPT               ; 5 = the Yes/No prompt waits for
        jne     .tmo                            ; the PLAYER: no timeout while it is open
        mov     eax, [m_now]
        mov     [m_sp_t], eax
        ret
  .idle:
        cmp     [m_sp_seen], 0
        jne     .done
pv      mov     edx, [ebx+D2C_CURSORITEM]
        cmp     edx, [m_sp_ci]
        jne     .done
        mov     edx, [g_gold]
        cmp     edx, [m_sp_gold]
        jne     .done
        cmp     [m_sp_age], CP_QUIET_MS
        jae     .free
  .tmo: cmp     [m_sp_age], CP_TIMEOUT_MS
        jb      .ret
        mov     [m_sp_busy], 0
pv      stdcall ev, fmt_ev_cp_tmo, [m_sp_age], [ebx+D2C_TRADE_STATE], [m_sp_gold], [g_gold], [ebx+D2C_CURSORITEM], 0
        ret
  .done:
pv      stdcall ev, fmt_ev_cp_done, [m_sp_age], [ebx+D2C_TRADE_STATE], [m_sp_gold], [g_gold], [ebx+D2C_CURSORITEM], 0
  .free:
        mov     [m_sp_busy], 0
  .ret: ret

; click_pace_gate (ebx = D2Client, esi = pressed): drops A / X / Y while a click
; is in flight or the shop is busy; else arms the wait (click_pace_start after
; the clicks, end of ui_buttons).
click_pace_gate:
        mov     [m_sp_arm], 0
        test    esi, BTN_A or BTN_X or BTN_Y
        jz      .r
        call    cp_panels
        test    eax, eax
        jz      .r
        cmp     [m_sp_busy], 0
        jne     .hold
        cmp     eax, 1
        jne     .go
pv      cmp     dword [ebx+D2C_TRADE_STATE], 4
        ja      .hold
  .go:  mov     [m_sp_arm], 1
  .r:   ret
  .hold:
        and     esi, not (BTN_A or BTN_X or BTN_Y)
        and     [m_pressed], not (BTN_A or BTN_X or BTN_Y)
        inc     [g_cp_held]
        mov     eax, [m_now]
        sub     eax, [m_sp_t]
        mov     ecx, fmt_ev_cp_hold1            ; first one per panel session: normal level
        cmp     [m_sp_logged], 0
        je      @f
        mov     ecx, fmt_ev_cp_hold
    @@: mov     [m_sp_logged], 1
pv      stdcall ev, ecx, eax, [ebx+D2C_TRADE_STATE], [m_sp_busy], 0, 0, 0
        ret

click_pace_start:
        cmp     [m_sp_arm], 0
        je      .r
        mov     [m_sp_arm], 0
        mov     [m_sp_busy], 1
        mov     [m_sp_seen], 0
        mov     eax, [m_now]
        mov     [m_sp_t], eax
pv      mov     eax, [ebx+D2C_CURSORITEM]       ; NB: sampled AFTER the click; a
        mov     [m_sp_ci], eax                  ; synchronous pick-up is already in it
        mov     eax, [g_gold]                   ; gold of this tick (before the click)
        mov     [m_sp_gold], eax
pv      mov     eax, [ebx+D2C_TRADE_STATE]
        cmp     eax, 4
        jbe     @f
        mov     [m_sp_seen], 1                  ; the click started a transaction
    @@: pv stdcall ev, fmt_ev_cp_start, [ebx+D2C_TRADE_STATE], [m_sp_ci], [m_sp_gold], 0, 0, 0
  .r:   ret

; proc key_hold(vk, ms): key down now, key up after ms (key_hold_tick, every tick
; in game and at the menu). A new hold first releases the previous one.
proc key_hold vk, ms
        call    key_hold_release
        mov     eax, [vk]
        mov     [kh_vk], eax
        mov     eax, [m_now]
        add     eax, [ms]
        mov     [kh_t], eax
        stdcall vkey, [vk], 1
        ret
endp
key_hold_tick:
        cmp     [kh_vk], 0
        je      .ret
        mov     eax, [m_now]
        cmp     eax, [kh_t]
        js      .ret
        call    key_hold_release
  .ret: ret
key_hold_release:
        mov     eax, [kh_vk]
        test    eax, eax
        jz      .ret
        mov     [kh_vk], 0
        stdcall vkey, eax, 0
  .ret: ret

; ---------------------------------------------------------------------------
; ui_cursor_item: track the item on the cursor; remember where it was picked
; up (so B can put it back) and its size (placement hover point).
; The game also keeps a Tome / Scroll of Identify in the cursor item while its
; identify cursor is up (right click on it): cursor mode >= CURMODE_USE, and
; DrawCursor then draws the identify cursor instead of the item. That item is
; not HELD: m_ci stays 0 (targets are hovered at their centre, A identifies the
; item under the cursor), m_ciu has it.
ui_cursor_item:
pv      mov     eax, [ebx+D2C_CURSORITEM]
        test    eax, eax
        jz      .held
pv      cmp     dword [ebx+D2C_CURSORMODE], CURMODE_USE
        jl      .held
        cmp     eax, [m_ciu]                    ; 'use on an item' mode (identify)
        je      .use0
        mov     [m_ciu], eax
        push    eax
pv      stdcall ev, fmt_ev_ciuse, eax, [eax+UNIT_TXT], [ebx+D2C_CURSORMODE], 0, 0, 0
        pop     eax
  .use0:
        xor     eax, eax
        jmp     .eff
  .held:
        cmp     [m_ciu], 0
        je      .eff
        push    eax
        stdcall ev, fmt_ev_ciuse_end, [m_ciu], 0, 0, 0, 0, 0
        pop     eax
        mov     [m_ciu], 0
  .eff:
        mov     [m_ci], eax
        cmp     eax, [m_ci_prev]
        je      .ret
        mov     ecx, [m_ci_prev]
        mov     [m_ci_prev], eax
        mov     [m_ci_was], ecx                 ; (item_dims clobbers ecx)
        mov     [m_ci_w], 1
        mov     [m_ci_h], 1
        test    eax, eax
        jz      .none
        stdcall item_dims, eax
        mov     [m_ci_w], eax
        mov     [m_ci_h], edx
        ; picked up from an empty cursor right after our own click: origin known
        mov     [m_origin_ok], 0
        cmp     [m_ci_was], 0
        jne     .log
        mov     eax, [m_now]
        sub     eax, [m_click_time]
        cmp     eax, 1500
        ja      .log
        mov     eax, [m_click_x]
        mov     [m_origin_x], eax
        mov     eax, [m_click_y]
        mov     [m_origin_y], eax
        mov     [m_origin_ok], 1
        ; the item's own target (last tick's list) gives its cells: put it back at
        ; their centre, not at the click point - a 2-wide item clicked left of its
        ; centre went back one column to the left and swapped with the item there
        push    esi
        mov     eax, [m_ci]
        xor     ecx, ecx
  .ot:  cmp     ecx, [tg_n]
        jae     .otx
        mov     esi, ecx
        shl     esi, 5
        add     esi, tg_buf
        cmp     [esi+28], eax
        jne     .otn
        mov     edx, [esi]
        add     edx, [esi+8]
        sar     edx, 1
        mov     [m_origin_x], edx
        mov     edx, [esi+4]
        add     edx, [esi+12]
        sar     edx, 1
        mov     [m_origin_y], edx
        jmp     .otx
  .otn: inc     ecx
        jmp     .ot
  .otx: pop     esi
  .log: mov     eax, [m_ci]
        stdcall ev, fmt_ev_ci, eax, [eax+UNIT_TXT], [m_ci_w], [m_ci_h], [m_origin_ok], 0
        ret
  .none:
        cmp     ecx, -1
        je      .none2
pv      cmp     dword [ebx+D2C_UITABLE+0Eh*4], 0 ; anvil: an item put on it is remembered
        je      .none2                          ; with where it came from (anvil_b)
        cmp     [m_anv_ph], 0
        jne     .none2                          ; (our own return, not a placement)
        push    ecx                             ; only a click on the anvil's box
        mov     ecx, [m_click_x]                ; places it there (not a return to
        cmp     ecx, ANVIL_BOX_X0               ; the inventory with the window open)
        jl      .notbox
        cmp     ecx, ANVIL_BOX_X1
        jg      .notbox
        mov     ecx, [m_click_y]
        cmp     ecx, ANVIL_BOX_Y0
        jl      .notbox
        cmp     ecx, ANVIL_BOX_Y1
        jg      .notbox
        pop     ecx
        mov     [m_anv_item], ecx
        push    ecx edi                         ; the next step is OK: the cursor goes there
        mov     edi, ANVIL_LBL_OK
        call    snap_label
        pop     edi ecx
        mov     eax, [m_origin_ok]
        mov     [m_anv_ok], eax
        mov     eax, [m_origin_x]
        mov     [m_anv_ox], eax
        mov     eax, [m_origin_y]
        mov     [m_anv_oy], eax
        jmp     .none2
  .notbox:
        pop     ecx
  .none2:
        mov     [m_origin_ok], 0
        cmp     ecx, -1
        je      .ret
        stdcall ev, fmt_ev_ci_none, ecx, 0, 0, 0, 0, 0
  .ret: ret

; item_dims(item) -> eax = width, edx = height (cells), via D2Common #10114
proc item_dims uses ebx, item
        mov     [m_dim_w], 1
        mov     [m_dim_h], 1
        cmp     [pGetItemDims], 0
        jne     .have
        gm_module sz_d2common
        test    eax, eax
        jz      .out
        gm_func eax, ORD_GETITEMDIMS
        mov     [pGetItemDims], eax
        test    eax, eax
        jz      .out
  .have:
        stdcall [pGetItemDims], [item], m_dim_w, m_dim_h, sz_d2pad_file, 1
        movzx   eax, byte [m_dim_w]
        movzx   edx, byte [m_dim_h]
        cmp     eax, 1
        jae     @f
        mov     eax, 1
    @@: cmp     edx, 1
        jae     @f
        mov     edx, 1
    @@: ret
  .out: mov     eax, 1
        mov     edx, 1
        ret
endp

; ---------------------------------------------------------------------------
; build_targets: rebuild tg_buf from the open panels.
build_targets:
        push    ebx esi edi ebp
        mov     ebx, [m_base]
        mov     [tg_n], 0
        mov     edi, tg_lay
        xor     eax, eax
        mov     ecx, TG_GRIDS
        rep     stosd
        mov     [m_tg_ngrid], eax
        mov     [m_tg_nitem], eax
        mov     ecx, [m_item_dump]
        mov     [m_item_dump_now], ecx
        mov     [m_item_dump], eax
        mov     [m_tg_ncomp], eax
        mov     [m_tg_nfixed], eax
        ; grids (+ their items) for the open panels. The inventory is also on
        ; screen (UI slot 1 stays 0) with the stash, cube, vendor, trade, and the
        ; anvil (Charsi's Imbue / Larzuk's Add Sockets).
pv      mov     eax, [ebx+D2C_UITABLE+01h*4]
pv      or      eax, [ebx+D2C_UITABLE+0Eh*4]
pv      or      eax, [ebx+D2C_UITABLE+19h*4]
pv      or      eax, [ebx+D2C_UITABLE+1Ah*4]
pv      or      eax, [ebx+D2C_UITABLE+0Ch*4]
pv      or      eax, [ebx+D2C_UITABLE+17h*4]
        jz      @f
pv      lea     eax, [ebx+D2C_INV_GRID]
        stdcall add_grid, TG_INV, eax, 0
        mov     esi, inv_comp_rvas
        mov     edi, TG_EQUIP
        call    add_comps
    @@: pv cmp     dword [ebx+D2C_UITABLE+19h*4], 0
        je      .nostash
pv      lea     eax, [ebx+D2C_BIGBANK_GRID]
pv      cmp     dword [ebx+D2C_EXPANSION], 0
        jne     @f
pv      lea     eax, [ebx+D2C_BANK_GRID]
    @@: stdcall add_grid, TG_STASH, eax, 4
  .nostash:
pv      cmp     dword [ebx+D2C_UITABLE+1Ah*4], 0
        je      @f
pv      lea     eax, [ebx+D2C_CUBE_GRID]
        stdcall add_grid, TG_CUBE, eax, 3
    @@: pv cmp     dword [ebx+D2C_UITABLE+0Ch*4], 0
        je      @f
pv      lea     eax, [ebx+D2C_STORE_GRID]
        stdcall add_grid, TG_STORE, eax, -2      ; -2: the vendor's items on the current tab
    @@: pv cmp     dword [ebx+D2C_UITABLE+17h*4], 0 ; player trade: our own offer grid
        je      @f                              ; (the stash's group; they never show
        call    trade_layout                    ; together). The other side's grid is
        test    eax, eax                        ; only a view: no targets
        jz      @f
        stdcall add_grid, TG_STASH, eax, ITEMPAGE_TRADE
    @@: pv cmp     dword [ebx+D2C_UITABLE+24h*4], 0
        je      @f
        mov     esi, merc_comp_rvas
        mov     edi, TG_MERC
        call    add_comps
    @@: call    add_fixed
        call    add_skill_icons
        call    add_belt                        ; every belt row (belts.txt)
        call    add_stat_buttons                ; character screen '+' buttons
        call    add_picker_icons                ; the mini skill list (slot 03)
        call    belt_overlap_filter             ; the pop-up covers the panel
        ; dev: dump the list when it changes shape (D2PAD_UIDUMP=1)
        mov     eax, [tg_n]
        cmp     eax, [m_tg_n_logged]
        je      .ret
        mov     [m_tg_n_logged], eax
        mov     [m_item_dump], 1               ; dev: dump the items on the next pass
        stdcall ev, fmt_ev_targets, eax, [m_tg_ngrid], [m_tg_nitem], [m_tg_ncomp], [m_tg_nfixed], 0
        call    log_rects
if DEV
        cmp     [ui_dump], 0
        je      .ret
        call    dump_targets
end if
  .ret: pop     ebp edi esi ebx
        ret

; add_target: eax=x0 ecx=y0 edx=x1 esi=y1 edi=label, [m_at_item]=item. Keeps all regs.
add_target:
        push    ebx
        mov     ebx, [tg_n]
        cmp     ebx, MAX_TARGETS
        jae     .full
        shl     ebx, 5
        add     ebx, tg_buf
        mov     [ebx], eax
        mov     [ebx+4], ecx
        mov     [ebx+8], edx
        mov     [ebx+12], esi
        push    eax
        add     eax, edx
        sar     eax, 1
        mov     [ebx+16], eax
        mov     eax, ecx
        add     eax, esi
        sar     eax, 1
        mov     [ebx+20], eax
        pop     eax
        mov     [ebx+24], edi
        push    eax
        mov     eax, [m_at_item]
        mov     [ebx+28], eax
        pop     eax
        inc     [tg_n]
  .full:
        pop     ebx
        ret

; add_grid(group, layout, storage loc or -1): items first (one target each,
; covering their cells), then every free cell.
proc add_grid uses ebx esi edi, group, layout, loc
        mov     esi, [layout]
        movzx   eax, byte [esi+LAY_COLS]
        movzx   ecx, byte [esi+LAY_ROWS]
        movzx   edx, byte [esi+LAY_CW]
        dec     eax
        cmp     eax, 15
        ja      .bad
        dec     ecx
        cmp     ecx, 15
        ja      .bad
        cmp     edx, 8
        jb      .bad
        movzx   edx, byte [esi+LAY_CH]
        cmp     edx, 8
        jb      .bad
        mov     eax, [group]
        mov     [tg_lay+eax*4], esi
        ; dump the layout once per panel opening
        cmp     [m_lay_logged+eax*4], esi
        je      @f
        mov     [m_lay_logged+eax*4], esi
        movzx   ecx, byte [esi+LAY_COLS]
        movzx   edx, byte [esi+LAY_ROWS]
        shl     edx, 8
        or      ecx, edx
        movzx   edx, byte [esi+LAY_CW]
        movzx   edi, byte [esi+LAY_CH]
        shl     edi, 8
        or      edx, edi
        mov     edi, esi
        sub     edi, [m_base]
        stdcall ev, fmt_ev_layout, eax, edi, ecx, [esi+LAY_LEFT], [esi+LAY_TOP], edx
    @@: ; occupancy map for this group
        mov     edi, [group]
        shl     edi, 8
        add     edi, tg_occ
        push    edi
        xor     eax, eax
        mov     ecx, 256/4
        rep     stosd
        pop     edi
        cmp     [loc], -1
        je      .cells
        ; --- items of the player in this storage page, or of the vendor on its
        ; current tab (D2Client+11BC48, byte 0..3 = ItemData page)
        mov     eax, [m_player]
        cmp     [loc], -2
        jne     .owner
        call    find_trade_npc
        test    eax, eax
        jz      .cells
        mov     ecx, [m_base]
pv      movzx   ecx, byte [ecx+D2C_STORE_TAB]
        mov     [loc], ecx
  .owner:
        mov     eax, [eax+UNIT_INVENTORY]
        test    eax, eax
        jz      .cells
        mov     ebx, [eax+INV_FIRSTITEM]
        xor     eax, eax
        mov     [m_ag_guard], eax
  .item:
        test    ebx, ebx
        jz      .cells
        inc     [m_ag_guard]
        cmp     [m_ag_guard], 400
        ja      .cells
        cmp     dword [ebx+UNIT_TYPE], 4
        jne     .inext
        mov     eax, [ebx+UNIT_DATA]
        test    eax, eax
        jz      .cells
        cmp     byte [eax+ITEMDATA_NODE], 1
        jne     .inext
        movzx   ecx, byte [eax+ITEMDATA_LOC]
        cmp     ecx, [loc]
        jne     .inext
        mov     eax, [ebx+UNIT_PPATH]
        test    eax, eax
        jz      .inext
        mov     ecx, [eax+ITEMPATH_X]
        mov     edx, [eax+ITEMPATH_Y]
        mov     [m_ag_x], ecx
        mov     [m_ag_y], edx
        stdcall item_dims, ebx
        mov     [m_ag_w], eax
        mov     [m_ag_h], edx
if DEV
        cmp     [ui_dump], 0
        je      @f
        cmp     [m_item_dump_now], 0           ; once after each list change (D2PAD_UIDUMP=1)
        je      @f
        mov     eax, [ebx+UNIT_DATA]
        movzx   ecx, byte [eax+ITEMDATA_LOC]
        movzx   edx, byte [eax+ITEMDATA_NODE]
        shl     edx, 8
        or      ecx, edx
        mov     edx, [m_ag_w]
        shl     edx, 8
        or      edx, [m_ag_h]
        stdcall ev, fmt_ev_itemdump, [group], [ebx+UNIT_TXT], ecx, [m_ag_x], [m_ag_y], edx
    @@:
end if
        ; bounds
        mov     eax, [m_ag_x]
        add     eax, [m_ag_w]
        movzx   ecx, byte [esi+LAY_COLS]
        cmp     eax, ecx
        ja      .inext
        mov     eax, [m_ag_y]
        add     eax, [m_ag_h]
        movzx   ecx, byte [esi+LAY_ROWS]
        cmp     eax, ecx
        ja      .inext
        ; mark cells
        mov     edx, [m_ag_y]
  .mr:  mov     ecx, [m_ag_x]
  .mc:  mov     eax, edx
        shl     eax, 4
        add     eax, ecx
        mov     byte [edi+eax], 1
        inc     ecx
        mov     eax, [m_ag_x]
        add     eax, [m_ag_w]
        cmp     ecx, eax
        jb      .mc
        inc     edx
        mov     eax, [m_ag_y]
        add     eax, [m_ag_h]
        cmp     edx, eax
        jb      .mr
        ; target = the cells it covers
        mov     [m_at_item], ebx
        push    esi edi
        movzx   ecx, byte [esi+LAY_CW]
        mov     eax, [m_ag_x]
        imul    eax, ecx
        add     eax, [esi+LAY_LEFT]
        mov     edx, [m_ag_w]
        imul    edx, ecx
        add     edx, eax
        movzx   ecx, byte [esi+LAY_CH]
        mov     edi, [m_ag_y]
        imul    edi, ecx
        add     edi, [esi+LAY_TOP]
        push    edi
        mov     edi, [m_ag_h]
        imul    edi, ecx
        pop     ecx
        add     edi, ecx
        mov     esi, edi                        ; y1
        mov     edi, [group]
        shl     edi, 24
        mov     ebx, [m_ag_x]
        shl     ebx, 16
        or      edi, ebx
        mov     ebx, [m_ag_y]
        shl     ebx, 8
        or      edi, ebx
        or      edi, TGF_ITEM
        call    add_target
        mov     ebx, [m_at_item]
        pop     edi esi
        inc     [m_tg_nitem]
  .inext:
        mov     eax, [ebx+UNIT_DATA]
        test    eax, eax
        jz      .cells
        mov     ebx, [eax+ITEMDATA_NEXT]
        jmp     .item
  .cells:
        mov     [m_at_item], 0
        xor     edx, edx                        ; row
  .row: xor     ecx, ecx                        ; col
  .col: mov     eax, edx
        shl     eax, 4
        add     eax, ecx
        cmp     byte [edi+eax], 0
        jne     .cnext
        push    ecx edx esi edi
        movzx   ebx, byte [esi+LAY_CW]
        mov     eax, ecx
        imul    eax, ebx
        add     eax, [esi+LAY_LEFT]
        push    eax
        add     eax, ebx
        mov     [m_ag_x1], eax
        movzx   ebx, byte [esi+LAY_CH]
        mov     eax, edx
        imul    eax, ebx
        add     eax, [esi+LAY_TOP]
        mov     [m_ag_y0], eax
        add     eax, ebx
        mov     esi, eax                        ; y1
        mov     edi, [group]
        shl     edi, 24
        shl     ecx, 16
        or      edi, ecx
        shl     edx, 8
        or      edi, edx
        pop     eax                             ; x0
        mov     ecx, [m_ag_y0]
        mov     edx, [m_ag_x1]
        call    add_target
        pop     edi esi edx ecx
        inc     [m_tg_ngrid]
  .cnext:
        inc     ecx
        movzx   eax, byte [esi+LAY_COLS]
        cmp     ecx, eax
        jb      .col
        inc     edx
        movzx   eax, byte [esi+LAY_ROWS]
        cmp     edx, eax
        jb      .row
        ret
  .bad: ret
endp

; add_comps: esi = table of 10 RVAs (body-slot rects {l,r,t,b,w,h}), edi = group
add_comps:
        push    ebp
        cmp     [m_lay_logged+edi*4-4*TG_EQUIP+4*TG_GRIDS], 0
        jne     .nolog
        mov     [m_lay_logged+edi*4-4*TG_EQUIP+4*TG_GRIDS], 1
        xor     ebp, ebp
  .lg:  mov     eax, [esi+ebp*4]
        add     eax, ebx
        movzx   ecx, byte [eax+COMP_W]
        movzx   edx, byte [eax+COMP_H]
        shl     edx, 8
        or      ecx, edx
        push    eax
        stdcall ev, fmt_ev_comp, edi, ebp, [eax+RECT_L], [eax+RECT_R], [eax+RECT_T], [eax+RECT_B]
        pop     eax
        inc     ebp
        cmp     ebp, 10
        jb      .lg
  .nolog:
        xor     ebp, ebp
  .c:   mov     eax, [esi+ebp*4]
        add     eax, ebx
        mov     edx, [eax+RECT_R]
        mov     ecx, [eax+RECT_L]
        cmp     edx, ecx
        jle     .n                              ; unused slot
        push    esi edi
        mov     [m_at_item], 0
        mov     esi, [eax+RECT_B]
        mov     ecx, [eax+RECT_T]
        mov     eax, [eax+RECT_L]
        shl     edi, 24
        push    ebp
        shl     ebp, 16
        or      edi, ebp
        pop     ebp
        call    add_target
        pop     edi esi
        inc     [m_tg_ncomp]
  .n:   inc     ebp
        cmp     ebp, 10
        jb      .c
        pop     ebp
        ret

; add_fixed: buttons/tabs/list entries from ui_fixed, relative to an anchor:
;   0 = right panel (player InvRect left/top), 1 = left panel (Big Bank InvRect
;   left/top), 2 = screen centre top, 3 = HUD bottom centre, 4 = screen pixels (the anvil window).
; Entry: db uislot, anchor, tabgroup, index / dw x0, y0, x1, y1 (12 bytes)
add_fixed:
        push    esi edi ebp
        mov     esi, ui_fixed
  .e:   movzx   eax, byte [esi]
        cmp     eax, 0FFh
        je      .done
pv      cmp     dword [ebx+D2C_UITABLE+eax*4], 0
        je      .n
        movzx   eax, byte [esi+1]
        call    anchor_xy                       ; eax/edx = origin
        mov     [m_ag_x], eax
        mov     [m_ag_y], edx
        movsx   eax, word [esi+4]
        add     eax, [m_ag_x]
        movsx   ecx, word [esi+6]
        add     ecx, [m_ag_y]
        movsx   edx, word [esi+8]
        add     edx, [m_ag_x]
        push    esi
        movzx   edi, byte [esi+2]               ; tab group
        shl     edi, 16
        movzx   ebp, byte [esi+3]               ; index
        shl     ebp, 8
        or      edi, ebp
        movzx   ebp, byte [esi]                 ; ui slot in the low byte
        or      edi, ebp
        or      edi, TG_FIXED shl 24
        movsx   esi, word [esi+10]
        add     esi, [m_ag_y]
        mov     [m_at_item], 0
        call    add_target
        pop     esi
        inc     [m_tg_nfixed]
  .n:   add     esi, 12
        jmp     .e
  .done:
        pop     ebp edi esi
        ret

; inv_origin -> eax, edx = the right panel origin: the player InvRect (l, t)
; from D2Client's layout cache. The cache (+408C0) is only filled once a
; panel that uses it has been shown - a waypoint opened before the inventory
; read 0 and put every waypoint target at x - 320 (off screen). Empty cache:
; the same origin from the screen size, which is what inventory.txt holds
; (640x480: 320,0; 800x600: 400,60 - hi-res records).
inv_origin:
pv      mov     eax, [ebx+D2C_INV_RECT+RECT_L]
pv      mov     edx, [ebx+D2C_INV_RECT+RECT_T]
pv      cmp     [ebx+D2C_INV_RECT+RECT_R], eax  ; valid rect: r > l
        jg      .ret
pv      mov     eax, [ebx+D2C_SCREEN_W]
        shr     eax, 1
pv      mov     edx, [ebx+D2C_SCREEN_H]
        sub     edx, 480
        sar     edx, 1
  .ret: ret

; anchor_xy: eax = anchor id -> eax = x, edx = y
anchor_xy:
        cmp     eax, 4                          ; 4 = screen pixels (the anvil window)
        jne     @f
        xor     eax, eax
        xor     edx, edx
        ret
    @@: cmp     eax, 1
        je      .left
        cmp     eax, 2
        je      .ctop
        cmp     eax, 3
        je      .hud
        jmp     inv_origin
  .left:
        call    inv_origin
        sub     eax, 320
        ret
  .ctop:
pv      mov     eax, [ebx+D2C_SCREEN_W]
        shr     eax, 1
        xor     edx, edx
        ret
  .hud: pv mov     eax, [ebx+D2C_SCREEN_W]
        shr     eax, 1
pv      mov     edx, [ebx+D2C_SCREEN_H]
        ret

; add_skill_icons: skill tree (UI slot 4) icons of the shown page, from data:
; class skills (D2Common #11120 count / #10044 id), SkillsTxt -> SkillDesc
; (D2Client +17F0: page +2, row +3, column +4), placed with the game's own
; formula (+27C50 / +27CA0): left = ScreenW - [+11B9A0] - colOff[col],
; bottom = ScreenH + [+11B9A4] - rowOff[row], 48 x 48 pixels.
add_skill_icons:
pv      cmp     dword [ebx+D2C_UITABLE+04h*4], 0
        je      .ret
        push    esi edi ebp
        cmp     [pClassSkillCount], 0
        jne     @f
        gm_module sz_d2common
        test    eax, eax
        jz      .done
        mov     esi, eax
        gm_func esi, ORD_CLASSSKILLCOUNT
        mov     [pClassSkillCount], eax
        gm_func esi, ORD_CLASSSKILLID
        mov     [pClassSkillId], eax
        test    eax, eax
        jz      .done
        cmp     [pClassSkillCount], 0
        je      .done
    @@: mov     eax, [m_player]
        mov     eax, [eax+UNIT_TXT]
        mov     [m_sk_class], eax
        stdcall [pClassSkillCount], eax
        cmp     eax, 64
        jbe     @f
        mov     eax, 64
    @@: mov     [m_sk_n], eax
        xor     esi, esi
  .s:   cmp     esi, [m_sk_n]
        jae     .done
        stdcall [pClassSkillId], [m_sk_class], esi
        test    eax, eax
        js      .n
        mov     [m_sk_id], eax
        gc_skilldesc ebx                        ; eax = SkillDesc* or 0
        test    eax, eax
        jz      .n
        movzx   ecx, byte [eax+SKD_PAGE]        ; page
pv      cmp     ecx, [ebx+D2C_SKILLPAGE]
        jne     .n
        movzx   edx, byte [eax+SKD_ROW]         ; row 1..6
        movzx   edi, byte [eax+SKD_COL]         ; column 1..3
        dec     edx
        cmp     edx, 5
        ja      .n
        dec     edi
        cmp     edi, 2
        ja      .n
        push    esi
pv      mov     eax, [ebx+D2C_SCREEN_W]
pv      sub     eax, [ebx+D2C_PANELOFF_X]
        sub     eax, [skill_col_off+edi*4]      ; x0
pv      mov     esi, [ebx+D2C_SCREEN_H]
pv      add     esi, [ebx+D2C_PANELOFF_Y]
        sub     esi, [skill_row_off+edx*4]      ; y1 (bottom)
        lea     ecx, [esi-48]                   ; y0
        push    edx
        lea     edx, [eax+48]                   ; x1
pv      mov     ebp, [ebx+D2C_SKILLPAGE]
        inc     edi
        shl     edi, 16
        or      edi, ebp
        pop     ebp
        inc     ebp
        shl     ebp, 8
        or      edi, ebp
        or      edi, TG_SKILL shl 24
        push    [m_sk_id]
        pop     [m_at_item]                     ; skill id (logs only)
        call    add_target
        mov     [m_at_item], 0
        pop     esi
        inc     [m_tg_nfixed]
  .n:   inc     esi
        jmp     .s
  .done:
        pop     ebp edi esi
  .ret: ret

if DEV
; dump_targets (dev)
dump_targets:
        push    esi edi
        xor     esi, esi
  .l:   cmp     esi, [tg_n]
        jae     .d
        mov     edi, esi
        shl     edi, 5
        add     edi, tg_buf
        stdcall ev, fmt_ev_tdump, esi, [edi+24], [edi], [edi+4], [edi+8], [edi+12]
        inc     esi
        cmp     esi, 120
        jb      .l
  .d:   pop     edi esi
        ret
end if

; ---------------------------------------------------------------------------
; find_label: eax = label -> eax = index or -1
find_label:
        push    ecx edx
        mov     edx, eax
        xor     ecx, ecx
  .l:   cmp     ecx, [tg_n]
        jae     .no
        mov     eax, ecx
        shl     eax, 5
        cmp     [tg_buf+eax+24], edx
        je      .yes
        inc     ecx
        jmp     .l
  .yes: mov     eax, ecx
        pop     edx ecx
        ret
  .no:  or      eax, -1
        pop     edx ecx
        ret

; hover_point: eax = target index -> eax = x, edx = y. With an item on the
; cursor, grid targets use the centre of the held item's block whose top-left
; is the target's cell (clamped into the grid) - where the game places it.
hover_point:
        push    ebx esi edi
        shl     eax, 5
        lea     esi, [tg_buf+eax]
        mov     eax, [esi+16]
        mov     edx, [esi+20]
        cmp     [m_ci], 0
        je      .ret
        mov     ecx, [esi+24]
        shr     ecx, 24
        cmp     ecx, TG_GRIDS
        jae     .ret
        mov     edi, [tg_lay+ecx*4]
        test    edi, edi
        jz      .ret
        ; col
        mov     ecx, [esi+24]
        shr     ecx, 16
        and     ecx, 0FFh
        movzx   eax, byte [edi+LAY_COLS]
        sub     eax, [m_ci_w]
        jns     @f
        xor     eax, eax
    @@: cmp     ecx, eax
        jbe     @f
        mov     ecx, eax
    @@: movzx   ebx, byte [edi+LAY_CW]
        imul    ecx, ebx
        add     ecx, [edi+LAY_LEFT]
        mov     eax, [m_ci_w]
        imul    eax, ebx
        shr     eax, 1
        add     ecx, eax
        push    ecx
        ; row
        mov     ecx, [esi+24]
        shr     ecx, 8
        and     ecx, 0FFh
        movzx   eax, byte [edi+LAY_ROWS]
        sub     eax, [m_ci_h]
        jns     @f
        xor     eax, eax
    @@: cmp     ecx, eax
        jbe     @f
        mov     ecx, eax
    @@: movzx   ebx, byte [edi+LAY_CH]
        imul    ecx, ebx
        add     ecx, [edi+LAY_TOP]
        mov     eax, [m_ci_h]
        imul    eax, ebx
        shr     eax, 1
        add     ecx, eax
        mov     edx, ecx
        pop     eax
  .ret: pop     edi esi ebx
        ret

; ---------------------------------------------------------------------------
; mouse primitives (synchronous, like vkey)
; cursor_to(x, y): WM_MOUSEMOVE at x,y (the game stores MouseX/Y itself)
proc cursor_to x, y
        mov     eax, [x]
        mov     [m_cx], eax
        mov     eax, [y]
        mov     [m_cy], eax
        stdcall mouse_msg, WM_MOUSEMOVE, 0
        mov     eax, [m_now]                    ; ui_move_echo repeats the move once
        mov     [m_echo_t], eax
        mov     [m_echo], 1
        ret
endp

; ui_move_echo: every UI-mode tick (ebx = D2Client). MOVE_ECHO_MS after a pad
; cursor move (cursor_to) the same WM_MOUSEMOVE is sent once more, at the same
; spot. The mercenary panel (UI slot 24h) picks the item for its tooltip in the
; mouse-move handler from the hover state of the frame BEFORE the move, so a
; single synthetic move showed the previously hovered item: D-pad onto the bow
; from the armour showed the armour's stats (seen in game on 1.13c, 1.13d and
; 1.14d, windowed; the tooltip state +11BC38 and its rect +E0EA8 lagged one move
; behind the cursor). A real mouse sends a stream of moves and never shows it;
; one more move after a frame has been drawn does the same. The player's own
; inventory showed the right tooltip either way; the extra move goes to the same
; position, so no panel sees a hover change and nothing is clicked.
ui_move_echo:
        cmp     [m_echo], 0
        je      .ret
        mov     eax, [m_now]
        sub     eax, [m_echo_t]
        cmp     eax, MOVE_ECHO_MS
        jb      .ret
        mov     [m_echo], 0
pv      mov     eax, [ebx+D2C_MOUSEX]           ; only while the cursor is still where
        cmp     eax, [m_cx]                     ; the pad put it (a real mouse took over
        jne     .ret                            ; otherwise and sends its own moves)
pv      mov     eax, [ebx+D2C_MOUSEY]
        cmp     eax, [m_cy]
        jne     .ret
        stdcall mouse_msg, WM_MOUSEMOVE, 0
        stdcall ev, fmt_ev_echo, [m_cx], [m_cy], 0, 0, 0, 0
  .ret: ret

; mouse_msg(msg, wparam) at m_cx, m_cy
proc mouse_msg msg, wparam
        mov     eax, [m_base]                   ; scaled window (D2DX): game -> client pixels
pv      stdcall xf_update, [eax+D2C_SCREEN_W], [eax+D2C_SCREEN_H]
        mov     eax, [m_cy]
        shl     eax, 16
        mov     ecx, [m_cx]
        and     ecx, 0FFFFh
        or      eax, ecx
        call    xf_lparam
        invoke  CallWindowProcA, [m_mouse_proc], [hwnd_game], [msg], [wparam], eax
        mov     eax, [m_base]                   ; keep our copy equal to the game's
pv      mov     ecx, [eax+D2C_MOUSEX]
        mov     [m_cx], ecx
pv      mov     ecx, [eax+D2C_MOUSEY]
        mov     [m_cy], ecx
        ret
endp

; click(button 0 = left / 1 = right, modifier vk or 0). Atomic down + up.
proc click uses ebx esi, button, modvk
        mov     eax, [m_now]
        mov     [m_click_time], eax
        mov     eax, [m_cx]
        mov     [m_click_x], eax
        mov     eax, [m_cy]
        mov     [m_click_y], eax
        xor     esi, esi                        ; extra wParam bits
        mov     eax, [modvk]
        test    eax, eax
        jz      @f
        mov     [m_ui_mod_vk], eax
        mov     byte [vk_state+eax], 1          ; hooked GetKeyState/GetAsyncKeyState see it
        mov     esi, MK_SHIFT
        cmp     eax, VK_SHIFT
        je      @f
        mov     esi, MK_CONTROL
    @@: cmp     [button], 0
        jne     .right
        mov     byte [vk_state+VK_LBUTTON], 1
        lea     eax, [esi+MK_LBUTTON]
        stdcall mouse_msg, WM_LBUTTONDOWN, eax
        mov     byte [vk_state+VK_LBUTTON], 0
        stdcall mouse_msg, WM_LBUTTONUP, esi
        jmp     .mod
  .right:
        mov     byte [vk_state+VK_RBUTTON], 1
        lea     eax, [esi+MK_RBUTTON]
        stdcall mouse_msg, WM_RBUTTONDOWN, eax
        mov     byte [vk_state+VK_RBUTTON], 0
        stdcall mouse_msg, WM_RBUTTONUP, esi
  .mod: mov     eax, [modvk]
        test    eax, eax
        jz      @f
        mov     byte [vk_state+eax], 0
        mov     [m_ui_mod_vk], 0
    @@: ret
endp

; ---------------------------------------------------------------------------
; ui_free_cursor: right stick moves the cursor freely (speed ~ deflection^2).
ui_free_cursor:
        cmp     [m_pan_active], 0               ; the stick pans the automap
        jne     .ret
        mov     eax, [pad_rstick]
        call    stick_dir
        jc      .ret
        ; reload the float position when someone else moved the cursor
        fld     [m_fcx]
        fistp   [m_tmp]
        mov     eax, [m_tmp]
        cmp     eax, [m_cx]
        jne     .reload
        fld     [m_fcy]
        fistp   [m_tmp]
        mov     eax, [m_tmp]
        cmp     eax, [m_cy]
        je      .move
  .reload:
        fild    [m_cx]
        fstp    [m_fcx]
        fild    [m_cy]
        fstp    [m_fcy]
  .move:
        fld     [f_tmag]
        fmul    st0, st0
        fimul   [i_cursor_speed]
        fadd    [f_half]                        ; >= 0.5 px per tick when out of the deadzone
        fld     st0
        fmul    [f_tx]
        fadd    [m_fcx]
        fstp    [m_fcx]
        fmul    [f_ty]
        fadd    [m_fcy]
        fstp    [m_fcy]
        ; clamp to the screen
        fldz
        fcomp   [m_fcx]
        fnstsw  ax
        sahf
        jbe     @f                              ; 0 <= x
        fldz
        fstp    [m_fcx]
    @@: fldz
        fcomp   [m_fcy]
        fnstsw  ax
        sahf
        jbe     @f
        fldz
        fstp    [m_fcy]
    @@: pv mov     eax, [ebx+D2C_SCREEN_W]
        dec     eax
        mov     [m_tmp], eax
        fild    [m_tmp]
        fcomp   [m_fcx]
        fnstsw  ax
        sahf
        jae     @f
        fild    [m_tmp]
        fstp    [m_fcx]
    @@: pv mov     eax, [ebx+D2C_SCREEN_H]
        dec     eax
        mov     [m_tmp], eax
        fild    [m_tmp]
        fcomp   [m_fcy]
        fnstsw  ax
        sahf
        jae     @f
        fild    [m_tmp]
        fstp    [m_fcy]
    @@: fld     [m_fcx]
        fistp   [m_tmp]
        mov     eax, [m_tmp]
        fld     [m_fcy]
        fistp   [m_tmp]
        mov     ecx, [m_tmp]
        cmp     eax, [m_cx]
        jne     .send
        cmp     ecx, [m_cy]
        je      .ret
  .send:
        mov     [m_snap], 0
        stdcall cursor_to, eax, ecx
        inc     [g_ui_freemoves]
  .ret: ret

; ---------------------------------------------------------------------------
; nav_dir_edge -> eax = direction to move this tick (0 up, 1 right, 2 down,
; 3 left) or -1. D-pad wins over the left stick; first step on press, then
; auto-repeat after NAV_FIRST_MS every NAV_REPEAT_MS.
nav_dir_edge:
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
        ; left stick, dominant axis
        mov     eax, [pad_lstick]
        movsx   ecx, ax                         ; x
        sar     eax, 16                         ; y (+ up)
        mov     edx, ecx
        sar     edx, 31
        xor     ecx, edx
        sub     ecx, edx                        ; |x|
        push    ecx
        mov     edx, eax
        sar     edx, 31
        xor     eax, edx
        sub     eax, edx                        ; |y|
        pop     ecx
        cmp     ecx, eax
        jb      .vert
        cmp     ecx, NAV_STICK_MIN
        jb      .none
        movsx   ecx, word [pad_lstick]
        test    ecx, ecx
        mov     ecx, 1
        jns     .have
        mov     ecx, 3
        jmp     .have
  .vert:
        cmp     eax, NAV_STICK_MIN
        jb      .none
        movsx   ecx, word [pad_lstick+2]
        test    ecx, ecx
        mov     ecx, 0
        jns     .have
        mov     ecx, 2
  .have:
        cmp     ecx, [m_nav_dir]
        je      .held
        mov     [m_nav_dir], ecx
        mov     eax, [m_now]
        add     eax, NAV_FIRST_MS
        mov     [m_nav_next], eax
        mov     eax, ecx
        ret
  .held:
        mov     eax, [m_now]
        cmp     eax, [m_nav_next]
        js      .wait
        add     eax, NAV_REPEAT_MS
        mov     [m_nav_next], eax
        mov     eax, ecx
        ret
  .none:
        mov     [m_nav_dir], -1
  .wait:
        or      eax, -1
        ret

; ui_nav_input: snap navigation
ui_nav_input:
        call    nav_dir_edge
        cmp     eax, -1
        je      .ret
        call    belt_nav_up                     ; Up from the HUD belt row opens the pop-up
        ; waypoint panel, Up from the top row -> the SHOWN act's tab (the
        ; geometric nearest is tab III above the row centre, which is not even
        ; drawn before act III is reached)
        test    eax, eax
        jnz     .nav
        cmp     [m_snap], (TG_FIXED shl 24) or (1 shl 8) or 14h
        jne     .nav
        push    edi
        mov     edi, [m_tab_idx+3*4]
        shl     edi, 8
        or      edi, (TG_FIXED shl 24) or (3 shl 16) or 14h
        call    snap_label
        jc      @f
        stdcall ev, fmt_ev_wp_tab, edi, eax, edx, 0, 0, 0
        pop     edi
        ret
    @@: pop     edi
        xor     eax, eax
  .nav: push    [m_snap]
        stdcall nav_move, eax
        pop     eax
        ; anvil: D-pad from the inventory / equipment toward the window lands on
        ; the item box first, not on OK / Cancel below it (the nearest in that
        ; direction); OK and Cancel are below the box (Down from it)
pv      cmp     dword [ebx+D2C_UITABLE+0Eh*4], 0
        je      .ret
        mov     ecx, eax                        ; the target we came from
        and     ecx, 0FF0000FFh
        cmp     ecx, (TG_FIXED shl 24) or 0Eh
        je      .ret                            ; from the anvil's own targets: as is
        mov     ecx, [m_snap]
        cmp     ecx, ANVIL_LBL_OK
        je      @f
        cmp     ecx, ANVIL_LBL_CANCEL
        jne     .ret
    @@: push    edi
        mov     edi, ANVIL_LBL_BOX
        call    snap_label
        pop     edi
        jc      .ret
        stdcall ev, fmt_ev_anv_box, eax, edx, 0, 0, 0, 0
  .ret: ret

; snap_label: edi = target label -> snap the cursor to that target, eax/edx =
; its hover point, CF=0; CF=1 if there is no such target or it is not on screen.
snap_label:
        mov     eax, edi
        call    find_label
        cmp     eax, -1
        je      .no
        call    hover_point                     ; eax = x, edx = y
        test    eax, eax
        jle     .no
        test    edx, edx
        jle     .no
pv      cmp     eax, [ebx+D2C_SCREEN_W]
        jge     .no
        mov     [m_snap], edi
        push    eax edx
        stdcall cursor_to, eax, edx
        pop     edx eax
        clc
        ret
  .no:  stc
        ret

; nav_move(dir): pick the best target in that direction and hover it.
proc nav_move uses ebx esi edi, dir
        ; reference rectangle: the snapped target, else a point at the cursor
        mov     eax, [dir]
        mov     [m_nav_dirv], eax
        mov     [m_nav_from], -1
        mov     eax, [m_snap]
        test    eax, eax
        jz      .point
        call    find_label
        cmp     eax, -1
        je      .point
        mov     [m_nav_from], eax
        shl     eax, 5
        lea     esi, [tg_buf+eax]
        mov     eax, [esi]
        mov     [m_r_x0], eax
        mov     eax, [esi+4]
        mov     [m_r_y0], eax
        mov     eax, [esi+8]
        mov     [m_r_x1], eax
        mov     eax, [esi+12]
        mov     [m_r_y1], eax
        jmp     .scan
  .point:
        ; not on a target yet: the first press snaps to the nearest target
        call    nearest_target
        cmp     eax, -1
        je      .none
        mov     esi, eax
        jmp     .go
  .scan:
        mov     [m_nav_best], -1
        mov     [m_nav_score], 7FFFFFFFh
        xor     esi, esi
  .t:   cmp     esi, [tg_n]
        jae     .picked
        cmp     esi, [m_nav_from]
        je      .tn
        mov     edi, esi
        shl     edi, 5
        add     edi, tg_buf
        call    nav_score                       ; eax = score or -1
        cmp     eax, -1
        je      .tn
        cmp     eax, [m_nav_score]
        jge     .tn
        mov     [m_nav_score], eax
        mov     [m_nav_best], esi
  .tn:  inc     esi
        jmp     .t
  .picked:
        mov     esi, [m_nav_best]
        cmp     esi, -1
        je      .edge
  .go:  mov     eax, esi
        shl     eax, 5
        mov     eax, [tg_buf+eax+24]
        mov     [m_snap], eax
        mov     eax, esi
        call    hover_point
        push    eax edx
        stdcall cursor_to, eax, edx
        pop     edx eax
        mov     ecx, esi
        shl     ecx, 5
        mov     edi, [tg_buf+ecx+24]
        mov     ecx, edi
        shr     ecx, 24
        mov     ecx, [group_names+ecx*4]
        push    edx eax
        mov     eax, [dir]
        cmp     [m_nav_from], -1
        jne     @f
        mov     eax, 4                          ; 'snap'
    @@: mov     eax, [dir_names+eax*4]
        pop     edx
        pop     esi
        stdcall ev, fmt_ev_nav, eax, ecx, edi, edx, esi, [m_ci]
        ret
  .edge:
        mov     eax, [dir]
        stdcall ev, fmt_ev_navedge, [dir_names+eax*4], [m_snap], 0, 0, 0, 0
        ret
  .none:
        ret
endp

; nav_score: edi = candidate target, m_r_* = reference rect, [m_nav_dirv].
; eax = score (lower is better) or -1 if the candidate is not in that direction.
nav_score:
        push    ebx ecx edx esi
        mov     eax, [m_nav_dirv]
        cmp     eax, 1
        je      .right
        cmp     eax, 2
        je      .down
        cmp     eax, 3
        je      .left
  .up:  mov     ecx, [m_r_y0]                   ; cfwd = Rcy - Ccy
        add     ecx, [m_r_y1]
        sar     ecx, 1
        sub     ecx, [edi+20]
        mov     edx, [m_r_y0]                   ; fwd = R.y0 - C.y1
        sub     edx, [edi+12]
        jmp     .xside
  .down:
        mov     ecx, [edi+20]
        mov     eax, [m_r_y0]
        add     eax, [m_r_y1]
        sar     eax, 1
        sub     ecx, eax
        mov     edx, [edi+4]                    ; fwd = C.y0 - R.y1
        sub     edx, [m_r_y1]
  .xside:  ; overlap on x, side offset of the centres
        mov     eax, [edi+8]
        cmp     eax, [m_r_x1]
        jle     @f
        mov     eax, [m_r_x1]
    @@: mov     ebx, [edi]
        cmp     ebx, [m_r_x0]
        jge     @f
        mov     ebx, [m_r_x0]
    @@: sub     eax, ebx                        ; overlap (<= 0: none)
        mov     ebx, [m_r_x0]
        add     ebx, [m_r_x1]
        sar     ebx, 1
        mov     esi, [edi+16]
        sub     esi, ebx
        jmp     .score
  .right:
        mov     ecx, [edi+16]
        mov     eax, [m_r_x0]
        add     eax, [m_r_x1]
        sar     eax, 1
        sub     ecx, eax
        mov     edx, [edi]                      ; fwd = C.x0 - R.x1
        sub     edx, [m_r_x1]
        jmp     .yside
  .left:
        mov     ecx, [m_r_x0]
        add     ecx, [m_r_x1]
        sar     ecx, 1
        sub     ecx, [edi+16]
        mov     edx, [m_r_x0]                   ; fwd = R.x0 - C.x1
        sub     edx, [edi+8]
  .yside:
        mov     eax, [edi+12]
        cmp     eax, [m_r_y1]
        jle     @f
        mov     eax, [m_r_y1]
    @@: mov     ebx, [edi+4]
        cmp     ebx, [m_r_y0]
        jge     @f
        mov     ebx, [m_r_y0]
    @@: sub     eax, ebx
        mov     ebx, [m_r_y0]
        add     ebx, [m_r_y1]
        sar     ebx, 1
        mov     esi, [edi+20]
        sub     esi, ebx
  .score:  ; ecx = centre forward distance, edx = edge gap, eax = side overlap, esi = side offset
        cmp     ecx, 2
        jle     .no
        cmp     edx, -6
        jl      .no
        test    edx, edx
        jns     @f
        xor     edx, edx
    @@: test    eax, eax
        jle     .gap
        xor     eax, eax
        jmp     .sum
  .gap: neg     eax
        inc     eax
        lea     eax, [eax*2+eax]                ; 3 x side gap
  .sum: add     eax, edx
        mov     ebx, esi
        sar     ebx, 31
        xor     esi, ebx
        sub     esi, ebx
        shr     esi, 2
        add     eax, esi
        pop     esi edx ecx ebx
        ret
  .no:  or      eax, -1
        pop     esi edx ecx ebx
        ret

; nearest_target -> eax = index of the target under / nearest to the cursor, or -1
nearest_target:
        push    ebx ecx edx esi edi
        or      ebx, -1
        mov     [m_nav_score], 7FFFFFFFh
        xor     esi, esi
  .t:   cmp     esi, [tg_n]
        jae     .d
        mov     edi, esi
        shl     edi, 5
        add     edi, tg_buf
        mov     eax, [edi+16]
        sub     eax, [m_cx]
        imul    eax, eax
        mov     ecx, [edi+20]
        sub     ecx, [m_cy]
        imul    ecx, ecx
        add     eax, ecx
        ; inside the rectangle wins
        mov     ecx, [m_cx]
        cmp     ecx, [edi]
        jl      @f
        cmp     ecx, [edi+8]
        jge     @f
        mov     ecx, [m_cy]
        cmp     ecx, [edi+4]
        jl      @f
        cmp     ecx, [edi+12]
        jge     @f
        xor     eax, eax
    @@: cmp     eax, [m_nav_score]
        jae     .n
        mov     [m_nav_score], eax
        mov     ebx, esi
  .n:   inc     esi
        jmp     .t
  .d:   mov     eax, ebx
        pop     edi esi edx ecx ebx
        ret

; target_under_cursor -> eax = index or -1
target_under_cursor:
        push    esi edi
        xor     esi, esi
  .t:   cmp     esi, [tg_n]
        jae     .no
        mov     edi, esi
        shl     edi, 5
        add     edi, tg_buf
        mov     eax, [m_cx]
        cmp     eax, [edi]
        jl      .n
        cmp     eax, [edi+8]
        jge     .n
        mov     eax, [m_cy]
        cmp     eax, [edi+4]
        jl      .n
        cmp     eax, [edi+12]
        jge     .n
        mov     eax, esi
        pop     edi esi
        ret
  .n:   inc     esi
        jmp     .t
  .no:  or      eax, -1
        pop     edi esi
        ret

; ui_rehover: keep the cursor on the snapped target's hover point (it moves
; when an item is picked up / put down, or the target list changes).
ui_rehover:
        mov     eax, [m_snap]
        test    eax, eax
        jz      .ret
        call    find_label
        cmp     eax, -1
        jne     .found
        mov     eax, [m_snap]                   ; item <-> free cell at the same place
        xor     eax, TGF_ITEM
        call    find_label
        cmp     eax, -1
        jne     .found
        call    target_under_cursor
        cmp     eax, -1
        je      .lost
  .found:
        mov     ecx, eax
        shl     ecx, 5
        mov     ecx, [tg_buf+ecx+24]
        mov     [m_snap], ecx
        call    hover_point
        cmp     eax, [m_cx]
        jne     .move
        cmp     edx, [m_cy]
        je      .ret
  .move:
        stdcall cursor_to, eax, edx
        ret
  .lost:
        mov     [m_snap], 0
  .ret: ret

; cursor_in_ui -> eax = 1 if the cursor is on a target or inside an open panel
; rect (a held item may only be clicked there: never dropped into the world).
cursor_in_ui:
        call    target_under_cursor
        cmp     eax, -1
        jne     .yes
        push    esi
        mov     esi, panel_rects
  .r:   mov     eax, [esi]
        cmp     eax, -1
        je      .no
pv      cmp     dword [ebx+D2C_UITABLE+eax*4], 0
        je      .n
        mov     eax, [esi+4]
pv      cmp     eax, D2C_BIGBANK_RECT
        jne     @f
pv      cmp     dword [ebx+D2C_EXPANSION], 0
        jne     @f
pv      mov     eax, D2C_BANK_RECT
    @@: add     eax, ebx
        mov     ecx, [m_cx]
        cmp     ecx, [eax+RECT_L]
        jl      .n
        cmp     ecx, [eax+RECT_R]
        jg      .n
        mov     ecx, [m_cy]
        cmp     ecx, [eax+RECT_T]
        jl      .n
        cmp     ecx, [eax+RECT_B]
        jg      .n
        pop     esi
  .yes: mov     eax, 1
        ret
  .n:   add     esi, 8
        jmp     .r
  .no:  pop     esi
        xor     eax, eax
        ret

; ---------------------------------------------------------------------------
; ui_buttons: A X Y B LB RB in UI mode
ui_buttons:
        push    esi
        mov     esi, [m_pressed]
        test    esi, BTN_Y                      ; identify cursor: a sell / transfer /
        jz      @f                              ; Shift click would only use it up
        cmp     [m_ciu], 0
        je      @f
        and     esi, not BTN_Y
        stdcall ev, fmt_ev_ciuse_y, [m_ciu], 0, 0, 0, 0, 0
    @@: call    click_pace_gate                 ; one shop/stash click in flight
        test    esi, BTN_A
        jz      .x
        call    target_under_cursor             ; A on the anvil's Cancel = B there
        cmp     eax, -1
        je      @f
        shl     eax, 5
        cmp     dword [tg_buf+eax+24], ANVIL_LBL_CANCEL
        jne     @f
        call    anvil_b
        test    eax, eax
        jnz     .x
    @@:
        cmp     [m_ci], 0
        je      .a_ok
        call    cursor_in_ui
        test    eax, eax
        jnz     .a_ok
        stdcall ev, fmt_ev_refuse, [m_cx], [m_cy], 0, 0, 0, 0
        jmp     .x
  .a_ok:
        stdcall ev, fmt_ev_click, sz_btn_a, sz_click_l, [m_cx], [m_cy], [m_snap], [m_ci]
        stdcall click, 0, 0
  .x:   test    esi, BTN_X
        jz      .y
        stdcall ev, fmt_ev_click, sz_btn_x, sz_click_r, [m_cx], [m_cy], [m_snap], [m_ci]
        stdcall click, 1, 0
  .y:   test    esi, BTN_Y
        jz      .b
pv      cmp     dword [ebx+D2C_UITABLE+0Ch*4], 0
        je      @f
        stdcall ev, fmt_ev_click, sz_btn_y, sz_click_ctrl, [m_cx], [m_cy], [m_snap], [m_ci]
        stdcall click, 0, VK_CONTROL             ; vendor: Ctrl+click = sell (LeftClickItem +96CB7)
        jmp     .b
    @@: call    qt_try_start
        test    eax, eax
        jnz     .b
        stdcall ev, fmt_ev_click, sz_btn_y, sz_click_shift, [m_cx], [m_cy], [m_snap], [m_ci]
        stdcall click, 0, VK_SHIFT
  .b:   test    esi, BTN_B
        jz      .lb
        call    anvil_b                         ; the anvil's item goes back first
        test    eax, eax
        jnz     .lb
        cmp     [m_ciu], 0
        jne     .idcancel
        cmp     [m_ci], 0
        je      .esc
        cmp     [m_origin_ok], 0
        je      .keep
        stdcall ev, fmt_ev_return, [m_origin_x], [m_origin_y], [m_ci], 0, 0, 0
        stdcall cursor_to, [m_origin_x], [m_origin_y]
        mov     [m_snap], 0
        stdcall click, 0, 0
        jmp     .lb
  .keep:
        stdcall ev, fmt_ev_keep, [m_ci], 0, 0, 0, 0, 0
        jmp     .lb
  .esc: stdcall ev, fmt_ev_close, 0, 0, 0, 0, 0, 0
        call    real_esc                        ; key-down + WM_CHAR + key-up
        jmp     .lb
  .idcancel:
        ; identify cursor: the game ends it on a right click, but a right click on
        ; an item also uses that item (a potion is drunk) and Esc closes the panel
        ; with the cursor still up. Right-click the inventory panel's empty
        ; background instead (below the body slots, right of the gold field), then
        ; put the cursor back: the panel stays open, as with a returned item.
        stdcall ev, fmt_ev_ciuse_b, [m_ciu], 0, 0, 0, 0, 0
        push    [m_cx] [m_cy]
        call    inv_origin                      ; eax, edx = the inventory panel origin
        add     eax, ID_CANCEL_DX
        add     edx, ID_CANCEL_DY
        stdcall cursor_to, eax, edx
        stdcall click, 1, 0
        pop     ecx eax
        stdcall cursor_to, eax, ecx
  .lb:  test    esi, BTN_LB
        jz      @f
        stdcall ui_tab, -1
    @@: test    esi, BTN_RB
        jz      @f
        stdcall ui_tab, 1
    @@: call    click_pace_start
        pop     esi
        ret

; ui_tab(step): next/previous tab of the open panel, else swap weapons.
; tab_groups entry: dd ui slot, RVA of the game's current-tab variable (0 = we
; track it ourselves), dd count | first<<8 (value of the first tab), dd tab group id
; A vendor shows only the tabs it has items on (Anya: I, II, and IV; no III).
; vendor_tab_mask reads which tabs those are from the vendor's own items (their
; ItemData page = the tab), and the step skips every other tab, both ways. (The
; old way clicked the tab and retried when the game's tab variable did not move,
; but the retry restarted from the shown tab, so RB on Anya's tab II clicked the
; missing tab III four times and stuck there.)
proc ui_tab uses esi edi, step
        mov     esi, tab_groups
  .g:   mov     eax, [esi]
        cmp     eax, -1
        je      .swap
pv      cmp     dword [ebx+D2C_UITABLE+eax*4], 0
        jne     .have
        add     esi, 16
        jmp     .g
  .have:
        mov     [m_tab_tries], 0
        or      [m_tab_mask], -1                ; every tab
        cmp     byte [esi], 0Ch                 ; vendor: only the tabs with items
        jne     @f
        call    vendor_tab_mask
        test    eax, eax
        jz      @f                              ; no items seen: every tab
        mov     [m_tab_mask], eax
    @@: mov     edi, [esi+12]                   ; tab group id
        call    tab_current                     ; eax = index of the shown tab
        mov     [m_tab_start], eax
  .calc:
        add     eax, [step]
        movzx   ecx, byte [esi+8]               ; count
        test    eax, eax
        jns     @f
        lea     eax, [ecx-1]
    @@: cmp     eax, ecx
        jb      @f
        xor     eax, eax
    @@: bt      [m_tab_mask], eax               ; a tab the vendor does not show: the next one
        jc      .use
        inc     [m_tab_tries]
        cmp     [m_tab_tries], ecx
        jb      .calc
        mov     eax, [m_tab_start]              ; none (cannot happen): stay
  .use: mov     [m_tab_idx+edi*4], eax
        ; find the fixed target of that tab
        shl     edi, 16
        shl     eax, 8
        or      edi, eax
        or      edi, TG_FIXED shl 24
        movzx   eax, byte [esi]
        or      edi, eax
        mov     eax, edi
        call    find_label
        cmp     eax, -1
        je      .notab
        push    [m_cx] [m_cy]
        shl     eax, 5
        stdcall cursor_to, [tg_buf+eax+16], [tg_buf+eax+20]
        stdcall ev, fmt_ev_tab, edi, [m_cx], [m_cy], [m_tab_mask], 0, 0
        stdcall click, 0, 0
        pop     ecx eax
        stdcall cursor_to, eax, ecx             ; back where the cursor was
  .ret: ret
  .notab:
        stdcall ev, fmt_ev_notab, edi, 0, 0, 0, 0, 0
        ret
  .swap:
        stdcall run_cmd, CMD_SWAP, sz_ui_swap
        ret
endp

; ---------------------------------------------------------------------------
; Quick transfer (Y with the stash or cube open; vanilla 1.13c has no such
; shortcut): pick the snapped item up, put it into the first free block of the
; other container, both with ordinary clicks.
qt_try_start:
        push    esi edi
        cmp     [m_ci], 0
        jne     .no
pv      cmp     dword [ebx+D2C_UITABLE+19h*4], 0
        jne     @f
pv      cmp     dword [ebx+D2C_UITABLE+1Ah*4], 0
        je      .no
    @@: call    target_under_cursor
        cmp     eax, -1
        je      .no
        shl     eax, 5
        lea     esi, [tg_buf+eax]
        mov     eax, [esi+24]
        test    eax, TGF_ITEM
        jz      .no
        shr     eax, 24
        mov     edi, TG_INV                     ; stash/cube -> inventory
        cmp     eax, TG_INV
        jne     .dest
        mov     edi, TG_STASH                   ; inventory -> stash, else cube
pv      cmp     dword [ebx+D2C_UITABLE+19h*4], 0
        jne     .dest
        mov     edi, TG_CUBE
  .dest:
        cmp     [tg_lay+edi*4], 0
        je      .no
        mov     [m_qt_dest], edi
        mov     eax, [esi+28]
        mov     [m_qt_item], eax
        stdcall item_dims, eax
        mov     [m_qt_w], eax
        mov     [m_qt_h], edx
        call    qt_find_room
        test    eax, eax
        jz      .full
        stdcall ev, fmt_ev_qt, [m_qt_item], [m_qt_dest], [m_qt_c], [m_qt_r], [m_qt_w], [m_qt_h]
        stdcall click, 0, 0                     ; pick it up
        mov     [m_qt_phase], 1
        mov     eax, [m_now]
        mov     [m_qt_t0], eax
        mov     eax, 1
        pop     edi esi
        ret
  .full:
        stdcall ev, fmt_ev_qt_full, [m_qt_item], [m_qt_dest], [m_qt_w], [m_qt_h], 0, 0
        mov     eax, 1                          ; consumed (nothing happens)
        pop     edi esi
        ret
  .no:  xor     eax, eax
        pop     edi esi
        ret

; qt_find_room: first free w x h block in grid m_qt_dest -> eax = 1, m_qt_c/r
qt_find_room:
        push    ebx esi edi
        mov     eax, [m_qt_dest]
        mov     esi, [tg_lay+eax*4]
        mov     edi, eax
        shl     edi, 8
        add     edi, tg_occ
        xor     edx, edx                        ; row
  .r:   mov     eax, edx
        add     eax, [m_qt_h]
        movzx   ecx, byte [esi+LAY_ROWS]
        cmp     eax, ecx
        ja      .none
        xor     ecx, ecx                        ; col
  .c:   mov     eax, ecx
        add     eax, [m_qt_w]
        movzx   ebx, byte [esi+LAY_COLS]
        cmp     eax, ebx
        ja      .nextr
        ; is the w x h block at (ecx, edx) free?
        mov     [m_qf_c], ecx
        mov     [m_qf_r], edx
        mov     ebx, edx                        ; row in block
  .br:  mov     eax, [m_qf_c]                   ; col in block
  .bc:  push    ebx
        shl     ebx, 4
        add     ebx, eax
        cmp     byte [edi+ebx], 0
        pop     ebx
        jne     .busy
        inc     eax
        mov     ecx, [m_qf_c]
        add     ecx, [m_qt_w]
        cmp     eax, ecx
        jb      .bc
        inc     ebx
        mov     ecx, [m_qf_r]
        add     ecx, [m_qt_h]
        cmp     ebx, ecx
        jb      .br
        mov     eax, [m_qf_c]
        mov     [m_qt_c], eax
        mov     eax, [m_qf_r]
        mov     [m_qt_r], eax
        mov     eax, 1
        pop     edi esi ebx
        ret
  .busy:
        mov     ecx, [m_qf_c]
        mov     edx, [m_qf_r]
        inc     ecx
        jmp     .c
  .nextr:
        inc     edx
        jmp     .r
  .none:
        xor     eax, eax
        pop     edi esi ebx
        ret

; ui_quick_transfer: advance a running transfer
ui_quick_transfer:
        mov     eax, [m_qt_phase]
        test    eax, eax
        jz      .ret
        cmp     eax, 1
        jne     .p2
        mov     eax, [m_ci]
        cmp     eax, [m_qt_item]
        je      .place
        mov     eax, [m_now]
        sub     eax, [m_qt_t0]
        cmp     eax, QT_TIMEOUT_MS
        jb      .ret
        stdcall ev, fmt_ev_qt_fail, sz_qt_pick, [m_ci], 0, 0, 0, 0
        mov     [m_qt_phase], 0
        ret
  .place:
        push    esi
        mov     eax, [m_qt_dest]
        mov     esi, [tg_lay+eax*4]
        test    esi, esi
        jz      .gone
        movzx   ecx, byte [esi+LAY_CW]
        mov     eax, [m_qt_c]
        imul    eax, ecx
        add     eax, [esi+LAY_LEFT]
        mov     edx, [m_qt_w]
        imul    edx, ecx
        shr     edx, 1
        add     eax, edx
        push    eax
        movzx   ecx, byte [esi+LAY_CH]
        mov     eax, [m_qt_r]
        imul    eax, ecx
        add     eax, [esi+LAY_TOP]
        mov     edx, [m_qt_h]
        imul    edx, ecx
        shr     edx, 1
        add     eax, edx
        pop     ecx
        stdcall cursor_to, ecx, eax
        stdcall click, 0, 0                     ; put it down
        ; snap to where it went
        mov     eax, [m_qt_dest]
        shl     eax, 24
        mov     ecx, [m_qt_c]
        shl     ecx, 16
        or      eax, ecx
        mov     ecx, [m_qt_r]
        shl     ecx, 8
        or      eax, ecx
        or      eax, TGF_ITEM
        mov     [m_snap], eax
        mov     [m_qt_phase], 2
        mov     eax, [m_now]
        mov     [m_qt_t0], eax
        pop     esi
        ret
  .gone:
        pop     esi
        stdcall ev, fmt_ev_qt_fail, sz_qt_gone, [m_ci], 0, 0, 0, 0
        mov     [m_qt_phase], 0
        ret
  .p2:  cmp     [m_ci], 0
        jne     @f
        stdcall ev, fmt_ev_qt_done, [m_qt_item], [m_qt_dest], [m_qt_c], [m_qt_r], 0, 0
        mov     [m_qt_phase], 0
        ret
    @@: mov     eax, [m_now]
        sub     eax, [m_qt_t0]
        cmp     eax, QT_TIMEOUT_MS
        jb      .ret
        stdcall ev, fmt_ev_qt_fail, sz_qt_place, [m_ci], 0, 0, 0, 0
        mov     [m_qt_phase], 0
  .ret: ret

if DEV                                  ; dev build only
; ---------------------------------------------------------------------------
; Dev tool (test scripts only): snapshot D2Client's .data and diff three
; snapshots, to find "current tab" style variables.
proc dev_snap uses esi edi, n
        cmp     [snap_mem], 0
        jne     @f
        pval    eax, D2C_DATA_SIZE
        imul    eax, eax, 3
        invoke  VirtualAlloc, 0, eax, MEM_COMMIT, PAGE_READWRITE
        mov     [snap_mem], eax
        test    eax, eax
        jz      .ret
    @@: mov     eax, [n]
        cmp     eax, 3
        jae     .ret
pv      imul    edi, eax, D2C_DATA_SIZE
        add     edi, [snap_mem]
        mov     esi, [m_base]
pv      add     esi, D2C_DATA_RVA
        pval    ecx, D2C_DATA_SIZE
        shr     ecx, 2
        rep     movsd
        stdcall ev, fmt_ev_snap, [n], 0, 0, 0, 0, 0
  .ret: ret
endp

dev_diff:
        push    ebx esi edi
        mov     esi, [snap_mem]
        xor     ebx, ebx                        ; lines
        test    esi, esi
        jz      .ret
        xor     edi, edi                        ; offset
        mov     [m_tmp2], eax                   ; mode 1 = s0 == s2 != s1
  .l:   mov     eax, [esi+edi]
pv      mov     ecx, [esi+edi+D2C_DATA_SIZE]
pv      lea     edx, [esi+edi+D2C_DATA_SIZE]
pv      mov     edx, [edx+D2C_DATA_SIZE]
        cmp     [m_tmp2], 0
        je      .m0
        cmp     eax, edx
        jne     .n
        cmp     eax, ecx
        je      .n
        jmp     .hit
  .m0:  cmp     eax, 64
        jae     .n
        cmp     ecx, 64
        jae     .n
        cmp     edx, 64
        jae     .n
        cmp     eax, ecx
        je      .n
        cmp     ecx, edx
        je      .n
        cmp     eax, edx
        je      .n
  .hit: push    eax
pv      lea     eax, [edi+D2C_DATA_RVA]
        mov     [m_tmp], eax
        pop     eax
        stdcall ev, fmt_ev_diff, [m_tmp], eax, ecx, edx, 0, 0
        inc     ebx
        cmp     ebx, 120
        jae     .ret
  .n:   add     edi, 4
pv      cmp     edi, D2C_DATA_SIZE
        jb      .l
  .ret: stdcall ev, fmt_ev_diffend, ebx, 0, 0, 0, 0, 0
        pop     edi esi ebx
        ret

end if

; log_rects: the panel rectangles (InvRect, from inventory.txt) of the open panels
log_rects:
        push    esi
        mov     esi, panel_rects
  .r:   mov     eax, [esi]
        cmp     eax, -1
        je      .d
pv      cmp     dword [ebx+D2C_UITABLE+eax*4], 0
        je      .n
        mov     ecx, [esi+4]
pv      cmp     ecx, D2C_BIGBANK_RECT
        jne     @f
pv      cmp     dword [ebx+D2C_EXPANSION], 0
        jne     @f
pv      mov     ecx, D2C_BANK_RECT
    @@: add     ecx, ebx
        stdcall ev, fmt_ev_rect, eax, [ecx+RECT_L], [ecx+RECT_R], [ecx+RECT_T], [ecx+RECT_B], 0
  .n:   add     esi, 8
        jmp     .r
  .d:   pop     esi
        ret

; ---------------------------------------------------------------------------
; (the original town_interact / check_interact were merged into interact.inc)

if DEV                                  ; dev build only
; dev_units (script 'units'): monsters/NPCs, objects, ground items and tiles
; (types 1, 2, 4 on the ground, 5) within 40 subtiles
dev_units:
        push    ebx esi edi ebp
        mov     ebp, [m_base]
        mov     [m_tmp], 0
        mov     [m_ms_p1], 0
        mov     [m_ms_p2], 0
        mov     [m_ti_type], 0                  ; 0 = players + corpses
  .t:   mov     eax, [m_ti_type]
        shl     eax, 9
pv      lea     ebx, [ebp+D2C_UNIT_TABLE+eax]
        xor     edi, edi
  .b:   mov     esi, [ebx+edi*4]
  .c:   test    esi, esi
        jz      .nb
        cmp     dword [esi+UNIT_TYPE], 4        ; items: only those on the ground
        jne     @f
        cmp     dword [esi+UNIT_MODE], ITEMMODE_GROUND
        jne     .n
    @@: cmp     dword [esi+UNIT_TYPE], 3        ; no missiles
        je      .n
        mov     ecx, esi
pv      lea     eax, [ebp+D2C_GETUNITX]
        call    eax
        mov     [m_ag_x], eax
        sub     eax, [m_px]
        imul    eax, eax
        mov     [m_ag_w], eax
        mov     ecx, esi
pv      lea     eax, [ebp+D2C_GETUNITY]
        call    eax
        mov     [m_ag_y], eax
        sub     eax, [m_py]
        imul    eax, eax
        add     eax, [m_ag_w]
        cmp     eax, 40*40
        ja      .n
pv      lea     eax, [ebp+D2C_UNITTESTSELECT]
        gc_uts  eax, esi, 0, 0, 0
        mov     ecx, [esi+UNIT_MODE]
        shl     ecx, 8
        or      ecx, [esi+UNIT_TYPE]
        stdcall ev, fmt_ev_unit, ecx, [esi+UNIT_ID], [esi+UNIT_TXT], [m_ag_x], [m_ag_y], eax
        cmp     dword [esi+UNIT_TYPE], 1        ; monsters/NPCs - flags for the NPC filter
        jne     .cnt
        mov     eax, [esi+UNIT_DATA]
        xor     ecx, ecx
        xor     edx, edx
        test    eax, eax
        jz      @f
        mov     eax, [eax+MONDATA_TXT]
        test    eax, eax
        jz      @f
        mov     ecx, [eax+MONTXT_FLAGS]
        movzx   edx, word [eax+MONTXT_NAMESTR]  ; name string id
        call    .msrec
    @@: push    ecx edx
        call    unit_name
        pop     edx ecx
        stdcall ev, fmt_ev_unit1, [esi+UNIT_MODE], [esi+UNIT_FLAGS], [esi+UNIT_FLAGS+4], ecx, edx, eax
  .cnt: inc     [m_tmp]
        cmp     [m_tmp], 60
        ja      .done
  .n:   mov     esi, [esi+UNIT_HASHNEXT]
        jmp     .c
  .nb:  inc     edi
        cmp     edi, 128
        jb      .b
        inc     [m_ti_type]
        cmp     [m_ti_type], 5
        jbe     .t
  .done:
        call    dev_monstats
        pop     ebp edi esi ebx
        ret
  .msrec:  ; remember two MonStatsTxt records with different ids (eax = record)
        push    ecx
        movzx   ecx, word [eax]
        cmp     [m_ms_p1], 0
        jne     @f
        mov     [m_ms_p1], eax
        mov     [m_ms_t1], ecx
        pop     ecx
        ret
    @@: cmp     ecx, [m_ms_t1]
        je      @f
        mov     [m_ms_p2], eax
        mov     [m_ms_t2], ecx
    @@: pop     ecx
        ret

; dev_monstats (dev 'units'): walk the whole MonStats table and log every
; row with the npc (100h) or interact (200h) flag, with its display name. The
; table base and record size come from two records seen on live units; rows are
; read while their wId (+0) equals the row index (IsBadReadPtr-guarded).
dev_monstats:
        push    ebx esi edi
        mov     eax, [m_ms_p2]
        test    eax, eax
        jz      .ret
        sub     eax, [m_ms_p1]
        cdq
        mov     ecx, [m_ms_t2]
        sub     ecx, [m_ms_t1]
        idiv    ecx
        test    eax, eax
        jle     .ret
        cmp     eax, 1000h
        ja      .ret
        mov     ebx, eax                        ; record size
        imul    eax, [m_ms_t1]
        mov     edi, [m_ms_p1]
        sub     edi, eax                        ; row 0
        stdcall ev, fmt_ev_ms_hdr, ebx, edi, 0, 0, 0, 0
        xor     esi, esi
  .r:   invoke  IsBadReadPtr, edi, ebx
        test    eax, eax
        jnz     .end
        movzx   eax, word [edi]
        cmp     eax, esi
        jne     .end
        mov     eax, [edi+MONTXT_FLAGS]
        test    eax, MONFLAG_NPC or MONFLAG_INTERACT
        jz      .n
        push    esi
        mov     dword [m_ms_fake+UNIT_TYPE], 1        ; unit_name wants a unit: fake one
        mov     dword [m_ms_fake+UNIT_DATA], m_ms_fakedata
        mov     [m_ms_fakedata+MONDATA_TXT], edi
        mov     esi, m_ms_fake
        call    unit_name
        pop     esi
        movzx   ecx, word [edi+MONTXT_NAMESTR]
        stdcall ev, fmt_ev_ms_row, esi, [edi+MONTXT_FLAGS], ecx, eax, 0, 0
  .n:   inc     esi
        add     edi, ebx
        cmp     esi, 2000
        jb      .r
  .end: stdcall ev, fmt_ev_ms_end, esi, 0, 0, 0, 0, 0
  .ret: pop     edi esi ebx
        ret

end if

; vendor_tab_mask -> eax = bit n set if the vendor we trade with has an item on
; tab n (ItemData page 0..3 of its store items), 0 if none / no vendor.
vendor_tab_mask:
        push    ebx
        call    find_trade_npc                  ; (uses edx)
        xor     edx, edx
        test    eax, eax
        jz      .r
        mov     eax, [eax+UNIT_INVENTORY]
        test    eax, eax
        jz      .r
        mov     ebx, [eax+INV_FIRSTITEM]
        xor     ecx, ecx                        ; guard
  .i:   test    ebx, ebx
        jz      .r
        inc     ecx
        cmp     ecx, 400
        ja      .r
        cmp     dword [ebx+UNIT_TYPE], 4
        jne     .n
        mov     eax, [ebx+UNIT_DATA]
        test    eax, eax
        jz      .r
        cmp     byte [eax+ITEMDATA_NODE], 1
        jne     .n
        movzx   eax, byte [eax+ITEMDATA_LOC]
        cmp     eax, 4
        jae     .n
        bts     edx, eax
  .n:   mov     eax, [ebx+UNIT_DATA]
        test    eax, eax
        jz      .r
        mov     ebx, [eax+ITEMDATA_NEXT]
        jmp     .i
  .r:   mov     eax, edx
        pop     ebx
        ret

; trade_layout (ebx = D2Client) -> eax = our own trade grid's layout ('Trade Page 2',
; inventory.txt record 7, from D2Common's InvGrid getter at the game's resolution), 0 if none
trade_layout:
        cmp     [pInvGrid], 0
        jne     .have
        gm_module sz_d2common
        test    eax, eax
        jz      .no
        gm_func eax, ORD_INVGRID
        mov     [pInvGrid], eax
        test    eax, eax
        jz      .no
  .have:
pv      mov     eax, [ebx+D2C_HIRES]
        stdcall [pInvGrid], INVREC_TRADE2, eax, m_trade_lay
        mov     eax, m_trade_lay
        ret
  .no:  xor     eax, eax
        ret

; tab_current: esi = tab_groups entry, edi = group id -> eax = index of the
; shown tab (the game's variable when known, else d2pad's own count)
tab_current:
        mov     eax, [esi+4]
        test    eax, eax
        jz      .own
        cmp     byte [esi+10], 1
        jne     .dw
        movzx   eax, byte [ebx+eax]
        jmp     .rel
  .dw:  mov     eax, [ebx+eax]
  .rel: movzx   ecx, byte [esi+9]               ; value of the first tab
        sub     eax, ecx
        mov     [m_tab_idx+edi*4], eax
        ret
  .own: mov     eax, [m_tab_idx+edi*4]
        ret

; find_trade_npc -> eax = UnitAny* of the NPC we trade with, or 0
; (id at D2Client+11971D, valid flag +119721; lookup as in +408C0)
find_trade_npc:
        mov     ecx, [m_base]
pv      cmp     dword [ecx+D2C_TRADE_NPC+4], 0
        je      .no
pv      mov     edx, [ecx+D2C_TRADE_NPC]
        mov     eax, edx
        and     eax, 7Fh
pv      mov     eax, [ecx+D2C_UNIT_TABLE+200h+eax*4]
  .l:   test    eax, eax
        jz      .no
        cmp     [eax+UNIT_ID], edx
        je      .yes
        mov     eax, [eax+UNIT_HASHNEXT]
        jmp     .l
  .yes: cmp     dword [eax+UNIT_TYPE], 1
        jne     .no
        ret
  .no:  xor     eax, eax
        ret

; log_hires_data: once per session, the inventory.txt rects/grids the game
; would use at 640x480 (hires 0) and 800x600 (hires 1), via the same D2Common
; getters as D2Client +408C0 (#10584 record, #11012 InvRect, #10760 InvGrid).
log_hires_data:
        push    esi edi
        gm_module sz_d2common
        test    eax, eax
        jz      .ret
        mov     esi, eax
        gm_func esi, ORD_INVRECORD
        mov     [pInvRecord], eax
        gm_func esi, ORD_INVRECT
        mov     [pInvRect], eax
        gm_func esi, ORD_INVGRID
        mov     [pInvGrid], eax
        test    eax, eax
        jz      .ret
        cmp     [pInvRect], 0
        je      .ret
        cmp     [pInvRecord], 0
        je      .ret
        mov     eax, [m_base]
pv      stdcall [pInvRecord], [m_player], 0, [eax+D2C_EXPANSION]
        mov     [hires_recs], eax               ; player record (first entry)
        xor     esi, esi
  .r:   mov     edi, [hires_recs+esi*4]
        cmp     edi, -1
        je      .ret
        xor     eax, eax
  .h:   push    eax
        stdcall [pInvRect], edi, eax, m_hr_rect
        pop     eax
        push    eax
        stdcall [pInvGrid], edi, eax, m_hr_grid
        pop     eax
        push    eax
        mov     ecx, edi
        shl     ecx, 8
        or      ecx, eax                        ; record<<8 | hires
        stdcall ev, fmt_ev_hires, ecx, [m_hr_rect], [m_hr_rect+4], [m_hr_rect+8], [m_hr_rect+12], 0
        movzx   ecx, byte [m_hr_grid+LAY_COLS]
        movzx   edx, byte [m_hr_grid+LAY_ROWS]
        shl     edx, 8
        or      ecx, edx
        stdcall ev, fmt_ev_hires2, ecx, [m_hr_grid+LAY_LEFT], [m_hr_grid+LAY_TOP], [m_hr_grid+LAY_RIGHT], [m_hr_grid+LAY_BOTTOM], 0
        pop     eax
        inc     eax
        cmp     eax, 2
        jb      .h
        inc     esi
        jmp     .r
  .ret: pop     edi esi
        ret

; ===========================================================================
; expanded belt (all rows) and the character screen's stat '+' buttons
; ===========================================================================
; belt_layout (ebx = D2Client): belt_buf = the belts.txt record of the belt the
; game draws now ([+F5384], set every frame by the belt draw +28DC0 from the item
; in body location 8; 2 = no belt), via D2Common #10991 (type, hires, out).
; m_belt_n = boxes (4 per row), m_belt_rows, m_belt_open = pop-up shown
; ([+11C46C] hover state or UI slot 1F 'Show Belt'). CF=1: no data.
belt_layout:
        cmp     [pBeltBoxes], 0
        jne     .have_fn
        gm_module sz_d2common
        test    eax, eax
        jz      .no
        gm_func eax, ORD_BELTBOXES
        mov     [pBeltBoxes], eax
        test    eax, eax
        jz      .no
  .have_fn:
pv      mov     eax, [ebx+D2C_BELTTYPE]
        cmp     eax, 6                          ; 7 belt types per resolution
        ja      .no
pv      mov     ecx, [ebx+D2C_HIRES]
        cmp     eax, [m_belt_type]
        jne     .load
        cmp     ecx, [m_belt_hires]
        je      .open
  .load:
        mov     [m_belt_type], eax
        mov     [m_belt_hires], ecx
        stdcall [pBeltBoxes], eax, ecx, belt_buf
        movzx   eax, byte [belt_buf+BELT_COUNT_OFF]
        and     eax, not 3
        cmp     eax, 16
        jbe     @f
        mov     eax, 16
    @@: mov     [m_belt_n], eax
        shr     eax, 2
        mov     [m_belt_rows], eax
        ; log: type, hires, boxes, rows, HUD box 1 (t<<16|l) and the top-left box (t<<16|l)
        mov     eax, [belt_buf+BELT_BOX_OFF+RECT_T]
        shl     eax, 16
        or      ax, word [belt_buf+BELT_BOX_OFF+RECT_L]
        mov     ecx, [m_belt_n]
        sub     ecx, 4
        jns     @f
        xor     ecx, ecx
    @@: shl     ecx, 4
        mov     edx, [belt_buf+BELT_BOX_OFF+ecx+RECT_T]
        shl     edx, 16
        or      dx, word [belt_buf+BELT_BOX_OFF+ecx+RECT_L]
        stdcall ev, fmt_ev_belt, [m_belt_type], [m_belt_hires], [m_belt_n], [m_belt_rows], eax, edx
  .open:
pv      mov     eax, [ebx+D2C_BELTPOPUP]
pv      or      eax, [ebx+D2C_UITABLE+1Fh*4]
        neg     eax
        sbb     eax, eax
        neg     eax
        mov     [m_belt_open], eax
        cmp     eax, [m_belt_open_prev]
        je      @f
        mov     [m_belt_open_prev], eax
pv      stdcall ev, fmt_ev_beltpop, eax, [ebx+D2C_BELTPOPUP], [ebx+D2C_UITABLE+1Fh*4], [m_belt_rows], 0, 0
    @@: clc
        ret
  .no:  mov     [m_belt_n], 0
        mov     [m_belt_rows], 0
        mov     [m_belt_open], 0
        stc
        ret

; add_belt (ebx = D2Client): one target per belt box, wherever the HUD belt is a
; target (inventory, stash, vendor, cube, or the pop-up itself). Row 0 is the HUD
; row (always); rows 1..3 only while the pop-up is shown - they are drawn over the
; panel only then, and a click there otherwise hits the panel underneath.
; Labels: 09 col row 00. A / X / Y are the game's normal clicks on the box (A picks
; up / places a potion, X drinks it, Y Shift-clicks).
add_belt:
        mov     [m_belt_open], 0
pv      mov     eax, [ebx+D2C_UITABLE+01h*4]
pv      or      eax, [ebx+D2C_UITABLE+0Eh*4]
pv      or      eax, [ebx+D2C_UITABLE+19h*4]
pv      or      eax, [ebx+D2C_UITABLE+0Ch*4]
pv      or      eax, [ebx+D2C_UITABLE+1Ah*4]
pv      or      eax, [ebx+D2C_UITABLE+1Fh*4]
        jz      .ret
        call    belt_layout
        jc      .ret
        push    esi edi ebp
        xor     ebp, ebp
  .b:   cmp     ebp, [m_belt_n]
        jae     .done
        mov     eax, ebp
        shr     eax, 2                          ; row
        jz      @f
        cmp     [m_belt_open], 0
        je      .done
    @@: mov     edi, ebp
        and     edi, 3                          ; column
        shl     edi, 16
        shl     eax, 8
        or      edi, eax
        or      edi, TG_BELT shl 24
        mov     edx, ebp
        shl     edx, 4
        add     edx, belt_buf+BELT_BOX_OFF
        mov     eax, [edx+RECT_L]
        mov     ecx, [edx+RECT_T]
        mov     esi, [edx+RECT_B]
        mov     edx, [edx+RECT_R]
        mov     [m_at_item], 0
        call    add_target
        inc     [m_tg_nfixed]
        inc     ebp
        jmp     .b
  .done:
        pop     ebp edi esi
  .ret: ret

; belt_overlap_filter (ebx = D2Client): while the pop-up is shown it covers part
; of the panel and takes the clicks there (the game's hit test +26320 uses the
; rect from the top row's first box to the HUD row's last box). Every non-belt
; target whose centre lies inside that rect is dropped.
belt_overlap_filter:
        cmp     [m_belt_open], 0
        je      .ret
        cmp     [m_belt_rows], 1
        jbe     .ret
        push    esi edi
        mov     eax, [m_belt_n]
        sub     eax, 4
        shl     eax, 4
        mov     ecx, [belt_buf+BELT_BOX_OFF+eax+RECT_L]
        mov     [m_bp_l], ecx
        mov     ecx, [belt_buf+BELT_BOX_OFF+eax+RECT_T]
        mov     [m_bp_t], ecx
        mov     ecx, [belt_buf+BELT_BOX_OFF+3*16+RECT_R]
        mov     [m_bp_r], ecx
        mov     ecx, [belt_buf+BELT_BOX_OFF+3*16+RECT_B]
        mov     [m_bp_b], ecx
        xor     esi, esi                        ; read index
        xor     edi, edi                        ; write index
  .l:   cmp     esi, [tg_n]
        jae     .end
        mov     eax, esi
        shl     eax, 5
        lea     edx, [tg_buf+eax]
        mov     ecx, [edx+24]
        shr     ecx, 24
        cmp     ecx, TG_BELT
        je      .keep
        mov     ecx, [edx+16]
        cmp     ecx, [m_bp_l]
        jl      .keep
        cmp     ecx, [m_bp_r]
        jg      .keep
        mov     ecx, [edx+20]
        cmp     ecx, [m_bp_t]
        jl      .keep
        cmp     ecx, [m_bp_b]
        jg      .keep
        inc     [m_belt_hidden]                 ; covered by the pop-up
        jmp     .n
  .keep:
        cmp     esi, edi
        je      .k2
        push    esi edi
        mov     eax, edi
        shl     eax, 5
        lea     edi, [tg_buf+eax]
        mov     esi, edx
        mov     ecx, 8
        rep     movsd
        pop     edi esi
  .k2:  inc     edi
  .n:   inc     esi
        jmp     .l
  .end: mov     [tg_n], edi
        pop     edi esi
  .ret: ret

; belt_nav_up: eax = nav direction (kept). Up from a HUD-row belt box while the
; belt has more rows but the pop-up is not shown: hover the box again (the game
; opens the pop-up on mouse-over, +26FA0); if that does not open it, run the
; game's 'Show Belt' command (16h; it only closes overlay panels such as the mini
; skill list - inventory, stash, vendor and cube stay open). The targets are then
; rebuilt, so the same Up press steps into row 2.
belt_nav_up:
        test    eax, eax
        jnz     .ret
        mov     ecx, [m_snap]
        mov     edx, ecx
        shr     edx, 24
        cmp     edx, TG_BELT
        jne     .ret
        test    ecx, 0FF00h                     ; HUD row only
        jnz     .ret
        cmp     [m_belt_rows], 1
        jbe     .ret
        cmp     [m_belt_open], 0
        jne     .ret
        push    eax
        stdcall cursor_to, [m_cx], [m_cy]       ; hover again
pv      cmp     dword [ebx+D2C_BELTPOPUP], 0
        je      .cmd
        stdcall ev, fmt_ev_beltopen, sz_belt_hover, [m_belt_rows], 0, 0, 0, 0
        jmp     .rebuild
  .cmd: stdcall run_cmd, CMD_SHOWBELT, sz_showbelt
pv      cmp     dword [ebx+D2C_UITABLE+1Fh*4], 0
        je      .fail
        mov     [m_belt_bycmd], 1
        stdcall ev, fmt_ev_beltopen, sz_belt_cmd, [m_belt_rows], 0, 0, 0, 0
  .rebuild:
        call    build_targets
        pop     eax
  .ret: ret
  .fail:
pv      stdcall ev, fmt_ev_beltfail, [m_belt_rows], [ebx+D2C_BELTTYPE], 0, 0, 0, 0
        pop     eax
        ret

; belt_cmd_close: a pop-up d2pad opened with 'Show Belt' (UI slot 1F) is closed
; again by the same command once the cursor leaves the belt (or UI mode ends:
; belt_cmd_close_force). A pop-up the player opened by hand is never touched.
belt_cmd_close:
        cmp     [m_belt_bycmd], 0
        je      belt_cmd_close_force.ret
        mov     eax, [m_snap]
        shr     eax, 24
        cmp     eax, TG_BELT
        je      belt_cmd_close_force.ret
belt_cmd_close_force:
        cmp     [m_belt_bycmd], 0
        je      .ret
        mov     [m_belt_bycmd], 0
        push    ebx
        mov     ebx, [m_base]
pv      cmp     dword [ebx+D2C_UITABLE+1Fh*4], 0
        je      @f
        stdcall run_cmd, CMD_SHOWBELT, sz_showbelt_off
    @@: pop     ebx
  .ret: ret

; add_stat_buttons (ebx = D2Client): the four '+' buttons of the character screen
; (UI slot 02) while there are unspent stat points (stat 4) - the game draws and
; accepts them only then. Positions from the game's own table +DD810 and hit test
; (+BDE00): x + [+11B9A0] .. +28h, y + [+11B9A4] + ScreenH - 1F6h .. +16h.
; A = a plain left click = one point (the game spends ALL points on Shift+click).
; Labels: 07 00 idx 02, idx 40..43 = table order (Strength, Dexterity, Vitality, Energy).
add_stat_buttons:
pv      cmp     dword [ebx+D2C_UITABLE+02h*4], 0
        je      .ret
        stdcall get_stat, [m_player], STAT_STATPTS
        mov     ecx, eax
        cmp     ecx, [m_stat_pts_prev]
        je      @f
        mov     [m_stat_pts_prev], ecx
        push    ecx
        stdcall ev, fmt_ev_statpts, ecx, 0, 0, 0, 0, 0
        pop     ecx
    @@: test    ecx, ecx
        jle     .ret
        push    esi edi ebp
        xor     ebp, ebp
  .s:   imul    edx, ebp, STATBTN_STRIDE
        add     edx, ebx
pv      mov     eax, [edx+D2C_STATBTN]          ; x
pv      add     eax, [ebx+D2C_PANELOFF_X]
pv      mov     ecx, [edx+D2C_STATBTN+4]        ; y
pv      add     ecx, [ebx+D2C_PANELOFF_Y]
pv      add     ecx, [ebx+D2C_SCREEN_H]
        sub     ecx, STATBTN_YOFF
        inc     eax                             ; the game's test is exclusive on both sides
        inc     ecx
        lea     edx, [eax+STATBTN_W-2]
        lea     esi, [ecx+STATBTN_H-2]
        lea     edi, [ebp+STATBTN_IDX0]
        shl     edi, 8
        or      edi, (TG_FIXED shl 24) or 02h
        mov     [m_at_item], 0
        call    add_target
        inc     [m_tg_nfixed]
        inc     ebp
        cmp     ebp, STATBTN_N
        jb      .s
        pop     ebp edi esi
  .ret: ret
