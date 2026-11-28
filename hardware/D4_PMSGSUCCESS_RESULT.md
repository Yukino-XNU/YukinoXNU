# D4-PMSGSUCCESS-R1 real-device result

Date: 2026-11-28
Result: **FAILED BEFORE LK MENU — logo loop; D4P2 branch never executed**

## Observation

- Only POCO logo.
- No LK menu.
- Repeated logo/reboot loop.
- Manual fastboot used to recover.
- No Volume Up was effective because the LK menu never appeared.

## Candidate

```text
IMG     49bb7e2de8a1fb2b7a629303f0cb8bc0e9f10ca59083545852613b776ca0ff0e
LK      db209b9e8314f5a9bed735a05b06dc07acc90b63741f4a643e4f4b7ad08844a5
XNU     a2b7118083aeaeb6f972019cfe007812fdadb2789fd55e8944f0b6a4c7e65e43
RAMDISK ea604e0c80eb142d7456d787a1fc92795dda33a203fcb4e11ef5a02f56685303
```

## pstore

Baseline before test:

```text
5512 B
sha256 62e63d2e236350578ae28a5d087cbd12196688e0e1676085564138047e0b1118
```

After restore, pmsg unchanged:

```text
5512 B
sha256 62e63d2e236350578ae28a5d087cbd12196688e0e1676085564138047e0b1118
```

No D4P2 record can exist for this run because XNU never executed.

## Meaning

This is a pre-LK boot regression, not a D4P2 success/failure branch result.
It provides no evidence about PMSG writer success or rejection.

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
