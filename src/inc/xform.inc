; ---------------------------------------------------------------------------
; Scaled windows (renderer wrappers such as D2DX).
;
; D2DX draws the game into a window larger than the game resolution and, in its
; own WndProc (below ours in the chain), converts every mouse message from client
; pixels to game pixels:  gx = max(0, cx - ox) / s,  gy = cy / s,  with
; s = render height / game height and ox = horizontal centring (fullscreen).
; d2pad works in game pixels, so a synthetic mouse message is converted the
; other way before it reaches chain_proc; without that a 2x window puts the
; cursor at half the intended position. When the client area is exactly the
; game size (stock renderer) all of this is the identity.

; xf_update(game w, game h): measure the client area -> xf_on / xf_ch / xf_gh / xf_ox.
; Clobbers eax, ecx, edx.
proc xf_update gw, gh
        mov     [xf_on], 0
        invoke  GetClientRect, [hwnd_game], xf_rect
        test    eax, eax
        jz      .log
        mov     eax, [xf_rect+12]               ; bottom (left = top = 0)
        mov     ecx, [xf_rect+8]                ; right
        mov     edx, [gh]
        test    edx, edx
        jle     .log
        test    eax, eax
        jle     .log
        cmp     eax, edx
        jne     .on
        cmp     ecx, [gw]
        je      .log
  .on:  cmp     [mp_case], MP_CHAIN_D2WIN   ; case a: a wrapper (if any) is above us;
        jne     @f                              ;  real and pad points are game pixels
        mov     eax, 2                          ; state 2: scaled, but no mapping
        jmp     .log2
    @@: mov     [xf_ch], eax
        mov     [xf_gh], edx
        mov     [xf_cw], ecx
        mov     eax, [gw]                       ; scaled width = gw * ch / gh
        imul    eax, [xf_ch]
        xor     edx, edx
        div     [xf_gh]
        shr     eax, 1
        mov     ecx, [xf_cw]
        shr     ecx, 1
        sub     ecx, eax                        ; ox = cw/2 - scaled/2, at least 0
        jns     @f
        xor     ecx, ecx
    @@: mov     [xf_ox], ecx
        ; D2DX applies the x offset only in fullscreen (client = screen size);
        ; a windowed D2DX centres the picture but maps the mouse with offset 0
        invoke  GetSystemMetrics, SM_CXSCREEN
        cmp     eax, [xf_cw]
        jne     .wnd
        invoke  GetSystemMetrics, SM_CYSCREEN
        cmp     eax, [xf_ch]
        je      .fs
  .wnd: mov     [xf_ox], 0
  .fs:  mov     [xf_on], 1
  .log: ; one line per change of the mapping
        mov     eax, [xf_on]
  .log2:
        test    eax, eax
        jz      @f
        mov     edx, [xf_rect+8]
        shl     edx, 16
        or      edx, [xf_rect+12]
        add     eax, edx                        ; state 1 / 2 + packed client size
    @@: mov     ecx, [gw]
        shl     ecx, 16
        or      ecx, [gh]
        cmp     eax, [xf_last_c]
        jne     .chg
        cmp     ecx, [xf_last_g]
        je      .ret
  .chg: mov     [xf_last_c], eax
        mov     [xf_last_g], ecx
        cmp     [xf_on], 0
        jne     .onl
        test    eax, eax
        jz      .off
        stdcall ev, fmt_ev_xf_above, [xf_rect+8], [xf_rect+12], [gw], [gh], 0, 0
        ret
  .onl: mov     eax, sz_xf_mapped
        cmp     [mp_case], MP_MAP
        je      @f
        mov     eax, sz_xf_classp
    @@: stdcall ev, fmt_ev_xf_on, [xf_cw], [xf_ch], [gw], [gh], [xf_ox], eax
        ret
  .off: stdcall ev, fmt_ev_xf_off, [gw], [gh], 0, 0, 0, 0
  .ret: ret
endp

