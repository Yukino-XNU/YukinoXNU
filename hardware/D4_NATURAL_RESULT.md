# D4-NATURAL-R1 real-device result

Date: 2026-11-28
Result: **Text unreadable; ~0.5 s after Volume Up screen became garbled; no auto reset; manual recovery**

## Candidate

```text
IMG     2b5f9b5dc94051d993d509a47c9dcd8619dc206682fb60b3501963f624597ff7
LK      ce493fec5d5102a89fdb7df02419353264f5b232436080714b58a84343b1af90
XNU     175119324f829036f2225d7b3d44384b9ac703fbb9b50a18f329d09bce622c6d
RAMDISK ea604e0c80eb142d7456d787a1fc92795dda33a203fcb4e11ef5a02f56685303
```

## Observation

- LK menu appeared normally.
- One Volume Up press.
- About 0.5 s of code/画面变化 after the key.
- Then the screen became garbled.
- Too fast to read 0x11/0x12/A-B-C/0x30/0x19.
- No automatic reset.
- Device stopped; manual fastboot required.

No line of `iBoot version:` or other Native VC text was readable.

## Meaning

The 0012 reset was removed, so the old 6-second pre-store reset is absent.
This run did **not** produce a readable first text, and did not automatically
reset. The stopping point is unknown; it cannot be attributed to a successful
clear return, a failed clear, or a later VC path.

## Recovery

```text
slot=_b
boot_completed=1
boot_b=9138b74ebebf5286396ef4670d19e7b34da838b68d4ef47fe1fdc7d9a29a76b7
boot_a=b892a582891c15138e5e65a4d1508deaf8a422cfe86f281f0b7ac19874404829
pstore pmsg 6815 B
sha256 110652f0fae5487a8984542c0990bb95709c8dc352f89e8a6ba06f52c3cbf903
```

No slot switch, AVB/vbmeta change, other partition write, retry.
