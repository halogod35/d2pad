; patch/114d.inc - everything d2pad knows about Diablo II LoD 1.14d (Game.exe 1.14.3.71).
;
; Same symbols, same order as src/patch/113c.inc (read its header for the markers).
; Part of the all-patches build (scripts/gen_patchtab.py); a 1.14d-only build for
; development: sh scripts/build.sh --patch 114d release dev
;
; 1.14d has no game DLLs: D2Client, D2Common, D2Win, D2gfx, D2Lang ... are linked
; into Game.exe (image base 400000h, no ASLR flag, but a .reloc section). So:
;   - PATCH_ONE_EXE = 1: every "module base" is GetModuleHandleA(NULL);
;   - every D2C_ / D2W_ value is an RVA in Game.exe (VA - 400000h; the VA is in the
;     comment), and so are the ORD_* values (no ordinals exist);
;   - several functions changed their calling convention (MSVC 2015 recompile):
;     src/inc/gamecall.inc holds the 1.14d call shapes.
;
; Filled in by P8-02 from F:\Projects\Diablo II 1.14d\Game.exe (sha256 631066c1...,
; official LODPatch_114d, P8-01). Each comment keeps the 1.13c value, then "1.14d:"
; the evidence and a confidence [high / medium]. Evidence words:
;   disasm     own capstone disassembly of the 1.14d Game.exe; the comment names the
;              1.14d function and what in it matches the 1.13c function (same strings,
;              assert lines, constants, struct offsets, call order)
;   pair       the 1.13c and 1.14d functions reference their globals in the same
;              order; the 1.14d operand at the same position is the value
;   refs a/b   relocated code references in 1.14d (a) vs 1.13c (b)
;   d2bs       noah-/d2bs D2Ptrs.h / D2Structs.h (1.14d-only fork; "Updated 1.14d")
;   LF         dschu012/d2lootfilter D2Ptrs.h, 1.14d column
;   DD         psi29a/d2decomped docs/research/re/names.tsv (1.14d Game.exe names)
;   [same]     structure offset unchanged; confirmed by the 1.14d code noted
; None of this was run in game yet (P8-02 was static only).

; ===========================================================================
; identity: the runtime patch check (src/inc/patch.inc). Read with pefile from the
; 1.14d Game.exe (P8-01 / P8-02).
; ===========================================================================
PATCH_NAME          equ '1.14d'
PATCH_GAMEVER_MS    = 0001000Eh ; Game.exe FileVersion 1.14.3.71 (VS_FIXEDFILEINFO, pefile) [high]
PATCH_GAMEVER_LS    = 00030047h
; the one module: the process exe (patch.inc calls GetModuleHandleA(NULL) for it)
macro patch_early_modules {
        pmod 'Game.exe', 574DDFBCh, 5BA000h ; PE TimeDateStamp (2016-05-31), SizeOfImage [high]
}
; the per-base check in game_tick compares the "D2Client" and "D2Common" bases,
; which are both the exe in 1.14d, with these: the exe's own identity again
D2CLIENT_TIMESTAMP  = 574DDFBCh ; = Game.exe (1.13c D2Client 4B95CA3Eh) [high]
D2CLIENT_IMAGESIZE  = 5BA000h   ; = Game.exe [high]
D2COMMON_TIMESTAMP  = 574DDFBCh ; = Game.exe (1.13c D2Common 4B95C439h) [high]
D2COMMON_IMAGESIZE  = 5BA000h   ; = Game.exe [high]

; module names: only used as log text in 1.14d (gm_module asks for the exe)
MOD_D2CLIENT        equ 'Game.exe'
MOD_D2COMMON        equ 'Game.exe'
MOD_D2GFX           equ 'Game.exe'
MOD_D2WIN           equ 'Game.exe'
MOD_D2LANG          equ 'Game.exe'

PATCH_ONE_EXE       = 1         ; see src/inc/gamecall.inc
TXT_CLIENT          equ 'Game.exe'
TXT_BADVER          equ 'Game.exe'
TXT_PC_MODS         equ 'Game.exe matches'
TXT_WIN             equ 'Game.exe'   ; module of the game's window procedures (log)

; ===========================================================================
; the former D2Client.dll (Game.exe 44C000..4F4FFF, DD game-srcfiles); RVAs
; ===========================================================================
D2C_TEXT_LO         = 001000h   ; 1.13c: 001000h. Game.exe .text start (pefile) [high]
D2C_TEXT_HI         = 2CC000h   ; 1.13c: 0CE000h. .text 1000h + 2CA5A1h, next section .rdata at 2CC000h [high]
D2C_DATA_RVA        = 30F000h   ; 1.13c: 0DB000h. dev snap / diff only: the D2Client globals lie in
D2C_DATA_SIZE       = 0B7000h   ;  70F000h..7C5FFFh of the exe .data (705000h..994CA3h); 1.13c 49AE0h
; --- movement: ClickMap and the player ---
D2C_CLICKMAP        = 062D00h   ; 462D00. 1.13c: 01BF20h (stdcall, ret 10h). 1.14d: ecx = type, edx = x,
                                ; stack y, flags, ret 8 (gc_clickmap). disasm: GetUIVar(9) busy test, [busy]
                                ; at +23h, GetUnitX/Y on unit types 2/4, stat 0Ah for flag 8, switch type <= 5,
                                ; identical to 1.13c; d2bs ClickMap 0x62D00; 6 callers (44BF40..44C370) [high]
