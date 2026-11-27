# D4-NOFB-R1 real-device result

Date: 2026-11-28
Result: **NO RESET — removing pre-VC initialize_screen kprintf did not unblock PE**

## Observation

- LK menu appeared.
- Last Stage: **19**.
- No new text.
- No automatic 6 s reset.
- Manual fastboot required.

## Meaning

The removed kprintf:

```text
video_console.c:2876
initialize_screen: b=...
```

was not the blocking call. The stop is before or inside the remaining
`initialize_screen()` path, or in an earlier call between the proven
STARTUP_SUB_KPRINTF point and PE.

Next work must audit:

```text
ml_io_map_unmappable()
vc_initialize()
vc_progress / gc_ops / vc_acquire_delay
```

and not add further kprintf patches.

## Candidate

```text
IMG     e4061f8116947c039fd9fb2daeb75fe30910f122b9335df4993172f09810fa3d
LK      b4b15993b41c7dbc5ec5767c01524c46f52ec7ba7afca73f7f55fba46ccd2454
XNU     5499b7130b7889eaaa761c72f3abea197d2209167e18d27b13bb33f86da0eb29
RAMDISK ea604e0c80eb142d7456d787a1fc92795dda33a203fcb4e11ef5a02f56685303
```

## Recovery

```text
slot=_b
boot_completed=1
boot_b=9138b74ebebf5286396ef4670d19e7b34da838b68d4ef47fe1fdc7d9a29a76b7
boot_a=b892a582891c15138e5e65a4d1508deaf8a422cfe86f281f0b7ac19874404829
pstore pmsg=5512 B
sha256=37cc84e541e74e0e442613bbb9de0f1e82655b1b198e26d6a186084834ecca57
```

No slot switch, AVB/vbmeta change, other partition write, retry.
