; =====================================================================
; X11 окно - ФИНАЛЬНАЯ ВЕРСИЯ (CreateWindow + MapWindow + цикл событий)
; Компиляция: nasm -f elf64 x11_final.asm -o x11_final.o
; Линковка:   ld x11_final.o -o x11_final
; Запуск:     ./x11_final
; =====================================================================

BITS 64

%define SYS_WRITE   1
%define SYS_READ    0
%define SYS_CLOSE   3
%define SYS_SOCKET  41
%define SYS_CONNECT 42
%define SYS_EXIT    60
%define SYS_NANOSLEEP 35

%define AF_UNIX     1
%define SOCK_STREAM 1

%define X_CreateWindow          1
%define X_MapWindow             8

%define CWBackPixel             0x00000002
%define CWOverrideRedirect      0x00000008
%define WHITE_PIXEL             0x00FFFFFF

X11_SOCKET_PATH: db "/tmp/.X11-unix/X1", 0
ROOT_WINDOW_ID:  equ 0x000004d6

section .data
    msg1: db "Reading server data...", 10
    len1: equ $ - msg1
    msg2: db "Server data read complete", 10
    len2: equ $ - msg2
    msg3: db "ID Base: 0x"
    len3: equ $ - msg3
    msg4: db "ID Mask: 0x"
    len4: equ $ - msg4
    msg5: db "Using window ID: 0x"
    len5: equ $ - msg5
    msg6: db "CreateWindow sent", 10
    len6: equ $ - msg6
    msg7: db "MapWindow sent", 10
    len7: equ $ - msg7
    msg8: db "Event received: "
    len8: equ $ - msg8
    newline: db 10
    space: db " "
    hex: db "0123456789ABCDEF"

section .bss
    sock_fd:        resq 1
    addr:           resb 110
    wbuffer:        resb 4096
    event:          resb 8268
    extra_len:      resd 1
    resource_id_base: resd 1
    resource_id_mask: resd 1
    window_id:        resd 1
    temp_byte:      resb 1

section .text
    global _start

print_byte:
    push rbp
    mov rbp, rsp
    sub rsp, 16
    mov [rbp-4], bl
    movzx rdx, bl
    shr rdx, 4
    and rdx, 0x0f
    mov dl, [hex + rdx]
    mov [rbp-16], dl
    movzx rdx, byte [rbp-4]
    and rdx, 0x0f
    mov dl, [hex + rdx]
    mov [rbp-15], dl
    mov rax, SYS_WRITE
    mov rdi, 2
    lea rsi, [rbp-16]
    mov rdx, 2
    syscall
    leave
    ret

print_hex32:
    push rbp
    mov rbp, rsp
    sub rsp, 32
    mov [rbp-4], eax
    mov ebx, eax
    mov rcx, 8
.next_digit:
    rol ebx, 4
    mov al, bl
    and al, 0x0F
    movzx rax, al
    mov al, [hex + rax]
    mov [rbp-16], al
    push rcx
    push rbx
    push rax
    mov rax, SYS_WRITE
    mov rdi, 2
    lea rsi, [rbp-16]
    mov rdx, 1
    syscall
    pop rax
    pop rbx
    pop rcx
    dec rcx
    jnz .next_digit
    leave
    ret

print_buffer:
    push rbp
    mov rbp, rsp
    push rcx
    push rbx
    mov rcx, 0
.loop:
    cmp rcx, r12
    je .done
    movzx rbx, byte [rsi+rcx]
    push rcx
    push rsi
    push r12
    call print_byte
    pop r12
    pop rsi
    pop rcx
    push rcx
    push rsi
    push r12
    mov rax, SYS_WRITE
    mov rdi, 2
    mov rsi, space
    mov rdx, 1
    syscall
    pop r12
    pop rsi
    pop rcx
    inc rcx
    jmp .loop
.done:
    mov rax, SYS_WRITE
    mov rdi, 2
    mov rsi, newline
    mov rdx, 1
    syscall
    pop rbx
    pop rcx
    leave
    ret

