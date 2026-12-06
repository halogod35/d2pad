; patch/113d.inc - TEMPLATE for Diablo II LoD 1.13d. NOT FILLED IN YET.
;
; Same symbols, same order as src/patch/113c.inc (read its header for what each
; marker means). Build: sh scripts/build.sh --patch 113d release
;
; How to fill it in (P7-03):
;   1. Delete the 'display' / 'err' guard below.
;   2. Replace every TODO value. "1.13c: <value>" is what the symbol is in 1.13c, and
;      the rest of the comment says what it is and how it was found there:
;        BH       BH (slashdiablo-maphack) D2Ptrs.h has a 1.13d column for most
;                 D2Client RVAs and D2Common ordinals.
;        disasm   find the same function in the 1.13d module: search for the 1.13c
;                 function's bytes with the relocated operands masked, or follow the
;                 named caller / string; capstone + pefile in _research/pylibs.
;        snapdiff dev build in game: script 'snap' / 'diff' ops (docs/DEVELOPMENT.md).
;      D2Common ordinals are renumbered in 1.13d: never copy a 1.13c ordinal.
;   3. Lines marked "TODO verify (1.13c value kept ...)" are structure layouts believed
;      unchanged; confirm each one (BH D2Structs.h is shared by 1.13c and 1.13d) and
;      drop the TODO.
;   4. Identity (already filled in by P7-02 from the 1.13d files: PE TimeDateStamp /
;      SizeOfImage of D2Win, D2gfx, D2Lang, D2Client, D2Common; Game.exe 1.0.13.64).
;   5. Check the hook byte shapes: D2Client DrawCursor must start A1 imm32 / 83 EC imm8
;      and D2gfx PlayMovie A1 imm32 / 85 C0, else cursor.inc / movie.inc need work.
;   6. Build release + dev, then test in game (P7-04).

display 'd2pad: src/patch/113d.inc is a template - fill in every TODO first (see its header)', 13, 10
err
; ===========================================================================
; identity: the runtime patch check (src/inc/patch.inc) compares these with the
; running game before d2pad does anything. Values read with pefile from the
; 1.13d files in F:\Projects\Diablo II 1.13d (official LODPatch_113d, P7-01). DONE.
; ===========================================================================
PATCH_NAME          equ '1.13d'
PATCH_GAMEVER_MS    = 00010000h ; Game.exe FileVersion 1.0.13.64 (1.13c: 1.0.13.60), pefile VS_FIXEDFILEINFO; verified
PATCH_GAMEVER_LS    = 000D0040h ;   on the extracted 1.13d Game.exe (P7-02)
; modules mapped when d2pad loads (Game.exe imports D2Win + D2gfx, D2Win imports
; D2Lang and ijl11): checked at start-up, before the movie hook / subclassing.
; pmod name, PE TimeDateStamp, SizeOfImage
macro patch_early_modules {
        pmod 'D2Win.dll',  4E9DE451h, 0CF000h  ; 1.13c: 4B95C21Dh, 0CF000h (read with pefile from the 1.13d folder, P7-02)
        pmod 'D2gfx.dll',  4E9DE403h, 021000h  ; 1.13c: 4B95C154h, 021000h
        pmod 'D2Lang.dll', 4E9DE347h, 014000h  ; 1.13c: 4B95C108h, 014000h
}
; modules loaded later (D2Client with each game, D2Common by D2Client / D2Launch):
; checked on the main thread each time a new D2Client base is seen (game.inc).
D2CLIENT_TIMESTAMP  = 4E9DE60Ah ; 1.13c: 4B95CA3Eh. D2Client.dll PE TimeDateStamp
D2CLIENT_IMAGESIZE  = 136000h   ; 1.13c: 135000h. D2Client.dll SizeOfImage
D2COMMON_TIMESTAMP  = 4E9DE3E3h ; 1.13c: 4B95C439h. D2Common.dll PE TimeDateStamp
D2COMMON_IMAGESIZE  = 0AF000h   ; 1.13c: 0A9000h. D2Common.dll SizeOfImage

; module file names (1.14d has none of them: everything is in Game.exe)
MOD_D2CLIENT        equ 'D2Client.dll'
MOD_D2COMMON        equ 'D2Common.dll'
MOD_D2GFX           equ 'D2gfx.dll'
MOD_D2WIN           equ 'D2Win.dll'
MOD_D2LANG          equ 'D2Lang.dll'

