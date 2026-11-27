# D4-KFIX-PREPE-R1 real-device result

Date: 2026-11-27
Result: **NO RESET — no-op kprintf fix plus pre-PE probe still did not reach probe**

## Observation

- LK menu appeared.
- Last Stage: **19**.
- No new text.
- No automatic 6 s reset.
- Manual fastboot required.

## Meaning

Both configurations failed:

```text
no-op kprintf + probe after PE_create_console
no-op kprintf + probe immediately before PE_create_console
```

Therefore the no-op kprintf fix alone did not remove the stop, and the stop is
still before the pre-PE probe:

```text
STARTUP_SUB_KPRINTF init return
→ some path before PE_create_console
→ pre-PE probe
```

The next work must verify, from the actual built machine code, that the no-op
PE_kputc is really selected on CHOPIN, and inspect every call between
`kernel_startup_initialize_upto(STARTUP_SUB_KPRINTF)` and
`PE_create_console()` (including console/serial mode selection, boot-arg
parsing and any output path).

No further probe move should be attempted until that interval is source/machine
code audited.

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
