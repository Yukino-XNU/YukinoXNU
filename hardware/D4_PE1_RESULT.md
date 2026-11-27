# D4-PE1-R1 real-device result

Date: 2026-11-28
Result: **NO RESET — first initialize_screen does not return**

## Observation

- LK menu appeared.
- Last Stage: **19**.
- No new text.
- No automatic 6 s reset.
- Manual fastboot required.

## Localization

Baseline `D4-NOSERIAL-PASS` reaches a probe immediately before
`PE_create_console()`.

This candidate holds everything else constant and places the probe after:

```text
PE_initialize_console(&PE_state.video, kPETextMode);
yukino_psci_probe_reset();
```

No reset therefore places the stop inside the **first** `initialize_screen`,
called by `PE_initialize_console(..., kPETextMode)`.

The second `initialize_screen(NULL, kPEAcquireScreen)` and `gc_enable` are not
reached.

## Candidate

```text
IMG     8fe139f26c0e1e4fef6a946579613cb2c079dbcfbeb2de3e8611f240bf953f90
LK      8273ec857061da9fb0c2274c49ae9c575b7feaf6df84f0bd85ff207ac69017c2
XNU     912e0f944d2e9c4d6ff06d2b24a7e5b66a629566a7b843fd2cd28ef1ee7f55db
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
