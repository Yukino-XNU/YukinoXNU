# D4-PE1FIX-R1 real-device result

Date: 2026-11-28
Result: **NO RESET — pre-mapping kprintf removal did not fix first initialize_screen**

## Observation

- LK menu appeared.
- Last Stage: **19**.
- No new text or screen change.
- No automatic 6 s reset.
- Manual fastboot required.

## Localization

Baseline `D4-NOSERIAL-PASS` reaches a probe before `PE_create_console`.

Tested so far:

```text
probe before PE                           PASS
probe after first initialize_screen       FAIL
remove pre-mapping kprintf + same probe   FAIL
```

Therefore the first `initialize_screen` still does not return, and the removed
BRINGUP kprintf was not the blocker.

Stop is inside:

```text
PE_initialize_console(..., kPETextMode)
  -> initialize_screen(&PE_state.video, kPETextMode)
```

likely at mapping or `vc_initialize`; the second `initialize_screen(NULL,
kPEAcquireScreen)` and `gc_enable` are not reached.

## Candidate

```text
IMG     d6d4fac0fe744695453cbdff214ee76a3b1ce324ae8131469637e8a11fb5b673
LK      80b06d2e148cf85fd3dc376850b6ac8ea4a93fac25c2964e60c30994bc057be3
XNU     120d292076caaaf941835d99e6423aa4afbe7591f0e1d4e4b97af5cfb0318c19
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
