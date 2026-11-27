# D4-PSCI-PE-R1 real-device result

Date: 2026-11-27
Result: **NO RESET — stop after arm_vm_init, before PE_create_console return**

## Observation

- LK menu appeared.
- Last Stage: **19**.
- Volume Up pressed.
- No new kernel text appeared.
- No automatic reboot within the observation window.
- Device remained at Stage 19 and had to be manually moved to fastboot.

## Meaning

Previous probe proved `arm_vm_init` returned. This probe was placed after
`PE_create_console()`, and it did not fire. Therefore the stop lies somewhere in:

```text
arm_vm_init return
→ PE_consistent_debug_inherit
→ serial_init
→ kernel_startup_initialize_upto / kprintf
→ PE_create_console
→ probe
```

It is not yet proven to be inside `PE_create_console`; the next probe must
bisect this interval (e.g. after `PE_consistent_debug_inherit` or after
`serial_init`, before PE).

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
