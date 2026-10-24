/* QEMU-only deterministic SMC ABI fixture. Never linked into lk or XNU. */
.text
.global rng_fixture_reset
rng_fixture_reset:
    msr daifset, #0xf
    adr x0, rng_fixture_vectors
    msr vbar_el3, x0
    msr tpidr_el3, xzr
    mov x0, #(1 << 31)
    msr hcr_el2, x0
    mov x0, #3
    msr cnthctl_el2, x0
    msr cntvoff_el2, xzr
    ldr x0, =0x30d00800
    msr sctlr_el1, x0
    mov x0, #0x401
    msr scr_el3, x0
    ldr x0, =0x40200000
    msr elr_el3, x0
    mov x0, #0x3c5
    msr spsr_el3, x0
    mov x0, #0
    isb
    eret
.balign 2048
rng_fixture_vectors:
.set slot, 0
.rept 16
    .if slot == 8
        b rng_fixture_smc
    .else
        b rng_fixture_halt
    .endif
    .balign 128
    .set slot, slot + 1
.endr
rng_fixture_smc:
    mrs x9, esr_el3
    lsr x9, x9, #26
    cmp x9, #0x17
    b.ne rng_fixture_halt
    ldr w9, =0x74726e67
    cmp w1, w9
    b.ne rng_fixture_bad
    orr x9, x2, x3
    orr x9, x9, x4
    orr x9, x9, x5
    orr x9, x9, x6
    orr x9, x9, x7
    cbnz x9, rng_fixture_bad
    ldr w9, =0x8200026a
    sub w10, w0, w9
    cmp w10, #5
    b.hi rng_fixture_bad
    cmp w10, #1
    b.eq rng_fixture_zero
    cmp w10, #2
    b.eq rng_fixture_unknown
    cmp w10, #4
    b.eq rng_fixture_ones
    mrs x9, tpidr_el3
    add x9, x9, #1
    msr tpidr_el3, x9
    cmp w10, #3
    b.ne 1f
    mov x9, #7
1:  mov x0, x9
    add x1, x9, #1
    add x2, x9, #2
    add x3, x9, #3
    cmp w10, #5
    b.ne 2f
    orr x0, x0, #0xffffffff00000000
    orr x1, x1, #0xffffffff00000000
    orr x2, x2, #0xffffffff00000000
    orr x3, x3, #0xffffffff00000000
2:  eret
rng_fixture_zero:
    mov x0, #0
    mov x1, #0
    mov x2, #0
    mov x3, #0
    eret
rng_fixture_unknown:
    mov x0, #-1
    eret
rng_fixture_ones:
    mov x0, #-1
    mov x1, #-1
    mov x2, #-1
    mov x3, #-1
    eret
rng_fixture_bad:
    mov x0, #-2
    eret
rng_fixture_halt:
    wfe
    b rng_fixture_halt
.ltorg
