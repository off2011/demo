nasm -f elf64 hello_echo.asm -o hello_echo.o
ld hello_echo.o -o hello_echo
./hello_echo
