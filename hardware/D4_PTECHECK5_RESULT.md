# D4-PTECHECK5-R1 real-device result

Date: 2026-11-28
Result: **FAILED BEFORE LK MENU — logo boot loop; no PTE result**

## Observation

- No LK menu.
- POCO logo only.
- Repeated reboot/logo loop.
- Manual fastboot used to recover.

The PTE precheck did not execute because LK/XNU never reached the menu/probe.
This is not evidence about PTE state or delay branches.

## Candidate

```text
IMG     2918d84ba6a0d660c8bb2a9d7c596eede3069fff9b7d974b9aede92dab06f9c5
LK      01e74381538c02a24c887e0891b084f2f1d71b7acdee7a5a5c60e33545660d5d
XNU     1bfa0acab09ea5c030a28d416b1e2ed7fc7fc9f4b56e452cfe85984765f8107d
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
