#include <lk/boot.h>
#include <lk/log.h>

/* Linked only into the QEMU exception fixture, never a phone boot image. */
volatile struct lk_boot_status lk_boot_status;

_Noreturn void lk_main(lk_u64 x0, lk_u64 x1, lk_u64 x2, lk_u64 x3,
                      lk_u64 exception_level, lk_u64 sctlr)
{
    (void)x0; (void)x1; (void)x2; (void)x3; (void)sctlr;
    lk_log_init();
    lk_puts(exception_level == 2 ? "YukinoXNU: exception fixture EL2\n" : "YukinoXNU: exception fixture EL1\n");
    __asm__ volatile("brk #0x123");
    for (;;) __asm__ volatile("wfe");
}
