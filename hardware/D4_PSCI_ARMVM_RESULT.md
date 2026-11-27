# D4-PSCI-ARMVM-R1 real-device result

Date: 2026-11-27
Result: **PASS — arm_vm_init returned; PSCI reset after it**

## Observation

- LK menu appeared.
- Last Stage: **19**.
- Volume Up pressed once.
- Device rebooted automatically about **5–6 seconds** later.
- Fastboot entered; no second experiment boot.

## Meaning

Probe is placed immediately after:

```text
arm_vm_init(xmaxmem, args);
yukino_psci_probe_reset();   // 6 s
```

The active 6 s PSCI reset proves:

```text
arm_vm_init returned normally
```

This includes the already-proven MMU/TLB switch and pmap_bootstrap, and extends
the real-device execution boundary to the end of arm_vm_init.

## Candidate

```text
IMG     de3cc34d21d4f29ee6891e85ccecc1e86a0b33e403c63de5ae04f8291db0614f
LK      2b4bf58159381d6bec1e948eb85536317901ab6a3831af280f4efa5929501445
XNU     05ea1e4a9cbcd50f0519d40acecad9299cc73bb047342f6cecd096578858adf1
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