D2C_CLICKMAP_BUSY   = 3A5264h   ; 7A5264. 1.13c: 11C4D8h. disasm: ClickMap +23h cmp / +3Eh 'mov [x],1', the
                                ; frame loop clears it (462920); refs 3/4 [high]
D2C_GETMOUSEXOFF    = 05AFC0h   ; 45AFC0. 1.13c: 03F6C0h. 'mov eax,[7A520C] / sub eax,[7A5214] / ret' = the
                                ; 1.13c body; d2bs GetMouseXOffset 0x5AFC0 [high]
D2C_GETMOUSEYOFF    = 05AFD0h   ; 45AFD0. 1.13c: 03F6D0h. 'mov eax,[7A5208] / ret' right after the X one (as
                                ; in 1.13c); 45AFB0 is an identical copy (d2bs GetMouseYOffset 0x5AFB0) [high]
D2C_GETPLAYERUNIT   = 063DD0h   ; 463DD0. 1.13c: 0A4D60h. 'mov eax,[7A6A70] / ret'; d2bs + LF 0x63DD0, DD
                                ; client_player [high]
D2C_PLAYERUNIT      = 3A6A70h   ; 7A6A70. 1.13c: 11BBFCh. GetPlayerUnit reads it; d2bs PlayerUnit 0x3A6A70 [high]
D2C_MOUSEX          = 3A6AB0h   ; 7A6AB0. 1.13c: 11B828h. getter 468730 (UnitTestSelect compares it with the
                                ; screen width), cursor_click_left 467F20 stores it; d2bs MouseX [high]
D2C_MOUSEY          = 3A6AACh   ; 7A6AAC. 1.13c: 11B824h. getter 468740; d2bs MouseY 0x3A6AAC [high]
D2C_SEL_FLAG_A      = 3A6A94h   ; 7A6A94. 1.13c: 11C2F4h. GetSelectedUnit 467A10 tests it first, clears both
                                ; (as 1.13c +51A80); ClickMap's ground path calls 466FE0 = 'zero both' [high]
D2C_SEL_FLAG_B      = 3A6A98h   ; 7A6A98. 1.13c: 11C2F8h. same functions [high]
D2C_UITABLE         = 3A27C0h   ; 7A27C0. 1.13c: 0FAD80h. GetUIVar 4538D0 'mov eax,[ecx*4+7A27C0]' after
                                ; 'cmp ecx,26h' (d2bs GetUiVar_I 0x538D0); LF UIVar_Game 0x3A27C0 [high]
UI_COUNT            = 26h       ; 1.13c: 26h. GetUIVar asserts slot < 26h [high]
D2C_UI_ESCMENU      = 3A27E4h   ; 7A27E4. 1.13c: 0FADA4h. table + 9*4; ClickMap calls GetUIVar(9) [high]
D2C_AM_ON           = 3A27E8h   ; 7A27E8. 1.13c: 0FADA8h. table + 10*4; d2bs + LF AutomapOn 0x3A27E8 [high]
D2C_AM_SHIFTX       = 3A5188h   ; 7A5188. 1.13c: 11C1E8h. frame offset 459700: x offset 7A5198 = [7A5188] +28h
                                ; (1.13c +60D36: +11C1F8 = [+11C1E8] +28h); arrow handlers 4574F0 / 457500 -+10h;
                                ; reset by 457640 (toggle). LF Offset 0x3A5198 [high]
D2C_AM_SHIFTY       = 3A518Ch   ; 7A518C. 1.13c: 11C1ECh. 7A519C = [7A518C] +0Fh (1.13c +11C1EC +0Fh); handlers
                                ; 4574D0 / 4574E0 [high]
; --- hotkey commands / keyboard ---
D2C_CMDTABLE        = 312698h   ; 712698. 1.13c: 0F4F10h. key-down handler 46A840 (= 1.13c +38BB0, same code):
                                ; 'call [eax*12+712698]' after 'cmp eax,39h'; all 39h entries have the 1.13c
                                ; flags and the same empty slots [high]
CMD_COUNT           = 39h       ; 1.13c: 39h. 46A840 'cmp eax,39h' [high]
CMDT_SIZE           = 12        ; [same] 'lea eax,[eax+eax*2]' / *4 in 46A840 [high]
CMDT_FLAG           = 8         ; [same] 46A8D0 'cmp [ecx*4+7126A0],0' (= table +8) [high]
D2C_CMD_GATE        = 3A7418h   ; 7A7418. 1.13c: 11C434h. 46A8BE 'cmp [7A7418],2' before the flag test, as 1.13c;
                                ; setter 46AA20 (refs 5/44: the 1.13c inline writes are calls now) [high]
D2C_TRADE_STATE     = 3BCBF0h   ; 7BCBF0. 1.13c: 11BC34h. pair: layout cache 4835B0 tests it where 1.13c +90C04
                                ; does; refs 115/111; d2bs ShopCursorType 0x3BCBF0; DD inv modes [high]
