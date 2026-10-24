#include <lk/smp.h>
.text
.balign 64
.global lk_secondary_entry
.hidden lk_secondary_entry
.type lk_secondary_entry, %function
lk_secondary_entry:
    /* PSCI presents context_id in x0. Never run primary BSS/log/display init. */
    msr daifset, #0xf
    cmp x0, #LK_SMP_MAX_CPUS
    b.hs lk_secondary_rejected
    mrs x1, CurrentEL
    lsr x1, x1, #2
    cmp x1, #1
    b.eq 1f
    cmp x1, #2
    b.ne lk_secondary_rejected
    mrs x2, sctlr_el2
    b 2f
1:
    mrs x2, sctlr_el1
2:
    tbnz x2, #0, lk_secondary_rejected
    tbnz x2, #2, lk_secondary_rejected
    msr spsel, #1
    adr x9, lk_secondary_stacks
    add x10, x0, #1
    add x9, x9, x10, lsl #LK_SMP_STACK_SHIFT
    mov sp, x9
    msr tpidr_el1, x0
    adr x9, lk_secondary_vectors
    cmp x1, #2
    b.eq 3f
    msr vbar_el1, x9
    b 4f
3:
    msr vbar_el2, x9
4:
    isb
    bl lk_smp_secondary_main
lk_secondary_rejected:
    wfe
    b lk_secondary_rejected
.size lk_secondary_entry, . - lk_secondary_entry

.balign 2048
lk_secondary_vectors:
.rept 16
    b lk_secondary_exception
    .balign 128
.endr
lk_secondary_exception:
    msr daifset, #0xf
    mrs x0, tpidr_el1
    mrs x9, CurrentEL
    cmp x9, #8
    b.eq 5f
    mrs x1, esr_el1
    mrs x2, elr_el1
    mrs x3, far_el1
    b lk_smp_secondary_exception
5:
    mrs x1, esr_el2
    mrs x2, elr_el2
    mrs x3, far_el2
    b lk_smp_secondary_exception

.section .bss.secondary_stacks, "aw", %nobits
.balign 4096
.global lk_secondary_stacks
.hidden lk_secondary_stacks
lk_secondary_stacks:
.space LK_SMP_MAX_CPUS * (1 << LK_SMP_STACK_SHIFT)
.section .note.GNU-stack, "", %progbits
