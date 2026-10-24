#include <lk/boot.h>
#include <lk/cpu.h>
#include <lk/log.h>
#include <lk/smp.h>

/* Isolated QEMU fixture: eight synthetic Aff0 IDs, never a phone topology. */
volatile struct lk_boot_status lk_boot_status;

_Noreturn void lk_main(lk_u64 x0, lk_u64 x1, lk_u64 x2, lk_u64 x3,
                      lk_u64 level, lk_u64 sctlr)
{
    (void)x0; (void)x1; (void)x2; (void)x3; (void)sctlr;
    lk_log_init();
    lk_cpu_enable_icache(level);
    lk_puts(level == 2 ? "YukinoXNU: SMP fixture EL2\n" : "YukinoXNU: SMP fixture EL1\n");
    struct lk_smp_config config = {.conduit = level == 2 ? LK_PSCI_SMC : LK_PSCI_HVC, .count = 8};
    for (lk_u32 i = 0; i < config.count; ++i) config.affinity[i] = i;
    struct lk_smp_result result;
    config.affinity[7] = 6; /* Duplicate topology must fail before CPU_ON. */
    if (lk_smp_start(&config, &result) != -2 || result.requested) goto failed;
    config.affinity[7] = 7;
    int status = lk_smp_start(&config, &result);
    if (!result.requested || !result.online || result.passed != result.online ||
        (status == 0) != (result.passed == 8)) goto failed;
    for (lk_u32 i = 0; i < result.online; ++i) {
        volatile struct lk_smp_cpu *cpu = &lk_smp_cpus[i];
        if (cpu->state != LK_SMP_DONE || (cpu->mpidr & LK_MPIDR_AFFINITY_MASK) != i ||
            cpu->exception_level != level || (cpu->sctlr & 0x1005) != 0x1000 ||
            ((cpu->midr >> 4) & 4095) != 0xd07) goto failed;
    }
    lk_smp_report(&result);
    if (lk_smp_start(&config, &result) != -1) goto failed; /* No mailbox/stack reuse. */
    if ((int)(lk_u32)lk_psci_call(config.conduit, 0xc4000003, 1,
        (lk_uptr)lk_secondary_entry, 1) != -4) goto failed; /* ALREADY_ON. */
    lk_puts("YukinoXNU: SMP fixture checks passed\n");
    for (;;) __asm__ volatile("wfe");
failed:
    lk_puts("YukinoXNU: SMP fixture FAILED\n");
    for (;;) __asm__ volatile("wfe");
}
