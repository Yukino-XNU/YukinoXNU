# D4-PREMAP2-R1 real-device result

Date: 2026-11-28
Result: **PASS — probe before ml_io_map_unmappable executed after removing BRINGUP kprintf**

## Observation

- LK menu appeared.
- Last Stage: **19**.
- No new text or screen change.
- About **6 seconds** after Volume Up the device reset.
- Fastboot entered with Volume Down held; no second experiment boot.

## Meaning

Direct contrast with D4-PREMAP-R1:

```text
same probe immediately before ml_io_map_unmappable
BRINGUP kprintf present -> FAIL
BRINGUP kprintf removed -> PASS
```

The `initialize_screen: b=...` pre-mapping kprintf was the blocker at this
position. The probe is now proven to execute before `ml_io_map_unmappable`.

This does not yet prove mapping succeeds.

## Candidate

```text
IMG     c28361c80934c7c9a1261f6c3ff0b8945db8cd8e17ed3a6726228624233dac42
LK      ec018d0f450c3092ffb26338444f5dea86caf40870d85b94133658c647b44bab
XNU     caad10074fe6a8e163b970e811ed2e08e4adc5271fcbcfd69d2c60d8af53aa36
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
