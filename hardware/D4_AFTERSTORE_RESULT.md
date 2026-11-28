# D4-AFTERSTORE-R1 real-device result

Date: 2026-11-28
Result: **FAILED BEFORE LK MENU — logo loop; after-store probe never executed**

## Observation

- Only POCO logo.
- No LK menu.
- Repeated logo/reboot loop.
- Manual fastboot used to recover.
- No Volume Up test was possible.

## Offline verification before flashing

Two inline clear copies in the final XNU were checked:

```text
copy 1:
  0x73855c0  str w8, [x20]      ; first scalar store
  0x73855d8  bl  probe_reset

copy 2:
  0x7385cf8  str w8, [x23]      ; first scalar store
  0x7385d10  bl  probe_reset
```

No pre-store reset call remains. The old 0012 pre-store probe is absent.

## Candidate

```text
IMG     e5b238800f162b99d209ad1d06f2bf7ba75a400aab736a909f1a0c6146a7fd6e
LK      f7ed80e7dc55ed69a1988b5afa11546c55398a7fe25aaca22e9e365d90055ac5
XNU     a227e068a839f676c7beb6ede2554b2afcef43f8d91fde032db31dedb1b4dfcd
RAMDISK ea604e0c80eb142d7456d787a1fc92795dda33a203fcb4e11ef5a02f56685303
```

## pstore

Unchanged:

```text
5512 B
sha256 62e63d2e236350578ae28a5d087cbd12196688e0e1676085564138047e0b1118
```

No after-store probe record can exist because XNU never ran.

## Meaning

This is another pre-LK logo loop, not evidence about scalar first-store
continuation. The question remains unanswered on hardware.

## Recovery

```text
slot=_b
boot_completed=1
boot_b=9138b74ebebf5286396ef4670d19e7b34da838b68d4ef47fe1fdc7d9a29a76b7
boot_a=b892a582891c15138e5e65a4d1508deaf8a422cfe86f281f0b7ac19874404829
pstore pmsg 5512 B
sha256 62e63d2e236350578ae28a5d087cbd12196688e0e1676085564138047e0b1118
```

No slot switch, AVB/vbmeta change, other partition write, retry.
