# D4-POSTMAP-R1 real-device result

Date: 2026-11-28
Result: **NO RESET — ml_io_map_unmappable does not return**

## Observation

- LK menu appeared.
- Last Stage: **19**.
- No new text.
- No automatic 6 s reset.
- Manual fastboot required.

## Localization

Direct contrast with `D4-PREMAP2-PASS`:

```text
probe immediately before ml_io_map_unmappable   PASS
probe immediately after  ml_io_map_unmappable   FAIL
```

Therefore the mapping call does not return:

```text
io_map()
  -> pmap_map_bd_with_options()
```

The next stop is inside the framebuffer mapping path, not after it.

## Candidate

```text
IMG     4fde7fb3d9edae1677a42eddb7e1033d4516cebe0cf2538be94ee68de75d0bd5
LK      a829a44bdc624aae1cfc819cefcc70f2a8cbb7402b0de3ed3c27be10796d15a8
XNU     17d8104a58b8635fe155fbb521f46a8b45c239cceb15006541efa450d467c6c1
RAMDISK ea604e0c80eb142d7456d787a1fc92795dda33a203fcb4e11ef5a02f56685303
```

## Recovery

```text
slot=_b
boot_completed=1
boot_b=9138b74ebebf5286396ef4670d19e7b34da838b68d4ef47fe1fdc7d9a29a76b7
boot_a=b892a582891c15138e5e65a4d1508deaf8a422cfe86f281f0b7ac19874404829
pstore pmsg=5512 B
sha256=d8772c68829c1157311df191d72bc2ef6c78450fdbbb9641f1fca938042f99ee
```

No slot switch, AVB/vbmeta change, other partition write, retry.
