; patch/113d.inc - everything d2pad knows about Diablo II LoD 1.13d.
;
; Same symbols, same order as src/patch/113c.inc (read its header for the markers).
; Part of the all-patches build (scripts/gen_patchtab.py); a 1.13d-only build for
; development: sh scripts/build.sh --patch 113d release dev
;
; Filled in by P7-03 from the 1.13d files (F:\Projects\Diablo II 1.13d, official
; LODPatch_113d). Each comment keeps the 1.13c value and how it was found there, then
; "1.13d:" the evidence for the new value and a confidence:
;   xref vote a/b of n   the 1.13c code sites that reference the 1.13c address (n),
;                        how many of them were found uniquely in 1.13d with the
;                        relocated operands masked (b), and how many of those read the
;                        new address (a)
;   masked-prologue match  the 1.13c function's first bytes (relocations and branch
;                        targets masked) occur exactly once in 1.13d .text
;   call-site vote a/b   the 1.13c callers found in 1.13d, and how many call the new rva
;                        (for ordinals: the D2Client import thunk they call)
;   BH 1.13d             BH (slashdiablo-maphack) D2Ptrs.h 1.13d column
;   verified [same]      the structure is read by functions that are instruction-
;                        identical in 1.13c and 1.13d (addresses masked): D2Client unit
;                        lookup, GetSelectedUnit, UnitTestSelect, label layout,
;                        LeftClickItem, RightClickItem, belt draw / use, mouse move;
;                        D2Win hit test and scrollbar; D2Common GetUnitStat, item type /
;                        page / dims / beltable, inventory record / rect / grid, class
;                        skills; BH's single D2Structs.h serves both patches; and the
;                        in-game test (P7-03 report).
; D2Common and D2gfx / D2Lang ordinals are renumbered in 1.13d.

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
D2C_TEXT_LO         = 001000h ; 1.13c: 001000h. .text start  } run_cmd only calls a hotkey handler that lies. 1.13d: section table [high]
D2C_TEXT_HI         = 0CF000h ; 1.13c: 0CE000h. .text end    } inside D2Client .text (section table). 1.13d: .text 1000h + CD28Bh, next section .rdata at CF000h [high]
D2C_DATA_RVA        = 0DC000h ; 1.13c: 0DB000h. .data start  } dev snap / diff (section table). 1.13d: section table [high]
D2C_DATA_SIZE       = 49B3Ch ; 1.13c: 49AE0h. .data VirtualSize. 1.13d: section table VirtualSize [high]
; --- movement: ClickMap and the player ---
D2C_CLICKMAP        = 02B420h ; 1.13c: 01BF20h. void __stdcall ClickMap(type, x, y, flags), ret 10h. BH/D2BS; disasm. 1.13d: masked-prologue match (96 B unique); call-site vote 6/6; BH 1.13d agrees [high]
                                ; Signature check (game.inc): starts 'A1 <base+D2C_UI_ESCMENU>'
D2C_CLICKMAP_BUSY   = 11D2CCh ; 1.13c: 11C4D8h. set by ClickMap, cleared by the frame loop: 1 click / frame. disasm of ClickMap. 1.13d: xref vote 3/4 of 4 code sites [high]
D2C_GETMOUSEXOFF    = 05BC20h ; 1.13c: 03F6C0h. eax = [+119960h] - [+11C418h]. BH GetMouseXOffset. 1.13d: masked-prologue match; BH 1.13d agrees [high]
D2C_GETMOUSEYOFF    = 05BC30h ; 1.13c: 03F6D0h. eax = [+11995Ch]. BH GetMouseYOffset. 1.13d: BH 1.13d GetMouseYOffset; code = 'mov eax,[+106840]/ret' right after GetMouseXOffset (05BC20, matched), same layout as 1.13c [high]
D2C_GETPLAYERUNIT   = 0613C0h ; 1.13c: 0A4D60h. 'mov eax,[base+D2C_PLAYERUNIT] / ret' (signature check). BH GetPlayerUnit. 1.13d: masked-prologue match; BH 1.13d agrees; code reads the mapped PlayerUnit +11D050 [high]
D2C_PLAYERUNIT      = 11D050h ; 1.13c: 11BBFCh. UnitAny* of the player. BH PlayerUnit. 1.13d: xref vote 563/563 of 616 code sites; BH 1.13d agrees [high]
D2C_MOUSEX          = 11C950h ; 1.13c: 11B828h. game cursor x. BH MouseX. 1.13d: xref vote 120/120 of 124 code sites; BH 1.13d agrees [high]
D2C_MOUSEY          = 11C94Ch ; 1.13c: 11B824h. game cursor y. BH MouseY. 1.13d: xref vote 114/115 of 122 code sites; BH 1.13d agrees [high]
D2C_SEL_FLAG_A      = 11D578h ; 1.13c: 11C2F4h. hovered-unit state; ClickMap's ground path zeroes both. disasm of ClickMap. 1.13d: xref vote 62/63 of 64 code sites [high]
D2C_SEL_FLAG_B      = 11D57Ch ; 1.13c: 11C2F8h. 1.13d: xref vote 68/68 of 69 code sites [high]
D2C_UITABLE         = 11C890h ; 1.13c: 0FAD80h. DWORD[UI_COUNT], non-zero = panel open. BH UIVars / D2BS GetUIVar. 1.13d: xref vote 79/79 of 79 code sites [high]
UI_COUNT            = 26h ; 1.13c: 26h. entries of the UI table. 1.13d: UI table layout unchanged: Esc slot +24h and automap +28h at the same distances (ClickMap / BH) [medium]
D2C_UI_ESCMENU      = 11C8B4h ; 1.13c: 0FADA4h. UI slot 9; the first thing ClickMap reads (signature check). 1.13d: xref vote 21/21 of 24 code sites [high]
D2C_AM_ON           = 11C8B8h ; 1.13c: 0FADA8h. automap shown (BH / D2BS AutomapOn; flipped by the Tab toggle +3B8B0). 1.13d: xref vote 17/17 of 26 code sites; BH 1.13d agrees [high]
D2C_AM_SHIFTX       = 11CF4Ch ; 1.13c: 11C1E8h. automap user shift x / y (arrow-key handlers +5FB10..40 add +-16;. 1.13d: xref vote 6/6 of 9 code sites [high]
D2C_AM_SHIFTY       = 11CF50h ; 1.13c: 11C1ECh. reset by the toggle; added into the frame offset +11C1F8). disasm (mappan.inc). 1.13d: xref vote 8/9 of 9 code sites [high]
; --- hotkey commands / keyboard ---
D2C_CMDTABLE        = 0F6A80h ; 1.13c: 0F4F10h. {down handler, up handler, flag} x CMD_COUNT, indexed by command id. 1.13d: xref vote 6/6 of 9 code sites [high]
                                ; disasm of the WM_KEYDOWN handler +38BB0 (call [table+id*12])