; ===========================================================================
; D2Client.dll (1.13c preferred base 6FAB0000; d2pad only uses base + RVA)
; ===========================================================================
D2C_TEXT_LO         = TODO ; 1.13c: 001000h. .text start  } run_cmd only calls a hotkey handler that lies
D2C_TEXT_HI         = TODO ; 1.13c: 0CE000h. .text end    } inside D2Client .text (section table)
D2C_DATA_RVA        = TODO ; 1.13c: 0DB000h. .data start  } dev snap / diff (section table)
D2C_DATA_SIZE       = TODO ; 1.13c: 49AE0h. .data VirtualSize
; --- movement: ClickMap and the player ---
D2C_CLICKMAP        = TODO ; 1.13c: 01BF20h. void __stdcall ClickMap(type, x, y, flags), ret 10h. BH/D2BS; disasm.
                                ; Signature check (game.inc): starts 'A1 <base+D2C_UI_ESCMENU>'
D2C_CLICKMAP_BUSY   = TODO ; 1.13c: 11C4D8h. set by ClickMap, cleared by the frame loop: 1 click / frame. disasm of ClickMap
D2C_GETMOUSEXOFF    = TODO ; 1.13c: 03F6C0h. eax = [+119960h] - [+11C418h]. BH GetMouseXOffset
D2C_GETMOUSEYOFF    = TODO ; 1.13c: 03F6D0h. eax = [+11995Ch]. BH GetMouseYOffset
D2C_GETPLAYERUNIT   = TODO ; 1.13c: 0A4D60h. 'mov eax,[base+D2C_PLAYERUNIT] / ret' (signature check). BH GetPlayerUnit
D2C_PLAYERUNIT      = TODO ; 1.13c: 11BBFCh. UnitAny* of the player. BH PlayerUnit
D2C_MOUSEX          = TODO ; 1.13c: 11B828h. game cursor x. BH MouseX
D2C_MOUSEY          = TODO ; 1.13c: 11B824h. game cursor y. BH MouseY
D2C_SEL_FLAG_A      = TODO ; 1.13c: 11C2F4h. hovered-unit state; ClickMap's ground path zeroes both. disasm of ClickMap
D2C_SEL_FLAG_B      = TODO ; 1.13c: 11C2F8h
D2C_UITABLE         = TODO ; 1.13c: 0FAD80h. DWORD[UI_COUNT], non-zero = panel open. BH UIVars / D2BS GetUIVar
UI_COUNT            = TODO ; 1.13c: 26h. entries of the UI table
D2C_UI_ESCMENU      = TODO ; 1.13c: 0FADA4h. UI slot 9; the first thing ClickMap reads (signature check)
D2C_AM_ON           = TODO ; 1.13c: 0FADA8h. automap shown (BH / D2BS AutomapOn; flipped by the Tab toggle +3B8B0)
D2C_AM_SHIFTX       = TODO ; 1.13c: 11C1E8h. automap user shift x / y (arrow-key handlers +5FB10..40 add +-16;
D2C_AM_SHIFTY       = TODO ; 1.13c: 11C1ECh. reset by the toggle; added into the frame offset +11C1F8). disasm (mappan.inc)
; --- hotkey commands / keyboard ---
D2C_CMDTABLE        = TODO ; 1.13c: 0F4F10h. {down handler, up handler, flag} x CMD_COUNT, indexed by command id.
                                ; disasm of the WM_KEYDOWN handler +38BB0 (call [table+id*12])
