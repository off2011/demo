#include <linux/module.h>
#include <linux/export-internal.h>
#include <linux/compiler.h>

MODULE_INFO(name, KBUILD_MODNAME);

__visible struct module __this_module
__section(".gnu.linkonce.this_module") = {
	.name = KBUILD_MODNAME,
	.init = init_module,
#ifdef CONFIG_MODULE_UNLOAD
	.exit = cleanup_module,
#endif
	.arch = MODULE_ARCH_INIT,
};



static const struct modversion_info ____versions[]
__used __section("__versions") = {
	{ 0x296b9459, "strchr" },
	{ 0x9479a1e8, "strnlen" },
	{ 0xe54e0a6b, "__fortify_panic" },
	{ 0xd272d446, "__stack_chk_fail" },
	{ 0xcb8b6ec6, "kfree" },
	{ 0xbd03ed67, "random_kmalloc_seed" },
	{ 0xfaabfe5e, "kmalloc_caches" },
	{ 0xc064623f, "__kmalloc_cache_noprof" },
	{ 0xc1e6c71e, "__mutex_init" },
	{ 0x5403c125, "__init_waitqueue_head" },
	{ 0xe8213e80, "_printk" },
	{ 0x10361da9, "tty_register_ldisc" },
	{ 0x37031a65, "__register_chrdev" },
	{ 0x653aa194, "class_create" },
	{ 0xe486c4b7, "device_create" },
	{ 0x40abba50, "tty_unregister_ldisc" },
	{ 0x52b15b3b, "__unregister_chrdev" },
	{ 0xa1dacb42, "class_destroy" },
	{ 0x1595e410, "device_destroy" },
	{ 0x5a844b26, "__x86_indirect_thunk_rax" },
	{ 0xe4de56b4, "__ubsan_handle_load_invalid_value" },
	{ 0x7851be11, "__SCT__might_resched" },
	{ 0x7a5ffe84, "init_wait_entry" },
	{ 0xd272d446, "schedule" },
	{ 0x0db8d68d, "prepare_to_wait_event" },
	{ 0xc87f4bab, "finish_wait" },
	{ 0x092a35a2, "_copy_to_user" },
	{ 0x2435d559, "strncmp" },
	{ 0x16ab4215, "__wake_up" },
	{ 0xd272d446, "__fentry__" },
	{ 0xd272d446, "__x86_return_thunk" },
	{ 0xf46d5bf3, "mutex_lock" },
	{ 0xf46d5bf3, "mutex_unlock" },
	{ 0xbd03ed67, "__ref_stack_chk_guard" },
	{ 0xc609ff70, "strncpy" },
	{ 0x43a349ca, "strlen" },
	{ 0xa53f4e29, "memcpy" },
	{ 0xa5c7582d, "strsep" },
	{ 0x0a589842, "simple_strtoul" },
	{ 0xbebe66ff, "module_layout" },
};

static const u32 ____version_ext_crcs[]
__used __section("__version_ext_crcs") = {
	0x296b9459,
	0x9479a1e8,
	0xe54e0a6b,
	0xd272d446,
	0xcb8b6ec6,
	0xbd03ed67,
	0xfaabfe5e,
	0xc064623f,
	0xc1e6c71e,
	0x5403c125,
	0xe8213e80,
	0x10361da9,
	0x37031a65,
	0x653aa194,
	0xe486c4b7,
	0x40abba50,
	0x52b15b3b,
	0xa1dacb42,
	0x1595e410,
	0x5a844b26,
	0xe4de56b4,
	0x7851be11,
	0x7a5ffe84,
	0xd272d446,
	0x0db8d68d,
	0xc87f4bab,
	0x092a35a2,
	0x2435d559,
	0x16ab4215,
	0xd272d446,
	0xd272d446,
	0xf46d5bf3,
	0xf46d5bf3,
	0xbd03ed67,
	0xc609ff70,
	0x43a349ca,
	0xa53f4e29,
	0xa5c7582d,
	0x0a589842,
	0xbebe66ff,
};
static const char ____version_ext_names[]
__used __section("__version_ext_names") =
	"strchr\0"
	"strnlen\0"
	"__fortify_panic\0"
	"__stack_chk_fail\0"
	"kfree\0"
	"random_kmalloc_seed\0"
	"kmalloc_caches\0"
	"__kmalloc_cache_noprof\0"
	"__mutex_init\0"
	"__init_waitqueue_head\0"
	"_printk\0"
	"tty_register_ldisc\0"
	"__register_chrdev\0"
	"class_create\0"
	"device_create\0"
	"tty_unregister_ldisc\0"
	"__unregister_chrdev\0"
	"class_destroy\0"
	"device_destroy\0"
	"__x86_indirect_thunk_rax\0"
	"__ubsan_handle_load_invalid_value\0"
	"__SCT__might_resched\0"
	"init_wait_entry\0"
	"schedule\0"
	"prepare_to_wait_event\0"
	"finish_wait\0"
	"_copy_to_user\0"
	"strncmp\0"
	"__wake_up\0"
	"__fentry__\0"
	"__x86_return_thunk\0"
	"mutex_lock\0"
	"mutex_unlock\0"
	"__ref_stack_chk_guard\0"
	"strncpy\0"
	"strlen\0"
	"memcpy\0"
	"strsep\0"
	"simple_strtoul\0"
	"module_layout\0"
;

MODULE_INFO(depends, "");


MODULE_INFO(srcversion, "A12210A04B46B5CE52D0D3B");