CMD_COUNT           = 39h ; 1.13c: 39h. entries of the command table. 1.13d: 1.13d table has 39h entries of two .text pointers; key handler 'cmp eax,39h' [high]
CMDT_SIZE           = 12 ; verified [same]: entry size (run_cmd scales by *3*4: asserted in d2pad.inc)
CMDT_FLAG           = 8 ; verified [same]: entry: flag (non-zero = allowed while D2C_CMD_GATE == 2)
D2C_CMD_GATE        = 11D294h ; 1.13c: 11C434h. in-game keyboard mode 0 chat / 1 normal / 2 trade panel. disasm of +38BB0. 1.13d: xref vote 34/34 of 44 code sites [high]
D2C_TRADE_STATE     = 11CB24h ; 1.13c: 11BC34h. shop / trade cursor state (5 = Yes/No prompt). disasm of +95F80 / +972D0. 1.13d: xref vote 108/108 of 111 code sites; BH 1.13d agrees [high]
D2C_KEYTABLE        = 108D90h ; 1.13c: 11A2E0h. key-binding table {dd cmd, dw vk, dd primary} ... disasm of the +38BB0. 1.13d: xref vote 18/18 of 19 code sites [high]
D2C_KEYTABLE_END    = 109204h ; 1.13c: 11A754h. ... up to here                                  lookup loop bounds. 1.13d: xref vote 5/5 of 7 code sites [high]
KEYT_VK             = 4 ; verified [same]: entry: virtual key (word, FFFF = none)
KEYT_SIZE           = 10 ; verified [same]: entry size
D2C_HOTKEY_SKILL    = 101410h ; 1.13c: 119D30h. dd[16] skill id per skill hotkey (-1 = unassigned). disasm of +3D180 (packet 51h). 1.13d: xref vote 18/18 of 20 code sites [high]
D2C_HOTKEY_ITEM     = 1014B0h ; 1.13c: 119DD0h. dd[16] item id (charges / scrolls), -1 = none. 1.13d: xref vote 15/15 of 15 code sites [high]
D2C_HOTKEY_LEFT     = 101500h ; 1.13c: 119E20h. dd[16] != 0: the hotkey puts the skill on the LEFT hand. 1.13d: xref vote 16/16 of 16 code sites [high]
D2C_CLICKFLAGS      = 0437E0h ; 1.13c: 0427C0h. eax = 8 (run key / always-run) | 4 (stand still); clobbers ecx only. disasm (ClickMap callers). 1.13d: masked-prologue match (96 B unique); call-site vote 2/2 [high]
D2C_STANDSTILL      = 11D238h ; 1.13c: 11C3F0h. 1 while stand-still is held (command 24h / per-frame poll +43310). 1.13d: xref vote 16/16 of 17 code sites [high]
D2C_RUN_HELD        = 11D230h ; 1.13c: 11C3E8h. command 22h 'Run' held (+3AE40 down / +3ADF0 up). 1.13d: xref vote 9/9 of 11 code sites [high]
D2C_RUN_TOGGLE      = 11D234h ; 1.13c: 11C3ECh. command 23h 'Toggle Run/Walk' (+39C60 flips it). 1.13d: xref vote 13/13 of 19 code sites; BH 1.13d agrees [high]
D2C_IAT_GETKEYSTATE      = 0D0120h ; 1.13c: 0CF104h. D2Client IAT slot of user32!GetKeyState (pefile import table). 1.13d: pefile import table user32!GetKeyState [high]
D2C_IAT_GETASYNCKEYSTATE = 0D00F8h ; 1.13c: 0CF0FCh. D2Client IAT slot of user32!GetAsyncKeyState. 1.13d: pefile import table user32!GetAsyncKeyState [high]
D2C_IAT_DATATABLES  = 0CF474h ; 1.13c: 0CE474h. D2Client IAT slot -> D2Common 'sgptDataTables' (exported data, pefile). 1.13d: pefile import table D2Common!sgptDataTables; SkillDescOf (19F0) reads it [high]
; --- units / targeting ---
D2C_UNIT_TABLE      = 1047B8h ; 1.13c: 10A608h. UnitAny* [type][UNIT_HASH_BUCKETS]; bucket = id & 7Fh. disasm of the lookup. 1.13d: xref vote 94/94 of 106 code sites; BH 1.13d agrees [high]
                                ; +A4E20; LF / D2BS 'ServerSideUnitHashTables'
