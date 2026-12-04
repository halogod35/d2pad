; vpad.asm - TEST ONLY: a file-driven virtual pad, staged as xinput1_4.dll in the
; game folder for the RELEASE-build smoke test, where the D2PAD_SCRIPT
; engine does not exist. XInputGetState(0) returns the 16 bytes of the file named
; by %D2VPAD% (an XINPUT_STATE: packet, buttons, LT, RT, LX, LY, RX, RY); no file =
; connected and idle. The tester rewrites that file to move the stick. The real pad
; is not read while this DLL is present. Never ship it; delete it after the test.

format PE GUI 4.0 DLL
entry DllMain

include 'win32a.inc'

section '.text' code readable executable

DllMain:
        mov     eax, TRUE
        ret     12

; DWORD WINAPI XInputGetState(DWORD user, XINPUT_STATE *s)
XInputGetState:
        push    ebx esi edi
        cmp     dword [esp+12+4], 0
        jne     .absent
        mov     edi, [esp+12+8]
        xor     eax, eax
        mov     ecx, 4
        rep     stosd                           ; idle
        cmp     [have_path], 0
        jne     @f
        mov     [have_path], 1
        invoke  GetEnvironmentVariableA, sz_env, path, 260
        mov     [path_len], eax
    @@: cmp     [path_len], 0
        je      .ok
        invoke  CreateFileA, path, GENERIC_READ, FILE_SHARE_READ or FILE_SHARE_WRITE or FILE_SHARE_DELETE, 0, OPEN_EXISTING, 0, 0
        cmp     eax, INVALID_HANDLE_VALUE
        je      .ok
        mov     ebx, eax
        mov     esi, [esp+12+8]
        invoke  ReadFile, ebx, esi, 16, nread, 0
        invoke  CloseHandle, ebx
  .ok:  inc     [packet]
        mov     eax, [packet]
        mov     edi, [esp+12+8]
        mov     [edi], eax
        xor     eax, eax
        pop     edi esi ebx
        ret     8
  .absent:
        mov     eax, 1167                       ; ERROR_DEVICE_NOT_CONNECTED
        pop     edi esi ebx
        ret     8

section '.data' data readable writeable
sz_env    db 'D2VPAD',0
have_path dd 0
path_len  dd 0
packet    dd 0
nread     dd 0
path      rb 264

section '.idata' import data readable writeable
library kernel32,'KERNEL32.DLL'
import kernel32, CreateFileA,'CreateFileA', ReadFile,'ReadFile', CloseHandle,'CloseHandle', \
       GetEnvironmentVariableA,'GetEnvironmentVariableA'

section '.edata' export data readable
export 'xinput1_4.dll', XInputGetState,'XInputGetState'

section '.reloc' fixups data readable discardable
