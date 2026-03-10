section .data
    ; Директива db (define byte) определяет наши данные
    ; 0xA — это символ перевода строки (Line Feed, \n)
    ; 0 — это терминатор строки, если бы мы захотели использовать printf из Си, но для write он не обязателен
    msg db 'Hello, World!', 0xA
    len equ $ - msg   ; Вычисляем длину строки: текущий адрес ($) минус адрес начала msg

section .text
    global _start       ; Точка входа в программу для линковщика (ld)

_start:
    ; Системный вызов write (номер 1)
    ; arg1: int fd      (файловый дескриптор: 1 = stdout)
    ; arg2: const char *buf (указатель на строку)
    ; arg3: size_t count   (количество байт для вывода)
    mov rax, 1          ; Номер системного вызова (sys_write)
    mov rdi, 1          ; Аргумент 1: stdout
    mov rsi, msg        ; Аргумент 2: указатель на строку
    mov rdx, len        ; Аргумент 3: длина строки
    syscall             ; Вызов ядра

    ; Системный вызов exit (номер 60)
    ; arg1: int error_code (код возврата, 0 = успех)
    mov rax, 60         ; Номер системного вызова (sys_exit)
    xor rdi, rdi        ; Аргумент 1: код возврата 0 (обнуляем rdi через xor)
    syscall

