# D4-PREMAP-R1 real-device result

Date: 2026-11-28
Result: **NO RESET — probe before ml_io_map_unmappable not reached**

## Observation

- LK menu appeared.
- Last Stage: **19**.
- No new text or screen change.
- No automatic 6 s reset.
- Manual fastboot required.

## Localization

Successful baseline `D4-NOSERIAL-PASS` reaches a probe before `PE_create_console`.

This candidate keeps the original `initialize_screen` BRINGUP kprintf and places
the probe immediately before:

```text
newVideoVirt = ml_io_map_unmappable(...)
```

No reset means the stop is before that call, despite the probe being already
inside the first `initialize_screen`.

Combined with earlier results:

```text
probe before PE                                      PASS
probe before ml_io_map_unmappable (kprintf present)  FAIL
probe after first initialize_screen (kprintf removed) FAIL
```

The likely path is:

```text
initialize_screen entry
→ pre-mapping BRINGUP kprintf (still blocks here)
```

If that kprintf is removed, the later mapping/VC path becomes the next stop.

## Candidate

```text
IMG     75cc1e8696bce02ad54313c8f107a9752cb5c92f5524586e53b4bd06d0693a31
LK      1e939df1b47721c16156aad558cfd97c50d802660f19ba674605312c77a522bf
XNU     cbb26cce825aa0db6859b6ab30d40e027066e2c23458b611ee2abd4b6fc0a10f
RAMDISK ea604e0c80eb142d7456d787a1fc92795dda33a203fcb4e11ef5a02f56685303
```

## Recovery

```text
slot=_b
boot_completed=1
boot_b=9138b74ebebf5286396ef4670d19e7b34da838b68d4ef47fe1fdc7d9a29a76b7
boot_a=b892a582891c15138e5e65a4d1508deaf8a422cfe86f281f0b7ac19874404829
pstore pmsg=5512 B
sha256=1e9f5b7747ea1088954c1fdc762a25deb7669270c23d6930467324a5789e6b92
```

No slot switch, AVB/vbmeta change, other partition write, retry.