D2C_KEYTABLE        = 3A6F90h   ; 7A6F90. 1.13c: 11A2E0h. 46A840 'mov ecx,7A6F90' loop start [high]
D2C_KEYTABLE_END    = 3A7404h   ; 7A7404. 1.13c: 11A754h. 46A840 'cmp ecx,7A7404' loop end [high]
KEYT_VK             = 4         ; [same] 46A860 'movzx eax,word [ecx+4]' [high]
KEYT_SIZE           = 10        ; [same] 46A88A 'add ecx,0Ah' [high]
D2C_HOTKEY_SKILL    = 3C06C8h   ; 7C06C8. 1.13c: 119D30h. hotkey store 4AA0C0 (DD hotkey_slot_store; 1.13c +3CE40)
                                ; '[ecx*4+7C06C8] := edx' (the skill) [high]
D2C_HOTKEY_ITEM     = 3C0768h   ; 7C0768. 1.13c: 119DD0h. same store; 4AA135 copies the picker item id into it;
                                ; skill + 0A0h as in 1.13c [high]
D2C_HOTKEY_LEFT     = 3C07B8h   ; 7C07B8. 1.13c: 119E20h. same store; 4AA116 sets 0 / 1 and turns it into the
                                ; packet's 8000h left flag; skill + 0F0h as in 1.13c [high]
D2C_CLICKFLAGS      = 04BEC0h   ; 44BEC0. 1.13c: 0427C0h. eax = 8 (run held / toggle) | 4 (stand still), the
                                ; 1.13c body (clobbers nothing now); also inlined into 44BF40.. [high]
D2C_STANDSTILL      = 3A0664h   ; 7A0664. 1.13c: 11C3F0h. CLICKFLAGS 3rd test (or 4) [high]
D2C_RUN_HELD        = 3A065Ch   ; 7A065C. 1.13c: 11C3E8h. CLICKFLAGS 1st test [high]
D2C_RUN_TOGGLE      = 3A0660h   ; 7A0660. 1.13c: 11C3ECh. CLICKFLAGS 2nd test; d2bs AlwaysRun 0x3A0660 [high]
D2C_IAT_GETKEYSTATE      = 2CC45Ch ; 6CC45C. 1.13c: 0CF104h. Game.exe import slot user32!GetKeyState (pefile).
                                ; Shared by every former module: 13 code refs (D2Client 7, D2Win edit boxes 4,
                                ; Storm 1 (VK 14h), the CRT thunk); hooked globally (P8-02 report) [high]
D2C_IAT_GETASYNCKEYSTATE = 2CC460h ; 6CC460. 1.13c: 0CF0FCh. user32!GetAsyncKeyState (pefile); 5 refs [high]
D2C_IAT_DATATABLES  = 344304h   ; 744304. 1.13c: 0CE474h (an import slot). 1.14d: the sgptDataTables
                                ; variable itself (gm_dtvar takes its address, no IAT): GetUnitStat 625480 and
                                ; SkillDescOf 4A89D0 read [744304]; d2bs + LF sgptDataTable 0x344304 [high]
; --- units / targeting ---
D2C_UNIT_TABLE      = 3A5E70h   ; 7A5E70. 1.13c: 10A608h. 463990 'shl edx,9 / and eax,7Fh / add edx,7A5E70'
                                ; (the table GetSelectedUnit 467A10 uses, as 1.13c +51A80); d2bs + LF
                                ; ServerSideUnitHashTables 0x3A5E70 [high]
UNIT_HASH_BUCKETS   = 128       ; [same] shl 9 / and 7Fh in 463990 [high]
D2C_GETUNITX        = 05ADF0h   ; 45ADF0. 1.13c: 001630h. int __fastcall(unit), unchanged convention; ClickMap
                                ; calls it; d2bs GetUnitX 0x5ADF0 [high]
D2C_GETUNITY        = 05AE20h   ; 45AE20. 1.13c: 001660h. d2bs GetUnitY 0x5AE20 [high]
D2C_UNITTESTSELECT  = 066870h   ; 466870. 1.13c: 0A68E0h (stdcall, ret 10h). 1.14d: ecx = unit, edx = x,
                                ; stack y, flag, ret 8 (gc_uts): PtInRect gets [ebp+8] / edx as y / x, the
                                ; flag [ebp+0Ch] gates the rect path; same 'CUnit.cpp' line 6EDh, +C4 bit 15h,
                                ; screen-half tests; GetSelectedUnit calls it (unit, 0, 0, 0) [high]
D2C_HOVER_TYPE      = 3A6A8Ch   ; 7A6A8C. 1.13c: 11964Ch. GetSelectedUnit 467A10 passes it as the type (edx) [high]
D2C_HOVER_ID        = 3A6A78h   ; 7A6A78. 1.13c: 119638h. ... and this as the id (ecx) [high]
D2C_PETLIST         = 3BB5BCh   ; 7BB5BC. 1.13c: 11C4D4h. hireling command 36h (469170) -> 478F20 walks
                                ; [7BB5BC]: +4 type 7, +0Ch owner, +20h flag, +30h next (1.13c +3AEE0 inline);
                                ; DD pet list head [high]
D2C_TRADE_NPC       = 3C0D25h   ; 7C0D25. 1.13c: 11971Dh. 4B3230 returns [7C0D25] and the valid flag
                                ; [7C0D29] (+4, as in 1.13c); d2bs RecentInteractId 0x3C0D25 [high]
