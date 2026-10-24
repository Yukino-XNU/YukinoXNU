.text
.balign 4
.global lk_smccc_smc32
.hidden lk_smccc_smc32
.type lk_smccc_smc32, %function
lk_smccc_smc32:
    cbz x2, 1f
    mrs x3, CurrentEL
    cmp x3, #4
    b.ne 1f
    stp x19, x30, [sp, #-16]!
    mov x19, x2
    mov w0, w0
    mov w1, w1
    mov x2, xzr
    mov x3, xzr
    mov x4, xzr
    mov x5, xzr
    mov x6, xzr
    mov x7, xzr
    smc #0
    stp x0, x1, [x19]
    stp x2, x3, [x19, #16]
    ldp x19, x30, [sp], #16
    mov w0, #0
    ret
1:
    mov w0, #-1
    ret
.size lk_smccc_smc32, . - lk_smccc_smc32
.section .note.GNU-stack, "", %progbits
