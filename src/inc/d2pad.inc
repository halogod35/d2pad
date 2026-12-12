; d2pad.inc - constants shared by ijl11.asm (proxy + d2pad) and testhost.asm
; Included after 'win32a.inc'.

; --- config: build mode + version -------------------------------------------
; src/build.sh passes  -d DEV=0|1  -d BUILD_YMD=yyyymmdd. Without them (plain
; fasm call) the dev build with date 0 is assembled.
;   DEV = 1  dev build: D2PAD_SCRIPT engine, dev script ops (set/units/snap/diff/
;            mouse), scan log, trace, UI dump, environment-variable overrides
;   DEV = 0  release build: none of the above; d2pad.ini is the only configuration
match =DEV, DEV { DEV equ 1 }
match =BUILD_YMD, BUILD_YMD { BUILD_YMD equ 0 }
D2PAD_VERSION equ '1.2.2-dev'
LV = 1                          ; first byte of a log format: VERBOSE-only line (logf / ev skip it below level 2)

; --- game patches: every patch-specific value lives in src/patch/<patch>.inc ----
; scripts/gen_patchtab.py turns them into src/inc/patch_tab.inc (generated, committed).
; scripts/build.sh passes  -d PATCH=all  (default: ONE DLL for every patch file; the
; running patch is identified at start-up, src/inc/patch.inc) or  -d PATCH=113c|...
; (a DLL for that patch only: developer tool / oracle, see src/inc/patchval.inc).
; d2pad stays inactive in a game none of its patches matches.
; Values the game defines in its data files / protocol (stat ids, items.txt rows,
; packet ids) and engine enums (UI slots, hotkey commands, unit modes, click types)
; stay below: they are the same in 1.13c, 1.13d and 1.14d.
match =PATCH, PATCH { PATCH equ all }
include 'patch_tab.inc'
if ~ defined PT_ONE_PATCH
        display 'd2pad: unknown PATCH (use all, or one of the patches in src/patch/)', 13, 10
        err
end if
include 'patchval.inc'           ; pv / pval / dbhex, the table section
include 'gamecall.inc'           ; module bases, function addresses, patch-dependent call shapes
; layout assumptions hard-coded in the instructions (see the patch file)
if CMDT_SIZE <> 12 | UNIT_HASH_BUCKETS <> 128
        display 'd2pad: run_cmd (*3*4) / the unit hash walks (shl 9, and 7Fh, +200h) need updating for this patch', 13, 10
        err
end if

; --- names --------------------------------------------------------------
ORIG_DLL_NAME equ 'ijl11o.dll'    ; renamed original Intel JPEG lib
INI_FILE_NAME equ 'd2pad.ini'     ; configuration, next to the DLL
OLD_LOG_NAME  equ 'd2pad.old.log' ; the log is rotated to this name
LOG_FILE_NAME equ 'd2pad.log'      ; written next to our DLL
WAIT_ENV_NAME equ 'D2PAD_WAIT_MS'   ; optional D2Client wait override (ms)

; --- kernel32 bits fasm's equates do not define --------------------------
FILE_APPEND_DATA                         = 4
GET_MODULE_HANDLE_EX_FLAG_PIN            = 1
GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS   = 4