D2C_NPC_SPEECH      = 3BF1C0h   ; 7BF1C0. 1.13c: 113A80h. 1 while an NPC speech text shows (.\UI\text.cpp):
                                ; set by the speech starters 4A10E0 / 4A1320, cleared by the per-frame draw
                                ; 4A0E70 when the text ends, read by the Esc skip 4A08C0; 8/8 code sites as in
                                ; 1.13c. In game: 0 / 1 / 0 around Tyrael's speech (snapdiff) [high]
D2C_HIRE_LIST       = 3C0D83h   ; 7C0D83. 1.13c: 11977Bh. dd (unaligned): the hire list's list control, 0 = none.
                                ; Read by the pick callback 4B3660 (vtable +2Ch / +34h) and deleted + zeroed
                                ; by the hire packet builder 4B1E80 (as 1.13c +46C00) [high]
D2C_HIRE_PICK       = 0B3660h   ; 4B3660. 1.13c: 047860h. hire list pick callback, no args: PlaySound 4B9A00, index
                                ; [7C0C60] = vtable +2Ch, then Yes/No 4B3610 or the packet 36h builder 4B1E80
                                ; (its only other caller is the Yes answer 4B2E92) [high]
D2C_HIRE_PICK_OP    = 0B3672h   ; 4B3672. 1.13c: 047875h. operand of 'mov ecx,[7C0D83]' at 4B3670 [high]
D2C_GOLD_ACTION     = 3A279Ch   ; 7A279C. 1.13c: 0FAD5Ch. gold dialog kind: set by the opener 454150 (ecx), read
                                ; by the OK callback 454080 (same 0..4 table: packet 50h, trade, 4Fh 14h / 13h) [high]
D2C_GOLD_EDIT       = 3A27A8h   ; 7A27A8. 1.13c: 0FAD68h. the number edit (ctor 4BBD80 at x 102h, y E4h); the arrows
                                ; 453FE0 read it with vtable +2Ch and set it with +38h, as 1.13c [high]
D2C_GOLD_AMOUNT     = 3A2A68h   ; 7A2A68. 1.13c: 11BBB0h. the amount OK sends (arrows 453FE0, OK 454080) [high]
D2C_GOLD_EDIT_VT    = 2DA7CCh   ; 6DA7CC. 1.13c: 0D6870h. the edit's vtable (ctor 4BBD80); +2Ch / +38h wrap the inner
                                ; edit's +2Ch / +3Ch (4BB560 value, 0 above [inner+30h]; 4BB4D0 set) [high]
; --- screen / inventory layout (cache 4835B0 = 1.13c +908C0, same call order) ---
D2C_SCREEN_W        = 31146Ch   ; 71146C. 1.13c: 0DBC48h. pair: UnitTestSelect / picker; d2bs + LF 0x31146C [high]
D2C_SCREEN_H        = 311470h   ; 711470. 1.13c: 0DBC4Ch. d2bs ScreenSizeY 0x311470; '-31h' HUD limit users [high]
D2C_HIRES           = 3A5218h   ; 7A5218. 1.13c: 11B99Ch. pair: pushed to every getter in the cache [high]
D2C_EXPANSION       = 3A04F4h   ; 7A04F4. 1.13c: 119854h. is_expansion 44DCC0 'mov eax,[7A04F4]' (107 callers
                                ; + 8 refs vs 119); d2bs ExpCharFlag 0x3A04F4 [high]
D2C_CURSORITEM      = 3A6ABCh   ; 7A6ABC. 1.13c: 11B834h. 4680A0 'mov eax,[7A6ABC] / ret' (d2bs GetCursorItem
                                ; 0x680A0); DrawCursor reads it [high]
D2C_CURSORMODE      = 3A6AF0h   ; 7A6AF0. 1.13c: 11B864h. cursor item mode (1 empty, 4 held, 6 identify, 7/8 no item):
                                ; DrawCursor 4684EB 'mov eax,[7A6AF0] / cmp eax,6 / jge' before the item cel [high]
D2C_INV_RECT        = 3BCAA0h   ; 7BCAA0. 1.13c: 10B2F8h. pair (cache) [high]
D2C_INV_GRID        = 3BCB88h   ; 7BCB88. 1.13c: 10B3E0h. pair; d2bs InventoryLayout 0x3BCB88 [high]
D2C_BANK_RECT       = 3BCA68h   ; 7BCA68. 1.13c: 10B2C0h. pair [high]
D2C_BANK_GRID       = 3BCB40h   ; 7BCB40. 1.13c: 10B398h. pair [high]
D2C_BIGBANK_RECT    = 3BCAF4h   ; 7BCAF4. 1.13c: 10B34Ch. pair [high]
D2C_BIGBANK_GRID    = 3BCA78h   ; 7BCA78. 1.13c: 10B2D0h. pair; d2bs StashLayout 0x3BCA78 [high]
D2C_CUBE_RECT       = 3BCB30h   ; 7BCB30. 1.13c: 10B388h. pair [high]
D2C_CUBE_GRID       = 3BCB70h   ; 7BCB70. 1.13c: 10B3C8h. pair; d2bs CubeLayout 0x3BCB70 [high]
D2C_STORE_RECT      = 3BCBB0h   ; 7BCBB0. 1.13c: 10B408h. pair (vendor record, inventory_rect 65C180) [high]
D2C_STORE_GRID      = 3BCB58h   ; 7BCB58. 1.13c: 10B3B0h. pair; d2bs StoreLayout 0x3BCB58 [high]
D2C_MERC_RECT       = 3BCB08h   ; 7BCB08. 1.13c: 10B360h. pair [high]
; body-slot rects (cache, component 0..9 in call order): player, mercenary. pair [high]
D2C_INV_COMPS       equ 3BCCA8h, 3BCC94h, 3BCCBCh, 3BCC6Ch, 3BCC80h, 3BCCD0h, 3BCCE4h, 3BCCF8h, 3BCD0Ch, 3BCD20h
D2C_MERC_COMPS      equ 3BCD88h, 3BCD74h, 3BCD9Ch, 3BCD4Ch, 3BCD60h, 3BCDB0h, 3BCDC4h, 3BCDD8h, 3BCDECh, 3BCE00h
D2C_STORE_TAB       = 3BCC04h   ; 7BCC04. 1.13c: 11BC48h. byte: the vendor click 488ABE pushes [7BCC04] with
                                ; STORE_GRID like 1.13c +94A6F; same save / set / restore uses; refs 50/45 [high]
