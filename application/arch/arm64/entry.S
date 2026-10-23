.section .text.boot, "ax"
.balign 8
.global _start
_start:
    b lk_entry
    .long 0
    .quad 0x80000
    .quad __image_end - _start
    .quad 8
    .quad 0, 0, 0
    .long 0x644d5241
    .long 0

lk_entry:
    /* Preserve x0-x3 exactly as the existing bootloader supplied them. */
    mrs x4, CurrentEL
    lsr x4, x4, #2
    cmp x4, #1
    b.eq 1f
    cmp x4, #2
    b.ne lk_rejected
    mrs x5, sctlr_el2
    b 2f
1:
    mrs x5, sctlr_el1
2:
    /* This entry implements the MMU-off, D-cache-off arm64 boot protocol. */
    tbnz x5, #0, lk_rejected
    tbnz x5, #2, lk_rejected
    msr daifset, #0xf
    msr spsel, #1
    adr x9, __stack_top
    mov sp, x9

    adr x9, __bss_start
    adr x10, __bss_end
3:
    cmp x9, x10
    b.hs 4f
    str xzr, [x9], #8
    b 3b
4:
    adr x9, lk_vectors
    cmp x4, #2
    b.eq 5f
    msr vbar_el1, x9
    b 6f
5:
    msr vbar_el2, x9
6:
    isb
    bl lk_main

.global lk_rejected
lk_rejected:
    /* No RAM writes or attempted MMU teardown for an unsupported entry. */
    wfe
    b lk_rejected

.balign 2048
lk_vectors:
.rept 16
    b lk_exception_entry
    .balign 128
.endr

lk_exception_entry:
    msr daifset, #0xf
    mrs x9, CurrentEL
    cmp x9, #8
    b.eq 7f
    mrs x0, esr_el1
    mrs x1, elr_el1
    mrs x2, far_el1
    b lk_exception
7:
    mrs x0, esr_el2
    mrs x1, elr_el2
    mrs x2, far_el2
    b lk_exception

.section .note.GNU-stack, "", %progbits
