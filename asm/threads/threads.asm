
; =====================================================================
; Многопоточность на чистом ассемблере: два потока инкрементируют счётчик
; Синхронизация через спинлок (атомарный бит)
; ИСПРАВЛЕННАЯ И ПОЛНОСТЬЮ РАБОЧАЯ ВЕРСИЯ
; Компиляция: nasm -f elf64 threads.asm -o threads.o
; Линковка:   ld threads.o -o threads
; Запуск:     ./threads
; =====================================================================

BITS 64

; ----- Системные вызовы Linux x86-64 -----
%define SYS_WRITE       1
%define SYS_EXIT        60
%define SYS_CLONE       56

; ----- Флаги для clone (создание потока) -----
%define CLONE_VM        0x00000100      ; Общая память
%define CLONE_FS        0x00000200      ; Общая информация о файловой системе
%define CLONE_FILES     0x00000400      ; Общие файловые дескрипторы
%define CLONE_SIGHAND   0x00000800      ; Общие обработчики сигналов
%define CLONE_THREAD    0x00010000      ; Поток (а не процесс)
%define CLONE_SYSVSEM   0x00040000      ; Общие семафоры SYSV
%define CLONE_VMASK     (CLONE_VM | CLONE_FS | CLONE_FILES | CLONE_SIGHAND | CLONE_THREAD | CLONE_SYSVSEM)

; ----- Структура спинлока -----
struc spinlock_t
    .lock:      resd 1      ; 0 = свободно, 1 = занято
endstruc

; =====================================================================
; Секция данных
; =====================================================================
section .data
    ; Общий счётчик
    counter:        dd 0
    ; Спинлок для защиты счётчика
    counter_lock:   istruc spinlock_t
        at spinlock_t.lock, dd 0
    iend

    ; Флаги завершения потоков
    thread_a_done:  dd 0
    thread_b_done:  dd 0

    ; Сообщения для вывода
    msg_start:      db "Starting threads...", 10
    msg_start_len:  equ $ - msg_start

    msg_thread_a:   db "Thread A: counter = "
    .len:           equ $ - msg_thread_a

    msg_thread_b:   db "Thread B: counter = "
    .len:           equ $ - msg_thread_b

    msg_done:       db "Final counter value: "
    msg_done_len:   equ $ - msg_done

    newline:        db 10

; ----- Буфер для преобразования чисел в строки -----
section .bss
    num_buffer:     resb 16
    ; Стеки для потоков (по 8 КБ на поток)
    stack1:         resb 8192
    stack2:         resb 8192
    stack_top1:     resq 1      ; выровненный указатель стека для потока A
    stack_top2:     resq 1      ; для потока B
    thread1_pid:    resq 1      ; (не используется, но для порядка)
    thread2_pid:    resq 1

; =====================================================================
; Секция кода
; =====================================================================
section .text
    global _start

; ---------------------------------------------------------------------
; Точка входа (главный поток)
; ---------------------------------------------------------------------
_start:
    ; Вывод стартового сообщения
    mov rax, SYS_WRITE
    mov rdi, 1
    mov rsi, msg_start
    mov rdx, msg_start_len
    syscall

    ; Выравнивание стеков для потоков (требуется 16-байтовое выравнивание)
    mov rax, stack1 + 8192
    and rax, -16                ; округление вниз до границы 16 байт
    mov [stack_top1], rax

    mov rax, stack2 + 8192
    and rax, -16
    mov [stack_top2], rax

    ; Создаём первый поток (thread A)
    mov rax, SYS_CLONE
    mov rdi, CLONE_VMASK
    mov rsi, [stack_top1]       ; указатель стека для нового потока
    xor rdx, rdx                ; parent tid (не нужен)
    xor r10, r10                ; child tid (не нужен)
    xor r8, r8                  ; указатель на структуру (не нужен)
    syscall

    cmp rax, 0
    je thread_a_entry           ; если 0, то мы в новом потоке A
    mov [thread1_pid], rax      ; сохраняем pid (в родителе)

    ; Создаём второй поток (thread B)
    mov rax, SYS_CLONE
    mov rdi, CLONE_VMASK
    mov rsi, [stack_top2]
    xor rdx, rdx
    xor r10, r10
    xor r8, r8
    syscall

    cmp rax, 0
    je thread_b_entry           ; если 0, то мы в новом потоке B
    mov [thread2_pid], rax


