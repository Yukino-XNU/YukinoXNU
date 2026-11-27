# D4-PMAPRET-R1 real-device result

Date: 2026-11-28
Result: **NO RESET — pmap_map_bd_with_options does not return**

## Observation

- LK menu appeared.
- Last Stage: **19**.
- No new text.
- No automatic 6 s reset.
- Manual fastboot required.

## Localization

Direct contrast with `D4-PREMAP2-PASS`:

```text
probe immediately before ml_io_map_unmappable   PASS
probe immediately after  pmap_map_bd_with_options FAIL
```

The pre-KMEM WCOMB branch is entered:

```text
io_map -> pmap_map_bd_with_options(start, phys, phys+0x9F8000,
                                   prot, PMAP_MAP_BD_WCOMB)
```

The mapping function does not return. The stop is inside:

- `pmap_pte(kernel_pmap, vaddr)` / PTE presence;
- `write_pte_strong` loop;
- `flush_mmu_tlb_region`.

No evidence yet which of these; no mapping strategy change attempted.

## Candidate

```text
IMG     e46f3db6c0c5808ca25725ee61ff0b419c0aa631fb4d82e1fb25d2c51f114ed5
LK      c93f3e5c6e926f087a8e12cf3024ede36b1bf0b9ddf33b85416b8da9da0e67b9
XNU     e77ac5c26263fa99f48c424858d7779bace198fedbf3806d192ec4c142b5ffc7
RAMDISK ea604e0c80eb142d7456d787a1fc92795dda33a203fcb4e11ef5a02f56685303
```

## Recovery

```text
slot=_b
boot_completed=1
boot_b=9138b74ebebf5286396ef4670d19e7b34da838b68d4ef47fe1fdc7d9a29a76b7
boot_a=b892a582891c15138e5e65a4d1508deaf8a422cfe86f281f0b7ac19874404829
pstore pmsg=5512 B
sha256=d8772c68829c1157311df191d72bc2ef6c78450fdbbb9641f1fca938042f99ee
```

No slot switch, AVB/vbmeta change, other partition write, retry.
