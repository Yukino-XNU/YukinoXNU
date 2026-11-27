# D4-PSCI-SERIAL-R1 real-device result

Date: 2026-11-27
Result: **PASS — serial_init returned; PSCI reset after it**

## Observation

- LK menu appeared.
- Last Stage: **19**.
- No new kernel text appeared after Volume Up.
- About **6 seconds** later, active PSCI reset occurred.
- Fastboot entered with Volume Down held; no second experiment boot.

## Meaning

Probe is immediately after:

```text
const unsigned int serial_exists = serial_init();
yukino_psci_probe_reset();   // 6 s
```

The active 6 s reset proves `serial_init()` returned on CHOPIN.

Combined with previous passes:

```text
arm_vm_init returned
serial_init returned
```

The failed `PE_create_console` probe places the stop between serial_init
return and PE_create_console return:

```text
serial_init return
→ kernel_startup_initialize_upto / kprintf
→ PE_create_console
→ probe
```

It is not yet proven to be inside PE; next probe should bisect at
`kernel_startup_initialize_upto(STARTUP_SUB_KPRINTF)` return or immediately
before `PE_create_console()`.

## Candidate

```text
IMG     5a11719d0e6237e73dca4a6115026c458af14953e1da1b084b0f6dd73ae17552
LK      2091ca21bc95d538179b038e628874ca5f8e643fe24098b446e7b533f6c2f707
XNU     5cf680f8b217fdb86de68d0fe7efe25f06b030b9ea2f13a6cda87f7cc0a10d14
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