D2C_SKILLPAGE       = 324BECh   ; 724BEC. 1.13c: 0E24F8h. 4AB533 = 1.13c +78240 (class byte, page, *3, table,
                                ; cmp FFFFFF6Bh); skill tree compares SkillDesc +2 with it; refs 12/12 [high]
D2C_SKILLDESC_OF    = 0A89D0h   ; 4A89D0. 1.13c: 0017F0h (eax = id). 1.14d: ecx = id (gc_skilldesc), same body
                                ; (B98h / BA0h / 23Ch, +194h, B94h / B8Ch, 120h); DD skill_desc_record [high]
D2C_PANELOFF_X      = 3A2858h   ; 7A2858. 1.13c: 11B9A0h. stat buttons 4A7827 / inv text x 486AE0 (= 1.13c
                                ; +8BEE0) add it; refs 315/280 [high]
D2C_PANELOFF_Y      = 3A285Ch   ; 7A285C. 1.13c: 11B9A4h. stat buttons 4A7803; refs 313/285 [high]
D2C_STATBTN         = 324A48h   ; 724A48. 1.13c: 0DD810h. the 56 table bytes are identical to 1.13c; read by
                                ; 4A77ED with the 1.13c code (+BCDDD) [high]
D2C_BELTTYPE        = 322354h   ; 722354. 1.13c: 0F5384h. belt draw 499040 (= 1.13c +28DC0) 'mov [722354],eax'
                                ; / '= 2' with assert 0B07h; refs 16/17 [high]
D2C_BELTPOPUP       = 3BEF98h   ; 7BEF98. 1.13c: 11C46Ch. 499040: cleared unless slot 1Fh / [7BEF9C], forced 0
                                ; in the Esc menu, then tested - the 1.13c sequence; refs 11/12 [high]
; --- cursor hook (cursor.inc) ---
D2C_DRAWCURSOR      = 0684C0h   ; 4684C0. 1.13c: 016A90h. DD cursor_draw: with [7A6B08] set, the item cel at the
                                ; mouse (cursor item, kind 4) or the hand; plain ret, 5 callers. Expected bytes
                                ; (1.14d shape): 55 8B EC 83 EC <FRAME> 83 3D <base+D2C_CURSOR_ON> 00 [high]
D2C_CURSOR_ON       = 3A6B08h   ; 7A6B08. 1.13c: 11C4F0h. DrawCursor +6 'cmp dword [7A6B08],0' [high]
D2C_DRAWCURSOR_FRAME = 4Ch      ; 1.13c: 4Ch. 'sub esp,4Ch' at +3 (checked, replayed with push ebp / mov ebp,esp) [high]
; --- belt refill / items (refill.inc, items.inc) ---
D2C_SEND_BYTE_DWORD = 078680h   ; 478680. 1.13c: 014940h (al id, ecx dword). 1.14d: cl = id, edx = dword, ret;
                                ; 5-byte packet through the sender 478350 (edi = length; d2bs SendGamePacket_I) [high]
D2C_SEND_BYTE_3DW   = 0786D0h   ; 4786D0. 1.13c: 0148E0h (al, ecx, edx, stack; ret 4). 1.14d: cl = id, edx =
                                ; dword 1, stack dword 2, dword 3, ret 8; 13-byte packet (edi = 0Dh) [high]
D2C_ITEM_BUSY       = 0C2240h   ; 4C2240. 1.13c: 081CB0h (eax = item). 1.14d: ecx = item; same body: item stat
                                ; list flag 2, else the player's state 36h [high]
D2C_ITEM_MARK       = 0C21F0h   ; 4C21F0. 1.13c: 081CE0h (eax = item). 1.14d: ecx = item; same body (state 36h,
                                ; 'push 0Ch / 2 / 0' list, callback 4C21E0) [high]
D2C_PLAYSOUND       = 0B9A00h   ; 4B9A00. 1.13c: 088A70h (ebx = id, 4 stack args, ret 10h). 1.14d: ecx = id,
                                ; edx = arg 1, stack args 2..4, ret 0Ch; same body (sound on, id > 0, 8Eh-byte
                                ; row, byte +3Ch, word +45h); 238 callers [high]
