#include <linux/module.h>
#include <linux/kernel.h>

int init_module(void)
{
    printk(KERN_INFO "Hello from test module\n");
    return 0;
}

void cleanup_module(void)
{
    printk(KERN_INFO "Goodbye from test module\n");
}

MODULE_LICENSE("GPL");