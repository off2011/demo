; ================================================
; Программа: приветствие + эхо-ввод
; Компиляция: nasm -f elf64 hello_echo.asm -o hello_echo.o
; Линковка:   ld hello_echo.o -o hello_echo
; Запуск:     ./hello_echo
; ================================================

section .data
    ; Приветственное сообщение
    hello_msg db 'Hello, World!', 0xA        ; 0xA = перевод строки (\n)
    hello_len equ $ - hello_msg

    ; Сообщение перед эхом введённой строки
    echo_msg db 'You entered: '
    echo_len equ $ - echo_msg                 ; длина без учёта завершающего нуля

section .bss
    ; Буфер для ввода (неинициализированные данные)
    input_buf resb 256        ; 256 байт – достаточно для короткой строки

section .text
    global _start

_start:
    ; ---- 1. Вывод hello_msg ----
    mov rax, 1                ; sys_write (номер 1)
    mov rdi, 1                ; дескриптор stdout (1)
    mov rsi, hello_msg        ; адрес строки
    mov rdx, hello_len        ; её длина
    syscall

    ; ---- 2. Чтение с клавиатуры ----
    mov rax, 0                ; sys_read (номер 0)
    mov rdi, 0                ; дескриптор stdin (0)
    mov rsi, input_buf        ; адрес буфера для приёма данных
    mov rdx, 256              ; максимальное количество байт для чтения
    syscall

    ; В rax теперь фактическая длина прочитанных данных (включая символ перевода строки, если пользователь нажал Enter)
    ; Сохраним её, потому что она понадобится для вывода
    mov rbx, rax              ; rbx = количество введённых байт

    ; Если прочитано 0 (пользователь нажал Ctrl+D) или произошла ошибка, просто выйдем
    cmp rax, 0
    jle exit_program

    ; ---- 3. Вывод поясняющего сообщения ----
    mov rax, 1
    mov rdi, 1
    mov rsi, echo_msg
    mov rdx, echo_len
    syscall

    ; ---- 4. Вывод самой введённой строки ----
    mov rax, 1
    mov rdi, 1
    mov rsi, input_buf
    mov rdx, rbx              ; выводим ровно столько байт, сколько прочитали
    syscall

    ; (Необязательно) Если хотим гарантированно добавить перевод строки после вывода,
    ; можно проверить, был ли последний символ '\n', и если нет – вывести его.
    ; Для простоты пропустим.

exit_program:
    ; ---- 5. Выход ----
    mov rax, 60               ; sys_exit
    xor rdi, rdi              ; код возврата 0
    syscall


