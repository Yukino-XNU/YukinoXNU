# D4-PE-PROGRESS-R1 real-device result

Date: 2026-11-28
Result: **FAILED BEFORE LK MENU — logo boot loop; no console progress observed**

## Observation

- Only POCO logo.
- No LK menu.
- Repeated logo/reboot loop.
- Manual fastboot used to recover.

The native boot progress messages never executed because LK never handed off.

## Candidate

```text
IMG     5a0ee7c155df7450e26a8a925e478a23dda437132e6760193d736762db5466d8
LK      1d245beb88694e69d97426bf1ca9e9e96387e307e20c0e75bce14cf26858b59b
XNU     aa36883e1e86e8ddd90a20ea0c1b285ae58f867cace10ef7a3fc5154c56c9c1f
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
