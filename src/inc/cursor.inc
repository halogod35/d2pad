; cursor.inc - hide the game's own cursor in world mode while the pad
; drives it; LT+L3 mercenary panel helper. Included into ijl11.asm's code
; section. Everything here runs on the GAME'S MAIN THREAD (game_tick, our
; WndProc, and the game's own frame draw which calls cursor_draw_hook).
;
; WHAT IS HIDDEN, AND HOW
;   D2Client+16A90 draws the in-game cursor once per frame (item on the cursor,
;   or the hand/gauntlet via the cursor-state table +F8558 -> +16870). Its first
;   8 bytes (mov eax,[+11C4F0] / sub esp,4Ch) are replaced by a jmp to
;   cursor_draw_hook. The hook returns at once while m_cur_hide is set, else it
;   replays the two instructions and jumps back to +16A98. Nothing else changes:
;   MouseX/Y, the game's hover code (+51E80), names, outlines, life bars and the
;   pad's hover parking (interact.inc park_cursor) all keep running; only the
;   picture of the cursor is not drawn.
;
;   m_cur_hide = 1 only when ALL hold (cursor_vis_update, every in-game tick):
;     - the feature is on (HIDE_CURSOR_DEFAULT, D2PAD_SHOWCURSOR=1 turns it off
;       and then the patch is not even installed);
;     - a player unit exists (out of game D2Win draws the menu cursor itself);
;     - world mode: no whitelisted panel (inventory, stash, ...), or only the
;       key-driven menus are open: the NPC menu alone, or the Esc menu;
;     - no item on the cursor (the item picture IS the cursor then);
;     - the pad has been used this session and the real mouse has not moved
;       since the last pad input (same ownership rule as park_cursor).
;   LB held + right stick (explicit item pick) keeps the cursor hidden: the game
;   highlights the picked item's label itself (by design).
;
;   The Windows cursor: D2gfx hides it for the game thread at window creation
;   (ShowCursor(FALSE) loop, D2gfx +8833B); cursor_probe logs the display count
;   once per game. As a belt-and-braces measure WM_SETCURSOR over the client
;   area is answered with SetCursor(NULL) while m_cur_hide is set
;   (d2pad_wndproc); otherwise the message goes to the game unchanged.

; ---------------------------------------------------------------------------
; cursor_install: from install_hooks, once per D2Client base. Verifies the
; original bytes, then writes the 8-byte jmp. Logged either way.
cursor_install:
        push    ebx esi
        mov     ebx, [m_base]
        cmp     [cur_cfg_hide], 0
        jne     .on
        stdcall ev, fmt_ev_cur_off, 0, 0, 0, 0, 0, 0
        jmp     .ret
  .on:  pv lea     esi, [ebx+D2C_DRAWCURSOR]
        cmp     byte [esi], 0E9h                ; already ours (same base re-hooked)?
        jne     .orig
        mov     eax, [esi+1]
        lea     eax, [esi+5+eax]
        cmp     eax, cursor_draw_hook
        jne     .bad
        jmp     .done
  .orig:
        cmp     [pc_one_exe], 0                 ; one-exe patch (1.14d) here, 1.13 at .c113
        je      .c113_2
        ; 1.14d 4684C0: push ebp / mov ebp,esp / sub esp,4Ch (6 bytes, replaced) then
        ; cmp dword [CURSOR_ON],0 (checked, not replaced). No branch into the first 6.
        cmp     dword [esi], 83EC8B55h
        jne     .bad
        cmp     word [esi+4], D2C_DRAWCURSOR_FRAME*100h + 0ECh
        jne     .bad
        cmp     word [esi+6], 3D83h
        jne     .bad
pv      lea     eax, [ebx+D2C_CURSOR_ON]
        cmp     [esi+8], eax
        jne     .bad
        invoke  VirtualProtect, esi, 8, PAGE_EXECUTE_READWRITE, cur_oldprot
        test    eax, eax
        jz      .vpfail
        mov     eax, cursor_draw_hook
        sub     eax, esi
        sub     eax, 5
        mov     word [esi+4], 9000h             ; rel32 byte 3 placeholder + 1 nop
        jmp     .cend_2
  .c113_2:
        cmp     byte [esi], 0A1h                ; mov eax,[base+11C4F0]
        jne     .bad