; --- skill picker (picker.inc): 4A9A00 = 1.13c +3CFA0 (spellsel.cpp line 23Dh both) ---
D2C_PK_SIDE         = 3C07FCh   ; 7C07FC. 1.13c: 11C420h. picker build 4AA7E0 tests it before 'mov byte
                                ; [count],0' (1.13c +3EC0F) [high]
D2C_PK_X            = 3C0300h   ; 7C0300. 1.13c: 119968h. 4A9A0D '[eax*4+7C0300] := edi' [high]
D2C_PK_Y            = 3C03F0h   ; 7C03F0. 1.13c: 119A58h. 4A9A26 [high]
D2C_PK_SKILL        = 3C04E0h   ; 7C04E0. 1.13c: 119B48h. 4A9A3B; DD 'the picker array 0x7c04e0' [high]
D2C_PK_ITEM         = 3C05D0h   ; 7C05D0. 1.13c: 119C38h. 4A9A4D [high]
D2C_PK_COUNT        = 3C06C0h   ; 7C06C0. 1.13c: 119D28h. byte, 4A9A5E 'add byte [7C06C0],1' [high]
; --- item labels (interact.inc label_nav) ---
D2C_LBL_LIST        = 3C54A8h   ; 7C54A8. 1.13c: 11FEF8h. 4C0810 'lea edi,[edi+edi*8] / shl edi,5 / add
                                ; edi,7C54A8' (120h entries, unit +10h, at most 20h); refs 3/3 [high]
D2C_LBL_COUNT       = 3C54A0h   ; 7C54A0. 1.13c: 117800h. 4C0640 hit loop 'cmp esi,[7C54A0]'; refs 7/7 [high]

; ===========================================================================
; the former D2Win.dll (Game.exe 4F9xxx..516xxx); RVAs
; ===========================================================================
D2W_FIRSTCTL        = 3D55BCh   ; 7D55BC. 1.13c: 214A0h. mouse dispatch 4F9B60 falls back to it when the modal
                                ; start is 0 (1.13c +17DD4); d2bs FirstControl 0x3D55BC [high]
D2W_FOCUSCTL        = 3D55CCh   ; 7D55CC. 1.13c: 214B0h. 4F9B63; d2bs FocusedControl 0x3D55CC [high]
D2W_MODALCTL        = 3D55D4h   ; 7D55D4. 1.13c: 214B8h. 4F9B75 / 4F9B9B, then FirstControl; refs 13/14 [high]
D2W_IAT_BITMASKS    = 2CE268h   ; 6CE268. 1.13c: 1B17Ch (an import slot). 1.14d: Fog's gdwBitMasks array itself
                                ; (gm_bitmasks takes its address): dd 1, 2, 4, 8 ...; the button ctor 501290 ORs
                                ; [6CE268] and [6CE270] into +8 (1.13c: mask[0], mask[2]) [high]

; ===========================================================================
; "ordinals": 1.14d exports none - these are RVAs of the functions in Game.exe
; ===========================================================================
ORD_GFX_GETHWND     = 0F59A0h   ; 4F59A0. 1.13c: #10048. 'mov eax,[7C8CBC] / ret'; d2bs GetHwnd 0xF59A0 [high]
ORD_GFX_PLAYMOVIE   = 0F5D90h   ; 4F5D90. 1.13c: #10027. stdcall (path, flags, callback) ret 0Ch -> renderer
                                ; table +38h (assert 2DCh; 1.13c 2D8h); cinematic_play 431870 calls it; DD
                                ; renderer_cutscene_setup. Expected bytes (1.14d shape): 55 8B EC A1 imm32 85 C0.
                                ; The Bink loop 6BBE40 ends on WM_CHAR / WM_LBUTTONDOWN like 1.13c [high]
ORD_MAPTOABSSCREEN  = 243260h   ; 643260. 1.13c: #11087. stdcall ret 8, same body; d2bs + LF 0x243260 [high]
ORD_GETUNITSTAT     = 225480h   ; 625480. 1.13c: #10973. stdcall ret 0Ch, unit +5Ch, tables +BD4h / +BCCh;
                                ; d2bs + LF 0x225480 [high]
ORD_GOLDLIMIT       = 222E70h   ; 622E70. 1.13c: #10049. inventory gold limit: GetUnitStat(unit, 0Ch, 0) * 2710h,
                                ; stdcall ret 4 (the only 'imul eax,eax,2710h' in Game.exe) [high]
ORD_ISTOWNBYROOM    = 21AB00h   ; 61AB00. 1.13c: #10057. stdcall ret 4: room +10h -> +58h -> +1D0h (66BAB0),
                                ; then the 6Ch-entry town table (6426A0), the 1.13c body; 135 callers [high]
ORD_GETITEMDIMS     = 2286C0h   ; 6286C0. 1.13c: #10114. stdcall ret 14h, ItemsTxt +10Fh / +110h, same body [high]
ORD_CLASSSKILLCOUNT = 246140h   ; 646140. 1.13c: #11120. stdcall ret 4, tables +BA4h [class] [high]
ORD_CLASSSKILLID    = 2460F0h   ; 6460F0. 1.13c: #10044. stdcall ret 8, +BA4h / +BA8h / +BACh, same body [high]
ORD_INVRECORD       = 221050h   ; 621050. 1.13c: #10584. stdcall (unit, page, expansion) ret 0Ch, assert 0A2Fh
                                ; both; the cache calls it with (unit, 0, is_expansion()) [high]
