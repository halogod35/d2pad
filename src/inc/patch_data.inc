; patch_data.inc - data of the runtime patch check (patch.inc). Included into
; ijl11.asm's .data section. The rows themselves (one per supported patch) are in
; the .d2pt section (patchval.inc, patch_tab.inc).

align 4
patch_ok      dd 0              ; 1 = a supported patch was identified: d2pad may act
pc_forced     dd 0              ; dev: D2PAD_PATCH_CHECK=0 skipped the decision
pc_gv_ms      dd 0              ; Game.exe VS_FIXEDFILEINFO FileVersion (0 = unreadable)
pc_gv_ls      dd 0
pc_row        dd 0              ; -> the selected row (0 = none)
pc_name       dd sz_pc_unknown_s ; its PATCH_NAME ('unknown' until one is selected)
pc_one_exe    dd 0              ; its PATCH_ONE_EXE (gamecall.inc tests it)
pc_exe        dd 0              ; 1.14d: Game.exe base once its identity matched (gm_module)
pc_bad_row    dd 0              ; -> the row whose mismatch is logged (the one Game.exe's
pc_bad_mod    dd 0              ;    FileVersion names, else the first): its first module
pc_bad_ts     dd 0              ;    that did not match, and that module's PE TimeDateStamp /
pc_bad_img    dd 0              ;    SizeOfImage in memory (0 / 0 = not loaded)
pc_cr_ts      dd 0              ; pc_check_row scratch
pc_cr_img     dd 0
pc_nfix       dd 0              ; patch-value sites rewritten by pt_apply
pc_fixfail    dd 0              ; 1 = pt_apply failed (VirtualProtect, or a site lost its sentinel)
pc_fixerr     dd 0              ; its GetLastError
pc_oldprot    dd 0
pc_vals       rd PT_NIDS        ; the selected patch's values, by PVID_* (pval, dbhex)
pc_texts      rd PT_NTEXT       ; the selected patch's texts (log escapes 10h..)

sz_pc_qmark   db '?',0
sz_pc_unknown db 'unknown patch',0
sz_pc_unknown_s db 'unknown',0
if DEV
sz_pc_env     db 'D2PAD_PATCH_CHECK',0
sz_pc_penv    db 'D2PAD_PATCH',0
sz_pc_dumpenv db 'D2PAD_DUMP_TEXT',0
fmt_pc_forced db 'patch: D2PAD_PATCH_CHECK=0 - the game does NOT match, d2pad runs anyway with the %s values (dev build)',0
end if

fmt_pc_game   db 'patch: d2pad supports %s; Game.exe file version %u.%u.%u.%u = %s',0
fmt_pc_ok     db 'patch: game patch %s: ', TXT_PC_MODS, ' (PE timestamp + image size) - d2pad active (%u patch values set)',0
fmt_pc_warn   db 'patch: WARNING: Game.exe is not the ', PATCH_NAME, ' Game.exe, but the game modules are - d2pad stays active',0
fmt_pc_mod    db 'patch: %s: PE timestamp %08X, image size %08X; %s expects %08X, %08X (0 = not loaded)',0
fmt_pc_off    db 'd2pad: this build is for %s, the game is %s - d2pad disabled (no hooks, no pad input); install the matching build. The game runs normally.',0
fmt_pc_off_unknown db 'd2pad: the game is a different or unknown version (d2pad supports %s) - d2pad disabled (no hooks, no pad input). The game runs normally.',0
fmt_pc_mixed  db 'd2pad: Game.exe is %s, but %s is not (mixed or modified install) - d2pad disabled (no hooks, no pad input). The game runs normally.',0
fmt_pc_fixfail db 'd2pad: could not set the %s values in d2pad itself (%u of %u sites, error %u) - d2pad disabled. The game runs normally.',0

FMT_XBUF_SIZE = 600
fmt_xbuf      rb FMT_XBUF_SIZE  ; logf: a format with its patch escapes expanded
arg_xbuf      rb FMT_XBUF_SIZE  ; a %s argument with escapes (fmt_expand_to)
