#include <lk/xnu.h>
#include <lk/boot.h>
#include <lk/log.h>

_Noreturn void lk_xnu_enter(void *context)
{
    const struct lk_xnu_boot *boot = context;
    if (!boot || !boot->ready || boot->status || boot->unavailable || !lk_smp_quiesced()) {
        lk_puts("YukinoXNU: XNU handoff refused\n");
        for (;;) __asm__ volatile("wfe");
    }
    lk_boot_status.stage = LK_STAGE_XNU;
    lk_puts("YukinoXNU: entering XNU\n");
    lk_xnu_jump(boot->entry, boot->args, boot->stack_top);
}
