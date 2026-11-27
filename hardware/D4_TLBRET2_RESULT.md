# D4-TLBRET2-R1 real-device result

Date: 2026-11-28
Result: **NO RESET — cannot distinguish flush failure from target-guard mismatch**

## Observation

- LK menu appeared.
- Last Stage: **19**.
- No new text.
- No automatic 6 s reset.
- Manual fastboot required.

## Localization

Probe is after `flush_mmu_tlb_region` only when the saved physical range matches:

```text
start == 0x78E0C000 (CHOPIN) or 0x453EC000 (QEMU)
end - start == 0x9F8000
```

No reset means one of:

1. target physical range did not match the guard; or
2. target TLB flush did not return.

Because the probe condition is now exact, this result **does not** by itself prove
the TLB flush blocks. A control probe before the flush with the same guard is
required to separate these cases.

`D4-PTELOOP-PASS` already proved the unguarded PTE loop completes before flush.

## Candidate

```text
IMG     6f3e107cd87041ec03b5b92066d0bd842d0574e3571b67f7499c84f8192ace1e
LK      cb7b49970825a9c79637776fa5c7f2baafd664e52788fd75e802811a458c120c
XNU     b6c7a3e277350759489792a26967f1d0599c1cf47608af580da8e0989961a223
RAMDISK ea604e0c80eb142d7456d787a1fc92795dda33a203fcb4e11ef5a02f56685303
```

## Recovery

```text
slot=_b
boot_completed=1
boot_b=9138b74ebebf5286396ef4670d19e7b34da838b68d4ef47fe1fdc7d9a29a76b7
boot_a=b892a582891c15138e5e65a4d1508deaf8a422cfe86f281f0b7ac19874404829
pstore pmsg=5512 B
sha256=c14eae455652c58dc2101c847a19c6a27509ac79a6bcb1b48bba15b940da9c21
```

No slot switch, AVB/vbmeta change, other partition write, retry.
