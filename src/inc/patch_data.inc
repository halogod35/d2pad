; patch_data.inc - data of the runtime patch check (patch.inc). Included into
; ijl11.asm's .data section.

align 4
patch_ok      dd 0              ; 1 = the game matches this build: d2pad may act
pc_forced     dd 0              ; dev: D2PAD_PATCH_CHECK=0 skipped the decision
pc_gv_ms      dd 0              ; Game.exe VS_FIXEDFILEINFO FileVersion (0 = unreadable)
pc_gv_ls      dd 0
pc_bad_mod    dd 0              ; -> the first pc_mods entry that did not match
pc_bad_ts     dd 0              ; ... its PE TimeDateStamp / SizeOfImage in memory
pc_bad_img    dd 0              ;     (0 / 0 = not loaded)
if PATCH_ONE_EXE
pc_exe        dd 0              ; 1.14d: Game.exe base once its identity matched (gm_module)
end if

; expected modules: dd TimeDateStamp, SizeOfImage, db name[16] (from the patch file)
PMOD_SIZE = 24
macro pmod name, ts, img {
  local a
        dd ts, img
  a     db name, 0
        rb a + 16 - $
}
pc_mods:
        patch_early_modules
pc_mods_end:

; Game.exe FileVersion -> patch name, for the log only (the DLL headers decide)
pc_known      dd 00010000h, 000D003Ch, sz_pc_113c      ; 1.0.13.60
              dd 00010000h, 000D0040h, sz_pc_113d      ; 1.0.13.64
              dd 0001000Eh, 00030047h, sz_pc_114d      ; 1.14.3.71
              dd 0, 0, 0
sz_pc_113c    db '1.13c',0
sz_pc_113d    db '1.13d',0
sz_pc_114d    db '1.14d',0
sz_pc_unknown db 'unknown patch',0
sz_pc_build   db PATCH_NAME,0
if DEV
sz_pc_env     db 'D2PAD_PATCH_CHECK',0
fmt_pc_forced db 'patch: D2PAD_PATCH_CHECK=0 - the game does NOT match this build, d2pad runs anyway (dev build)',0
end if

fmt_pc_game   db 'patch: this build is for %s; Game.exe file version %u.%u.%u.%u = %s',0
fmt_pc_ok     db 'patch: ', TXT_PC_MODS, ' this build (PE timestamp + image size) - d2pad active',0
fmt_pc_warn   db 'patch: WARNING: Game.exe is not the ', PATCH_NAME, ' Game.exe, but the game DLLs are - d2pad stays active',0
fmt_pc_mod    db 'patch: %s: PE timestamp %08X, image size %08X; this build expects %08X, %08X (0 = not loaded)',0
fmt_pc_off    db 'd2pad: this build is for ', PATCH_NAME, ', the game is %s - d2pad disabled (no hooks, no pad input); install the matching build. The game runs normally.',0
fmt_pc_off_unknown db 'd2pad: this build is for ', PATCH_NAME, ', the game is a different or unknown version - d2pad disabled (no hooks, no pad input); install the matching build. The game runs normally.',0
fmt_pc_mixed  db 'd2pad: this build is for ', PATCH_NAME, ' and Game.exe is ', PATCH_NAME, ', but %s is not (mixed or modified install) - d2pad disabled (no hooks, no pad input). The game runs normally.',0