CMD_COUNT           = TODO ; 1.13c: 39h. entries of the command table
CMDT_SIZE           = 12 ; TODO verify (1.13c value kept: believed the same) entry size (run_cmd scales by *3*4: asserted in d2pad.inc)
CMDT_FLAG           = 8 ; TODO verify (1.13c value kept: believed the same) entry: flag (non-zero = allowed while D2C_CMD_GATE == 2)
D2C_CMD_GATE        = TODO ; 1.13c: 11C434h. in-game keyboard mode 0 chat / 1 normal / 2 trade panel. disasm of +38BB0
D2C_TRADE_STATE     = TODO ; 1.13c: 11BC34h. shop / trade cursor state (5 = Yes/No prompt). disasm of +95F80 / +972D0
D2C_KEYTABLE        = TODO ; 1.13c: 11A2E0h. key-binding table {dd cmd, dw vk, dd primary} ... disasm of the +38BB0
D2C_KEYTABLE_END    = TODO ; 1.13c: 11A754h. ... up to here                                  lookup loop bounds
KEYT_VK             = 4 ; TODO verify (1.13c value kept: believed the same) entry: virtual key (word, FFFF = none)
KEYT_SIZE           = 10 ; TODO verify (1.13c value kept: believed the same) entry size
D2C_HOTKEY_SKILL    = TODO ; 1.13c: 119D30h. dd[16] skill id per skill hotkey (-1 = unassigned). disasm of +3D180 (packet 51h)
D2C_HOTKEY_ITEM     = TODO ; 1.13c: 119DD0h. dd[16] item id (charges / scrolls), -1 = none
D2C_HOTKEY_LEFT     = TODO ; 1.13c: 119E20h. dd[16] != 0: the hotkey puts the skill on the LEFT hand
D2C_CLICKFLAGS      = TODO ; 1.13c: 0427C0h. eax = 8 (run key / always-run) | 4 (stand still); clobbers ecx only. disasm (ClickMap callers)
D2C_STANDSTILL      = TODO ; 1.13c: 11C3F0h. 1 while stand-still is held (command 24h / per-frame poll +43310)
D2C_RUN_HELD        = TODO ; 1.13c: 11C3E8h. command 22h 'Run' held (+3AE40 down / +3ADF0 up)
D2C_RUN_TOGGLE      = TODO ; 1.13c: 11C3ECh. command 23h 'Toggle Run/Walk' (+39C60 flips it)
D2C_IAT_GETKEYSTATE      = TODO ; 1.13c: 0CF104h. D2Client IAT slot of user32!GetKeyState (pefile import table)
D2C_IAT_GETASYNCKEYSTATE = TODO ; 1.13c: 0CF0FCh. D2Client IAT slot of user32!GetAsyncKeyState
D2C_IAT_DATATABLES  = TODO ; 1.13c: 0CE474h. D2Client IAT slot -> D2Common 'sgptDataTables' (exported data, pefile)
; --- units / targeting ---
D2C_UNIT_TABLE      = TODO ; 1.13c: 10A608h. UnitAny* [type][UNIT_HASH_BUCKETS]; bucket = id & 7Fh. disasm of the lookup
                                ; +A4E20; LF / D2BS 'ServerSideUnitHashTables'
