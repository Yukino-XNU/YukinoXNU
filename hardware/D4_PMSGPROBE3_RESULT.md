# D4-PMSGPROBE3-R1 real-device result

Date: 2026-11-28
Result: **NOT CONFIRMED — reset at ~6 s, no D4P1 record read back**

## Candidate

```text
IMG     e1985d621dc6fca6afd626755740697784c729c7fd1103424e7bf88b5c6ef709
LK      f44378c5f48190f357dd6eb9dec63e656fdce9c958f9da7255b26caa0fb79e57
XNU     ad53b64b387b1379d2715d6090e83fad59efa17bd59a8e57653b711c97cc5ab5
RAMDISK ea604e0c80eb142d7456d787a1fc92795dda33a203fcb4e11ef5a02f56685303
```

## Observation

- LK menu appeared.
- One Volume Up press.
- About 6 s later the device actively reset.
- Last visible stage: 19.
- Manual fastboot used to recover.
- No D4P1 record was found in the post-restore pmsg image.

## pstore evidence

Raw pmsg-ramoops-0 after restore:

```text
5512 B
sha256 62e63d2e236350578ae28a5d087cbd12196688e0e1676085564138047e0b1118
```

`pmsg_parse76.py` lookup:

```text
session == 0x44345031   -> 0
build   == D4PMSG01     -> 0
```

No CRC-valid D4P1 record.

## Meaning

The probe reset confirms arrival at the guarded pre-store location, but this run
does **not** prove that `yukino_pmsg_mark()` wrote a record. The writer can return
early (missing DT node, bad DBGC header, invalid ring, insufficient space, or
`phystokv` failure) and the reset still executes.

Baseline pstore before the test could not be read as bytes; no pre-existing D4P1
marker was present.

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
