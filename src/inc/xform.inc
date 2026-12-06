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
  .on:  mov     [xf_ch], eax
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
        mov     [xf_on], 1
  .log: ; one line per change of the mapping
        mov     eax, [xf_on]
        test    eax, eax
        jz      @f
        mov     eax, [xf_rect+8]
        shl     eax, 16
        or      eax, [xf_rect+12]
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
        je      .off
        stdcall ev, fmt_ev_xf_on, [xf_cw], [xf_ch], [gw], [gh], [xf_ox], 0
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