UNIT_HASH_BUCKETS   = 128 ; verified [same]: buckets per unit type (code uses shl 9 / and 7Fh / +200h: asserted)
D2C_GETUNITX        = 001210h ; 1.13c: 001630h. int __fastcall(UnitAny*). BH GetUnitX. 1.13d: masked-prologue match (96 B unique); call-site vote 38/38; BH 1.13d agrees [high]
D2C_GETUNITY        = 001240h ; 1.13c: 001660h. BH GetUnitY. 1.13d: masked-prologue match (48 B unique); call-site vote 38/38; BH 1.13d agrees [high]
D2C_UNITTESTSELECT  = 063180h ; 1.13c: 0A68E0h. BOOL __stdcall(UnitAny*, 0, 0, 0) - what GetSelectedUnit (+51A80) uses. disasm. 1.13d: masked-prologue match (96 B unique); call-site vote 6/6 [high]
D2C_HOVER_TYPE      = 11C93Ch ; 1.13c: 11964Ch. hovered unit type  } read by GetSelectedUnit when. 1.13d: xref vote 6/6 of 6 code sites [high]
D2C_HOVER_ID        = 11C928h ; 1.13c: 119638h. hovered unit id    } [D2C_SEL_FLAG_A] != 0. disasm of +51A80. 1.13d: xref vote 7/7 of 7 code sites [high]
D2C_PETLIST         = 11CE30h ; 1.13c: 11C4D4h. first pet record (hireling command 36h +3AEE0 walks it). disasm. 1.13d: xref vote 51/51 of 55 code sites [high]
D2C_TRADE_NPC       = 101895h ; 1.13c: 11971Dh. dd (unaligned) id of the NPC traded with; +4 = valid flag. snapdiff + xrefs. 1.13d: xref vote 94/94 of 105 code sites; BH 1.13d agrees [high]
D2C_NPC_SPEECH      = 101A70h ; 1.13c: 113A80h. 1 while an NPC speech text shows. 1.13d: the Esc skip +77460 is 1.13c +7E6E0 (same code, other addresses); 8/8 code sites as in 1.13c [high]
D2C_HIRE_LIST       = 1018F3h ; 1.13c: 11977Bh. dd (unaligned): the hire list's list control, 0 = none. 1.13d: read by the pick callback +79D80 (vtable +2Ch / +34h, same code as 1.13c +47860) [high]
D2C_HIRE_PICK       = 079D80h ; 1.13c: 047860h. hire list pick callback (no args). 1.13d: the only xref of the 'call [eax+2Ch] / cmp eax,0Ah' pattern next to the packet-36h builder +79A00; starts with PlaySound +26270 like 1.13c [high]
D2C_HIRE_PICK_OP    = 079D95h ; 1.13c: 047875h. D2C_HIRE_PICK+15h, operand of 'mov ecx,[+1018F3]' (same layout as 1.13c) [high]
D2C_GOLD_ACTION     = 11C86Ch ; 1.13c: 0FAD5Ch. gold dialog kind. 1.13d: arrows +181B0 / close +19250 / OK +197F0 found by 1.13c's masked bytes; BH 1.13d GoldDialogAction agrees [high]
D2C_GOLD_EDIT       = 11C878h ; 1.13c: 0FAD68h. the dialog's number edit, read by the arrows +181B0 and the close +19250 [high]
D2C_GOLD_AMOUNT     = 11D568h ; 1.13c: 11BBB0h. the amount OK sends; BH 1.13d GoldDialogAmount agrees [high]
D2C_GOLD_EDIT_VT    = 0D8050h ; 1.13c: 0D6870h. the edit's vtable (ctor +14330, called by the opener with x 102h, y E4h; +2Ch / +38h = value get / set as 1.13c) [high]
; --- screen / inventory layout (cache filled by +408C0 from inventory.txt) ---
D2C_SCREEN_W        = 0F7034h ; 1.13c: 0DBC48h. 640 / 800. BH ScreenSizeX. 1.13d: xref vote 343/344 of 388 code sites; BH 1.13d agrees [high]
D2C_SCREEN_H        = 0F7038h ; 1.13c: 0DBC4Ch. 480 / 600. BH ScreenSizeY. 1.13d: xref vote 331/332 of 349 code sites; BH 1.13d agrees [high]
D2C_HIRES           = 11D2B4h ; 1.13c: 11B99Ch. 'high-res' flag passed to the D2Common inventory-record getters. disasm of +408C0. 1.13d: xref vote 56/56 of 56 code sites [high]
D2C_EXPANSION       = 1087B4h ; 1.13c: 119854h. != 0: LoD (6x8 'Big Bank' stash). BH Expansion / disasm. 1.13d: xref vote 113/113 of 119 code sites; BH 1.13d agrees [high]
D2C_CURSORITEM      = 11C95Ch ; 1.13c: 11B834h. UnitAny* held on the cursor (GetCursorItem +16020 = mov eax,[+11B834]). BH. 1.13d: xref vote 43/43 of 44 code sites [high]
D2C_CURSORMODE      = 11C98Ch ; 1.13c: 11B864h. cursor item mode: 1 empty, 4 item held, 6 'use on an item' (identify), 7/8 no item; DrawCursor draws the item cel only below 6. 1.13d: DrawCursor +14F37 'mov eax,[+11C98C] / cmp eax,6' (same shape as 1.13c) [high]
D2C_INV_RECT        = 101608h ; 1.13c: 10B2F8h. player record (class): InvRect. disasm of +408C0 (#11012 / #10760 / #10701. 1.13d: xref vote 11/11 of 12 code sites [high]
D2C_INV_GRID        = 1016F0h ; 1.13c: 10B3E0h. calls, in order)  InvGrid. 1.13d: xref vote 6/6 of 6 code sites; BH 1.13d agrees [high]
D2C_BANK_RECT       = 1015D0h ; 1.13c: 10B2C0h. record 8  'Bank Page 1' (classic 6x4 stash). 1.13d: xref vote 2/2 of 2 code sites [medium]
D2C_BANK_GRID       = 1016A8h ; 1.13c: 10B398h. 1.13d: xref vote 4/4 of 4 code sites; BH 1.13d agrees [high]
D2C_BIGBANK_RECT    = 10165Ch ; 1.13c: 10B34Ch. record 12 'Big Bank Page 1' (LoD 6x8 stash). 1.13d: xref vote 2/2 of 2 code sites [medium]
D2C_BIGBANK_GRID    = 1015E0h ; 1.13c: 10B2D0h. 1.13d: xref vote 4/4 of 4 code sites; BH 1.13d agrees [high]
D2C_CUBE_RECT       = 101698h ; 1.13c: 10B388h. record 9  'Transmogrify Box'. 1.13d: xref vote 2/2 of 2 code sites [medium]
D2C_CUBE_GRID       = 1016D8h ; 1.13c: 10B3C8h. 1.13d: xref vote 4/4 of 4 code sites; BH 1.13d agrees [high]
D2C_STORE_RECT      = 101718h ; 1.13c: 10B408h. record of the NPC traded with ('Monster' = 5). 1.13d: xref vote 5/5 of 5 code sites [high]
D2C_STORE_GRID      = 1016C0h ; 1.13c: 10B3B0h. 1.13d: xref vote 5/5 of 5 code sites; BH 1.13d agrees [high]
D2C_MERC_RECT       = 101670h ; 1.13c: 10B360h. record 13 'Hireling'. 1.13d: xref vote 1/1; same distance from INV_RECT as in 1.13c (+68h) [high]
; body-slot rects cached by +408C0 (#10701 component 0..9, in call order): player, mercenary
D2C_INV_COMPS       equ 11CBE0h, 11CBCCh, 11CBF4h, 11CBA4h, 11CBB8h, 11CC08h, 11CC1Ch, 11CC30h, 11CC44h, 11CC58h
                                ; 1.13c: 11BCF0h, 11BCDCh, 11BD04h, 11BCB4h, 11BCC8h, 11BD18h, 11BD2Ch, 11BD40h, 11BD54h, 11BD68h. 1.13d: xref votes per entry (9,1,8,1,1,1,1,1,1,1), all shifted by +EF0h like the 1.13c layout [high]
D2C_MERC_COMPS      equ 11CCC0h, 11CCACh, 11CCD4h, 11CC84h, 11CC98h, 11CCE8h, 11CCFCh, 11CD10h, 11CD24h, 11CD38h
                                ; 1.13c: 11BDD0h, 11BDBCh, 11BDE4h, 11BD94h, 11BDA8h, 11BDF8h, 11BE0Ch, 11BE20h, 11BE34h, 11BE48h. 1.13d: xref votes per entry (3,2,3,2,1,1,1,1,1,1), all shifted by +EF0h [high]
D2C_STORE_TAB       = 11CB38h ; 1.13c: 11BC48h. byte: shown vendor tab 0..3. snapdiff. 1.13d: xref vote 45/45 of 45 code sites [high]
D2C_SKILLPAGE       = 0F6EE0h ; 1.13c: 0E24F8h. dd: shown skill-tree page 1..3. snapdiff. 1.13d: xref vote 12/12 of 12 code sites [high]
D2C_SKILLDESC_OF    = 0019F0h ; 1.13c: 017F0h. eax = skill id -> eax = SkillDesc* (sgptDataTables +B98 / +194 / +B8C). disasm. 1.13d: masked-prologue match (64 B unique); call-site vote 28/28 [high]
D2C_PANELOFF_X      = 11D354h ; 1.13c: 11B9A0h. panel x offset used by the skill-tree icon formula (+27C50). disasm. 1.13d: xref vote 271/271 of 280 code sites; BH 1.13d agrees [high]
D2C_PANELOFF_Y      = 11D358h ; 1.13c: 11B9A4h. (+27CA0). 1.13d: xref vote 275/277 of 285 code sites [high]
D2C_STATBTN         = 0EBAC8h ; 1.13c: 0DD810h. character-panel '+' button table (4 x 14 bytes). disasm of +BDE00..+BDF80. 1.13d: xref vote 1/1; the 56 table bytes are identical to 1.13c [high]
D2C_BELTTYPE        = 0F3508h ; 1.13c: 0F5384h. belts.txt row of the equipped belt (2 = none). disasm of the belt draw +28DC0. 1.13d: xref vote 17/17 of 17 code sites [high]
D2C_BELTPOPUP       = 11CFC4h ; 1.13c: 11C46Ch. != 0 while the belt pop-up shows (mouse-move handler +26FA0). disasm. 1.13d: xref vote 11/11 of 12 code sites [high]
; --- cursor hook (cursor.inc) ---
D2C_DRAWCURSOR      = 014F10h ; 1.13c: 016A90h. per-frame in-game cursor draw. disasm (frame draw; cursor-state table +F8558). 1.13d: masked-prologue match (96 B unique); call-site vote 6/6 [high]
                                ; Expected bytes: A1 <base+D2C_CURSOR_ON> / 83 EC <D2C_DRAWCURSOR_FRAME>
D2C_CURSOR_ON       = 11D5A4h ; 1.13c: 11C4F0h. cursor system initialised (the 'mov eax,[...]' the hook replays). 1.13d: xref vote 4/4 of 5 code sites [high]
D2C_DRAWCURSOR_FRAME = 4Ch ; 1.13c: 4Ch. 'sub esp,imm8' at DrawCursor+5 (checked, and replayed by cursor_draw_hook). 1.13d: DrawCursor 1.13d starts A1 <+11D5A4> / 83 EC 4C, same shape [high]
; --- belt refill / items (refill.inc, items.inc): the client's Shift+click path
D2C_SEND_BYTE_DWORD = 0B6A30h ; 1.13c: 014940h. al = packet id, ecx = dword -> 5-byte packet. disasm of LeftClickItem +96AA0. 1.13d: masked-prologue match (96 B unique); call-site vote 20/20 [high]
D2C_SEND_BYTE_3DW   = 0B69D0h ; 1.13c: 0148E0h. al = id byte, ecx, edx, push dword; ret 4 (packet 20h / 26h). disasm of +98B60. 1.13d: masked-prologue match (96 B unique); call-site vote 3/3 [high]
D2C_ITEM_BUSY       = 0B9590h ; 1.13c: 081CB0h. eax = item -> eax != 0: pending action on the item. disasm of +96AA0. 1.13d: masked-prologue match (48 B unique); call-site vote 38/38 [high]
D2C_ITEM_MARK       = 0B9820h ; 1.13c: 081CE0h. eax = item: mark it pending (client state 36h). 1.13d: masked-prologue match (64 B unique); call-site vote 38/38 [high]
D2C_PLAYSOUND       = 026270h ; 1.13c: 088A70h. ebx = sound id; stdcall (0,0,0,0). 1.13d: masked-prologue match (96 B unique); call-site vote 40/40 [high]
; --- skill picker: the mini skill list, UI slot 03 (picker.inc) ---
D2C_PK_SIDE         = 11CAF0h ; 1.13c: 11C420h. 1 = left-hand list, 0 = right. disasm of the HUD click handler +296F0. 1.13d: xref vote 19/19 of 21 code sites [high]
D2C_PK_X            = 101048h ; 1.13c: 119968h. dd[60] icon left x     } rebuilt per frame by +3EBF0. 1.13d: xref vote 4/4 of 4 code sites [high]
D2C_PK_Y            = 101138h ; 1.13c: 119A58h. dd[60] icon bottom y   }. 1.13d: xref vote 2/2 of 2 code sites [medium]
D2C_PK_SKILL        = 101228h ; 1.13c: 119B48h. dd[60] skill id        }. 1.13d: xref vote 5/5 of 5 code sites [high]
D2C_PK_ITEM         = 101318h ; 1.13c: 119C38h. dd[60] item id         }. 1.13d: xref vote 6/6 of 6 code sites [high]
D2C_PK_COUNT        = 101408h ; 1.13c: 119D28h. byte: icon count       }. 1.13d: xref vote 10/10 of 10 code sites [high]
; --- item labels (interact.inc label_nav) ---
D2C_LBL_LIST        = 1218F0h ; 1.13c: 11FEF8h. ground-item labels laid out per frame by +58FB0. disasm. 1.13d: xref vote 3/3 of 3 code sites [high]
D2C_LBL_COUNT       = 108654h ; 1.13c: 117800h. their count. 1.13d: xref vote 7/7 of 7 code sites [high]

