# D4-PSCI-KPRINTF-R1 real-device result

Date: 2026-11-27
Result: **PASS — STARTUP_SUB_KPRINTF initialization returned; reset before first kprintf**

## Observation

- LK menu appeared.
- Last Stage: **19**.
- No new kernel text appeared.
- About **6 seconds** after Volume Up, active PSCI reset.
- Fastboot entered with Volume Down held; no second experiment boot.

## Meaning

Probe is immediately after:

```text
kernel_startup_initialize_upto(STARTUP_SUB_KPRINTF);
yukino_psci_probe_reset();   // 6 s
kprintf("kprintf initialized\n");
```

The 6 s active reset proves the STARTUP_SUB_KPRINTF initialization completed and
returned on CHOPIN.

Previous confirmed points:

```text
arm_vm_init returned
serial_init returned
STARTUP_SUB_KPRINTF initialization returned
```

Combined with the earlier failed probe after `PE_create_console()`, the stop is
now between this point and `PE_create_console` return:

```text
before first kprintf
→ kprintf output path
→ PE_create_console
→ probe
```

The next single probe should cross the first kprintf output and sit immediately
before `PE_create_console()`.

## Candidate

```text
IMG     ee2befe97c513bebf9fe0bfd3215500e486bf076b74a415c042c281347ba30f5
LK      e7d6d5646ededc808ff259765a3a6338134a2759f813e98746af825fa3b96290
XNU     0400af8cbbd90cb2d58b1d87f2576eed8fe497959bff6cf39ad153a8740b2927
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