; Главный поток ждёт завершения обоих потоков (опрос флагов)
.wait_loop:
    cmp dword [thread_a_done], 1
    jne .wait_loop
    cmp dword [thread_b_done], 1
    jne .wait_loop

    ; Вывод финального значения счётчика
    mov rax, SYS_WRITE
    mov rdi, 1
    mov rsi, msg_done
    mov rdx, msg_done_len
    syscall

    mov eax, [counter]
    call print_number
    call print_newline

    ; Выход
    mov rax, SYS_EXIT
    xor rdi, rdi
    syscall

; ---------------------------------------------------------------------
; Функция потока A (точка входа после clone)
; ---------------------------------------------------------------------
thread_a_entry:
    mov rbx, 10                     ; 10 итераций
.loop:
    ; Захватываем спинлок
    mov rdi, counter_lock
    call spinlock_lock

    ; Критическая секция: увеличиваем счётчик
    inc dword [counter]

    ; Выводим сообщение от потока A
    push rbx
    mov rax, SYS_WRITE
    mov rdi, 1
    mov rsi, msg_thread_a
    mov rdx, msg_thread_a.len
    syscall

    mov eax, [counter]
    call print_number
    call print_newline
    pop rbx

    ; Освобождаем спинлок
    mov rdi, counter_lock
    call spinlock_unlock

    ; Небольшая задержка, чтобы потоки чередовались
    mov rcx, 1000000
.delay:
    dec rcx
    jnz .delay

    dec rbx
    jnz .loop

    ; Устанавливаем флаг завершения
    mov dword [thread_a_done], 1

    ; Завершаем поток
    mov rax, SYS_EXIT
    xor rdi, rdi
    syscall

; ---------------------------------------------------------------------
; Функция потока B
; ---------------------------------------------------------------------
thread_b_entry:
    mov rbx, 10
.loop:
    mov rdi, counter_lock
    call spinlock_lock

    inc dword [counter]

    push rbx
    mov rax, SYS_WRITE
    mov rdi, 1
    mov rsi, msg_thread_b
    mov rdx, msg_thread_b.len
    syscall

    mov eax, [counter]
    call print_number
    call print_newline
    pop rbx

    mov rdi, counter_lock
    call spinlock_unlock

    mov rcx, 1000000
.delay:
    dec rcx
    jnz .delay

    dec rbx
    jnz .loop

    mov dword [thread_b_done], 1

    mov rax, SYS_EXIT
    xor rdi, rdi
    syscall

; ---------------------------------------------------------------------
; Спинлок: атомарный захват/освобождение
; void spinlock_lock(spinlock_t *lock)
; ---------------------------------------------------------------------
spinlock_lock:
.spin:
    lock bts dword [rdi], 0     ; проверяем и устанавливаем бит 0
    jnc .have_lock               ; если бит был 0 (CF=0), то захватили
    pause                        ; оптимизация для гипертрединга
    jmp .spin
.have_lock:
    ret

; void spinlock_unlock(spinlock_t *lock)
spinlock_unlock:
    lock btr dword [rdi], 0     ; сбрасываем бит 0 (освобождаем)
    ret

; ---------------------------------------------------------------------
; Вывод числа в десятичном виде (без знака)
; ---------------------------------------------------------------------
print_number:
    ; eax = число
    push rbx
    push rcx
    push rdx
    push rsi
    push rdi

    mov rcx, num_buffer + 15
    mov byte [rcx], 0

    test eax, eax
    jnz .convert
    ; Если число 0, выводим '0'
    dec rcx
    mov byte [rcx], '0'
    mov rdx, 1
    jmp .print

.convert:
    mov ebx, 10
.convert_loop:
    xor edx, edx
    div ebx
    add dl, '0'
    dec rcx
    mov [rcx], dl
    test eax, eax
    jnz .convert_loop

    mov rdx, num_buffer + 15
    sub rdx, rcx                ; длина строки

.print:
    mov rax, SYS_WRITE
    mov rdi, 1
    mov rsi, rcx
    syscall

    pop rdi
    pop rsi
    pop rdx
    pop rcx
    pop rbx
    ret

; ---------------------------------------------------------------------
; Печать перевода строки
; ---------------------------------------------------------------------
print_newline:
    push rax
    push rdi
    push rsi
    push rdx
    mov rax, SYS_WRITE
    mov rdi, 1
    mov rsi, newline
    mov rdx, 1
    syscall
    pop rdx
    pop rsi
    pop rdi
    pop rax
    ret