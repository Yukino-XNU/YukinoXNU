# D4-PTELOOP-R1 real-device result

Date: 2026-11-28
Result: **PASS — all 638 framebuffer PTEs were written before TLB flush**

## Observation

- LK menu appeared.
- Last Stage: **19**.
- No new text.
- About **6 seconds** after Volume Up the device reset.
- Fastboot entered with Volume Down held; no second experiment boot.

## Meaning

Probe is immediately after the entire `pmap_map_bd_with_options` PTE loop and
before `flush_mmu_tlb_region`:

```c
while (paddr < end) { ... write_pte_strong(...); ... }

yukino_psci_probe_reset();   // 6 s

if (end >= start) {
    flush_mmu_tlb_region(virt, (unsigned)(end - start));
}
```

Range: `0x9F8000` at 16 KiB pages = **638 pages**.

The reset proves:

- all 638 PTE lookups and writes completed;
- no PTE-null panic or compression assert in the loop;
- execution reached the TLB flush boundary.

It does not yet prove `flush_mmu_tlb_region` or `pmap_map_bd_with_options` return.

## Candidate

```text
IMG     7f4187d8a94b5902236cae064276a13fab9e12ec8e94499a322cc43ec1ddd2de
LK      590cfcb562287e5999c39378e435c661dd805ce943488ac9c704a3bff764461e
XNU     54427da32d768483d1ec7fbbadeeb458f69a782594ebdc8267a27cb022ee90c0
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
