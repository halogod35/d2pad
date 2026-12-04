; fakexinput.asm - TEST ONLY: scripted XInputGetState, staged as xinput1_4.dll
; in build/stage/fakepad/ so d2pad's change logging can be checked without a
; real pad. Never install this into the game folder.
;
; Each call advances a counter; every 20 calls (~0.3 s) the next scripted
; state is returned. Step 6 flips a button on every call to exercise the
; 100 ms log rate limit. After the script ends: "not connected".

format PE GUI 4.0 DLL
entry DllMain

include 'win32a.inc'
include '../src/inc/d2pad.inc'

CALLS_PER_STEP = 20
ERROR_DEVICE_NOT_CONNECTED = 1167

section '.text' code readable executable

DllMain:
        mov     eax, TRUE
        ret     12

; DWORD WINAPI XInputGetState(DWORD user, XINPUT_STATE *s)
XInputGetState:
        push    esi edi
        mov     eax, [calls]
        inc     [calls]
        xor     edx, edx
        mov     ecx, CALLS_PER_STEP
        div     ecx                             ; eax = step, edx = call within step
        cmp     eax, STEPS
        jae     .gone
        mov     esi, eax
        shl     esi, 4                          ; 16-byte entries
        add     esi, script
        cmp     eax, 6                          ; step 6: toggle A/B every call
        jne     .copy
        test    edx, 1
        jz      .copy
        add     esi, 16                         ; odd calls use the next entry
  .copy:
        mov     edi, [esp+8+8]                  ; s
        mov     ecx, 4
        rep     movsd
        mov     eax, [calls]
        mov     edi, [esp+8+8]
        mov     [edi+XS_PACKET], eax
        xor     eax, eax                        ; ERROR_SUCCESS
        pop     edi esi
        ret     8
  .gone:
        mov     eax, ERROR_DEVICE_NOT_CONNECTED
        pop     edi esi
        ret     8

section '.data' data readable writeable

; packet, buttons, LT, RT, LX, LY, RX, RY
script:
        dd 0
        dw 0
        db 0, 0
        dw 0, 0, 0, 0                   ; 0 idle
        dd 0
        dw 0                            ; 1 inside deadzone (LX 5000) + small RT (<=30): no log line expected
        db 0, 20
        dw 5000, 0, 0, 0
        dd 0
        dw 1000h                        ; 2 A
        db 0, 0
        dw 0, 0, 0, 0
        dd 0
        dw 1000h                        ; 3 A + left stick right
        db 0, 0
        dw 20000, 0, 0, 0
        dd 0
        dw 0                            ; 4 left stick left + LT
        db 255, 0
        dw -20000, 0, 0, 0
        dd 0
        dw 0                            ; 5 right stick down
        db 0, 0
        dw 0, 0, 0, -30000
        dd 0
        dw 1000h                        ; 6 A  (even calls)
        db 0, 0
        dw 0, 0, 0, 0
        dd 0
        dw 2000h                        ;   B  (odd calls, only reached from step 6)
        db 0, 0
        dw 0, 0, 0, 0
STEPS = 7

calls   dd 0

section '.edata' export data readable
export 'xinput1_4.dll', XInputGetState, 'XInputGetState'

section '.reloc' fixups data readable discardable
