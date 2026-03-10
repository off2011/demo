nasm -f elf64 x11_full.asm -o x11_full.o
ld x11_full.o -o x11_full
# Запуск (нужен работающий X-сервер)
./x11_full