; ===========================================================================
; D2Win.dll (1.13c preferred base 6F8E0000)
; ===========================================================================
D2W_FIRSTCTL        = 8DB34h ; 1.13c: 214A0h. Control* FirstControl (D2BS; ctor list append verified by disasm). 1.13d: xref vote 38/38; BH 1.13d FirstControl agrees [high]
D2W_FOCUSCTL        = 8DB44h ; 1.13c: 214B0h. Control* focused control (D2BS; reset with the list). 1.13d: xref vote 9/9; BH 1.13d FocusedControl agrees [high]
D2W_MODALCTL        = 8DB4Ch ; 1.13c: 214B8h. Control* input list start when set (mouse dispatch +17DD4 / +182D9). disasm. 1.13d: xref vote 13/13; same distance from FirstControl as in 1.13c (+18h) [high]
D2W_IAT_BITMASKS    = 1B1A0h ; 1.13c: 1B17Ch. D2Win IAT slot -> Fog gdwBitMasks (control flag test). pefile import table. 1.13d: pefile import table Fog!gdwBitMasks [high]

; ===========================================================================
; ordinals (GetProcAddress)
; ===========================================================================
ORD_GFX_GETHWND     = 10007 ; 1.13c: 10048. D2gfx: HWND __stdcall GetHwnd(void). BH. 1.13d: prologue match + D2Client call-site vote 38/38 + BH 1.13d [high]
ORD_GFX_PLAYMOVIE   = 10004 ; 1.13c: 10027. D2gfx: PlayMovie(path, flags, callback) stdcall -> renderer table +38h. 1.13d: only D2gfx export 'A1 imm32/85 C0/... call [eax+38h]/ret 0Ch'; D2Client callers 2/2 and D2Launch caller import #10004 [high]
                                ; disasm of the D2Launch / D2Client callers. Expected bytes: A1 imm32 / 85 C0
