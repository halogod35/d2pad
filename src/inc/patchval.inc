; patchval.inc - how one d2pad DLL carries the values of several game patches.
; Included by d2pad.inc right after the generated table (patch_tab.inc).
;
; src/patch/<patch>.inc holds every patch-specific value; scripts/gen_patchtab.py
; turns the patch files into src/inc/patch_tab.inc:
;   - a value that is the same in every patch is a plain constant;
;   - a value that differs is a PATCH VALUE with an id (PVID_<name>). In the
;     all-patches build (PATCH=all) its symbol is the sentinel 4Dii8000h (ii = id);
;   - text ('D2Client' / 'Game.exe' ...) is a one-byte log escape (logf expands it).
;
; Every source line that uses a patch value starts with 'pv':
;
;   pv      cmp     dword [ebx+D2C_UITABLE+ecx*4], 0
;
; pv assembles the line unchanged and records each sentinel dword in the bytes it
; produced (offset + sentinel: id and the addend the line added, e.g. the +30h of
; D2C_UITABLE+0Ch*4). patch_identify (patch.inc) picks the running patch, then
; pt_apply writes that patch's value + addend over every recorded sentinel, once,
; before any other d2pad code runs against the game. The code that runs is then the
; same instruction with a plain displacement / immediate: no indirection, no cost on
; hot paths. An unknown patch leaves the sentinels in place and d2pad never runs
; that code (the worker ends; the proxy only forwards).
;
; The same source also builds one-patch DLLs (PATCH=113c ...): the symbols are that
; patch's plain values, pv records nothing, the table holds one row. tests/
; check_patchvals.py compares the all-patches DLL, rewritten in memory for patch P
; exactly as pt_apply does, with the one-patch DLL for P: they must be byte-identical
; outside the table section. That proves every use was marked and rewritten.
;
; Rules:
;   - a patch value may be used as a 32-bit displacement or immediate, plus or minus
;     a constant (|addend| <= 1000h); never multiplied, divided, shifted or as an
;     8/16-bit operand. Use 'pval reg, NAME' (a load at run time) for anything else.
;   - in data: 'pv dd NAME' (no label on that line: use 'label x dword' above it).
;   - inside log text: the text symbols as they are (escapes), and 'dbhex NAME, n'
;     for a value printed as n hex digits.
;   - in the all-patches build a pv line without a patch value, or two sentinels
;     that overlap, stops the build.

PV_SENT_HI   = 4Dh                      ; sentinel = 4Dh shl 24 + id shl 16 + 8000h + addend
PV_ADD_MAX   = 1000h

pvn = 0                                 ; recorded sites so far
pvlast = 0

; pv_area: once, at the start of .text: the assembly-time list of recorded sites
macro pv_area {
  virtual at 0
  pvtab:: rb 8*2048
  end virtual }

macro pv line& {
 local a, b, n, d, i, r
 a = $
        line
 b = $
 if ~ PT_ONE_PATCH
  n = 0
  repeat b - a - 3
   load d dword from a + % - 1
   i = (d shr 16) and 0FFh
   if (d shr 24) = PV_SENT_HI & i < PT_NIDS & i <> PV_SENT_HI & (d and 0FFFFh) >= 8000h - PV_ADD_MAX & (d and 0FFFFh) <= 8000h + PV_ADD_MAX
    r = rva (a + % - 1)
    n = n + 1
    if pvn > 0 & r < pvlast + 4         ; recorded already (a pv inside a macro on
     if r > pvlast                       ; this line), or overlapping: ambiguous
      display 'd2pad: pv: two patch-value sentinels overlap on one line', 13, 10
      err
     end if
    else
     if pvn >= 2048
      display 'd2pad: pv: more than 2048 patch-value sites (pv_area)', 13, 10
      err
     end if
     store dword r at pvtab:pvn*8
     store dword d at pvtab:pvn*8+4
     pvlast = r
     pvn = pvn + 1
    end if
   end if
  end repeat
  if n = 0
   display 'd2pad: pv: a pv line without a patch value (or one used in a way pv cannot rewrite)', 13, 10
   err
  end if
 end if }

; pval reg, NAME: reg = the running patch's value of NAME (a load; for arithmetic
; that pv cannot rewrite). Valid once patch_identify selected the patch.
macro pval reg, name { mov reg, [pc_vals+PVID_#name*4] }

; dbhex NAME, n: inside a log format, the running patch's value of NAME as n
; upper-case hex digits (escape 1Fh, id, n; logf expands it)
macro dbhex name, n { db 1Fh, PVID_#name, n }

; --- the table section (.d2pt, after .idata, before .reloc) -----------------------
; Row layout (one per patch, generated rows in patch_tab.inc):
PTR_NAME     = 0                        ; -> 'x.yyz'
PTR_GVMS     = 4                        ; Game.exe FileVersion (VS_FIXEDFILEINFO MS / LS)
PTR_GVLS     = 8
PTR_ONE_EXE  = 12                       ; 1 = every game module is the exe (1.14d)
PTR_MODS     = 16                       ; -> pmod entries checked at start-up
PTR_NMODS    = 20
PTR_TEXTS    = 24                       ; PT_NTEXT x -> text (log escapes 10h..)
PTR_VALS     = PTR_TEXTS + PT_NTEXT*4   ; PT_NIDS x value
PMOD_SIZE    = 24                       ; pmod: dd TimeDateStamp, SizeOfImage, db name[16]
macro pmod name, ts, img {
  local a
        dd ts, img
  a     db name, 0
        rb a + 16 - $ }

; pt_section: the whole .d2pt content. The header comes first and has a fixed size,
; so code that reads it assembles to the same bytes in every build mode; everything
; behind it may differ in size.
macro pt_section {
pt_hdr_rows     dd pt_rowlist           ; -> dd row, row, ..., 0
pt_hdr_known    dd pt_known             ; -> dd ms, ls, name ... 0 (every patch file)
pt_hdr_fix      dd pt_fixups            ; -> dd rva, sentinel ... (pvn pairs)
pt_hdr_nfix     dd pvn
pt_hdr_version  dd sz_version
pt_hdr_supp     dd sz_supported
        pt_rows
        pt_known_list
        version_string                  ; cfg_data.inc
sz_supported    db PT_SUPPORTED, 0
        align 4
pt_fixups:
  repeat pvn
    load pt_q dword from pvtab:(%-1)*8
    load pt_r dword from pvtab:(%-1)*8+4
        dd pt_q, pt_r
  end repeat
}
