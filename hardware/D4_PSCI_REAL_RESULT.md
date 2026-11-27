# D4-PSCI-SMC-R1 real-device result

Date: 2026-11-27
Result: **PASS — XNU reached set_mmu_ttb/flush_mmu_tlb; PSCI reset occurred**

## Candidate

```text
IMG     boot-v2-d4-psci-r1.img
SHA256  11a4f46fa7fc956a4c349c5745cd0b37ff6bb4dcf4bad870dd4a3525f2e9b9c2
LK      1b94584076877b7949c9d32ed88977d1327c48c2be99f3a471c478d3b28604e1
XNU     a62a970adb5fe7804f9ab5238ecc52dee4e97a137a716dfb8295ed484b639307
RAMDISK ea604e0c80eb142d7456d787a1fc92795dda33a203fcb4e11ef5a02f56685303
```

## Observation

- LK menu appeared.
- Last visible Stage: **19** (`0x19`).
- Volume Up pressed once.
- After entering XNU, Volume Down was held.
- About **5 seconds** after Volume Up, the device rebooted automatically.
- Because Volume Down remained held, reboot entered **fastboot** instead of booting the
  experimental image a second time.

The observed delay is close to the implemented 6-second counter wait. This was an
active PSCI reset, not the historical ~39 s watchdog reset.

## Meaning

The probe is placed after:

```text
set_mmu_ttb(...)
flush_mmu_tlb();
```

Therefore the reboot is credible evidence that XNU executed `set_mmu_ttb` and
`flush_mmu_tlb` on CHOPIN hardware. The previous 0x19 stop is now narrowed: the stop
is **after** MMU table-base switch and TLB flush, in the following pmap/bootstrap/
Platform Expert path.

## Recovery

- Factory `boot_b` restored.
- `boot_b = 9138b74ebebf5286396ef4670d19e7b34da838b68d4ef47fe1fdc7d9a29a76b7`
- `boot_a = b892a582891c15138e5e65a4d1508deaf8a422cfe86f281f0b7ac19874404829`
- slot `_b`, boot_completed=1, Android normal.
- pstore pmsg captured 5512 bytes, sha256
  `34aaa211b586ea95414c473ed928547efdf7d1642b64976f7490dd2c8cc79cf9`.

No slot switch, no AVB/vbmeta change, no other partition write, no retry.
