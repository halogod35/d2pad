; testhost.asm - 32-bit console host for the staged ijl11.dll proxy
;
; Run from the stage folder that holds ijl11.dll (proxy) + ijl11o.dll (copy of
; the original). It:
;   1. sets D2PAD_WAIT_MS=2000 (unless already set) so d2pad's D2Client wait
;      times out quickly,
;   2. loads <exe dir>\ijl11.dll,
;   3. calls ordinal 1 (ijlGetLibVersion) and prints the version struct,
;      ordinals 2/3 (ijlInit/ijlFree, what D2Win uses) on a scratch struct,
;      and ordinal 6 (ijlErrorStr),
;   4. sleeps 5 s, then prints d2pad.log.
; Exit code: 0 if the version came from the real lib (major != 0), else 1.

format PE console 4.0
entry start

include 'win32a.inc'
include '../src/inc/d2pad.inc'

section '.text' code readable executable

; print(fmt, ...) cdecl: wvsprintfA + WriteFile to stdout.
print:
        lea     eax, [esp+8]            ; va_list -> first vararg
        mov     ecx, [esp+4]            ; fmt
        invoke  wvsprintfA, out_buf, ecx, eax
        invoke  WriteFile, [hStdOut], out_buf, eax, written, 0
        ret

; buf = directory of this exe + name
proc path_next_to_exe uses esi edi, buf, name
        invoke  GetModuleFileNameA, 0, [buf], MAX_PATH
        mov     edi, [buf]
        mov     edx, edi
        mov     ecx, eax
        xor     esi, esi
  .scan:
        cmp     esi, ecx
        jae     .copy
        mov     al, [edi+esi]
        inc     esi
        cmp     al, '\'
        jne     .scan
        lea     edx, [edi+esi]
        jmp     .scan
  .copy:
        mov     esi, [name]
    @@: lodsb
        mov     [edx], al
        inc     edx
        test    al, al
        jnz     @b
        ret
endp

start:
        invoke  GetStdHandle, STD_OUTPUT_HANDLE
        mov     [hStdOut], eax

        invoke  GetEnvironmentVariableA, sz_wait_env, tmp_buf, 16
        test    eax, eax
        jnz     @f
        invoke  SetEnvironmentVariableA, sz_wait_env, sz_wait_val
    @@:
        stdcall path_next_to_exe, dll_path, sz_proxy
        ccall   print, fmt_loading, dll_path
        invoke  LoadLibraryA, dll_path
        mov     [hProxy], eax
        test    eax, eax
        jnz     @f
        invoke  GetLastError
        ccall   print, fmt_load_fail, eax
        invoke  ExitProcess, 2
    @@: mov     ebx, eax
        invoke  GetModuleHandleA, sz_orig
        ccall   print, fmt_handles, ebx, eax

        ; --- ordinal 1: ijlGetLibVersion() -> IJLibVersion* ---
        invoke  GetProcAddress, ebx, 1
        mov     esi, eax
        ccall   print, fmt_ord, 1, esi
        call    esi
        mov     esi, eax
        test    esi, esi
        jz      .no_version
        ccall   print, fmt_version, dword [esi+IJLV_MAJOR], dword [esi+IJLV_MINOR], dword [esi+IJLV_BUILD], \
                     dword [esi+IJLV_NAME], dword [esi+IJLV_VERSION], dword [esi+IJLV_INTERNAL], \
                     dword [esi+IJLV_DATE], dword [esi+IJLV_CALLCONV]
        mov     eax, [esi+IJLV_MAJOR]
        mov     [exit_code], 0
        test    eax, eax
        jnz     .ord23
  .no_version:
        mov     [exit_code], 1

  .ord23:  ; --- ordinals 2/3: ijlInit(&props) / ijlFree(&props) ---
        invoke  GetProcAddress, ebx, 2
        stdcall eax, jpeg_props
        ccall   print, fmt_call, 2, eax
        invoke  GetProcAddress, ebx, 3
        stdcall eax, jpeg_props
        ccall   print, fmt_call, 3, eax
        ; --- ordinal 6: ijlErrorStr(-1) ---
        invoke  GetProcAddress, ebx, 6
        stdcall eax, IJL_EXCEPTION_DETECTED
        ccall   print, fmt_errstr, eax

        ccall   print, fmt_wait
        invoke  Sleep, 5000

        ; --- dump d2pad.log ---
        stdcall path_next_to_exe, log_path, sz_logname
        ccall   print, fmt_log, log_path
        invoke  CreateFileA, log_path, GENERIC_READ, FILE_SHARE_READ or FILE_SHARE_WRITE, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0
        cmp     eax, INVALID_HANDLE_VALUE
        je      .no_log
        mov     edi, eax
  .read:
        invoke  ReadFile, edi, file_buf, 4096, got, 0
        test    eax, eax
        jz      .log_done
        cmp     [got], 0
        je      .log_done
        invoke  WriteFile, [hStdOut], file_buf, [got], written, 0
        jmp     .read
  .log_done:
        invoke  CloseHandle, edi
        jmp     .exit
  .no_log:
        ccall   print, fmt_nolog
  .exit:
        invoke  ExitProcess, [exit_code]

section '.data' data readable writeable

sz_proxy      db 'ijl11.dll',0
sz_orig       db ORIG_DLL_NAME,0
sz_logname    db LOG_FILE_NAME,0
sz_wait_env   db WAIT_ENV_NAME,0
sz_wait_val   db '2000',0
fmt_loading   db 'testhost: LoadLibraryA %s',13,10,0
fmt_load_fail db 'testhost: load FAILED, GetLastError=%u',13,10,0
fmt_handles   db 'testhost: proxy at %08X, ijl11o.dll at %08X',13,10,0
fmt_ord       db 'testhost: ordinal %u -> %08X',13,10,0
fmt_version   db 'ijlGetLibVersion: %d.%d.%d  Name="%s" Version="%s" Internal="%s" Date="%s" CallConv="%s"',13,10,0
fmt_call      db 'testhost: ordinal %u returned %d',13,10,0
fmt_errstr    db 'ijlErrorStr(-1): "%s"',13,10,0
fmt_wait      db 'testhost: sleeping 5 s for the d2pad worker...',13,10,0
fmt_log       db '----- %s -----',13,10,0
fmt_nolog     db '(no log file)',13,10,0
exit_code     dd 1

hStdOut       dd ?
hProxy        dd ?
written       dd ?
got           dd ?
tmp_buf       rb 16
dll_path      rb MAX_PATH+16
log_path      rb MAX_PATH+16
out_buf       rb 1100
file_buf      rb 4096
jpeg_props    rb 65536            ; JPEG_CORE_PROPERTIES is a few KB; zeroed scratch

section '.idata' import data readable writeable

library kernel32,'KERNEL32.DLL',\
        user32,'USER32.DLL'

import kernel32,\
       CloseHandle,'CloseHandle',\
       CreateFileA,'CreateFileA',\
       ExitProcess,'ExitProcess',\
       GetEnvironmentVariableA,'GetEnvironmentVariableA',\
       GetLastError,'GetLastError',\
       GetModuleFileNameA,'GetModuleFileNameA',\
       GetModuleHandleA,'GetModuleHandleA',\
       GetProcAddress,'GetProcAddress',\
       GetStdHandle,'GetStdHandle',\
       LoadLibraryA,'LoadLibraryA',\
       ReadFile,'ReadFile',\
       SetEnvironmentVariableA,'SetEnvironmentVariableA',\
       Sleep,'Sleep',\
       WriteFile,'WriteFile'

import user32,\
       wvsprintfA,'wvsprintfA'
