# D4-NOSERIAL-R1 real-device result

Date: 2026-11-28
Result: **PASS — removing device `serial=3` lets the pre-PE probe execute**

## Observation

- LK menu appeared.
- Last Stage: **19**.
- No new text.
- About **6 seconds** after Volume Up the device reset.
- Fastboot entered with Volume Down held; no second experiment boot.

## Meaning

Candidate bootargs:

```text
-v debug=0x8 keepsyms=1 -noprogress cpus=1 yukino-irq-test=1
rd=md0 yukino-test-init=1 yukino-no-rtc=1
```

No `serial=3`.

The only functional change versus D4-NOKLOG was removal of device `serial=3`.
That removes the early serial-mode branch and its second kprintf path, allowing
execution to reach the probe immediately before `PE_create_console()`.

This confirms the early blocking path was:

```text
serial=3
-> PE_parse_boot_argn("serial")
-> kprintf("Serial mode specified: ...")
-> early os_log_with_args
```

It was not PE, framebuffer, vc_initialize, pmap or PSCI.

## Candidate

```text
IMG     fca02d2bfcbd41df311d50b8a63627380945e2c8d3ff3531feab2ef10f5aebda
LK      1232d512d8294e69eaf04fa026e5bb10f3aea593dd2717777311dd0743c4126a
XNU     042dcb0065b4570f0f7b1ffb34a72b33fcf1bf78c55e3171b783c8d144de9b12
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
