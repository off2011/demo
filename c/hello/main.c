#include <unistd.h>
#include <sys/syscall.h>

int main()
{
const char message[] = "hello word \n";
syscall(SYS_write, STDOUT_FILENO, message, sizeof(message)-1);
return 0;
}
