# D4-NATIVEVC-R1 real-device result

Date: 2026-11-28
Result: **FAIL — Stage 19, no Darwin text, no Native VC handover**

## Observation

- LK menu appeared.
- Volume Up accepted.
- Last Stage: **19**.
- No new text, no screen clear/flicker observed.
- No automatic reboot.
- Manual fastboot required.

Native VC did not take over the physical screen; no Darwin boot text appeared.
This is a functional failure, independent of any PSCI probe.

## Candidate

```text
IMG     84ed749131265de6dff3730594a4c254c04e291c635adfe688bd3eba09847ba0
LK      196cd00e8df58b7b8bb80ec2293d1274ede1077e3319735fb862d0073b734acb
XNU     7708fd0df73030a4f580fab0d37ce83f47d050cc21789a69738dbdd2fd3d32af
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
