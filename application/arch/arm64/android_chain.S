/* Android chain entry: called in place once the stock Image is decoded at
 * its destination. Masks interrupts, invalidates the icache over the
 * freshly written kernel and enters it with the live FDT, matching the
 * arm64 boot protocol (x0 = dtb, x1-x3 = 0). Never returns. */
.section .text.android_chain, "ax"
.global lk_android_chain_entry
.hidden lk_android_chain_entry
.type lk_android_chain_entry, %function
lk_android_chain_entry:
    /* x0 = live FDT, x1 = Image entry */
    msr daifset, #0xf
    mov x16, x1
    dsb sy
    ic iallu
    dsb sy
    isb
    mov x1, xzr
    mov x2, xzr
    mov x3, xzr
    br x16