ORD_MAPTOABSSCREEN  = 10115 ; 1.13c: 11087. D2Common: void __stdcall MapToAbsScreen(long *x, long *y). BH. 1.13d: prologue match + call-site vote 15/15 + BH 1.13d [high]
ORD_GETUNITSTAT     = 10550 ; 1.13c: 10973. D2Common: DWORD __stdcall GetUnitStat(UnitAny*, stat, layer). BH. 1.13d: prologue match + call-site vote 40/40 + BH 1.13d [high]
ORD_GOLDLIMIT       = 11159 ; 1.13c: 10049. D2Common inventory gold limit (level * 10000): the export at +381E0, instruction-identical to 1.13c +31940 apart from addresses [high]
ORD_ISTOWNBYROOM    = 10803 ; 1.13c: 10057. D2Common: BOOL __stdcall IsTownByRoom(Room1*). BH. 1.13d: prologue match (identical body incl. the town call) + call-site vote 40/40. BH lists 10691, but 1.13d #10691 is GetLevelNoByRoom (no town call) [high]
ORD_GETITEMDIMS     = 10143 ; 1.13c: 10114. D2Common: void __stdcall(item, BYTE *w, BYTE *h, file, line) (ItemsTxt +10F/+110). disasm. 1.13d: prologue match + call-site vote 11/11 [high]
ORD_CLASSSKILLCOUNT = 10407 ; 1.13c: 11120. D2Common: int __stdcall(class). disasm of the skill tree draw. 1.13d: prologue match + call-site vote 10/10 [high]
ORD_CLASSSKILLID    = 10340 ; 1.13c: 10044. D2Common: int __stdcall(class, index). 1.13d: prologue match + call-site vote 5/5 [high]
ORD_INVRECORD       = 10484 ; 1.13c: 10584. D2Common: int __stdcall(unit, page, expansion). disasm of D2Client +408C0. 1.13d: prologue match + call-site vote 19/19 [high]
ORD_INVRECT         = 10770 ; 1.13c: 11012. D2Common: void __stdcall(record, hires, InvRect*). 1.13d: prologue match + call-site vote 10/10 [high]
ORD_INVGRID         = 10964 ; 1.13c: 10760. D2Common: void __stdcall(record, hires, InvGrid*). 1.13d: prologue match + call-site vote 11/11 [high]
ORD_BELTBOXES       = 10370 ; 1.13c: 10991. D2Common: void __stdcall(type, hires, BeltsTxt *out). disasm of the belt draw +28DC0. 1.13d: prologue match + call-site vote 4/4 [high]
ORD_ITEMBELTABLE    = 10306 ; 1.13c: 10792. D2Common: BOOL __stdcall(item) ItemTypes 'Beltable' (+19). disasm of +96DAC. 1.13d: prologue match + call-site vote 3/3 [high]
ORD_ITEMPAGE        = 10810 ; 1.13c: 10020. D2Common: BYTE __stdcall(item) ItemData+45. disasm of +96DAC. 1.13d: prologue match + call-site vote 11/11 [high]
ORD_GETITEMTYPE     = 10121 ; 1.13c: 11088. D2Common: int __stdcall(item). disasm of the belt draw +28DC0. 1.13d: prologue match + call-site vote 17/17 + BH 1.13d [high]
ORD_GETLOCALETEXT   = 10004 ; 1.13c: 10003. D2Lang: wchar_t* __fastcall GetLocaleText(WORD id) (cx = id). BH, disasm. 1.13d: prologue match + D2Client call-site vote 40/40 + BH 1.13d [high]