pv      lea     eax, [ebx+D2C_CURSOR_ON]
        cmp     [esi+1], eax
        jne     .bad
        cmp     word [esi+5], 0EC83h            ; sub esp,imm8
        jne     .bad
        cmp     byte [esi+7], D2C_DRAWCURSOR_FRAME
        jne     .bad
        invoke  VirtualProtect, esi, 8, PAGE_EXECUTE_READWRITE, cur_oldprot
        test    eax, eax
        jz      .vpfail
        mov     eax, cursor_draw_hook
        sub     eax, esi
        sub     eax, 5
        mov     dword [esi+4], 90909000h        ; rel32 byte 3 placeholder + 3 nops
  .cend_2:
        mov     byte [esi+1], al                ; (no other thread runs this code:
        shr     eax, 8                          ;  we are on the main thread, which is
        mov     byte [esi+2], al                ;  the only thread that draws)
        shr     eax, 8
        mov     byte [esi+3], al
        shr     eax, 8
        mov     byte [esi+4], al
        mov     byte [esi], 0E9h
        invoke  VirtualProtect, esi, 8, [cur_oldprot], cur_oldprot
        invoke  FlushInstructionCache, -1, esi, 8
  .done:
pv      lea     eax, [ebx+D2C_CURSOR_ON]
        mov     [cur_flagptr], eax
        cmp     [pc_one_exe], 0                 ; one-exe patch (1.14d) here, 1.13 at .c113
        je      .c113_3
        lea     eax, [esi+6]
        jmp     .cend_3
  .c113_3:
        lea     eax, [esi+8]
  .cend_3:
        mov     [cur_resume], eax
        mov     [cur_patched], 1
        stdcall ev, fmt_ev_cur_patch, esi, cursor_draw_hook, [cur_resume], 0, 0, 0
        jmp     .ret
  .vpfail:
        invoke  GetLastError
        stdcall ev, fmt_ev_patch_fail, esi, eax, 0, 0, 0, 0
        jmp     .ret
  .bad: mov     [cur_patched], 0
        stdcall ev, fmt_ev_cur_bad, esi, [esi], [esi+4], 0, 0, 0
  .ret: pop     esi ebx
        ret

; ---------------------------------------------------------------------------
; cursor_draw_hook: replaces D2Client+16A90 (no args, cdecl, eax not used by
; any caller). Called by the game's frame draw on the main thread.
cursor_draw_hook:
        cmp     [m_cur_hide], 0
        jne     .skip
        cmp     [pc_one_exe], 0                 ; one-exe patch (1.14d) here, 1.13 at .c113
        je      .c113_4
        push    ebp                             ; replayed: the 1.14d prologue
        mov     ebp, esp
        sub     esp, D2C_DRAWCURSOR_FRAME
        jmp     [cur_resume]                    ; -> +6 (cmp dword [CURSOR_ON],0 ...)
  .c113_4:
        mov     eax, [cur_flagptr]              ; replayed: mov eax,[base+11C4F0]
        mov     eax, [eax]
        sub     esp, D2C_DRAWCURSOR_FRAME       ; replayed: sub esp,4Ch
        jmp     [cur_resume]                    ; -> +16A98 (test eax,eax ...)
  .skip:
        inc     [g_cur_skips]
        ret

; ---------------------------------------------------------------------------
; cursor_vis_update: every in-game tick (after interact_after). Decides
; m_cur_hide and logs every change of the reason.
cursor_vis_update:
        mov     eax, CR_OFF
        cmp     [cur_patched], 0
        je      .set
        cmp     [m_ui_active], 0
        je      .world
        call    cur_npc_menu_only               ; the NPC menu alone or the Esc menu: driven
        test    eax, eax                        ; by keys (Up / Down / Enter), no cursor needed
        mov     eax, CR_UI
        jz      .set
  .world:
        mov     eax, CR_ITEM
        mov     ecx, [m_base]
pv      cmp     dword [ecx+D2C_CURSORITEM], 0
        jne     .set
        mov     eax, CR_NOPAD
        mov     edx, [m_pad_t]
        test    edx, edx
        jz      .set
        mov     eax, CR_MOUSE
        mov     ecx, [m_real_mouse_t]
        test    ecx, ecx
        jz      .hide
        sub     ecx, edx
        cmp     ecx, CUR_MOUSE_GRACE_MS         ; signed: real mouse well after the last pad
        jge     .set                            ; input -> the mouse owns the cursor
        ; (a WM_MOUSEMOVE within the grace after a pad input is the game moving the
        ;  cursor itself as a panel closes - seen in test: skill tree closed by B)
  .hide:
        mov     eax, CR_HIDDEN
  .set: xor     ecx, ecx
        test    eax, eax
        setz    cl
        mov     [m_cur_hide], ecx
        cmp     eax, [m_cur_reason]
        je      .ret
        mov     [m_cur_reason], eax
        test    eax, eax
        jnz     .shown
        stdcall ev, fmt_ev_cur_hidden, [g_cur_skips], 0, 0, 0, 0, 0
        cmp     [cur_probed], 0
        jne     .ret
        mov     [cur_probed], 1
        call    cursor_probe
        ret
  .shown:
        stdcall ev, fmt_ev_cur_shown, [cur_reason_names+eax*4], [g_cur_skips], 0, 0, 0, 0
  .ret: ret

