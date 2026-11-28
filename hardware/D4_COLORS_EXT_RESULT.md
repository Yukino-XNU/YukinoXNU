# D4-COLORS-EXT-R1 real-device result

Date: 2026-11-28
Result: **GARBLED SCREEN BEFORE LK MENU — external gzip image accepted but display corrupted**

## Observation

- No LK menu visible.
- Physical screen became dark with green/dotted noise and horizontal streaking.
- No readable text and no normal POCO logo loop.
- Photo evidence: `evidence/chopin-d4-colors-ext-real-2026-11-28/screen-garbled.jpg`
  - sha256 `99fd477094dac80de0519b718fb2f837816acff3f04f39385dd06ae17375b8ec`
- Manual fastboot used to recover.

## Meaning

The boot image was accepted by the bootloader (unlike the previous logo-only
bootloop), but the decompressed LK / early display did not produce a usable
menu. Since the embedded gzip decompresses to a byte-identical LK on the host,
the remaining difference is the bootloader's compressed-stream handling or
early decompression/relocation result on device.

This is a distinct failure mode from the Python-gzip candidates.

## Candidate

```text
IMG     b6fc97c2573de65d455088d2abd7c042eaf43f524614b23f0cd49a35a30cc3f6
LK      7248575d544a7e5c0ace666995d258f1fc45a4b68b33eec8c4e8e894b6570c33
XNU     fde00c4768c0ac8e5d63a0d45e40a627c77efc7f15d1f34ebc85232fc67c78ee
RAMDISK ea604e0c80eb142d7456d787a1fc92795dda33a203fcb4e11ef5a02f56685303
```

## Recovery

```text
slot=_b
boot_completed=1
boot_b=9138b74ebebf5286396ef4670d19e7b34da838b68d4ef47fe1fdc7d9a29a76b7
boot_a=b892a582891c15138e5e65a4d1508deaf8a422cfe86f281f0b7ac19874404829
pstore total 0
```

No slot switch, AVB/vbmeta change, other partition write, retry.