; ===========================================================================
; D2Common data tables (sgptDataTables) and .txt record layouts
; ===========================================================================
DT_SKILLSTXT        = 0B98h ; 1.13c: 0B98h. sgptDataTables: SkillsTxt* (D2Client +17F0 reads it). disasm. 1.13d: SkillDescOf 1.13d reads [tables+BA0h]/[+B98h] identically [high]
DT_SKILLSCOUNT      = 0BA0h ; 1.13c: 0BA0h. record count. 1.13d: same [high]
SKILLSTXT_SIZE      = 23Ch ; verified [same]: SkillsTxt record size (D2MOO)
SKT_FLAGS           = 04h ; verified [same]: dword: skills.txt boolean columns (D2MOO order; verified in game)
SKT_RANGE           = 14h ; verified [same]: byte 'range' 0 none 1 h2h 2 rng 3 both 4 loc (D2MOO; +1BC9D tests it)
DT_ITEMTYPES        = 0BF8h ; 1.13c: 0BF8h. sgptDataTables: ItemTypesTxt*. disasm of D2Common #10792. 1.13d: D2Common #10306 (was #10792) instruction-identical [high]
DT_ITEMTYPESCOUNT   = 0BFCh ; 1.13c: 0BFCh. record count. 1.13d: same [high]
ITEMTYPES_SIZE      = 0E4h ; verified [same]: ItemTypesTxt record size, +0 code
MONTXT_FLAGS        = 0Ch ; verified [same]: MonStatsTxt dword flags (bit 8 npc, 9 interact, 10 intown, 15 killable). D2MOO
MONTXT_NAMESTR      = 06h ; verified [same]: MonStatsTxt word: string id of the display name. D2MOO
SKD_PAGE            = 2 ; verified [same]: SkillDesc byte: skill-tree page 1..3 (D2MOO SkillDescTxt)
SKD_ROW             = 3 ; verified [same]: SkillDesc byte: row 1..6
SKD_COL             = 4 ; verified [same]: SkillDesc byte: column 1..3
BELT_BUF_SIZE       = 108h ; verified [same]: BeltsTxt record copied by ORD_BELTBOXES
BELT_COUNT_OFF      = 4 ; verified [same]: box count (4/8/12/16)
BELT_BOX_OFF        = 8 ; verified [same]: boxes {l,r,t,b} dd x4 in screen coordinates
STATBTN_STRIDE      = 14 ; verified [same]: D2C_STATBTN entry: dd x, dd y, dd state, dw stat id
STATBTN_N           = 4 ; verified [same]: entries
; InvGrid (D2Common #10760) and InvRect (#11012) as cached by D2Client
LAY_COLS            = 0 ; verified [same]: InvGrid
LAY_ROWS            = 1 ; 1.13c: 1. 1.13d: layout unchanged (see the [same] note on the first field of this struct) [high]
LAY_LEFT            = 4 ; 1.13c: 4. 1.13d: layout unchanged (see the [same] note on the first field of this struct) [high]
LAY_RIGHT           = 8 ; 1.13c: 8. 1.13d: layout unchanged (see the [same] note on the first field of this struct) [high]
LAY_TOP             = 0Ch ; 1.13c: 0Ch. 1.13d: layout unchanged (see the [same] note on the first field of this struct) [high]
LAY_BOTTOM          = 10h ; 1.13c: 10h. 1.13d: layout unchanged (see the [same] note on the first field of this struct) [high]
LAY_CW              = 14h ; 1.13c: 14h. 1.13d: layout unchanged (see the [same] note on the first field of this struct) [high]
LAY_CH              = 15h ; 1.13c: 15h. 1.13d: layout unchanged (see the [same] note on the first field of this struct) [high]
RECT_L              = 0 ; verified [same]: InvRect
RECT_R              = 4 ; 1.13c: 4. 1.13d: layout unchanged (see the [same] note on the first field of this struct) [high]
RECT_T              = 8 ; 1.13c: 8. 1.13d: layout unchanged (see the [same] note on the first field of this struct) [high]
RECT_B              = 0Ch ; 1.13c: 0Ch. 1.13d: layout unchanged (see the [same] note on the first field of this struct) [high]
COMP_W              = 10h ; verified [same]: body-slot rect (D2C_INV_COMPS entry): byte width (log only)
COMP_H              = 11h ; verified [same]: byte height (log only)

; ===========================================================================
; game structures (BH + D2BS D2Structs.h 1.13c; checked against the 1.13c code)
; ===========================================================================
UNIT_TYPE           = 00h ; verified [same]: UnitAny
UNIT_TXT            = 04h ; verified [same]
UNIT_ID             = 0Ch ; verified [same]
UNIT_MODE           = 10h ; verified [same]
UNIT_DATA           = 14h ; verified [same]: MonsterData* / PlayerData* / ItemData*
UNIT_PPATH          = 2Ch ; verified [same]: Path* (players / monsters), ItemPath* (items)
UNIT_INVENTORY      = 60h ; verified [same]
UNIT_OWNERTYPE      = 94h ; verified [same]
UNIT_OWNERID        = 98h ; verified [same]
UNIT_INFO           = 0A8h ; verified [same]: Info* (skills)
UNIT_FLAGS          = 0C4h ; verified [same]
UNIT_HASHNEXT       = 0E4h ; 1.13c: 0E4h. bucket chain (the lookup +A4E20 follows +E4, not BH's +E8). disasm. 1.13d: unit lookup (1.13d +61480) instruction-identical to 1.13c +A4E20 [high]
PATH_FIXX           = 00h ; verified [same]: Path: dword 16.16 fixed position (xOffset word + xPos word)
PATH_X              = 02h ; verified [same]: WORD, subtiles (world coordinates)
PATH_FIXY           = 04h ; verified [same]
PATH_Y              = 06h ; verified [same]
PATH_ROOM1          = 1Ch ; verified [same]
ROOM1_ROOM2         = 10h ; verified [same]: Room1 -> Room2 -> Level -> dwLevelNo
ROOM2_LEVEL         = 58h ; verified [same]
LEVEL_NO            = 1D0h ; verified [same]
INFO_LEFT           = 08h ; verified [same]: Info: left skill
INFO_RIGHT          = 0Ch ; verified [same]: right skill
MONDATA_TXT         = 00h ; verified [same]: MonsterData: MonStatsTxt*
PLAYERNAME_LEN      = 16 ; verified [same]: PlayerData +0: char szName[16]
INV_FIRSTITEM       = 0Ch ; verified [same]: Inventory
ITEMDATA_BODYLOC    = 44h ; verified [same]: byte: body location of an equipped item (4 right, 5 left hand)
ITEMDATA_LOC        = 45h ; verified [same]: byte: 0 inventory, 3 cube, 4 stash (storage page)
ITEMDATA_NEXT       = 64h ; verified [same]: next item in the owner's inventory
ITEMDATA_NODE       = 69h ; verified [same]: byte: 1 storage, 2 belt, 3 equipped
ITEMPATH_X          = 0Ch ; verified [same]: ItemPath
ITEMPATH_Y          = 10h ; verified [same]
PET_TYPE            = 04h ; verified [same]: pet record (D2C_PETLIST): type (7 = hireling)
PET_UNITID          = 08h ; verified [same]
PET_OWNER           = 0Ch ; verified [same]
PET_FLAG20          = 20h ; verified [same]: must be 0
PET_NEXT            = 30h ; verified [same]
LBLG_SIZE           = 120h ; verified [same]: item label entry (D2C_LBL_LIST). disasm of +58FB0
LBLG_L              = 00h ; 1.13c: 00h. 1.13d: layout unchanged (see the [same] note on the first field of this struct) [high]
LBLG_T              = 04h ; 1.13c: 04h. 1.13d: layout unchanged (see the [same] note on the first field of this struct) [high]
LBLG_R              = 08h ; 1.13c: 08h. 1.13d: layout unchanged (see the [same] note on the first field of this struct) [high]
LBLG_B              = 0Ch ; 1.13c: 0Ch. 1.13d: layout unchanged (see the [same] note on the first field of this struct) [high]
LBLG_UNIT           = 10h ; 1.13c: 10h. 1.13d: layout unchanged (see the [same] note on the first field of this struct) [high]
LBLG_TEXT           = 14h ; 1.13c: 14h. wchar label text (colour codes FF 'c' n). 1.13d: layout unchanged (see the [same] note on the first field of this struct) [high]
LBL_MAX             = 32 ; verified [same]: the game lays out at most this many labels
; D2Win controls (D2BS Control struct; menu.inc)
CTL_TYPE            = 00h ; verified [same]
CTL_FLAGS           = 08h ; verified [same]: active = flags & mask[0] && flags & mask[2]
CTL_X               = 0Ch ; verified [same]
CTL_Y               = 10h ; verified [same]: BOTTOM edge (hit test D2Win +FEB0: y-h <= my < y)
CTL_SX              = 14h ; verified [same]
CTL_SY              = 18h ; verified [same]
CTL_NEXT            = 3Ch ; verified [same]
CTL_BTN_STYLE       = 40h ; verified [same]: button style (2 = toggle)
CTL_BTN_STATE       = 44h ; verified [same]: button down / toggled
CTL_BTN_TEXT        = 64h ; verified [same]: button wchar text (ctor #10068)
CTL_EDIT_TEXT       = 5Ch ; verified [same]: edit box wchar text[256] (ctor #10057), cursor +25C
CTL_DUMP            = 40h ; 1.13c: 40h. dev log only: 5 dwords of an image control dumped from here. 1.13d: layout unchanged (see the [same] note on the first field of this struct) [high]
TB_FIRSTLINE        = 48h ; verified [same]: textbox: first ControlText line (D2BS pFirstText; ctor zeroes it)
CTXT_NEXT           = 1Ch ; verified [same]: ControlText.pNext (+0 = wText)
SB_MAX              = 48h ; verified [same]: scrollbar: max position (D2Win +AD60)
SB_POS              = 4Ch ; verified [same]: scrollbar: position
IMG_HOTSPOTS        = 48h ; verified [same]: image: hotspot list {x, bottom, w, h, next-valid} (D2Win +10190)
CTL_EDIT            = 1 ; verified [same]: control types (D2BS)
CTL_IMAGE           = 2 ; 1.13c: 2. 1.13d: layout unchanged (see the [same] note on the first field of this struct) [high]
CTL_TEXTBOX         = 4 ; 1.13c: 4. 1.13d: layout unchanged (see the [same] note on the first field of this struct) [high]
CTL_SCROLL          = 5 ; 1.13c: 5. 1.13d: layout unchanged (see the [same] note on the first field of this struct) [high]
CTL_BUTTON          = 6 ; 1.13c: 6. 1.13d: layout unchanged (see the [same] note on the first field of this struct) [high]
CTL_LIST            = 7 ; 1.13c: 7. 1.13d: layout unchanged (see the [same] note on the first field of this struct) [high]
CTL_SMACK           = 9 ; 1.13c: 9. 1.13d: layout unchanged (see the [same] note on the first field of this struct) [high]

PATCH_FILE_OK = 1