UNIT_HASH_BUCKETS   = 128 ; TODO verify (1.13c value kept: believed the same) buckets per unit type (code uses shl 9 / and 7Fh / +200h: asserted)
D2C_GETUNITX        = TODO ; 1.13c: 001630h. int __fastcall(UnitAny*). BH GetUnitX
D2C_GETUNITY        = TODO ; 1.13c: 001660h. BH GetUnitY
D2C_UNITTESTSELECT  = TODO ; 1.13c: 0A68E0h. BOOL __stdcall(UnitAny*, 0, 0, 0) - what GetSelectedUnit (+51A80) uses. disasm
D2C_HOVER_TYPE      = TODO ; 1.13c: 11964Ch. hovered unit type  } read by GetSelectedUnit when
D2C_HOVER_ID        = TODO ; 1.13c: 119638h. hovered unit id    } [D2C_SEL_FLAG_A] != 0. disasm of +51A80
D2C_PETLIST         = TODO ; 1.13c: 11C4D4h. first pet record (hireling command 36h +3AEE0 walks it). disasm
D2C_TRADE_NPC       = TODO ; 1.13c: 11971Dh. dd (unaligned) id of the NPC traded with; +4 = valid flag. snapdiff + xrefs
D2C_NPCDLG_DEPTH    = TODO ; 1.13c: 10B208h. NPC dialog stack depth (speech / menu / Talk submenu). snapdiff + xrefs
; --- screen / inventory layout (cache filled by +408C0 from inventory.txt) ---
D2C_SCREEN_W        = TODO ; 1.13c: 0DBC48h. 640 / 800. BH ScreenSizeX
D2C_SCREEN_H        = TODO ; 1.13c: 0DBC4Ch. 480 / 600. BH ScreenSizeY
D2C_HIRES           = TODO ; 1.13c: 11B99Ch. 'high-res' flag passed to the D2Common inventory-record getters. disasm of +408C0
D2C_EXPANSION       = TODO ; 1.13c: 119854h. != 0: LoD (6x8 'Big Bank' stash). BH Expansion / disasm
D2C_CURSORITEM      = TODO ; 1.13c: 11B834h. UnitAny* held on the cursor (GetCursorItem +16020 = mov eax,[+11B834]). BH
D2C_INV_RECT        = TODO ; 1.13c: 10B2F8h. player record (class): InvRect. disasm of +408C0 (#11012 / #10760 / #10701
D2C_INV_GRID        = TODO ; 1.13c: 10B3E0h. calls, in order)  InvGrid
D2C_BANK_RECT       = TODO ; 1.13c: 10B2C0h. record 8  'Bank Page 1' (classic 6x4 stash)
D2C_BANK_GRID       = TODO ; 1.13c: 10B398h
D2C_BIGBANK_RECT    = TODO ; 1.13c: 10B34Ch. record 12 'Big Bank Page 1' (LoD 6x8 stash)
D2C_BIGBANK_GRID    = TODO ; 1.13c: 10B2D0h
D2C_CUBE_RECT       = TODO ; 1.13c: 10B388h. record 9  'Transmogrify Box'
D2C_CUBE_GRID       = TODO ; 1.13c: 10B3C8h
D2C_STORE_RECT      = TODO ; 1.13c: 10B408h. record of the NPC traded with ('Monster' = 5)
D2C_STORE_GRID      = TODO ; 1.13c: 10B3B0h
D2C_MERC_RECT       = TODO ; 1.13c: 10B360h. record 13 'Hireling'
; body-slot rects cached by +408C0 (#10701 component 0..9, in call order): player, mercenary
D2C_INV_COMPS       equ TODO ; 1.13c: 11BCF0h, 11BCDCh, 11BD04h, 11BCB4h, 11BCC8h, 11BD18h, 11BD2Ch, 11BD40h, 11BD54h, 11BD68h
D2C_MERC_COMPS      equ TODO ; 1.13c: 11BDD0h, 11BDBCh, 11BDE4h, 11BD94h, 11BDA8h, 11BDF8h, 11BE0Ch, 11BE20h, 11BE34h, 11BE48h
D2C_STORE_TAB       = TODO ; 1.13c: 11BC48h. byte: shown vendor tab 0..3. snapdiff
D2C_SKILLPAGE       = TODO ; 1.13c: 0E24F8h. dd: shown skill-tree page 1..3. snapdiff
D2C_SKILLDESC_OF    = TODO ; 1.13c: 017F0h. eax = skill id -> eax = SkillDesc* (sgptDataTables +B98 / +194 / +B8C). disasm
D2C_PANELOFF_X      = TODO ; 1.13c: 11B9A0h. panel x offset used by the skill-tree icon formula (+27C50). disasm
D2C_PANELOFF_Y      = TODO ; 1.13c: 11B9A4h. (+27CA0)
D2C_STATBTN         = TODO ; 1.13c: 0DD810h. character-panel '+' button table (4 x 14 bytes). disasm of +BDE00..+BDF80
D2C_BELTTYPE        = TODO ; 1.13c: 0F5384h. belts.txt row of the equipped belt (2 = none). disasm of the belt draw +28DC0
D2C_BELTPOPUP       = TODO ; 1.13c: 11C46Ch. != 0 while the belt pop-up shows (mouse-move handler +26FA0). disasm
; --- cursor hook (cursor.inc) ---
D2C_DRAWCURSOR      = TODO ; 1.13c: 016A90h. per-frame in-game cursor draw. disasm (frame draw; cursor-state table +F8558).
                                ; Expected bytes: A1 <base+D2C_CURSOR_ON> / 83 EC <D2C_DRAWCURSOR_FRAME>
D2C_CURSOR_ON       = TODO ; 1.13c: 11C4F0h. cursor system initialised (the 'mov eax,[...]' the hook replays)
D2C_DRAWCURSOR_FRAME = TODO ; 1.13c: 4Ch. 'sub esp,imm8' at DrawCursor+5 (checked, and replayed by cursor_draw_hook)
; --- belt refill / items (refill.inc, items.inc): the client's Shift+click path
D2C_SEND_BYTE_DWORD = TODO ; 1.13c: 014940h. al = packet id, ecx = dword -> 5-byte packet. disasm of LeftClickItem +96AA0
D2C_SEND_BYTE_3DW   = TODO ; 1.13c: 0148E0h. al = id byte, ecx, edx, push dword; ret 4 (packet 20h / 26h). disasm of +98B60
D2C_ITEM_BUSY       = TODO ; 1.13c: 081CB0h. eax = item -> eax != 0: pending action on the item. disasm of +96AA0
D2C_ITEM_MARK       = TODO ; 1.13c: 081CE0h. eax = item: mark it pending (client state 36h)
D2C_PLAYSOUND       = TODO ; 1.13c: 088A70h. ebx = sound id; stdcall (0,0,0,0)
; --- skill picker: the mini skill list, UI slot 03 (picker.inc) ---
D2C_PK_SIDE         = TODO ; 1.13c: 11C420h. 1 = left-hand list, 0 = right. disasm of the HUD click handler +296F0
D2C_PK_X            = TODO ; 1.13c: 119968h. dd[60] icon left x     } rebuilt per frame by +3EBF0
D2C_PK_Y            = TODO ; 1.13c: 119A58h. dd[60] icon bottom y   }
D2C_PK_SKILL        = TODO ; 1.13c: 119B48h. dd[60] skill id        }
D2C_PK_ITEM         = TODO ; 1.13c: 119C38h. dd[60] item id         }
D2C_PK_COUNT        = TODO ; 1.13c: 119D28h. byte: icon count       }
; --- item labels (interact.inc label_nav) ---
D2C_LBL_LIST        = TODO ; 1.13c: 11FEF8h. ground-item labels laid out per frame by +58FB0. disasm
D2C_LBL_COUNT       = TODO ; 1.13c: 117800h. their count

