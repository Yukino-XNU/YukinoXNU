#include <lk/boot.h>
#include <lk/log.h>
#include <lk/pstore.h>

_Noreturn void lk_exception(lk_u64 esr, lk_u64 elr, lk_u64 far)
{
    lk_boot_status.esr = esr;
    lk_boot_status.elr = elr;
    lk_boot_status.far = far;
    lk_boot_status.stage = LK_STAGE_EXCEPTION;
    lk_log_write("YukinoXNU: exception esr=");
    lk_log_hex(esr);
    lk_log_write(" elr=");
    lk_log_hex(elr);
    lk_log_write(" far=");
    lk_log_hex(far);
    lk_log_write("\n");
#ifdef LK_DEBUG
    lk_debug_event("pstore.readback.status", (lk_u64)lk_pstore_console_check(
        lk_log_record.text, lk_log_record.length));
    lk_log_debug_snapshot();
#endif
    /* Do not access the console: the fault may have originated in its MMIO. */
    __asm__ volatile("dsb sy" ::: "memory");
    for (;;) __asm__ volatile("wfe");
}
