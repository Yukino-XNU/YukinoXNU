# D4-TLBPRE2-R1 real-device result

Date: 2026-11-28
Result: **PASS — target guard matches; probe before TLB flush executes**

## Observation

- LK menu appeared.
- Last Stage: **19**.
- No new text.
- About **6 seconds** after Volume Up the device reset.
- Fastboot entered with Volume Down held; no second experiment boot.

## Contrast

Same target guard, same physical range `0x78E0C000 / 0x9F8000`:

```text
probe before flush_mmu_tlb_region   PASS
probe after  flush_mmu_tlb_region   FAIL
```

This proves:

- target guard matches the real framebuffer mapping;
- all 638 PTE writes completed before the probe;
- the stop is inside `flush_mmu_tlb_region` or its `sync_tlb_flush`, not in
  the PTE loop and not due to a guard mismatch.

## Candidate

```text
IMG     78732d2951e6e70949f653987f413892563dcda865544e827d59cb5f2c503e97
LK      ead82a0dfd284a24044dc15e46a2117721c5eb26658c3a0c77b1cdb6397d327a
XNU     3ef5d93e19dd2bdf09abf20b9a0a018f01952018c8fabb85724f45af84d4aaab
RAMDISK ea604e0c80eb142d7456d787a1fc92795dda33a203fcb4e11ef5a02f56685303
```

## Recovery

```text
slot=_b
boot_completed=1
boot_b=9138b74ebebf5286396ef4670d19e7b34da838b68d4ef47fe1fdc7d9a29a76b7
boot_a=b892a582891c15138e5e65a4d1508deaf8a422cfe86f281f0b7ac19874404829
pstore pmsg=5512 B
sha256=d816a22fa616913cee23dea7b38abe8f7ad262d80390331dbbc50aa1d910c984
```

No slot switch, AVB/vbmeta change, other partition write, retry.