; ===========================================================================
; D2Win.dll (1.13c preferred base 6F8E0000)
; ===========================================================================
D2W_FIRSTCTL        = TODO ; 1.13c: 214A0h. Control* FirstControl (D2BS; ctor list append verified by disasm)
D2W_FOCUSCTL        = TODO ; 1.13c: 214B0h. Control* focused control (D2BS; reset with the list)
D2W_MODALCTL        = TODO ; 1.13c: 214B8h. Control* input list start when set (mouse dispatch +17DD4 / +182D9). disasm
D2W_IAT_BITMASKS    = TODO ; 1.13c: 1B17Ch. D2Win IAT slot -> Fog gdwBitMasks (control flag test). pefile import table

; ===========================================================================
; ordinals (GetProcAddress)
; ===========================================================================
ORD_GFX_GETHWND     = TODO ; 1.13c: 10048. D2gfx: HWND __stdcall GetHwnd(void). BH
ORD_GFX_PLAYMOVIE   = TODO ; 1.13c: 10027. D2gfx: PlayMovie(path, flags, callback) stdcall -> renderer table +38h.
                                ; disasm of the D2Launch / D2Client callers. Expected bytes: A1 imm32 / 85 C0
ORD_MAPTOABSSCREEN  = TODO ; 1.13c: 11087. D2Common: void __stdcall MapToAbsScreen(long *x, long *y). BH
ORD_GETUNITSTAT     = TODO ; 1.13c: 10973. D2Common: DWORD __stdcall GetUnitStat(UnitAny*, stat, layer). BH
ORD_ISTOWNBYROOM    = TODO ; 1.13c: 10057. D2Common: BOOL __stdcall IsTownByRoom(Room1*). BH
ORD_GETITEMDIMS     = TODO ; 1.13c: 10114. D2Common: void __stdcall(item, BYTE *w, BYTE *h, file, line) (ItemsTxt +10F/+110). disasm
ORD_CLASSSKILLCOUNT = TODO ; 1.13c: 11120. D2Common: int __stdcall(class). disasm of the skill tree draw
ORD_CLASSSKILLID    = TODO ; 1.13c: 10044. D2Common: int __stdcall(class, index)
ORD_INVRECORD       = TODO ; 1.13c: 10584. D2Common: int __stdcall(unit, page, expansion). disasm of D2Client +408C0
ORD_INVRECT         = TODO ; 1.13c: 11012. D2Common: void __stdcall(record, hires, InvRect*)
ORD_INVGRID         = TODO ; 1.13c: 10760. D2Common: void __stdcall(record, hires, InvGrid*)
ORD_BELTBOXES       = TODO ; 1.13c: 10991. D2Common: void __stdcall(type, hires, BeltsTxt *out). disasm of the belt draw +28DC0
ORD_ITEMBELTABLE    = TODO ; 1.13c: 10792. D2Common: BOOL __stdcall(item) ItemTypes 'Beltable' (+19). disasm of +96DAC
ORD_ITEMPAGE        = TODO ; 1.13c: 10020. D2Common: BYTE __stdcall(item) ItemData+45. disasm of +96DAC
ORD_GETITEMTYPE     = TODO ; 1.13c: 11088. D2Common: int __stdcall(item). disasm of the belt draw +28DC0
ORD_GETLOCALETEXT   = TODO ; 1.13c: 10003. D2Lang: wchar_t* __fastcall GetLocaleText(WORD id) (cx = id). BH, disasm

