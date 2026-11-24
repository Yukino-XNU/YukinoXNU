/* Android chainload stub: position-independent, must run with the MMU off.
 * Copies the embedded stock Image over the destination and enters it with
 * the live FDT, matching the arm64 boot protocol (x0 = dtb, x1-x3 = 0). */
.section .text.android_chain, "ax"
.global __android_chain_stub_start
.hidden __android_chain_stub_start
.global __android_chain_stub_end
.hidden __android_chain_stub_end
__android_chain_stub_start:
    /* x0 = fdt, x1 = destination, x2 = source, x3 = length, x4 = entry */
    msr daifset, #0xf
    mov x16, x4
    mov x17, x0
    mov x18, x1
    mov x19, x2
    mov x20, x3
    /* The destination starts below the source, so a forward copy is safe. */
   1:  ldp x5, x6, [x19]
    stp x5, x6, [x18]
    ldp x7, x8, [x19, #16]
    stp x7, x8, [x18, #16]
    add x18, x18, #32
    add x19, x19, #32
    subs x20, x20, #32
    b.hs 1b
    dsb sy
    ic iallu
    dsb sy
    isb
    mov x0, x17
    mov x1, xzr
    mov x2, xzr
    mov x3, xzr
    br x16
__android_chain_stub_end:
