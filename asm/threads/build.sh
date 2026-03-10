nasm -f elf64 threads.asm -o threads.o
ld threads.o -o threads
./threads