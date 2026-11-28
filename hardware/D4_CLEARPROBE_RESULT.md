# D4-CLEARPROBE-R1 real-device result

Date: 2026-11-28
Result: **PROBE HIT — active reset ~6 s after Volume Up; no garbled framebuffer**

## Observation

- LK menu appeared normally.
- One Volume Up press.
- About **6 seconds** later the device actively reset.
- No garbled/point-noise screen was observed.
- Last visible stage: **19**.
- Fastboot reached; Android restored afterwards.

## Meaning

This is the first direct CHOPIN evidence that execution reaches a Native VC
`vc_clear_screen` inline copy immediately before its first framebuffer store.

It confirms only:

```text
diagnostic candidate reached at least one Native VC clear-screen
first-store frontier
```

It does **not** confirm:

- which of the two inline clear copies was hit;
- the target physical address;
- whether the early-L3 reuse branch or the legacy mapping branch was used;
- that the first store would succeed;
- that the subsequent garble/VC text path is healthy.

The absence of garble is consistent with the reset suppressing the first clear
store.

## Candidate

```text
IMG     06d3a83a601858cbc8e153b75bce16987f193fbd76b14076c525eed94a1dd6e5
LK      89c21cc7239c2fa86765073eb76f57240ed0c4440f37bcb5636e4d659ffc7d20
XNU     b41bd8afba7af9c5ccf8baaae81365372f7a6a73facef9096c25c63de8f75ba7
RAMDISK ea604e0c80eb142d7456d787a1fc92795dda33a203fcb4e11ef5a02f56685303
```

## Recovery

```text
slot=_b
boot_completed=1
boot_b=9138b74ebebf5286396ef4670d19e7b34da838b68d4ef47fe1fdc7d9a29a76b7
boot_a=b892a582891c15138e5e65a4d1508deaf8a422cfe86f281f0b7ac19874404829
pstore pmsg=5512 B
sha256=619f4215c9bdad014ce7c6062d2d9cade83e3eebb4ec83208c7392453202da49
```

No slot switch, AVB/vbmeta change, other partition write, retry.