; cur_npc_menu_only (UI mode is on) -> eax = 1 when no navigable panel
; (UI_NAV_LO / UI_NAV_HI) other than the NPC menu (UI slot 08: Talk / Trade /
; Cancel ...) is open. The menu is answered with Up / Down / Enter, so the cursor
; stays hidden over the NPC; a vendor, stash etc. opened from it show the cursor
; again. Slot 08 itself is not required: UI mode ends one tick after its panel
; closes (the key goes in synchronously), and in that gap the table already
; shows no navigable panel - without this the cursor flashed for a frame.
; The Esc menu (UI slot 09, with its Options submenus) also gives eax = 1 whatever
; is open under it: it is on top, takes every pad key, and is driven by Up / Down /
; Enter too. Its cursor is parked in the screen corner when it opens (ui_escmenu),
; which the user saw as a stray cursor at the top left; now it is not drawn while
; the pad drives the menu (a real mouse move shows it again, as in world mode).
; Clobbers ecx, edx.
cur_npc_menu_only:
        push    ebx
        mov     ebx, [m_base]
        mov     eax, 1
pv      cmp     dword [ebx+D2C_UI_ESCMENU], 0
        jne     .ret
        xor     eax, eax
        xor     ecx, ecx
  .l:   cmp     ecx, UI_NPCMENU
        je      .n
pv      cmp     dword [ebx+D2C_UITABLE+ecx*4], 0
        je      .n
        mov     edx, UI_NAV_LO
        cmp     ecx, 32
        jb      @f
        mov     edx, UI_NAV_HI
    @@: bt      edx, ecx                        ; bit index mod 32
        jc      .ret                            ; another navigable panel is open
  .n:   inc     ecx
        cmp     ecx, UI_COUNT
        jb      .l
        inc     eax
  .ret: pop     ebx
        ret

; cursor_probe: log the Windows cursor display count of the game thread
; (ShowCursor(FALSE) then ShowCursor(TRUE): net change 0). < 0 = the OS arrow
; is not shown over the game's window.
cursor_probe:
        invoke  ShowCursor, 0
        push    eax
        invoke  ShowCursor, 1
        pop     ecx
        stdcall ev, fmt_ev_cur_os, eax, ecx, 0, 0, 0, 0
        ret

; ---------------------------------------------------------------------------
; merc_panel: LT+L3. Logs whether the player has a hireling (the same test as
; the game's own handler, cmd 36h at +3AEE0), then runs the command anyway:
; without a hireling the game simply does nothing.
merc_panel:
        push    ebx esi
        mov     ebx, [m_base]
        xor     esi, esi                        ; esi = hireling unit id, 0 = none
pv      cmp     dword [ebx+D2C_EXPANSION], 0
        je      .log
        mov     ecx, [m_player]
        test    ecx, ecx
        jz      .log
        mov     ecx, [ecx+UNIT_ID]
pv      mov     eax, [ebx+D2C_PETLIST]
  .walk:
        test    eax, eax
        jz      .log
        cmp     dword [eax+PET_TYPE], PET_HIRELING
        jne     .next
        cmp     [eax+PET_OWNER], ecx
        jne     .next
        cmp     dword [eax+PET_FLAG20], 0
        jne     .next
        mov     edx, [eax+PET_UNITID]
        cmp     edx, -1
        je      .log
        lea     esi, [edx+1]                    ; id+1 (id 0 stays distinguishable)
        jmp     .log
  .next:
        mov     eax, [eax+PET_NEXT]
        jmp     .walk
  .log: test    esi, esi
        jnz     .have
pv      stdcall ev, fmt_ev_merc_none, [ebx+D2C_EXPANSION], 0, 0, 0, 0, 0
        jmp     .run
  .have:
        dec     esi
        stdcall ev, fmt_ev_merc_have, esi, 0, 0, 0, 0, 0
  .run: stdcall run_cmd, CMD_MERC, sz_merc
        pop     esi ebx
        ret
