/* Shared cold EL2 -> EL1 setup for the loader and PSCI secondary entry.
 * Only for a cold boot without a live stage-2/VHE environment. No stack use;
 * tmp/features are scratch, so boot_args/context registers stay untouched.
 */
#pragma once
#if defined(__ASSEMBLER__) || defined(ASSEMBLER)
.macro lk_el2_prepare tmp, features
    mov \tmp, #(1 << 31) /* RW=1, VM/TGE/interrupt routing/SMC trap disabled. */
    mrs \features, id_aa64isar1_el1
    tst \features, #0xff0 /* APA/API: do not trap supported PAuth at EL1. */
    b.eq .Llk_no_pauth\@
    orr \tmp, \tmp, #(1 << 40)
    orr \tmp, \tmp, #(1 << 41)
.Llk_no_pauth\@:
    msr hcr_el2, \tmp
    isb
    msr vttbr_el2, xzr
    mov \tmp, #0x33ff /* Architectural RES1 bits; FP/SIMD traps clear. */
    msr cptr_el2, \tmp
    msr mdcr_el2, xzr
    /* EL1 reads the virtual identity registers even with stage 2 disabled. */
    mrs \tmp, midr_el1
    msr vpidr_el2, \tmp
    mrs \tmp, mpidr_el1
    msr vmpidr_el2, \tmp
    mov \tmp, #3
    msr cnthctl_el2, \tmp
    msr cntvoff_el2, xzr
    mrs \features, id_aa64pfr0_el1
    ubfx \features, \features, #24, #4
    cbz \features, .Llk_no_gic\@
    mrs \tmp, S3_4_C12_C9_5 /* ICC_SRE_EL2 */
    orr \tmp, \tmp, #1
    orr \tmp, \tmp, #8
    msr S3_4_C12_C9_5, \tmp
    isb
    msr S3_4_C12_C11_0, xzr /* ICH_HCR_EL2: physical GIC, no virtual IRQs. */
.Llk_no_gic\@:
    isb
.endm
#endif