ORD_INVRECT         = 25C180h   ; 65C180. 1.13c: #11012. stdcall ret 0Ch; record*10h + hires, F0h records,
                                ; asserts 7Fh / 8Ch as 1.13c; DD inventory_rect [high]
ORD_INVGRID         = 25C1F0h   ; 65C1F0. 1.13c: #10760. stdcall ret 0Ch; copies 18h bytes from +10h, assert
                                ; 97h as 1.13c [high]
ORD_BELTBOXES       = 260CB0h   ; 660CB0. 1.13c: #10991. stdcall (type, hires, out) ret 0Ch, assert 83h,
                                ; 'rep movsd' 42h dwords: the 1.13c body [high]
ORD_ITEMBELTABLE    = 22BAD0h   ; 62BAD0. 1.13c: #10792. stdcall ret 4, ItemTypes (BF8h / BFCh, E4h) +19h [high]
ORD_ITEMPAGE        = 228250h   ; 628250. 1.13c: #10020. stdcall ret 4, ItemData +45h, 'or al,FFh'; DD [high]
ORD_GETITEMTYPE     = 22B400h   ; 62B400. 1.13c: #11088. stdcall ret 4, assert 67Dh (1.13c 67Eh); the belt draw
                                ; compares it with 13h as 1.13c [high]
ORD_GETLOCALETEXT   = 124A30h   ; 524A30. 1.13c: D2Lang #10003. __fastcall cx = id, unchanged; 'cmp si,4E20h'
                                ; patch-string range; d2bs GetLocaleText 0x124A30 [high]

; ===========================================================================
; D2Common data tables (sgptDataTables = [744304]) and .txt record layouts. The
; 1.14d Patch_D2.mpq data equals 1.13d's (P8-01); the record layouts are code.
; ===========================================================================
DT_SKILLSTXT        = 0B98h     ; [same] SkillDescOf 4A89D0 / DD skill_row 45C4B0 [high]
DT_SKILLSCOUNT      = 0BA0h     ; [same] same [high]
SKILLSTXT_SIZE      = 23Ch      ; [same] 'imul ecx,ecx,23Ch' in 4A89D0 [high]
SKT_FLAGS           = 04h       ; [same] DD skill_row_byte5_bit0 (byte +5 of the flags dword) [high]
SKT_RANGE           = 14h       ; [same] 462BFA 'movsx eax,byte [row+14h] / sub eax,1' = 1.13c +1BC9D [high]
DT_ITEMTYPES        = 0BF8h     ; [same] ItemBeltable 62BAD0 [high]
DT_ITEMTYPESCOUNT   = 0BFCh     ; [same] same [high]
ITEMTYPES_SIZE      = 0E4h      ; [same] same ('imul eax,eax,0E4h', +19h Beltable) [high]
MONTXT_FLAGS        = 0Ch       ; [same] d2bs MonsterTxt flag1 0x0C [high]
MONTXT_NAMESTR      = 06h       ; [same] d2bs MonsterTxt nLocaleTxtNo 0x06 [high]
SKD_PAGE            = 2         ; [same] skill tree 4AB8D6 'movsx ecx,byte [desc+2]' vs [SKILLPAGE] [high]
SKD_ROW             = 3         ; [same] 4AB8E2 'mov al,[desc+3]' -> row y [high]
SKD_COL             = 4         ; [same] D2MOO SkillDescTxt [high]
BELT_BUF_SIZE       = 108h      ; [same] ORD_BELTBOXES copies 42h dwords [high]
BELT_COUNT_OFF      = 4         ; [same] belt draw 'cmp byte [buf+4],bl' (499190) [high]
BELT_BOX_OFF        = 8         ; [same] belt_box_rect 660D5C 'lea eax,[box*16+row+8]' [high]
STATBTN_STRIDE      = 14        ; [same] the 56-byte table is byte-identical [high]
STATBTN_N           = 4         ; [same] [high]
; InvGrid / InvRect: ORD_INVGRID / ORD_INVRECT copy the same fields as 1.13c [same] [high]
LAY_COLS            = 0
LAY_ROWS            = 1
LAY_LEFT            = 4
LAY_RIGHT           = 8
LAY_TOP             = 0Ch
LAY_BOTTOM          = 10h
LAY_CW              = 14h
LAY_CH              = 15h
RECT_L              = 0
RECT_R              = 4
RECT_T              = 8
RECT_B              = 0Ch
COMP_W              = 10h       ; [same] (log only)
COMP_H              = 11h       ; [same] (log only)