; --- Intel JPEG Library 1.1 ----------------------------------------------
; All six exports are __stdcall. Argument bytes (checked against the
; original's 'ret n'): GetLibVersion 0, Init 4, Free 4, Read 8, Write 8,
; ErrorStr 4.
IJL_EXCEPTION_DETECTED = -1     ; returned by our thunks when ijl11o.dll is absent

; IJLibVersion (returned by ijlGetLibVersion)
IJLV_MAJOR    = 0
IJLV_MINOR    = 4
IJLV_BUILD    = 8
IJLV_NAME     = 12              ; char* fields follow
IJLV_VERSION  = 16
IJLV_INTERNAL = 20
IJLV_DATE     = 24
IJLV_CALLCONV = 28

; --- d2pad timing ---------------------------------------------------------
D2CLIENT_POLL_MS   = 500        ; GetModuleHandleA("D2Client.dll") interval (no time limit)
D2CLIENT_WAIT_MS   = 60000      ; unused (kept for testhost)
PAD_POLL_MS        = 16         ; ~60 Hz (Windows timer granularity may stretch it)
PAD_ABSENT_POLL_MS = 1000       ; polling an absent pad is slow; back off
LOG_MIN_GAP_MS     = 100        ; rate limit for pad state lines
STICK_DEADZONE     = 8000
TRIGGER_THRESHOLD  = 30         ; XINPUT_GAMEPAD_TRIGGER_THRESHOLD

; XINPUT_STATE (16 bytes)
XS_PACKET  = 0                  ; dword
XS_BUTTONS = 4                  ; word
XS_LT      = 6                  ; byte
XS_RT      = 7                  ; byte
XS_LX      = 8                  ; short x4: LX, LY, RX, RY
XS_LY      = 10
XS_RX      = 12
XS_RY      = 14
XINPUT_STATE_SIZE = 16

JOYINFOEX_SIZE = 52
JOY_RETURNALL  = 0FFh

; ===========================================================================
; movement (left stick -> D2CLIENT_ClickMap on the game's main thread)
; ===========================================================================
SCRIPT_FILE_NAME equ 'd2pad_test.txt' ; TEST ONLY: scripted stick, active only if this file exists
REPEAT_ENV_NAME  equ 'D2PAD_REPEAT_MS'  ; optional override of the re-issue interval
AHEAD_ENV_NAME   equ 'D2PAD_AHEAD'      ; optional override of the look-ahead (subtiles)
STATUS_ENV_NAME  equ 'D2PAD_STATUS_MS'  ; optional status/position log interval (dev: e.g. 100)

STATUS_MS          = 1000       ; position/status log interval
REPEAT_MS_DEFAULT  = 80         ; re-issue ClickMap while the stick is held (120 -> 80, shorter look-ahead)
AHEAD_DEFAULT      = 7          ; running look-ahead at full deflection, subtiles (5..7 by deflection; walking 3)
TICK_STALL_MS      = 3000       ; warn if the main thread has not taken a tick for this long
MAX_SCRIPT_STEPS   = 64
SCRIPT_BUF_SIZE    = 16384      ; one script drives launch -> game -> exit

WM_D2PAD_TICK      = 8000h + 2D0h   ; WM_APP + 0x2D0, posted by the worker, handled by our subclass

CLICK_LEFT_DOWN     = 0         ; ClickMap type: 0 L-down, 1 L-hold, 2 L-up, 3 R-down, 4 R-hold, 5 R-up
CLICK_LEFT_HOLD     = 1
CLICK_LEFT_UP       = 2
CLICK_RIGHT_DOWN    = 3
CLICK_RIGHT_HOLD    = 4
CLICK_RIGHT_UP      = 5
CLICK_FLAGS_NORMAL  = 8         ; bit 8 = run (what the game passes when the Run key /
                                ; always-run is on, +427C0), bit 4 = stand still (Shift)
CLICK_FLAG_SHIFT    = 4
CLICK_FLAG_RUN      = 8         ; OR-ed into every held-cast click (game.inc cast_click)

MVS_NOMODULE = 0                ; movie hook state (movie.inc)
MVS_NOEXPORT = 1
MVS_BADBYTES = 2
MVS_VPFAIL   = 3
MVS_OK       = 4
MV_NAME_LEN  = 64
MV_SKIP_BTNS = 1000h or 2000h or 0010h   ; A, B, Start (XInput bits) skip a playing movie

; the movement block list is gone - one WHITELIST (UI_NAV_LO/HI below)
; decides both "stick movement paused" and "UI mode".

; XINPUT_CAPABILITIES (20 bytes)
XC_TYPE    = 0
XC_SUBTYPE = 1
XC_FLAGS   = 2
XC_BUTTONS = 4
XC_LT      = 6
XC_RT      = 7
XC_LX      = 8
XC_LY      = 10
XC_RX      = 12
XC_RY      = 14
XC_VIB_L   = 16
XC_VIB_R   = 18
XINPUT_CAPS_SIZE = 20

; ===========================================================================
; combat + hotkeys. RVAs, ordinals and struct offsets: src/patch/<PATCH>.inc
; ("+XXXXX" in comments below = a 1.13c D2Client RVA).
; ===========================================================================
CAST_MS_ENV_NAME  equ 'D2PAD_CAST_MS'   ; optional hold re-issue interval for casts (default 40)
TRACE_ENV_NAME    equ 'D2PAD_TRACE'     ; 1 = log the player position every main-thread tick (dev)
SCAN_ENV_NAME     equ 'D2PAD_SCANLOG'   ; 1 = log every auto-target candidate once per second (dev)

; --- hotkey commands (D2Client's own key-binding machinery) ---
; [+11C434] is the game's in-game KEYBOARD MODE (capstone, D2Client 1.13c):
;   1 = normal: the hotkey table +F51BC (WM_KEYDOWN +38BB0 / UP +38AD0) is registered
;   2 = trade/storage panel open: NPC shop 0Ch (+4AD26, +4B07D, +C1E06), stash 19h
;       (+98583, +C1FB8), cube 1Ah (+98153, +C2037); also restored to 2 when the chat
;       box closes over such a panel (+70DE8..+70E9F). Only flagged commands run
;       (chat 05h, belt, show-belt, swap, ...). The keyboard behaves the same.
;   0 = chat box open (UI slot 05h): chat toggle = hotkey command 05h (Enter) +3BC10
;       -> +3BD24/+3BD42; the shop's own Enter key +98990 -> +98AB9; UI switch case 05
;       +C1D0B. The hotkey table is UNREGISTERED; the chat box reads WM_CHAR only
;       (+70C40: 0Dh send, 1Bh close -> +70DB9) - a WM_KEYDOWN Esc never closes it.
;   Back to 1 when the panel closes (+4ADB5, +70E56, ...).
GATE_CHAT         = 0
GATE_TRADE        = 2
UI_CHAT           = 05h         ; UI slot: chat box (gate 0 while open)
UI_NPCMENU        = 08h         ; UI slot: NPC menu (Talk / Trade / Cancel ...), driven by Up / Down / Enter
; The shop's Esc/Space handler (+972D0) returns while UI slot 05 (chat) is set, and
; acts only in trade states [+11BC34] 1,2,3,4,9; its left click (+9BED0) only in 0..4.
TRADE_PROMPT      = 5           ; [+11BC34] = 5 while the game's Yes/No confirm (left-click buy /
                                ; sell) is open: set by +95F80 after +47D60 built the prompt, back to 1 by
                                ; the cancel +3D300 (Esc) or the transaction (verified in game)
ESC_PARK_X        = 4           ; Esc menu: the cursor is parked here (top-left corner, no entry there)
ESC_PARK_Y        = 4
ID_CANCEL_DX      = 250         ; B with the identify cursor: right click here, relative to the inventory
ID_CANCEL_DY      = 400         ;   panel origin (empty background right of the gold field, 640 and 800 wide)
CURMODE_USE       = 6           ; [D2C_CURSORMODE] >= 6: the cursor item (if any) is not held but used on
                                ; an item (Tome / Scroll of Identify): DrawCursor draws the item only below 6
CMD_CHARACTER     = 00h         ; C
CMD_INVENTORY     = 01h         ; I
CMD_AUTOMAP       = 07h         ; Tab
CMD_SKILLTREE     = 0Ch         ; T
CMD_SKILL1        = 0Eh         ; Skill 1..8  = 0Eh..15h -> +3D5B0(esi = 0..7)
CMD_BELT1         = 17h         ; Use belt 1..4 = 17h..1Ah
CMD_STANDSTILL    = 24h         ; Shift (also polled per frame by +43310 via GetAsyncKeyState)
CMD_SHOWITEMS     = 25h         ; Alt (down + up handler, UI slot 0Dh)
CMD_SWAP          = 2Ch         ; W (packet 60h via +90F60)
CMD_SKILL9        = 2Eh         ; Skill 9..16 = 2Eh..35h
CMD_MERC          = 36h         ; "Hireling screen" (LoD default O). Handler +3AEE0: needs LoD
                                ; ([+119854]), a player and a type-7 pet owned by the player in the
                                ; pet list [+11C4D4]; else it returns silently. Toggles UI slot 24h.

; --- units / targeting ---
MONFLAG_NPC    = 100h
STAT_HP        = 6
STAT_MAXHP     = 7
STAT_MANA      = 8
STAT_MAXMANA   = 9
STAT_GOLD      = 14             ; gold carried (logs it for the buy/sell test)
STAT_GOLDBANK  = 15             ; gold in the stash
STAT_STATPTS   = 4              ; unspent stat points (the level-up "new stats" button, UI 06)
STAT_NEWSKILLS = 5              ; unspent skill points (the "new skills" button, UI 07)
STAT_ALIGNMENT = 172
MODE_DEATH     = 0
MODE_DEAD      = 12
PMODE_DEAD     = 11h            ; player mode checked by the hotkey handlers
CP_WATCH_MS    = 5000           ; own-corpse retrieval watch (log only)

TARGET_RANGE      = 15          ; subtiles (world distance)
MELEE_BUBBLE      = 3           ; subtiles: inside this radius the cone is ignored
CAST_MS_DEFAULT   = 40          ; ~ one game frame (25 fps)
LB_HOLD_MS        = 250         ; LB held longer = show items, shorter = swap
CAST_POINT_MIN    = 5           ; no-target cast point distance (subtiles)

; XInput button bits (+ our LT/RT bits)
BTN_DUP   = 0001h
BTN_DDOWN = 0002h
BTN_DLEFT = 0004h
BTN_DRIGHT= 0008h
BTN_START = 0010h
BTN_BACK  = 0020h
BTN_L3    = 0040h
BTN_R3    = 0080h
BTN_LB    = 0100h
BTN_RB    = 0200h
BTN_A     = 1000h
BTN_B     = 2000h
BTN_X     = 4000h
BTN_Y     = 8000h
BTN_LT    = 10000h
BTN_RT    = 20000h

EV_COUNT  = 512                 ; main -> worker log ring (32-byte entries)
KR_COUNT  = 16                  ; worker -> main virtual-key request ring
MAX_SCRIPT_STEPS_P2 = 600
SCRIPT_TAP_MS     = 120

; script ops
SOP_STICK   = 0
SOP_RSTICK  = 1
SOP_BDOWN   = 2
SOP_BUP     = 3
SOP_WAIT    = 4
SOP_RELEASE = 5
SOP_KEY     = 6                 ; a = vk, b = 0 up / 1 down / 2 tap

; ===========================================================================
; UI navigation (RVAs / layouts: src/patch/<PATCH>.inc).
; ===========================================================================
UIDUMP_ENV_NAME  equ 'D2PAD_UIDUMP'     ; 1 = log every target list rebuild (dev)

; Layout cache filled by D2Client +408C0 from inventory.txt (D2Common #10584 record,
; #11012 InvRect {l,r,t,b}, #10760 InvGrid {cols,rows,_,_,l,r,t,b,cw,ch}, #10701 body slots)

; target groups (label = group<<24 | col<<16 | row<<8 | flags)
TG_INV     = 1
TG_STASH   = 2
TG_CUBE    = 3
TG_STORE   = 4
TG_EQUIP   = 5
TG_MERC    = 6
TG_FIXED   = 7
TG_SKILL   = 8
ITEMPAGE_TRADE = 2               ; ItemData page of an item in our own trade offer
INVREC_TRADE2  = 7               ; inventory.txt 'Trade Page 2' (our own offer grid; 6 = the other side's)
TG_GRIDS   = 5                  ; grid groups are 1..4
TGF_ITEM   = 1                  ; label flag: an item covering one or more cells
MAX_TARGETS = 400
TG_SIZE    = 32                 ; x0 y0 x1 y1 cx cy label item

NAV_FIRST_MS  = 300             ; D-pad / left-stick auto-repeat
NAV_REPEAT_MS = 110
NAV_STICK_MIN = 16000           ; left stick deflection that counts as a direction in UI mode
PAN_SPEED     = 10              ; automap pan: pixels per tick at full deflection
CURSOR_SPEED  = 13              ; right stick: pixels per tick at full deflection (~60 ticks/s)
QT_TIMEOUT_MS = 1500            ; quick-transfer step timeout

; UI table slots that put the pad into UI mode (and pause stick movement).
; A WHITELIST of real, navigable panels. Every other slot is ignored (logged once
; per game as "ignored") - HUD flags, alerts and overlays must never take control.
; Seen in game:
;   01 inventory, 02 character, 04 skill tree, 08 NPC menu, 09 Esc menu,
;   0C vendor, 0F quest log, 14 waypoint, 19 stash
; Item panels named by BH + D2BS whose layout code exists, not yet seen
; (the test character had no cube/merc, single player has no trade, and the anvil
; window needs Charsi's Imbue (Act 1) or Larzuk's Add Sockets (Act 5); the cube,
; merc, and anvil have since been seen in game, trade has not):
;   0E anvil (Charsi's Imbue / Larzuk's Add Sockets), 17 trade, 1A Horadric Cube, 24 merc inventory
;   (24 is the slot D2Client's own 'Hireling screen' command 36h toggles
;   (+3AF47/+3AF8E read [UI+24h*4]); BH/D2BS name it merc inventory - UNVERIFIED
;   IN GAME: no hireling (Kashya's Rogues need Blood Raven killed first))
; NOT panels (never UI mode): 06/07 level-up "new stats"/"new skills" buttons,
;   0A automap, 0D Alt (item labels), 11 quest-update alert (packet 5D),
;   15 mini panel bar, 22 help button, 23 HUD portraits; also unverified
;   05 chat line, 10 bark scroll, 16 party, 18 message log,
;   1F expanded belt (the stick keeps walking; the D-pad uses the belt).
; 03 = the mini skill list (skill picker, picker.inc) IS a UI-mode panel now.
UI_NAV_LO = (1 shl 1) or (1 shl 2) or (1 shl 3) or (1 shl 4) or (1 shl 8) or (1 shl 9) or             (1 shl 0Ch) or (1 shl 0Eh) or (1 shl 0Fh) or (1 shl 14h) or             (1 shl 17h) or (1 shl 19h) or (1 shl 1Ah)
UI_NAV_HI = 1 shl (24h - 32)
FAILSAFE_MS = 1000              ; Back + Start held this long = force world mode
; the failsafe first CLOSES what is open (real Esc / close-button clicks /
; chat box), one step every GO_STEP_MS, and only then lets world mode return.
GO_STEP_MS   = 120              ; ~3 frames at 25 fps between two steps
GO_MAX_STEPS = 7                ; then give up: stay in UI mode and say so
ENTER_GAP_MS = 500              ; min. time between two Enter keys d2pad sends in game
ENTER_GUARD_MS = 1500           ; chat box opening this soon after our Enter = ours, closed again
REPEAT_MIN_DEF = 150            ; [UI] repeat_min_ms default (turbo / repeat filter)
CP_QUIET_MS    = 250            ; a shop/stash click that changed nothing is done after this
WL_WAIT_MS     = 5000           ; after the window went away, wait this long for its thread to end
WL_GRACE_MS    = 2000           ; thread ended, process still up this long -> TerminateProcess
CP_TIMEOUT_MS  = 1500           ; no answer from the game: logged, clicks allowed again

; kr_ring ops beyond vkey 0/1/2 (dev, script only)
KOP_SNAP = 3                    ; snapshot D2Client .data into buffer n (0..2)
KOP_DIFF = 4                    ; log dwords whose three snapshots are distinct small values
KOP_MOUSE = 6                   ; move the UI cursor to s_mouse_xy (x | y<<16)
SOP_MOUSE = 7
KOP_UNITS = 5                   ; log NPCs (type 1, npc flag) and objects (type 2) near the player
KOP_MOVIE = 7                   ; dev: PlayMovie through the hook + a simulated Bink message loop (movie.inc)
KOP_PEEK = 8                    ; dev: log [D2Client+rva] and up to two dereferences (s_peek_*)
KOP_CHAR = 9                    ; dev: WM_CHAR <code> synchronously into the game's WndProc
SOP_PEEK = 13                   ; script: peek <rva> <off1|-1> <off2|-1> [ms] (decimal)
INTERACT_RANGE = 12             ; town interact: subtiles
TOWN_BUBBLE    = 8              ; town interact: any direction inside this radius (out-of-cone ranks last)
; ===========================================================================
; movement stop / look-ahead, D2R-style interact (interact.inc)
; ===========================================================================
ITEMMODE_GROUND = 3             ; item unit mode: 0 stored 1 equipped 2 belt 3 ground 4 cursor 5 dropping 6 socketed
IT_RANGE_LB   = 8               ; LB held + right stick: pick range (subtiles)
IT_SKIP_N     = 8               ; refused-item list (power of two)
IT_SKIP_MS    = 10000           ; a refused item (no room) is not offered again for this long
PK_WATCH_MS   = 2500            ; after A on an item: check it left the ground
PK_NEAR       = 3               ; ... and if not, whether we stood next to it (subtiles)
PARK_IDLE_MS  = 30000           ; pad idle this long: leave the cursor alone
PARK_SELF_DY  = 24              ; no target: cursor rests this many pixels above the player's feet
SOP_SET       = 8               ; script 'set <var> <value>' (dev knobs, dv_table)
DV_COUNT      = 12
; the stick pause after an interact click (A) is state-driven (interact.inc ia_pause_tick)
IA_CAP_MS       = 1500          ; safety cap
IA_LEGACY_MS    = 800           ; the original fixed pause (dev mode 'set 11 0', for the before/after measurement)
IA_STAND_MIN_MS = 200           ; 'player stopped' counts only after this (the walk takes a frame or two to start)
IA_STAND_TICKS  = 3             ; ... and after this many consecutive standing ticks
PMODE_NEUTRAL   = 1             ; player modes: 1 neutral, 5 town neutral (2 walk, 3 run, 6 town walk)
PMODE_TNEUTRAL  = 5
MEASURE_MS      = 5000          ; 'first stick click after the pause' is logged only within this
MONFLAG_INTERACT = 200h
NAME_SLOTS      = 256
WP_HOLD_TICKS   = 20            ; ticks (~330 ms) the waypoint row snap is held while the panel slides in
NPC_TALK_MS     = 90000         ; an NPC speech is assumed over after this
NPCSKIP_N       = 8             ; NPC 'not talkable' log: remembered unit ids (power of two)           ; rotating name buffers for log lines         ; MonStats 'interact' column (bit 9 of MonStatsTxt+0C)
SW_MS         = 1500            ; stop watch: how long after a stop (acts once the player is 1 subtile past the stop target)
SW_TRIES      = 3

; ===========================================================================
; out-of-game menus (inc\menu.inc). D2Win offsets / Control layout: src/patch/<PATCH>.inc.
MT_FIXED      = 100h            ; target type for measured (non-control) rectangles
MENU_MAX_CTL  = 128
MENU_MAX_T    = 64
MENU_W        = 800             ; the out-of-game screens are always 800x600
MENU_H        = 600
STRPOOL_N     = 64
STRPOOL_LEN   = 40
SCR_CHARSEL   = 1
SCR_MAIN      = 2
NE_CHARS      = 28              ; A-Z, '-', '_'
NAME_MAX      = 15
SOP_WAITGAME  = 9               ; script: waitgame [ms]   (player in the world)
SOP_WAITMENU  = 10              ; script: waitmenu [ms]   (no player, menu targets on screen)
SOP_WAITBTN   = 11              ; script: waitbtn WORD [ms] (a button whose text starts with WORD)
SCRIPT_MAX_TOK = 32
SCRIPT_COND_DEFAULT_MS = 30000
MT_SLOT       = 101h            ; target type: character-select slot (textbox pair)
SLOT_W        = 200
SLOT_H        = 92
SLOT_FULL_W   = 272             ; 200 + the 72-px box right of it (the selection frame is 272x93)
SLOT_FULL_H   = 93
MT_FIGURE     = 102h            ; target type: clickable image (class figure)
FIGURE_W      = 88              ; class-figure image (Create New Character)
FIGURE_H      = 184
SOP_WAITSNAP  = 12              ; script: waitsnap WORD [ms] (the pad's snapped target text starts with WORD)
MOVE_ECHO_MS  = 80              ; ui_move_echo: a pad cursor move is repeated once after this
KEY_HOLD_MS   = 100             ; Esc-menu / menu keys are held this long (read on a later frame)
ANVIL_LBL_BOX    = (TG_FIXED shl 24) or (1 shl 8) or 0Eh   ; ui_fixed labels of the anvil window
ANVIL_LBL_OK     = (TG_FIXED shl 24) or (2 shl 8) or 0Eh
ANVIL_LBL_CANCEL = (TG_FIXED shl 24) or (3 shl 8) or 0Eh
ANVIL_BOX_X0  = 120             ; the anvil's item box: screen pixels, the same at 640x480
ANVIL_BOX_X1  = 210             ; and 800x600 (the ui_fixed row)
ANVIL_BOX_Y0  = 102
ANVIL_BOX_Y1  = 219
ANVIL_BOX_X   = 165             ; ... its centre
ANVIL_BOX_Y   = 160
ANVIL_RETRY_MS = 250            ; ... and clicks the item's cell again this often
ANVIL_STEP_MS = 1500            ; each step of B's return of the anvil's item waits this long at most
; the game's gold dialog ("How much gold would you like to drop / deposit / withdraw?"):
; the opener places its controls at fixed screen points, the same in every patch and at
; 640x480 and 800x600 (x = left, y = bottom; measured in game)
GOLD_EDIT_INNER = 8             ; edit control: the inner edit object ...
GOLD_EDIT_MAX   = 30h           ; ... and its max (the dialog's gold limit); same in every patch
GOLD_VT_GET     = 2Ch           ; edit vtable: value (thiscall, no args; 0 if above the max)
GOLD_VT_SET     = 38h           ; edit vtable: set value (thiscall, 1 arg) - what the game's arrows call
GOLD_OK_X       = 268           ; OK button (250, 287 bottom-left, 36x36): centre
GOLD_OK_Y       = 269
GOLD_CANCEL_X   = 373           ; Cancel button (355, 287 bottom-left)
GOLD_CANCEL_Y   = 269
GOLD_TXT_X      = 258           ; first digit of the amount (edit control at x 102h)
GOLD_TXT_Y      = 232           ; the edit box's bottom edge: the cursor points up at the stepped digit
GOLD_DIGIT_W    = 9             ; width of one digit in the dialog's font (5 digits = 47 px)
GOLD_TXT_MINX   = 246           ; the cursor stays inside the edit box
GOLD_STEP_MAX   = 5             ; steps 1, 10, 100, 1 000, 10 000, 100 000
GOLD_FAST1_MS   = 1500          ; Up / Down held this long: repeat every GOLD_FAST1_REP ms ...
GOLD_FAST1_REP  = 50
GOLD_FAST2_MS   = 3000          ; ... and after this long every GOLD_FAST2_REP ms
GOLD_FAST2_REP  = 25

; ===========================================================================
; stick-click remap + hidden game cursor in world mode
; ===========================================================================
; Stick clicks (world AND UI mode - the game's own hotkey commands toggle the
; panel, so the same button opens and closes it):
;   R3 = inventory (cmd 01)        LT+R3 = skill tree (cmd 0C)
;   L3 = character (cmd 00)        LT+L3 = mercenary inventory (cmd 36, slot 24h)
PET_HIRELING      = 7           ; pet type of a hired mercenary

; Game cursor. D2Client+16A90 (no args, cdecl) draws the in-game cursor every
; frame: if an item is on the cursor ([+11B834] type 4) it draws the item, else
; it calls the draw callback of the cursor-state table +F8558 (0x1C per state,
; callback at +14 = +16870 'ohand'/'grasp'/'Gaunt'.., +15FC0 'buysell'). Out of
; game D2Win draws its own cursor (not touched). The function starts
;   A1 <base+11C4F0>   mov eax,[+11C4F0]   (cursor system initialised)
;   83 EC 4C           sub esp,4Ch
; and those 8 bytes are replaced by 'jmp cursor_draw_hook' + 3 nops.
HIDE_CURSOR_DEFAULT = 1         ; build default: hide the game cursor in world mode
                                ; while the pad is the last-used device (Phase 4: d2pad.ini)
SHOWCURSOR_ENV_NAME equ 'D2PAD_SHOWCURSOR' ; 1 = never hide (no code patch)
; reasons for cursor_vis_update (0 = hidden)
CR_HIDDEN   = 0
CR_OFF      = 1                 ; feature off / patch not installed
CR_UI       = 2                 ; UI mode (whitelisted panel, Esc menu)
CR_ITEM     = 3                 ; an item is on the cursor
CR_NOPAD    = 4                 ; the pad has not been used yet this session
CR_MOUSE    = 5                 ; the real mouse moved after the last pad input
HTCLIENT          = 1           ; WM_SETCURSOR hit-test code (fasm's equates lack it)
CUR_MOUSE_GRACE_MS = 150        ; a "real" mouse move this soon after a pad input does
                                ; not show the cursor (the game moves it itself when a panel closes)

; ===========================================================================
; expanded belt, stat '+' buttons, A = left skill layout, target lock
; ===========================================================================
; --- skill layout (game.inc handle_buttons) ---
;   A            cast the current LEFT skill with a left click (ClickMap 0/1/2, Shift on
;                ground targets); never selects or changes a skill. Interact first.
;   X B Y RB RT  skill hotkeys F1..F5 (game commands Skill 1..5): select + cast
;   LT + same    skill hotkeys F6..F10 (Skill 6..8, then Skill 9/10 = cmd 2E/2F)
;   LT + A       reserved (logged, no action)
; A hotkey whose skill is select-only (aura or passive, SkillsTxt flags) is only selected.
FKEY_COUNT        = 10
SKF_PASSIVE       = 10h         ; SkillsTxt flag bits (SKT_FLAGS): 'passive'
SKF_AURA          = 20h         ;   'aura'
SKF_SELECTONLY    = SKF_PASSIVE or SKF_AURA
; --- target lock (game.inc lock_target) ---
LOCK_RANGE2       = 506         ; (1.5 x TARGET_RANGE)^2 = 22.5^2: a locked target is kept out to here
; --- expanded belt (ui.inc add_belt) ---
; D2Client's per-frame belt draw (+28DC0) reads the belt item in body location 8
; (D2Common #11139), checks item type 13h 'belt' (#11088) and stores its belts.txt
; row in [+F5384] (2 = no belt: the pop-up is never drawn). D2Common #10991
; (type, hires, out) copies belts.txt record type + 7*hires (0x108 bytes):
; +4 box count (4/8/12/16), +8 boxes {l,r,t,b} dd x4 in screen coordinates,
; box i = column i%4, row i/4 (row 0 = the HUD row). The pop-up is shown while
; [+11C46C] != 0 (set by the in-game mouse-move handler +26FA0 when the cursor
; is over the HUD belt row W/2+17h..W/2+91h, H-27h..H-0Ah; cleared when it leaves
; the pop-up rect unless UI slot 1Fh is set) or UI slot 1Fh is set (hotkey
; command 16h 'Show Belt', handler +3B300: needs an item of type 'belt' in body loc 8).
CMD_SHOWBELT      = 16h
TG_BELT           = 9           ; target group: belt box (label 09 col row 00)
; --- character screen stat '+' buttons (ui.inc add_stat_buttons) ---
; D2Client's character-panel click handler (+BDE00..+BDF80) walks a 4-entry table at
; +DD810 (stride 14: dd x, dd y, dd state, dw stat id) and sends packet 3A (stat id)
; for the button under the cursor when stat 4 (unspent points) > 0. Hit box:
; x+[+11B9A0] < mx < x+[+11B9A0]+28h, y+[+11B9A4]+H-1F6h < my < that+16h.
; Shift held = spend all points (GetKeyState) - our A click never holds Shift.
STATBTN_W         = 28h
STATBTN_H         = 16h
STATBTN_YOFF      = 1F6h
STATBTN_IDX0      = 40          ; fixed-target index 40..43 (label 07 00 idx 02)

; ===========================================================================
; automatic belt refill (inc\refill.inc) + skill-assignment picker (inc\picker.inc)
; ===========================================================================
; --- (5) refill: the client's own "Shift+left-click a potion in the inventory" path.
; D2Client LeftClickItem (+96AA0), no item on the cursor, item under the cursor owned
; by the player, Ctrl not held: at +96DAC, if wParam has MK_SHIFT (4):
;   D2Common #10792(item) != 0      ItemTypes.txt 'Beltable' of the item's type
;   D2Common #10020(item) == 0      ItemData+45 storage page 0 = the inventory
;   send packet 63h [item id]        +14940 (al = 63h, ecx = id) -> +143E0 SendPacket(5 bytes)
;   play sound 0EBh                   +88A70 (ebx = sound, stdcall 0,0,0,0)
;   mark the item 'pending'           +81CE0 (eax = item): client state 36h on the item
; and before all that the generic 'item busy' test +81CB0 (eax = item; != 0 = a click on
; this item is still pending) that every LeftClickItem branch makes.
AUTOREFILL_DEFAULT  = 1         ; build default (Phase 4: d2pad.ini)
AUTOREFILL_ENV_NAME equ 'D2PAD_AUTOREFILL' ; 0 = off
PKT_ITEM_TO_BELT    = 63h
SND_ITEM_TO_BELT    = 0EBh
RF_RATE_MS          = 150       ; at most one item per 150 ms
RF_CONFIRM_MS       = 1000      ; the sent item must show up in the belt within this
RF_SKIP_MS          = 10000     ; else it is not tried again for this long
RF_SKIP_N           = 8
RF_INV_MAX          = 64
; --- (6) skill picker: the game's mini skill list (UI slot 03). D2Client:
;   HUD click handler (+296F0..): left skill button x 75h..A5h, right W-A5h..W-75h,
;   y H-30h..H: toggles slot 03 (SetUIVar +C2790) and sets the list side [+11C420]
;   (1 = left-hand list, 0 = right-hand list). Command 0Dh 'Skill Speed Bar' (S,
;   handler +3B470) toggles slot 03 with side 0.
;   Per frame while slot 03 is set (+C3B9B -> +3EBF0) the list is rebuilt: count byte
;   [+119D28], dd[60] icon left x [+119968], bottom y [+119A58], skill id [+119B48],
;   item id (charges) [+119C38]. Icons are 30h x 30h (hit test x..x+30h, y-30h..y).
;   Click on an icon (+3ECB0): packet 3Ch (skill | 80000000h if the side is left) and
;   the list closes - so the RIGHT list can only set the right hand.
;   Skill N commands (Skill 1..8 = 0Eh..15h, 9..16 = 2Eh..35h) with slot 03 open call
;   +3D180(N-1): the icon under MouseX/Y is bound to hotkey N on the list's side
;   (tables +119D30 / +119E20 / +119DD0, packet 51h) - binding-independent when d2pad
;   runs the command itself.
PK_MAX        = 60
PK_ICON       = 30h
CMD_SKILLBAR  = 0Dh
TG_PICK       = 10              ; target group: picker icon (label 0A idx side 00)
HUD_LSKILL_CX = 8Dh             ; centre of the left skill button (75h..A5h)
HUD_RSKILL_DX = 8Dh             ; right skill button centre = W - 8Dh
HUD_SKILL_DY  = 18h             ; y centre = H - 18h
PK_BHOLD_MS   = 500             ; B held this long in the picker = bind F2 (tap = close)
PK_LREQ_MS    = 1500            ; A in the right list: wait this long for the left list

; ===========================================================================
; d2pad.ini, bindings, log level / size cap, release vs dev build
; ===========================================================================
; --- pad actions (d2pad.ini [Bindings] value names, cfg_data.inc act_names) ---
ACT_NONE      = 0
ACT_SKILL1    = 1               ; 1..10 = skill_1..skill_10 (the game's skill hotkeys F1..F10)
ACT_LEFT      = 11              ; left_skill: interact first, else cast the LEFT skill
ACT_INV       = 12              ; inventory
ACT_CHAR      = 13              ; character
ACT_TREE      = 14              ; skill_tree
ACT_MERC      = 15              ; merc
ACT_AUTOMAP   = 16              ; automap
ACT_MENU      = 17              ; menu (Esc: game menu / close panel)
ACT_SWAP      = 18              ; swap_weapons (on press)
ACT_SHOW      = 19              ; show_items (held)
ACT_SWAPSHOW  = 20              ; swap_or_show_items (tap = swap, hold = show items)
ACT_BELT1     = 21              ; 21..24 = belt_1..belt_4
ACT_PICKER    = 25              ; skill_picker
ACT_TP        = 26              ; town_portal (inc\items.inc)
ACT_MERC1     = 27              ; 27..30 = merc_belt_1..merc_belt_4 (Shift + belt N)
ACT_SKILL11   = 31              ; skill_11 = the game's Skill 11 hotkey (F11, command 30h)
ACT_COUNT     = 32
; bindable inputs: 15 buttons, entry = button index (+16 with LT held)
BIND_BTNS     = 15
BIND_ENTRIES  = 32
BI_A = 0
BI_B = 1
BI_X = 2
BI_Y = 3
BI_LB = 4
BI_RB = 5
BI_RT = 6
BI_L3 = 7
BI_R3 = 8
BI_SELECT = 9
BI_START = 10
BI_UP = 11
BI_DOWN = 12
BI_LEFT = 13
BI_RIGHT = 14
BIND_LT       = 16
LABEL_LEN     = 32              ; "LT+Select = skill_picker" log labels, built at start
; --- log ---
LOGLV_OFF     = 0
LOGLV_NORMAL  = 1
LOGLV_VERBOSE = 2
SUMMARY_MS    = 60000           ; normal level: one summary line per minute in game
; --- d2pad.ini value kinds (cfg_table) ---
CK_INT        = 0
CK_BOOL       = 1
CK_QUARTER    = 2               ; subtiles in the ini, quarter subtiles inside
CK_FACTOR     = 3               ; decimal factor with 2 places ("1.5"), stored x100
CK_LEVEL      = 4               ; off | normal | verbose (or 0/1/2)

; ===========================================================================
; in-game Yes/No prompt, label navigation, run into reach, F11, town_portal, merc potions
; ===========================================================================
; --- (1) item labels (interact.inc label_nav). D2Client +58FB0 (from the draw
; +C3D5F while UI slot 0Dh 'show items' is set) lays out the ground-item labels
; every frame: entries of 120h bytes at +11FEF8, at most 32, count at +117800;
; a label hit (left <= MouseX <= right, top <= MouseY <= bottom+4) hovers the item
; via +51E30 (SetHoverUnitLocked). UnitTestSelect refuses ground items while
; labels are shown (+A6BA3), so the sprite hover point cannot be used then.
UI_SHOWITEMS    = 0Dh
LB_UNIT         = 0              ; d2pad's copy, 32-byte entries
LB_L            = 4
LB_T            = 8
LB_R            = 12
LB_B            = 16
LB_ID           = 20
LB_TXT          = 24
LB_GAME         = 28             ; -> the game's entry (text)
LBL_FLICK       = 20000          ; right stick past this = a flick (max of |x|, |y|)
LBL_REARM       = 12000          ; ... after being back under this
LBL_REPEAT1     = 350            ; held: first repeat after, then every
LBL_REPEAT      = 180
LBL_AHEAD       = 3              ; px: a candidate's centre must be this far ahead
LBL_PLAYER_DY   = 30             ; origin without a highlighted label: above the player's feet
; --- (2) run into reach: the game's own click flags +427C0 return bit 8 (run) while
; [+11C3E8] (command 22h 'Run' key held: +3AE40 down / +3ADF0 up) or [+11C3EC] (command
; 23h 'Toggle Run/Walk', R: +39C60 flips it) is set, bit 4 while [+11C3F0] (Shift,
; stand still). d2pad's held-cast clicks OR in bit 8 (CLICK_FLAG_RUN) - see cast_click.
SKR_H2H         = 1              ; SkillsTxt 'range' values (SKT_RANGE; the game's own right-click-on-unit code +1BC9D tests it the same way)
SKR_BOTH        = 3
SKR_LOC         = 4
RUN_APPR_REACH2 = 12             ; dist^2 (subtiles) above which a melee cast runs to its target itself
; --- (3) town_portal (items.inc). RightClickItem +98B60 -> packet 20h [id][x][y]
; via +148E0 (al = id byte, ecx, edx, push dword; ret 4), then +81CE0 (pending);
; the belt-use path +29990 sends packet 26h [id][merc flag][0] the same way.
PKT_USE_ITEM    = 20h
PKT_USE_BELT    = 26h
TXT_TP_TOME     = 518            ; ItemsTxt: tbk Tome of Town Portal (misc 508.. elx hpo mpo hpf mpf
TXT_TP_SCROLL   = 529            ; vps yps rvs rvl wms tbk ibk amu vip rin gld bks bkd aqv tch cqv tsc isc;
                                 ; gold 523 and isc 530 verified in game, tbk/tsc too)
ITEMNODE_STORAGE = 1
ITEMNODE_BELT   = 2
STAT_QUANTITY   = 70             ; tome charges / stack size
TPU_GAP_MS      = 1000           ; town_portal / merc_belt: one use per second
TPU_WATCH_MS    = 1200           ; result logged this long after the use
CFG_E_SIZE    = 28              ; dd section, key, var, default, min, max, kind