; xf_lparam: eax = packed game point (x | y << 16) -> eax = packed client point.
; Client c = floor(g*ch/gh) + 1 when the window is larger (strictly inside
; [g*s, (g+1)*s), so D2DX's division lands on g); ceil(g*ch/gh) otherwise.
; Clobbers ecx, edx.
xf_lparam:
        cmp     [xf_on], 0
        je      .ret
        cmp     [mp_case], MP_MAP               ; only when our messages pass the wrapper
        jne     .ret
        push    ebx
        movzx   ebx, ax                         ; gx
        shr     eax, 16                         ; gy
        call    .axis
        push    eax
        mov     eax, ebx
        call    .axis
        add     eax, [xf_ox]
        pop     ecx
        shl     ecx, 16
        and     eax, 0FFFFh
        or      eax, ecx
        pop     ebx
  .ret: ret
  .axis:
        imul    eax, [xf_ch]
        xor     edx, edx
        div     [xf_gh]
        mov     ecx, [xf_ch]
        cmp     ecx, [xf_gh]
        ja      .up
        test    edx, edx
        jz      .done
  .up:  inc     eax
  .done: ret

; xf_game: eax = packed client point (a real WM_MOUSEMOVE) -> eax = packed game
; point, the way D2DX maps it. Clobbers ecx, edx.
xf_game:
        cmp     [xf_on], 0
        je      .ret
        push    ebx
        movzx   ebx, ax                         ; cx
        shr     eax, 16                         ; cy
        imul    eax, [xf_gh]
        xor     edx, edx
        div     [xf_ch]
        push    eax
        mov     eax, ebx
        sub     eax, [xf_ox]
        jns     @f
        xor     eax, eax
    @@: imul    eax, [xf_gh]
        xor     edx, edx
        div     [xf_ch]
        pop     ecx
        shl     ecx, 16
        and     eax, 0FFFFh
        or      eax, ecx
        pop     ebx
  .ret: ret

; mp_select: called once after subclassing. Where do our own mouse messages go?
;  a) chain_proc in D2Win.dll: nothing between us and the game's WndProc (a wrapper
;     such as D2DX subclassed after us, ABOVE us, and converts the real mouse before
;     we see it). Pad points in game pixels to chain_proc. (Windows, measured.)
;  b) else the class WndProc in D2Win.dll: a wrapper subclassed BELOW us; pad points
;     in game pixels go straight to the class proc, past the wrapper. (Linux order.)
;  c) else: chain_proc, pad points mapped game -> client (xf_lparam).
; The real-mouse echo check (xf_game) maps back in b and c (a wrapper below us sees
; the real client pixels after us). Keyboard / WM_CHAR always go to chain_proc.
; Dev build: D2PAD_MOUSE_PROC=chain|class|map forces a / b / c.
mp_select:
        push    ebx esi edi
        gm_module sz_d2win                      ; 1.14d: the exe = 'inside the game image'
        mov     [mp_d2win], eax
        invoke  GetClassLongA, [hwnd_game], GCL_WNDPROC
        mov     [mp_class], eax
        stdcall mp_modname, [chain_proc], mp_name1
        mov     [mp_mod_chain], eax
        stdcall mp_modname, [mp_class], mp_name2
        mov     [mp_mod_class], eax
        ccall   logf, fmt_mp_procs, [chain_proc], mp_name1, [mp_mod_chain], [mp_class], mp_name2, [mp_mod_class]
        xor     edi, edi                        ; forced: 0
        mov     eax, [mp_d2win]
        test    eax, eax
        jz      .c
        cmp     eax, [mp_mod_chain]
        je      .a
        cmp     eax, [mp_mod_class]
        je      .b
  .c:   mov     ebx, MP_MAP
        mov     esi, [chain_proc]
        jmp     .ovr
  .a:   mov     ebx, MP_CHAIN_D2WIN
        mov     esi, [chain_proc]
        jmp     .ovr
  .b:   mov     ebx, MP_CLASS
        mov     esi, [mp_class]
  .ovr:
if DEV
        invoke  GetEnvironmentVariableA, sz_mp_env, env_buf, 16
        test    eax, eax
        jz      .set
        mov     ax, word [env_buf]
        or      ax, 2020h                       ; lower case
        cmp     ax, 'ch'
        je      .fa
        cmp     ax, 'cl'
        je      .fb
        cmp     ax, 'ma'
        jne     .set
        mov     ebx, MP_MAP
        mov     esi, [chain_proc]
        inc     edi
        jmp     .set
  .fa:  mov     ebx, MP_CHAIN_D2WIN
        mov     esi, [chain_proc]
        inc     edi
        jmp     .set
  .fb:  mov     ebx, MP_CLASS
        mov     esi, [mp_class]
        inc     edi
end if
  .set: mov     [m_mouse_proc], esi
        mov     [mp_case], ebx
        mov     eax, sz_mp_auto
        test    edi, edi
        jz      @f
        mov     eax, sz_mp_forced
    @@: push    eax
        mov     ecx, [mp_case_names+ebx*4]      ; the case text names TXT_WIN (an escape):
        push    edi                             ; expand it, logf only expands the format
        mov     edi, arg_xbuf
        call    fmt_expand_to
        pop     edi
        pop     eax
        ccall   logf, fmt_mp_case, esi, ecx, eax
        pop     edi esi ebx
        ret

; mp_modname(address, buf) -> eax = module handle (0 = none); buf = the module's
; file name without its path, or "?" (e.g. a CallWindowProc handle).
proc mp_modname addr, buf
        mov     [mp_tmpmod], 0
        invoke  GetModuleHandleExA, GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS or 2, [addr], mp_tmpmod
        mov     eax, [mp_tmpmod]
        test    eax, eax
        jnz     .f
        mov     eax, [buf]
        mov     dword [eax], '?'
        xor     eax, eax
        ret
  .f:   invoke  GetModuleFileNameA, [mp_tmpmod], [buf], 260
        mov     ecx, [buf]
        mov     edx, ecx
  .l:   mov     al, [ecx]
        test    al, al
        jz      .d
        inc     ecx
        cmp     al, 5Ch                         ; backslash
        jne     .l
        mov     edx, ecx
        jmp     .l
  .d:   mov     ecx, [buf]
  .cp:  mov     al, [edx]
        mov     [ecx], al
        inc     edx
        inc     ecx
        test    al, al
        jnz     .cp
        mov     eax, [mp_tmpmod]
        ret
endp
