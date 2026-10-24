#include <lk/boot.h>
#include <lk/cpu.h>
#include <lk/log.h>
#include <lk/smp.h>

/* Isolated QEMU fixture: eight synthetic Aff0 IDs, never a phone topology. */
volatile struct lk_boot_status lk_boot_status;

/* Firmware-quirk fixture: every CPU receives context_id=0. The production
 * entry must identify the physical CPU before choosing a stack/mailbox.
 * --wrap applies only to this isolated test image.
 */
__asm__(".text\n.balign 4\n.global __wrap_lk_secondary_entry\n"
        ".hidden __wrap_lk_secondary_entry\n__wrap_lk_secondary_entry:\n"
        "mov x0, #0\nb __real_lk_secondary_entry\n");

_Noreturn void lk_main(lk_u64 x0, lk_u64 x1, lk_u64 x2, lk_u64 x3,
                      lk_u64 level, lk_u64 sctlr)
{
    (void)x0; (void)x1; (void)x2; (void)x3; (void)sctlr;
    lk_log_init();
    lk_cpu_enable_icache(level);
    lk_puts(level == 2 ? "YukinoXNU: SMP fixture EL2\n" : "YukinoXNU: SMP fixture EL1\n");
    struct lk_smp_config config = {.conduit = level == 2 ? LK_PSCI_SMC : LK_PSCI_HVC, .count = 8};
    /* Reverse the slots as well: boot CPU 0 is slot 7, not slot 0. */
    for (lk_u32 i = 0; i < config.count; ++i) config.affinity[i] = 7 - i;
    struct lk_smp_result result;
    config.affinity[7] = config.affinity[6]; /* Duplicate topology must fail before CPU_ON. */
    if (lk_smp_start(&config, &result) != -2 || result.requested) goto failed;
    config.affinity[7] = 0;
    int status = lk_smp_start(&config, &result);
    if (!result.requested || !result.online || result.primary != 7 || result.passed != result.online ||
        (status == 0) != (result.passed == 8)) goto failed;
    for (lk_u32 i = 0; i < 8; ++i) {
        volatile struct lk_smp_cpu *cpu = &lk_smp_cpus[i];
        if (cpu->cpu_on) {
            if ((result.online_mask | result.passed_mask) & (1U << i)) goto failed;
            continue;
        }
        if (!(result.online_mask & (1U << i)) || !(result.passed_mask & (1U << i))) goto failed;
        if (cpu->state != LK_SMP_DONE || (cpu->mpidr & LK_MPIDR_AFFINITY_MASK) != config.affinity[i] ||
            cpu->exception_level != level || (cpu->sctlr & 0x1005) != 0x1000 ||
            ((cpu->midr >> 4) & 4095) != 0xd07) goto failed;
        if (i != result.primary && (lk_smp_entry_traces[i].stage != 5 ||
            lk_smp_entry_traces[i].context ||
            (lk_smp_entry_traces[i].mpidr & LK_MPIDR_AFFINITY_MASK) != config.affinity[i])) goto failed;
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
