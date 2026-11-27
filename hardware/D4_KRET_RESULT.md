# D4-KRET-R1 real-device result

Date: 2026-11-28
Result: **NO RESET — first kprintf itself blocks before return**

## Observation

- LK menu appeared.
- Last Stage: **19**.
- No new text after Volume Up.
- No automatic 6 s reset.
- Manual fastboot required.

## Baseline isolation

Candidate is the clean `D4-PSCI-KPRINTF-PASS` source with **no** kprintf
no-op/guard/disable changes. Only the PSCI probe was moved to immediately after:

```c
kprintf("kprintf initialized\n");
yukino_psci_probe_reset();
```

## Evidence

- KPRINTF-PASS: probe **before** this kprintf -> reset PASS.
- KRET: probe immediately **after** this kprintf -> no reset.
- Therefore `kprintf("kprintf initialized\n")` does not return on CHOPIN.
- PE and framebuffer mapping are not reached; previous PE-internal hypotheses are withdrawn.

The blocking path is inside `kprintf`/`_doprnt_log`/`os_log_with_args` or its
selected `PE_kputc` sink. Existing attempted fixes (no-op sink, disabling
serial output, skipping only this call) were not validated in isolation and
must not be stacked further.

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