; ===========================================================================
; game structures: d2bs D2Structs.h (1.14d) agrees with every value; the code
; noted confirms the ones d2pad depends on most [same] [high]
; ===========================================================================
UNIT_TYPE           = 00h       ; GetUnitX 'mov eax,[ecx]'
UNIT_TXT            = 04h       ; GetItemDims 'mov eax,[eax+4]'
UNIT_ID             = 0Ch       ; unit chain 463940 'cmp [eax+0Ch],ecx'
UNIT_MODE           = 10h       ; d2bs dwMode; 464AAE 'cmp [esi+10h],2'
UNIT_DATA           = 14h       ; ItemPage 'mov eax,[eax+14h]'
UNIT_PPATH          = 2Ch       ; GetUnitX 'mov ecx,[ecx+2Ch]'
UNIT_INVENTORY      = 60h       ; belt draw 'mov eax,[eax+60h]'
UNIT_OWNERTYPE      = 94h       ; d2bs dwOwnerType
UNIT_OWNERID        = 98h       ; d2bs dwOwnerId
UNIT_INFO           = 0A8h      ; d2bs pInfo
UNIT_FLAGS          = 0C4h      ; UnitTestSelect '[ebx+0C4h] shr 15h'
UNIT_HASHNEXT       = 0E4h      ; unit chain 463955 'mov eax,[eax+0E4h]'
PATH_FIXX           = 00h       ; d2bs Path
PATH_X              = 02h
PATH_FIXY           = 04h
PATH_Y              = 06h
PATH_ROOM1          = 1Ch
ROOM1_ROOM2         = 10h       ; IsTownByRoom / room_level_id 61A1B0 'mov ecx,[eax+10h]'
ROOM2_LEVEL         = 58h       ; 66BAB0 'mov eax,[ecx+58h]'
LEVEL_NO            = 1D0h      ; 66BAB3 'mov eax,[eax+1D0h]'
INFO_LEFT           = 08h       ; d2bs Info
INFO_RIGHT          = 0Ch
MONDATA_TXT         = 00h       ; d2bs MonsterData / 464AA2 'mov ecx,[eax]'
PLAYERNAME_LEN      = 16        ; d2bs PlayerData szName[10h]
INV_FIRSTITEM       = 0Ch       ; d2bs Inventory pFirstItem
ITEMDATA_BODYLOC    = 44h       ; d2bs ItemData
ITEMDATA_LOC        = 45h       ; ItemPage 'mov al,[eax+45h]'
ITEMDATA_NEXT       = 64h       ; d2bs ItemData pNextInvItem
ITEMDATA_NODE       = 69h       ; d2bs ItemData NodePage
ITEMPATH_X          = 0Ch       ; GetUnitX on items 'mov eax,[eax+0Ch]'
ITEMPATH_Y          = 10h       ; d2bs ItemPath
PET_TYPE            = 04h       ; pet walk 478F40 (D2C_PETLIST)
PET_UNITID          = 08h       ; 478F62
PET_OWNER           = 0Ch       ; 478F45
PET_FLAG20          = 20h       ; 478F4E
PET_NEXT            = 30h       ; 478F53
LBLG_SIZE           = 120h      ; label layout 4C08DF (D2C_LBL_LIST)
LBLG_L              = 00h       ; 4C0640 hit loop reads +0 / +4 / +8 / +0Ch like 1.13c
LBLG_T              = 04h
LBLG_R              = 08h
LBLG_B              = 0Ch
LBLG_UNIT           = 10h       ; 4C08EF 'mov [edi+10h],ebx'
LBLG_TEXT           = 14h
LBL_MAX             = 32        ; 4C08D6 'cmp edi,20h'
; D2Win controls: the 1.14d constructors (button 501290, edit box 5001D0) write
; the 1.13c offsets; text box 4FB6A0, image 4FD5D0, scrollbar 508120 read them
CTL_TYPE            = 00h       ; button ctor 'mov [esi],6'
CTL_FLAGS           = 08h       ; ctor ORs mask[0] / mask[2] into +8; image hit test tests them
CTL_X               = 0Ch
CTL_Y               = 10h       ; image hit test: y - h from +10h / +18h
CTL_SX              = 14h
CTL_SY              = 18h
CTL_NEXT            = 3Ch       ; mouse dispatch 4F9BD3 'mov esi,[esi+3Ch]'
CTL_BTN_STYLE       = 40h       ; button ctor
CTL_BTN_STATE       = 44h       ; button ctor
CTL_BTN_TEXT        = 64h       ; button ctor 'lea ecx,[esi+64h]' + wide copy (d2bs's +6Ch does not hold)
CTL_EDIT_TEXT       = 5Ch       ; edit box ctor 'mov word [esi+5Ch],di', cursor +25Ch
CTL_DUMP            = 40h       ; dev log only
TB_FIRSTLINE        = 48h       ; text box 4FB6D6 'mov edi,[ecx+48h]'
CTXT_NEXT           = 1Ch       ; text box 4FB6E0 'mov ebx,[edi+1Ch]'
SB_MAX              = 48h       ; scrollbar 508179 'mov ebx,[esi+48h]'
SB_POS              = 4Ch       ; scrollbar 5081BD 'mov edi,[esi+4Ch]'
IMG_HOTSPOTS        = 48h       ; image 4FD632 'mov eax,[eax+48h]' (assert 159h as 1.13c)
CTL_EDIT            = 1         ; edit box ctor 'mov [esi],1'
CTL_IMAGE           = 2         ; image 'cmp [eax],2'
CTL_TEXTBOX         = 4         ; text box 'cmp [ecx],4'
CTL_SCROLL          = 5
CTL_BUTTON          = 6
CTL_LIST            = 7
CTL_SMACK           = 9

PATCH_FILE_OK = 1
