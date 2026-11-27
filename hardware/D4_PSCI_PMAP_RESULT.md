# D4-PSCI-PMAP-R1 real-device result

Date: 2026-11-27
Result: **PASS — pmap_bootstrap returned; PSCI reset after it**

## Candidate

```text
IMG     boot-v2-d4-psci-pmap.img
SHA256  ff504c2fd8f7fdead3010a17abbbbd1dbf46015b614f0dd995b6ac1a7fa1c544
LK      b3e9e329d221cda45803d904a2fbf314e5ef278b487014fab7888bb8c4d3b5a7
XNU     83bb216e3d10128850c60335bcb1ff9cd211a98cfb5887f5c6adbb8a68489537
RAMDISK ea604e0c80eb142d7456d787a1fc92795dda33a203fcb4e11ef5a02f56685303
```

## Observation

- LK menu appeared.
- Last visible Stage: **19**.
- Volume Up pressed once.
- Volume Down held after entering XNU.
- About **6 seconds** later the device rebooted automatically.
- Fastboot was entered with Volume Down still held; no second experiment boot.

## Meaning

Probe is immediately after:

```text
pmap_bootstrap(dynamic_memory_begin);
yukino_psci_probe_reset();
```

The 6 s active reset proves:

```text
set_mmu_ttb / flush_mmu_tlb / pmap_bootstrap returned
```

on CHOPIN hardware. This was not a watchdog reset.

## Recovery

```text
slot=_b
boot_completed=1
boot_b=9138b74ebebf5286396ef4670d19e7b34da838b68d4ef47fe1fdc7d9a29a76b7
boot_a=b892a582891c15138e5e65a4d1508deaf8a422cfe86f281f0b7ac19874404829
pstore pmsg bytes=5512 sha256=3941561289f85e4b2aa843b735513753e89298d99a54c0db4605a4e3cacef218
```

No slot switch, AVB/vbmeta change, other partition write, retry.
