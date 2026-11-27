# D4-PTEPASS-R1 real-device result

Date: 2026-11-28
Result: **PASS — first pmap_pte non-null check and compression check passed**

## Observation

- LK menu appeared.
- Last Stage: **19**.
- No new text.
- About **6 seconds** after Volume Up the device reset.
- Fastboot entered with Volume Down held; no second experiment boot.

## Meaning

Probe is placed in `pmap_map_bd_with_options` after:

```c
ptep = pmap_pte(kernel_pmap, vaddr);
if (ptep == PT_ENTRY_NULL) panic(...);
assert(!ARM_PTE_IS_COMPRESSED(*ptep, ptep));
yukino_psci_probe_reset();   // 6 s
write_pte_strong(ptep, tmplate);
```

The reset proves:

- first PTE lookup returned non-NULL;
- PTE compression assert passed;
- execution reached immediately before first `write_pte_strong`.

It does **not** prove the entire 0x9F8000 range has valid PTEs or that the
mapping completes.

## Candidate

```text
IMG     fa3c3a21d3fba6e58b0ebc6f5982d020859d8e31ef9839c2002de0005b69a1f7
LK      65a65b2619d277dd1ca3bbd08869c054965f659c4f5b254e9f044d6d6e53a005
XNU     38a4a92dacdc81cbbc50ced6404e3aaf1ea8a1ffc0362f073de6eaaad9b37a38
RAMDISK ea604e0c80eb142d7456d787a1fc92795dda33a203fcb4e11ef5a02f56685303
```

## Recovery

```text
slot=_b
boot_completed=1
boot_b=9138b74ebebf5286396ef4670d19e7b34da838b68d4ef47fe1fdc7d9a29a76b7
boot_a=b892a582891c15138e5e65a4d1508deaf8a422cfe86f281f0b7ac19874404829
pstore pmsg=5512 B
sha256=b7c04a3e11cdc1994a4599811336be1e27efdd0fa283c82235aa9e72227335b9
```

No slot switch, AVB/vbmeta change, other partition write, retry.