_start:
    mov rax, SYS_SOCKET
    mov rdi, AF_UNIX
    mov rsi, SOCK_STREAM
    xor rdx, rdx
    syscall
    test rax, rax
    js error
    mov [sock_fd], rax

    mov word [addr], AF_UNIX
    lea rsi, [X11_SOCKET_PATH]
    lea rdi, [addr+2]
    call copy_string

    mov rax, SYS_CONNECT
    mov rdi, [sock_fd]
    lea rsi, [addr]
    mov rdx, 110
    syscall
    test rax, rax
    jnz error

    ; Инициализация
    mov byte [wbuffer], 'B'
    mov byte [wbuffer+1], 0
    mov byte [wbuffer+2], 0
    mov byte [wbuffer+3], 11
    mov word [wbuffer+4], 0
    mov dword [wbuffer+6], 0
    mov dword [wbuffer+10], 0

    mov rax, SYS_WRITE
    mov rdi, [sock_fd]
    mov rsi, wbuffer
    mov rdx, 12
    syscall
    cmp rax, 12
    jne error

    ; Читаем заголовок
    mov rax, SYS_READ
    mov rdi, [sock_fd]
    mov rsi, wbuffer
    mov rdx, 8
    syscall
    cmp rax, 8
    jne error
    cmp byte [wbuffer], 1
    jne error

    mov rax, SYS_WRITE
    mov rdi, 2
    mov rsi, msg1
    mov rdx, len1
    syscall

    ; Длина доп. данных
    movzx ax, byte [wbuffer+6]
    shl ax, 8
    movzx dx, byte [wbuffer+7]
    add ax, dx
    shl ax, 2
    mov [extra_len], eax

    ; Читаем все доп. данные
    mov rax, SYS_READ
    mov rdi, [sock_fd]
    mov rsi, event
    mov rdx, [extra_len]
    syscall
    cmp rax, [extra_len]
    jne error

    mov rax, SYS_WRITE
    mov rdi, 2
    mov rsi, msg2
    mov rdx, len2
    syscall

    ; ID Base и Mask
    mov eax, [event+4]
    bswap eax
    mov [resource_id_base], eax
    mov eax, [event+8]
    bswap eax
    mov [resource_id_mask], eax

    ; Выводим ID Base
    mov rax, SYS_WRITE
    mov rdi, 2
    mov rsi, msg3
    mov rdx, len3
    syscall
    mov eax, [resource_id_base]
    call print_hex32
    mov rax, SYS_WRITE
    mov rdi, 2
    mov rsi, newline
    mov rdx, 1
    syscall

    ; Выводим ID Mask
    mov rax, SYS_WRITE
    mov rdi, 2
    mov rsi, msg4
    mov rdx, len4
    syscall
    mov eax, [resource_id_mask]
    call print_hex32
    mov rax, SYS_WRITE
    mov rdi, 2
    mov rsi, newline
    mov rdx, 1
    syscall

    ; Генерируем ID
    mov eax, [resource_id_base]
    mov ecx, 1
    and ecx, [resource_id_mask]
    or eax, ecx
    mov [window_id], eax

    ; Выводим ID
    mov rax, SYS_WRITE
    mov rdi, 2
    mov rsi, msg5
    mov rdx, len5
    syscall
    mov eax, [window_id]
    call print_hex32
    mov rax, SYS_WRITE
    mov rdi, 2
    mov rsi, newline
    mov rdx, 1
    syscall

    ; ===== CREATE WINDOW =====
    mov rsi, wbuffer

    ; Заголовок
    mov byte [rsi], X_CreateWindow
    mov byte [rsi+1], 24
    mov byte [rsi+2], 0x00
    mov byte [rsi+3], 0x0A

    ; Window ID (в big-endian)
    mov eax, [window_id]
    bswap eax
    mov dword [rsi+4], eax

    ; Parent ID
    mov eax, ROOT_WINDOW_ID
    bswap eax
    mov dword [rsi+8], eax

    ; X = 500
    mov byte [rsi+12], 0x01
    mov byte [rsi+13], 0xF4
    ; Y = 300
    mov byte [rsi+14], 0x01
    mov byte [rsi+15], 0x2C
    ; Width = 800
    mov byte [rsi+16], 0x03
    mov byte [rsi+17], 0x20
    ; Height = 600
    mov byte [rsi+18], 0x02
    mov byte [rsi+19], 0x58
    ; Border width = 1
    mov byte [rsi+20], 0x00
    mov byte [rsi+21], 0x01
    ; Class = 1
    mov byte [rsi+22], 0x00
    mov byte [rsi+23], 0x01
    ; Visual = 0
    mov dword [rsi+24], 0
    ; Value-mask
    mov eax, 0x0000000A
    bswap eax
    mov dword [rsi+28], eax
    ; Background
    mov eax, 0x00FFFFFF
    bswap eax
    mov dword [rsi+32], eax
    ; Override redirect
    mov eax, 0x00000001
    bswap eax
    mov dword [rsi+36], eax

    ; Отправляем
    mov rax, SYS_WRITE
    mov rdi, [sock_fd]
    mov rsi, wbuffer
    mov rdx, 40
    syscall
    cmp rax, 40
    jne error

    mov rax, SYS_WRITE
    mov rdi, 2
    mov rsi, msg6
    mov rdx, len6
    syscall

    ; ===== MAP WINDOW =====
    mov rsi, wbuffer
    mov byte [rsi], X_MapWindow
    mov byte [rsi+1], 0
    mov byte [rsi+2], 0x00
    mov byte [rsi+3], 0x02
    mov eax, [window_id]
    bswap eax
    mov dword [rsi+4], eax

    mov rax, SYS_WRITE
    mov rdi, [sock_fd]
    mov rsi, wbuffer
    mov rdx, 8
    syscall
    cmp rax, 8
    jne error

    mov rax, SYS_WRITE
    mov rdi, 2
    mov rsi, msg7
    mov rdx, len7
    syscall

    ; ===== ГЛАВНЫЙ ЦИКЛ СОБЫТИЙ =====
event_loop:
    mov rax, SYS_READ
    mov rdi, [sock_fd]
    mov rsi, event
    mov rdx, 1024
    syscall
    mov r12, rax
    mov rax, SYS_WRITE
    mov rdi, 2
    mov rsi, msg8
    mov rdx, len8
    syscall
    mov rsi, event
    call print_buffer
    jmp event_loop

error:
    mov rax, SYS_EXIT
    mov rdi, 1
    syscall

copy_string:
    push rcx
    xor rcx, rcx
.loop:
    mov al, [rsi+rcx]
    mov [rdi+rcx], al
    test al, al
    jz .done
    inc rcx
    cmp rcx, 107
    jl .loop
.done:
    pop rcx
    ret

section .data
delay:       dq 0, 5000000
