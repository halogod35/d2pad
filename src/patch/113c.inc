; patch/113c.inc - everything d2pad knows about ONE game patch: Diablo II LoD 1.13c.
;
; scripts/gen_patchtab.py reads every patch file and writes src/inc/patch_tab.inc,
; which the build includes (run it after any change here; scripts/build.sh refuses a
; stale table). A value that is the same in every patch file becomes a constant; a
; value that differs becomes a patch value that d2pad sets at start-up for the
; identified patch (src/inc/patchval.inc). Every value in here can change between
; patches: module identity, RVAs, ordinals, IAT slots, the original bytes the hooks
; expect, and the layout of the game structures d2pad reads.
; Values the game defines in its data files or protocol (stat ids, items.txt rows,
; packet ids, sound ids) and the engine's enums (UI slots, hotkey command ids, unit
; modes, ClickMap click types) are the same in 1.13c, 1.13d and 1.14d and stay in
; src/inc/d2pad.inc.
;
; Every symbol here must also exist in every other patch file (src/patch/*.inc,
; same names, same order; the generator checks it). src/patch/113d.inc is the
; template for a new patch with game DLLs, 114d.inc for a one-exe patch.
;
; Markers in the comments:
;   [same]   a structure offset / layout believed identical in 1.13c, 1.13d and
;            1.14d (BH, D2BS and D2MOO use one struct definition for all of them);
;            still re-check it when porting.
;   BH       found in / confirmed by BH (slashdiablo-maphack) D2Ptrs.h / D2Structs.h,
;            which lists 1.13c AND 1.13d values side by side - the quickest source
;            for a 1.13d port.
;   D2BS     D2BS D2Ptrs.h / D2Structs.h (1.13c naming).
;   disasm   found by local disassembly (capstone) of the 1.13c module; the comment
;            names the function / xref to look for in the other patch.
;   snapdiff found in game with the dev 'snap' / 'diff' script ops (DEVELOPMENT.md).
; "+XXXXX" in comments = a 1.13c RVA in that module.

; ===========================================================================
; identity: the runtime patch check (src/inc/patch.inc) compares these with the
; running game before d2pad does anything. Values read with pefile from the
; original 1.13c files (Blizzard patch LODPatch_113c).
; ===========================================================================
PATCH_NAME          equ '1.13c'
PATCH_GAMEVER_MS    = 00010000h ; Game.exe VS_FIXEDFILEINFO FileVersion 1.0.13.60 (logged; a
PATCH_GAMEVER_LS    = 000D003Ch ;   different Game.exe with matching modules only warns)
; modules mapped when d2pad loads (Game.exe imports D2Win + D2gfx, D2Win imports
; D2Lang and ijl11): checked at start-up, before the movie hook / subclassing.
; pmod name, PE TimeDateStamp, SizeOfImage
macro patch_early_modules {
        pmod 'D2Win.dll',  4B95C21Dh, 0CF000h
        pmod 'D2gfx.dll',  4B95C154h, 021000h
        pmod 'D2Lang.dll', 4B95C108h, 014000h
}
; modules loaded later (D2Client with each game, D2Common by D2Client / D2Launch):
; checked on the main thread each time a new D2Client base is seen (game.inc).
D2CLIENT_TIMESTAMP  = 4B95CA3Eh ; D2Client.dll PE TimeDateStamp
D2CLIENT_IMAGESIZE  = 135000h   ; D2Client.dll SizeOfImage
D2COMMON_TIMESTAMP  = 4B95C439h ; D2Common.dll PE TimeDateStamp
D2COMMON_IMAGESIZE  = 0A9000h   ; D2Common.dll SizeOfImage

; module file names (1.14d has none of them: everything is in Game.exe)
MOD_D2CLIENT        equ 'D2Client.dll'
MOD_D2COMMON        equ 'D2Common.dll'
MOD_D2GFX           equ 'D2gfx.dll'
MOD_D2WIN           equ 'D2Win.dll'
MOD_D2LANG          equ 'D2Lang.dll'

; image layout: 0 = one DLL per game module (D2Client, D2Common, D2Win, D2gfx, D2Lang);
;   module bases come from GetModuleHandleA(MOD_*), functions from GetProcAddress(ORD_*),
;   the hooks and calls use the 1.13 byte shapes / calling conventions (src/inc/gamecall.inc).
; 1 = everything in the process exe (1.14d): every 'module base' is GetModuleHandleA(NULL),
;   every D2C_/D2W_ value is an RVA in the exe, ORD_* are RVAs too, and gamecall.inc uses
;   the 1.14d call shapes. d2pad tests it at run time (pc_one_exe): src/inc/gamecall.inc
;   and the spots marked 'one-exe patch' in the code.
PATCH_ONE_EXE       = 0
TXT_CLIENT          equ 'D2Client'  ; how log lines name the module the D2C_ RVAs are relative to
TXT_BADVER          equ 'D2Client / D2Common' ; what the per-base identity check compares (log)
TXT_PC_MODS         equ 'the loaded game DLLs match' ; start-up check result (log)
TXT_WIN             equ 'D2Win'      ; module of the game's window procedures (log)

; ===========================================================================
; D2Client.dll (1.13c preferred base 6FAB0000; d2pad only uses base + RVA)
; ===========================================================================
D2C_TEXT_LO         = 001000h   ; .text start  } run_cmd only calls a hotkey handler that lies
D2C_TEXT_HI         = 0CE000h   ; .text end    } inside D2Client .text (section table)
D2C_DATA_RVA        = 0DB000h   ; .data start  } dev snap / diff (section table)
D2C_DATA_SIZE       = 49AE0h    ; .data VirtualSize
; --- movement: ClickMap and the player ---
D2C_CLICKMAP        = 01BF20h   ; void __stdcall ClickMap(type, x, y, flags), ret 10h. BH/D2BS; disasm.
                                ; Signature check (game.inc): starts 'A1 <base+D2C_UI_ESCMENU>'
D2C_CLICKMAP_BUSY   = 11C4D8h   ; set by ClickMap, cleared by the frame loop: 1 click / frame. disasm of ClickMap
D2C_GETMOUSEXOFF    = 03F6C0h   ; eax = [+119960h] - [+11C418h]. BH GetMouseXOffset
D2C_GETMOUSEYOFF    = 03F6D0h   ; eax = [+11995Ch]. BH GetMouseYOffset
D2C_GETPLAYERUNIT   = 0A4D60h   ; 'mov eax,[base+D2C_PLAYERUNIT] / ret' (signature check). BH GetPlayerUnit
D2C_PLAYERUNIT      = 11BBFCh   ; UnitAny* of the player. BH PlayerUnit
D2C_MOUSEX          = 11B828h   ; game cursor x. BH MouseX
D2C_MOUSEY          = 11B824h   ; game cursor y. BH MouseY
D2C_SEL_FLAG_A      = 11C2F4h   ; hovered-unit state; ClickMap's ground path zeroes both. disasm of ClickMap
D2C_SEL_FLAG_B      = 11C2F8h
D2C_UITABLE         = 0FAD80h   ; DWORD[UI_COUNT], non-zero = panel open. BH UIVars / D2BS GetUIVar
UI_COUNT            = 26h       ; entries of the UI table
D2C_UI_ESCMENU      = 0FADA4h   ; UI slot 9; the first thing ClickMap reads (signature check)
D2C_AM_ON           = 0FADA8h   ; automap shown (BH / D2BS AutomapOn; flipped by the Tab toggle +3B8B0)
D2C_AM_SHIFTX       = 11C1E8h   ; automap user shift x / y (arrow-key handlers +5FB10..40 add +-16;
D2C_AM_SHIFTY       = 11C1ECh   ;  reset by the toggle; added into the frame offset +11C1F8). disasm (mappan.inc)
; --- hotkey commands / keyboard ---
D2C_CMDTABLE        = 0F4F10h   ; {down handler, up handler, flag} x CMD_COUNT, indexed by command id.
                                ; disasm of the WM_KEYDOWN handler +38BB0 (call [table+id*12])
CMD_COUNT           = 39h       ; entries of the command table
CMDT_SIZE           = 12        ; [same] entry size (run_cmd scales by *3*4: asserted in d2pad.inc)
CMDT_FLAG           = 8         ; [same] entry: flag (non-zero = allowed while D2C_CMD_GATE == 2)
D2C_CMD_GATE        = 11C434h   ; in-game keyboard mode 0 chat / 1 normal / 2 trade panel. disasm of +38BB0
D2C_TRADE_STATE     = 11BC34h   ; shop / trade cursor state (5 = Yes/No prompt). disasm of +95F80 / +972D0
D2C_KEYTABLE        = 11A2E0h   ; key-binding table {dd cmd, dw vk, dd primary} ... disasm of the +38BB0
D2C_KEYTABLE_END    = 11A754h   ; ... up to here                                  lookup loop bounds
KEYT_VK             = 4         ; [same] entry: virtual key (word, FFFF = none)
KEYT_SIZE           = 10        ; [same] entry size
D2C_HOTKEY_SKILL    = 119D30h   ; dd[16] skill id per skill hotkey (-1 = unassigned). disasm of +3D180 (packet 51h)
D2C_HOTKEY_ITEM     = 119DD0h   ; dd[16] item id (charges / scrolls), -1 = none
D2C_HOTKEY_LEFT     = 119E20h   ; dd[16] != 0: the hotkey puts the skill on the LEFT hand
D2C_CLICKFLAGS      = 0427C0h   ; eax = 8 (run key / always-run) | 4 (stand still); clobbers ecx only. disasm (ClickMap callers)
D2C_STANDSTILL      = 11C3F0h   ; 1 while stand-still is held (command 24h / per-frame poll +43310)
D2C_RUN_HELD        = 11C3E8h   ; command 22h 'Run' held (+3AE40 down / +3ADF0 up)
D2C_RUN_TOGGLE      = 11C3ECh   ; command 23h 'Toggle Run/Walk' (+39C60 flips it)
D2C_IAT_GETKEYSTATE      = 0CF104h ; D2Client IAT slot of user32!GetKeyState (pefile import table)
D2C_IAT_GETASYNCKEYSTATE = 0CF0FCh ; D2Client IAT slot of user32!GetAsyncKeyState
D2C_IAT_DATATABLES  = 0CE474h   ; D2Client IAT slot -> D2Common 'sgptDataTables' (exported data, pefile)
; --- units / targeting ---
D2C_UNIT_TABLE      = 10A608h   ; UnitAny* [type][UNIT_HASH_BUCKETS]; bucket = id & 7Fh. disasm of the lookup
                                ; +A4E20; LF / D2BS 'ServerSideUnitHashTables'
UNIT_HASH_BUCKETS   = 128       ; [same] buckets per unit type (code uses shl 9 / and 7Fh / +200h: asserted)
D2C_GETUNITX        = 001630h   ; int __fastcall(UnitAny*). BH GetUnitX
D2C_GETUNITY        = 001660h   ; BH GetUnitY
D2C_UNITTESTSELECT  = 0A68E0h   ; BOOL __stdcall(UnitAny*, 0, 0, 0) - what GetSelectedUnit (+51A80) uses. disasm
D2C_HOVER_TYPE      = 11964Ch   ; hovered unit type  } read by GetSelectedUnit when
D2C_HOVER_ID        = 119638h   ; hovered unit id    } [D2C_SEL_FLAG_A] != 0. disasm of +51A80
D2C_PETLIST         = 11C4D4h   ; first pet record (hireling command 36h +3AEE0 walks it). disasm
D2C_TRADE_NPC       = 11971Dh   ; dd (unaligned) id of the NPC traded with; +4 = valid flag. snapdiff + xrefs
D2C_NPC_SPEECH      = 113A80h   ; 1 while an NPC speech text shows (UI\text.cpp): set by the speech starters
                                ; +7CFC0 / +7D3C0 (with the text's +16h flag), cleared by the per-frame text
                                ; draw +7EA90 when the text ends, read by the Esc skip +7E6E0. disasm
D2C_HIRE_LIST       = 11977Bh   ; dd (unaligned): the mercenary hire list's list control (C++ object, ctor +67F20,
                                ; 0 while no hire list shows). Created at +4961E with the pick callback
                                ; D2C_HIRE_PICK; zeroed wherever the list is deleted (e.g. +46C56, +4782E). disasm
D2C_HIRE_PICK       = 047860h   ; the hire list's pick callback (a click on a row): sound, index = list vtable
                                ; +2Ch (the highlighted row) -> [+119654], then the 'replace your current one'
                                ; Yes/No (+47810) or the hire packet 36h (+46C00). No arguments, no register
                                ; input, returns eax 0. disasm (packet 36h builder +46C00 and its 2 callers)
D2C_HIRE_PICK_OP    = 047875h   ; D2C_HIRE_PICK+15h: the address operand of its 'mov ecx,[base+D2C_HIRE_LIST]'
                                ; (d2pad checks it before every call)
D2C_GOLD_ACTION     = 0FAD5Ch   ; dd: what the gold dialog does: 0/1 drop (packet 50h), 2 trade, 3 deposit, 4 withdraw.
                                ; Set by the dialog opener +C30E0 (arg), read by its OK callback +BFDF0
                                ; (BH/d2bs PerformGoldDialogAction and GoldDialogAction agree). disasm
D2C_GOLD_EDIT       = 0FAD68h   ; dd: the gold dialog's number edit (C++ control, 0 = no dialog). Created by +C30E0
                                ; (x 102h, y E4h, max = gold stat 0Eh, stash 0Fh for withdraw), freed by +BF720. The
                                ; arrows (+BE190) and OK read it with vtable +2Ch (value; 0 if above the max) and set
                                ; it with +38h (thiscall, 1 arg). Neighbours: +FAD60 dialog, +FAD64 arrows, +FAD6C OK,
                                ; +FAD70 Cancel. disasm
D2C_GOLD_AMOUNT     = 11BBB0h   ; dd: the amount the OK callback sends (copied from the edit by the arrows and the
                                ; close routine +BF720). BH/d2bs GoldDialogAmount. disasm
D2C_GOLD_EDIT_VT    = 0D6870h   ; the edit's vtable (ctor +38A20); d2pad checks [D2C_GOLD_EDIT] against it before
                                ; every call. disasm
; --- screen / inventory layout (cache filled by +408C0 from inventory.txt) ---
D2C_SCREEN_W        = 0DBC48h   ; 640 / 800. BH ScreenSizeX
D2C_SCREEN_H        = 0DBC4Ch   ; 480 / 600. BH ScreenSizeY
D2C_HIRES           = 11B99Ch   ; 'high-res' flag passed to the D2Common inventory-record getters. disasm of +408C0
D2C_EXPANSION       = 119854h   ; != 0: LoD (6x8 'Big Bank' stash). BH Expansion / disasm
D2C_CURSORITEM      = 11B834h   ; UnitAny* held on the cursor (GetCursorItem +16020 = mov eax,[+11B834]). BH
D2C_CURSORMODE      = 11B864h   ; cursor item mode: 1 empty, 4 item held, 6 'use on an item' (identify: the tome /
                                ;  scroll stays in CURSORITEM), 7/8 no item. DrawCursor +16AB7 draws the item cel
                                ;  only below 6 (setters +3D333, +6070, +6040; reader +5F60). disasm + snapdiff
D2C_INV_RECT        = 10B2F8h   ; player record (class): InvRect. disasm of +408C0 (#11012 / #10760 / #10701
D2C_INV_GRID        = 10B3E0h   ;  calls, in order)  InvGrid
D2C_BANK_RECT       = 10B2C0h   ; record 8  'Bank Page 1' (classic 6x4 stash)
D2C_BANK_GRID       = 10B398h
D2C_BIGBANK_RECT    = 10B34Ch   ; record 12 'Big Bank Page 1' (LoD 6x8 stash)
D2C_BIGBANK_GRID    = 10B2D0h
D2C_CUBE_RECT       = 10B388h   ; record 9  'Transmogrify Box'
D2C_CUBE_GRID       = 10B3C8h
D2C_STORE_RECT      = 10B408h   ; record of the NPC traded with ('Monster' = 5)
D2C_STORE_GRID      = 10B3B0h
D2C_MERC_RECT       = 10B360h   ; record 13 'Hireling'
; body-slot rects cached by +408C0 (#10701 component 0..9, in call order): player, mercenary
D2C_INV_COMPS       equ 11BCF0h, 11BCDCh, 11BD04h, 11BCB4h, 11BCC8h, 11BD18h, 11BD2Ch, 11BD40h, 11BD54h, 11BD68h
D2C_MERC_COMPS      equ 11BDD0h, 11BDBCh, 11BDE4h, 11BD94h, 11BDA8h, 11BDF8h, 11BE0Ch, 11BE20h, 11BE34h, 11BE48h
D2C_STORE_TAB       = 11BC48h   ; byte: shown vendor tab 0..3. snapdiff
D2C_SKILLPAGE       = 0E24F8h   ; dd: shown skill-tree page 1..3. snapdiff
D2C_SKILLDESC_OF    = 017F0h    ; eax = skill id -> eax = SkillDesc* (sgptDataTables +B98 / +194 / +B8C). disasm
D2C_PANELOFF_X      = 11B9A0h   ; panel x offset used by the skill-tree icon formula (+27C50). disasm
D2C_PANELOFF_Y      = 11B9A4h   ; (+27CA0)
D2C_STATBTN         = 0DD810h   ; character-panel '+' button table (4 x 14 bytes). disasm of +BDE00..+BDF80
D2C_BELTTYPE        = 0F5384h   ; belts.txt row of the equipped belt (2 = none). disasm of the belt draw +28DC0
D2C_BELTPOPUP       = 11C46Ch   ; != 0 while the belt pop-up shows (mouse-move handler +26FA0). disasm
; --- cursor hook (cursor.inc) ---
D2C_DRAWCURSOR      = 016A90h   ; per-frame in-game cursor draw. disasm (frame draw; cursor-state table +F8558).
                                ; Expected bytes: A1 <base+D2C_CURSOR_ON> / 83 EC <D2C_DRAWCURSOR_FRAME>
D2C_CURSOR_ON       = 11C4F0h   ; cursor system initialised (the 'mov eax,[...]' the hook replays)
D2C_DRAWCURSOR_FRAME = 4Ch      ; 'sub esp,imm8' at DrawCursor+5 (checked, and replayed by cursor_draw_hook)
; --- belt refill / items (refill.inc, items.inc): the client's Shift+click path
D2C_SEND_BYTE_DWORD = 014940h   ; al = packet id, ecx = dword -> 5-byte packet. disasm of LeftClickItem +96AA0
D2C_SEND_BYTE_3DW   = 0148E0h   ; al = id byte, ecx, edx, push dword; ret 4 (packet 20h / 26h). disasm of +98B60
D2C_ITEM_BUSY       = 081CB0h   ; eax = item -> eax != 0: pending action on the item. disasm of +96AA0
D2C_ITEM_MARK       = 081CE0h   ; eax = item: mark it pending (client state 36h)
D2C_PLAYSOUND       = 088A70h   ; ebx = sound id; stdcall (0,0,0,0)
; --- skill picker: the mini skill list, UI slot 03 (picker.inc) ---
D2C_PK_SIDE         = 11C420h   ; 1 = left-hand list, 0 = right. disasm of the HUD click handler +296F0
D2C_PK_X            = 119968h   ; dd[60] icon left x     } rebuilt per frame by +3EBF0
D2C_PK_Y            = 119A58h   ; dd[60] icon bottom y   }
D2C_PK_SKILL        = 119B48h   ; dd[60] skill id        }
D2C_PK_ITEM         = 119C38h   ; dd[60] item id         }
D2C_PK_COUNT        = 119D28h   ; byte: icon count       }
; --- item labels (interact.inc label_nav) ---
D2C_LBL_LIST        = 11FEF8h   ; ground-item labels laid out per frame by +58FB0. disasm
D2C_LBL_COUNT       = 117800h   ; their count

; ===========================================================================
; D2Win.dll (1.13c preferred base 6F8E0000)
; ===========================================================================
D2W_FIRSTCTL        = 214A0h    ; Control* FirstControl (D2BS; ctor list append verified by disasm)
D2W_FOCUSCTL        = 214B0h    ; Control* focused control (D2BS; reset with the list)
D2W_MODALCTL        = 214B8h    ; Control* input list start when set (mouse dispatch +17DD4 / +182D9). disasm
D2W_IAT_BITMASKS    = 1B17Ch    ; D2Win IAT slot -> Fog gdwBitMasks (control flag test). pefile import table

; ===========================================================================
; ordinals (GetProcAddress)
; ===========================================================================
ORD_GFX_GETHWND     = 10048     ; D2gfx: HWND __stdcall GetHwnd(void). BH
ORD_GFX_PLAYMOVIE   = 10027     ; D2gfx: PlayMovie(path, flags, callback) stdcall -> renderer table +38h.
                                ; disasm of the D2Launch / D2Client callers. Expected bytes: A1 imm32 / 85 C0
ORD_MAPTOABSSCREEN  = 11087     ; D2Common: void __stdcall MapToAbsScreen(long *x, long *y). BH
ORD_GETUNITSTAT     = 10973     ; D2Common: DWORD __stdcall GetUnitStat(UnitAny*, stat, layer). BH
ORD_GOLDLIMIT       = 10049     ; D2Common: DWORD __stdcall InventoryGoldLimit(UnitAny*) = level (stat 0Ch) * 10000
                                ; (+31940: imul eax,eax,2710h). The gold dialog's withdraw cap (gold_withdraw). disasm
ORD_ISTOWNBYROOM    = 10057     ; D2Common: BOOL __stdcall IsTownByRoom(Room1*). BH
ORD_GETITEMDIMS     = 10114     ; D2Common: void __stdcall(item, BYTE *w, BYTE *h, file, line) (ItemsTxt +10F/+110). disasm
ORD_CLASSSKILLCOUNT = 11120     ; D2Common: int __stdcall(class). disasm of the skill tree draw
ORD_CLASSSKILLID    = 10044     ; D2Common: int __stdcall(class, index)
ORD_INVRECORD       = 10584     ; D2Common: int __stdcall(unit, page, expansion). disasm of D2Client +408C0
ORD_INVRECT         = 11012     ; D2Common: void __stdcall(record, hires, InvRect*)
ORD_INVGRID         = 10760     ; D2Common: void __stdcall(record, hires, InvGrid*)
ORD_BELTBOXES       = 10991     ; D2Common: void __stdcall(type, hires, BeltsTxt *out). disasm of the belt draw +28DC0
ORD_ITEMBELTABLE    = 10792     ; D2Common: BOOL __stdcall(item) ItemTypes 'Beltable' (+19). disasm of +96DAC
ORD_ITEMPAGE        = 10020     ; D2Common: BYTE __stdcall(item) ItemData+45. disasm of +96DAC
ORD_GETITEMTYPE     = 11088     ; D2Common: int __stdcall(item). disasm of the belt draw +28DC0
ORD_GETLOCALETEXT   = 10003     ; D2Lang: wchar_t* __fastcall GetLocaleText(WORD id) (cx = id). BH, disasm

; ===========================================================================
; D2Common data tables (sgptDataTables) and .txt record layouts
; ===========================================================================
DT_SKILLSTXT        = 0B98h     ; sgptDataTables: SkillsTxt* (D2Client +17F0 reads it). disasm
DT_SKILLSCOUNT      = 0BA0h     ;   record count
SKILLSTXT_SIZE      = 23Ch      ; [same] SkillsTxt record size (D2MOO)
SKT_FLAGS           = 04h       ; [same] dword: skills.txt boolean columns (D2MOO order; verified in game)
SKT_RANGE           = 14h       ; [same] byte 'range' 0 none 1 h2h 2 rng 3 both 4 loc (D2MOO; +1BC9D tests it)
DT_ITEMTYPES        = 0BF8h     ; sgptDataTables: ItemTypesTxt*. disasm of D2Common #10792
DT_ITEMTYPESCOUNT   = 0BFCh     ;   record count
ITEMTYPES_SIZE      = 0E4h      ; [same] ItemTypesTxt record size, +0 code
MONTXT_FLAGS        = 0Ch       ; [same] MonStatsTxt dword flags (bit 8 npc, 9 interact, 10 intown, 15 killable). D2MOO
MONTXT_NAMESTR      = 06h       ; [same] MonStatsTxt word: string id of the display name. D2MOO
SKD_PAGE            = 2         ; [same] SkillDesc byte: skill-tree page 1..3 (D2MOO SkillDescTxt)
SKD_ROW             = 3         ; [same] SkillDesc byte: row 1..6
SKD_COL             = 4         ; [same] SkillDesc byte: column 1..3
BELT_BUF_SIZE       = 108h      ; [same] BeltsTxt record copied by ORD_BELTBOXES
BELT_COUNT_OFF      = 4         ; [same] box count (4/8/12/16)
BELT_BOX_OFF        = 8         ; [same] boxes {l,r,t,b} dd x4 in screen coordinates
STATBTN_STRIDE      = 14        ; [same] D2C_STATBTN entry: dd x, dd y, dd state, dw stat id
STATBTN_N           = 4         ; [same] entries
; InvGrid (D2Common #10760) and InvRect (#11012) as cached by D2Client
LAY_COLS            = 0         ; [same] InvGrid
LAY_ROWS            = 1
LAY_LEFT            = 4
LAY_RIGHT           = 8
LAY_TOP             = 0Ch
LAY_BOTTOM          = 10h
LAY_CW              = 14h
LAY_CH              = 15h
RECT_L              = 0         ; [same] InvRect
RECT_R              = 4
RECT_T              = 8
RECT_B              = 0Ch
COMP_W              = 10h       ; [same] body-slot rect (D2C_INV_COMPS entry): byte width (log only)
COMP_H              = 11h       ; [same] byte height (log only)

; ===========================================================================
; game structures (BH + D2BS D2Structs.h 1.13c; checked against the 1.13c code)
; ===========================================================================
UNIT_TYPE           = 00h       ; [same] UnitAny
UNIT_TXT            = 04h       ; [same]
UNIT_ID             = 0Ch       ; [same]
UNIT_MODE           = 10h       ; [same]
UNIT_DATA           = 14h       ; [same] MonsterData* / PlayerData* / ItemData*
UNIT_PPATH          = 2Ch       ; [same] Path* (players / monsters), ItemPath* (items)
UNIT_INVENTORY      = 60h       ; [same]
UNIT_OWNERTYPE      = 94h       ; [same]
UNIT_OWNERID        = 98h       ; [same]
UNIT_INFO           = 0A8h      ; [same] Info* (skills)
UNIT_FLAGS          = 0C4h      ; [same]
UNIT_HASHNEXT       = 0E4h      ; bucket chain (the lookup +A4E20 follows +E4, not BH's +E8). disasm
PATH_FIXX           = 00h       ; [same] Path: dword 16.16 fixed position (xOffset word + xPos word)
PATH_X              = 02h       ; [same] WORD, subtiles (world coordinates)
PATH_FIXY           = 04h       ; [same]
PATH_Y              = 06h       ; [same]
PATH_ROOM1          = 1Ch       ; [same]
ROOM1_ROOM2         = 10h       ; [same] Room1 -> Room2 -> Level -> dwLevelNo
ROOM2_LEVEL         = 58h       ; [same]
LEVEL_NO            = 1D0h      ; [same]
INFO_LEFT           = 08h       ; [same] Info: left skill
INFO_RIGHT          = 0Ch       ; [same] right skill
MONDATA_TXT         = 00h       ; [same] MonsterData: MonStatsTxt*
PLAYERNAME_LEN      = 16        ; [same] PlayerData +0: char szName[16]
INV_FIRSTITEM       = 0Ch       ; [same] Inventory
ITEMDATA_BODYLOC    = 44h       ; [same] byte: body location of an equipped item (4 right, 5 left hand)
ITEMDATA_LOC        = 45h       ; [same] byte: 0 inventory, 3 cube, 4 stash (storage page)
ITEMDATA_NEXT       = 64h       ; [same] next item in the owner's inventory
ITEMDATA_NODE       = 69h       ; [same] byte: 1 storage, 2 belt, 3 equipped
ITEMPATH_X          = 0Ch       ; [same] ItemPath
ITEMPATH_Y          = 10h       ; [same]
PET_TYPE            = 04h       ; [same] pet record (D2C_PETLIST): type (7 = hireling)
PET_UNITID          = 08h       ; [same]
PET_OWNER           = 0Ch       ; [same]
PET_FLAG20          = 20h       ; [same] must be 0
PET_NEXT            = 30h       ; [same]
LBLG_SIZE           = 120h      ; [same] item label entry (D2C_LBL_LIST). disasm of +58FB0
LBLG_L              = 00h
LBLG_T              = 04h
LBLG_R              = 08h
LBLG_B              = 0Ch
LBLG_UNIT           = 10h
LBLG_TEXT           = 14h       ; wchar label text (colour codes FF 'c' n)
LBL_MAX             = 32        ; [same] the game lays out at most this many labels
; D2Win controls (D2BS Control struct; menu.inc)
CTL_TYPE            = 00h       ; [same]
CTL_FLAGS           = 08h       ; [same] active = flags & mask[0] && flags & mask[2]
CTL_X               = 0Ch       ; [same]
CTL_Y               = 10h       ; [same] BOTTOM edge (hit test D2Win +FEB0: y-h <= my < y)
CTL_SX              = 14h       ; [same]
CTL_SY              = 18h       ; [same]
CTL_NEXT            = 3Ch       ; [same]
CTL_BTN_STYLE       = 40h       ; [same] button style (2 = toggle)
CTL_BTN_STATE       = 44h       ; [same] button down / toggled
CTL_BTN_TEXT        = 64h       ; [same] button wchar text (ctor #10068)
CTL_EDIT_TEXT       = 5Ch       ; [same] edit box wchar text[256] (ctor #10057), cursor +25C
CTL_DUMP            = 40h       ; dev log only: 5 dwords of an image control dumped from here
TB_FIRSTLINE        = 48h       ; [same] textbox: first ControlText line (D2BS pFirstText; ctor zeroes it)
CTXT_NEXT           = 1Ch       ; [same] ControlText.pNext (+0 = wText)
SB_MAX              = 48h       ; [same] scrollbar: max position (D2Win +AD60)
SB_POS              = 4Ch       ; [same] scrollbar: position
IMG_HOTSPOTS        = 48h       ; [same] image: hotspot list {x, bottom, w, h, next-valid} (D2Win +10190)
CTL_EDIT            = 1         ; [same] control types (D2BS)
CTL_IMAGE           = 2
CTL_TEXTBOX         = 4
CTL_SCROLL          = 5
CTL_BUTTON          = 6
CTL_LIST            = 7
CTL_SMACK           = 9

PATCH_FILE_OK = 1