; ===========================================================================
; D2Common data tables (sgptDataTables) and .txt record layouts
; ===========================================================================
DT_SKILLSTXT        = TODO ; 1.13c: 0B98h. sgptDataTables: SkillsTxt* (D2Client +17F0 reads it). disasm
DT_SKILLSCOUNT      = TODO ; 1.13c: 0BA0h. record count
SKILLSTXT_SIZE      = 23Ch ; TODO verify (1.13c value kept: believed the same) SkillsTxt record size (D2MOO)
SKT_FLAGS           = 04h ; TODO verify (1.13c value kept: believed the same) dword: skills.txt boolean columns (D2MOO order; verified in game)
SKT_RANGE           = 14h ; TODO verify (1.13c value kept: believed the same) byte 'range' 0 none 1 h2h 2 rng 3 both 4 loc (D2MOO; +1BC9D tests it)
DT_ITEMTYPES        = TODO ; 1.13c: 0BF8h. sgptDataTables: ItemTypesTxt*. disasm of D2Common #10792
DT_ITEMTYPESCOUNT   = TODO ; 1.13c: 0BFCh. record count
ITEMTYPES_SIZE      = 0E4h ; TODO verify (1.13c value kept: believed the same) ItemTypesTxt record size, +0 code
MONTXT_FLAGS        = 0Ch ; TODO verify (1.13c value kept: believed the same) MonStatsTxt dword flags (bit 8 npc, 9 interact, 10 intown, 15 killable). D2MOO
MONTXT_NAMESTR      = 06h ; TODO verify (1.13c value kept: believed the same) MonStatsTxt word: string id of the display name. D2MOO
SKD_PAGE            = 2 ; TODO verify (1.13c value kept: believed the same) SkillDesc byte: skill-tree page 1..3 (D2MOO SkillDescTxt)
SKD_ROW             = 3 ; TODO verify (1.13c value kept: believed the same) SkillDesc byte: row 1..6
SKD_COL             = 4 ; TODO verify (1.13c value kept: believed the same) SkillDesc byte: column 1..3
BELT_BUF_SIZE       = 108h ; TODO verify (1.13c value kept: believed the same) BeltsTxt record copied by ORD_BELTBOXES
BELT_COUNT_OFF      = 4 ; TODO verify (1.13c value kept: believed the same) box count (4/8/12/16)
BELT_BOX_OFF        = 8 ; TODO verify (1.13c value kept: believed the same) boxes {l,r,t,b} dd x4 in screen coordinates
STATBTN_STRIDE      = 14 ; TODO verify (1.13c value kept: believed the same) D2C_STATBTN entry: dd x, dd y, dd state, dw stat id
STATBTN_N           = 4 ; TODO verify (1.13c value kept: believed the same) entries
; InvGrid (D2Common #10760) and InvRect (#11012) as cached by D2Client
LAY_COLS            = 0 ; TODO verify (1.13c value kept: believed the same) InvGrid
LAY_ROWS            = TODO ; 1.13c: 1
LAY_LEFT            = TODO ; 1.13c: 4
LAY_RIGHT           = TODO ; 1.13c: 8
LAY_TOP             = TODO ; 1.13c: 0Ch
LAY_BOTTOM          = TODO ; 1.13c: 10h
LAY_CW              = TODO ; 1.13c: 14h
LAY_CH              = TODO ; 1.13c: 15h
RECT_L              = 0 ; TODO verify (1.13c value kept: believed the same) InvRect
RECT_R              = TODO ; 1.13c: 4
RECT_T              = TODO ; 1.13c: 8
RECT_B              = TODO ; 1.13c: 0Ch
COMP_W              = 10h ; TODO verify (1.13c value kept: believed the same) body-slot rect (D2C_INV_COMPS entry): byte width (log only)
COMP_H              = 11h ; TODO verify (1.13c value kept: believed the same) byte height (log only)

; ===========================================================================
; game structures (BH + D2BS D2Structs.h 1.13c; checked against the 1.13c code)
; ===========================================================================
UNIT_TYPE           = 00h ; TODO verify (1.13c value kept: believed the same) UnitAny
UNIT_TXT            = 04h ; TODO verify (1.13c value kept: believed the same)
UNIT_ID             = 0Ch ; TODO verify (1.13c value kept: believed the same)
UNIT_MODE           = 10h ; TODO verify (1.13c value kept: believed the same)
UNIT_DATA           = 14h ; TODO verify (1.13c value kept: believed the same) MonsterData* / PlayerData* / ItemData*
UNIT_PPATH          = 2Ch ; TODO verify (1.13c value kept: believed the same) Path* (players / monsters), ItemPath* (items)
UNIT_INVENTORY      = 60h ; TODO verify (1.13c value kept: believed the same)
UNIT_OWNERTYPE      = 94h ; TODO verify (1.13c value kept: believed the same)
UNIT_OWNERID        = 98h ; TODO verify (1.13c value kept: believed the same)
UNIT_INFO           = 0A8h ; TODO verify (1.13c value kept: believed the same) Info* (skills)
UNIT_FLAGS          = 0C4h ; TODO verify (1.13c value kept: believed the same)
UNIT_HASHNEXT       = TODO ; 1.13c: 0E4h. bucket chain (the lookup +A4E20 follows +E4, not BH's +E8). disasm
PATH_FIXX           = 00h ; TODO verify (1.13c value kept: believed the same) Path: dword 16.16 fixed position (xOffset word + xPos word)
PATH_X              = 02h ; TODO verify (1.13c value kept: believed the same) WORD, subtiles (world coordinates)
PATH_FIXY           = 04h ; TODO verify (1.13c value kept: believed the same)
PATH_Y              = 06h ; TODO verify (1.13c value kept: believed the same)
PATH_ROOM1          = 1Ch ; TODO verify (1.13c value kept: believed the same)
ROOM1_ROOM2         = 10h ; TODO verify (1.13c value kept: believed the same) Room1 -> Room2 -> Level -> dwLevelNo
ROOM2_LEVEL         = 58h ; TODO verify (1.13c value kept: believed the same)
LEVEL_NO            = 1D0h ; TODO verify (1.13c value kept: believed the same)
INFO_LEFT           = 08h ; TODO verify (1.13c value kept: believed the same) Info: left skill
INFO_RIGHT          = 0Ch ; TODO verify (1.13c value kept: believed the same) right skill
MONDATA_TXT         = 00h ; TODO verify (1.13c value kept: believed the same) MonsterData: MonStatsTxt*
PLAYERNAME_LEN      = 16 ; TODO verify (1.13c value kept: believed the same) PlayerData +0: char szName[16]
INV_FIRSTITEM       = 0Ch ; TODO verify (1.13c value kept: believed the same) Inventory
ITEMDATA_BODYLOC    = 44h ; TODO verify (1.13c value kept: believed the same) byte: body location of an equipped item (4 right, 5 left hand)
ITEMDATA_LOC        = 45h ; TODO verify (1.13c value kept: believed the same) byte: 0 inventory, 3 cube, 4 stash (storage page)
ITEMDATA_NEXT       = 64h ; TODO verify (1.13c value kept: believed the same) next item in the owner's inventory
ITEMDATA_NODE       = 69h ; TODO verify (1.13c value kept: believed the same) byte: 1 storage, 2 belt, 3 equipped
ITEMPATH_X          = 0Ch ; TODO verify (1.13c value kept: believed the same) ItemPath
ITEMPATH_Y          = 10h ; TODO verify (1.13c value kept: believed the same)
PET_TYPE            = 04h ; TODO verify (1.13c value kept: believed the same) pet record (D2C_PETLIST): type (7 = hireling)
PET_UNITID          = 08h ; TODO verify (1.13c value kept: believed the same)
PET_OWNER           = 0Ch ; TODO verify (1.13c value kept: believed the same)
PET_FLAG20          = 20h ; TODO verify (1.13c value kept: believed the same) must be 0
PET_NEXT            = 30h ; TODO verify (1.13c value kept: believed the same)
LBLG_SIZE           = 120h ; TODO verify (1.13c value kept: believed the same) item label entry (D2C_LBL_LIST). disasm of +58FB0
LBLG_L              = TODO ; 1.13c: 00h
LBLG_T              = TODO ; 1.13c: 04h
LBLG_R              = TODO ; 1.13c: 08h
LBLG_B              = TODO ; 1.13c: 0Ch
LBLG_UNIT           = TODO ; 1.13c: 10h
LBLG_TEXT           = TODO ; 1.13c: 14h. wchar label text (colour codes FF 'c' n)
LBL_MAX             = 32 ; TODO verify (1.13c value kept: believed the same) the game lays out at most this many labels
; D2Win controls (D2BS Control struct; menu.inc)
CTL_TYPE            = 00h ; TODO verify (1.13c value kept: believed the same)
CTL_FLAGS           = 08h ; TODO verify (1.13c value kept: believed the same) active = flags & mask[0] && flags & mask[2]
CTL_X               = 0Ch ; TODO verify (1.13c value kept: believed the same)
CTL_Y               = 10h ; TODO verify (1.13c value kept: believed the same) BOTTOM edge (hit test D2Win +FEB0: y-h <= my < y)
CTL_SX              = 14h ; TODO verify (1.13c value kept: believed the same)
CTL_SY              = 18h ; TODO verify (1.13c value kept: believed the same)
CTL_NEXT            = 3Ch ; TODO verify (1.13c value kept: believed the same)
CTL_BTN_STYLE       = 40h ; TODO verify (1.13c value kept: believed the same) button style (2 = toggle)
CTL_BTN_STATE       = 44h ; TODO verify (1.13c value kept: believed the same) button down / toggled
CTL_BTN_TEXT        = 64h ; TODO verify (1.13c value kept: believed the same) button wchar text (ctor #10068)
CTL_EDIT_TEXT       = 5Ch ; TODO verify (1.13c value kept: believed the same) edit box wchar text[256] (ctor #10057), cursor +25C
CTL_DUMP            = TODO ; 1.13c: 40h. dev log only: 5 dwords of an image control dumped from here
TB_FIRSTLINE        = 48h ; TODO verify (1.13c value kept: believed the same) textbox: first ControlText line (D2BS pFirstText; ctor zeroes it)
CTXT_NEXT           = 1Ch ; TODO verify (1.13c value kept: believed the same) ControlText.pNext (+0 = wText)
SB_MAX              = 48h ; TODO verify (1.13c value kept: believed the same) scrollbar: max position (D2Win +AD60)
SB_POS              = 4Ch ; TODO verify (1.13c value kept: believed the same) scrollbar: position
IMG_HOTSPOTS        = 48h ; TODO verify (1.13c value kept: believed the same) image: hotspot list {x, bottom, w, h, next-valid} (D2Win +10190)
CTL_EDIT            = 1 ; TODO verify (1.13c value kept: believed the same) control types (D2BS)
CTL_IMAGE           = TODO ; 1.13c: 2
CTL_TEXTBOX         = TODO ; 1.13c: 4
CTL_SCROLL          = TODO ; 1.13c: 5
CTL_BUTTON          = TODO ; 1.13c: 6
CTL_LIST            = TODO ; 1.13c: 7
CTL_SMACK           = TODO ; 1.13c: 9

PATCH_FILE_OK = 1
