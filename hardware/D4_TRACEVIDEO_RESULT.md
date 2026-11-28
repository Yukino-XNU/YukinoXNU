# D4-TRACEVIDEO-R1 real-device result

Date: 2026-11-28
Result: **0x12 captured; Boot_Video values visible**

## Candidate

```text
IMG     ae1a1ec38c177cfc5bce5d5eb493054ac645ac0cf7497f24f454153df636e426
LK      3c5d6fe83c095497e413b1699fe573d3ce7aca325304bb3d18c7776c9329b620
XNU     f9727f0c6a5772e1321d172793779ebf0e9632d58cb7b2bb3b279b6b0889df93
RAMDISK ea604e0c80eb142d7456d787a1fc92795dda33a203fcb4e11ef5a02f56685303
```

## Observation

- LK menu appeared normally.
- One Volume Up press.
- Visible sequence:

```text
stage=11
stage=12
A=0000000078e0c000
B=000000000001100
C=0000043800000960
stage=30
stage=19
```

Then about 6 s later, automatic reset.
User reported slight screen artifacts while the trace text was visible.

## Decode

```text
A = 0x0000000078E0C000   Video.v_baseAddr
B = 0x0000000000001100   Video.v_rowBytes = 4352
C = 0x0000043800000960
    width  = C >> 32   = 0x438  = 1080
    height = C & 0xffffffff = 0x960 = 2400
```

All digits are as visible; no historical substitution.

## After 0x12

- 0x30 observed.
- 0x19 observed.
- Automatic reset occurred.
- Stage-42 A/B/C are not attributed to 0x12.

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
