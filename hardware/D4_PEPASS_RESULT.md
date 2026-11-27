# D4-PEPASS-R1 real-device result

Date: 2026-11-28
Result: **NO RESET — PE_create_console does not return**

## Observation

- LK menu appeared.
- Last Stage: **19**.
- No new text.
- No automatic 6 s reset.
- Manual fastboot required.

## Baseline

`D4-NOSERIAL-PASS` proved the same path reaches a probe **immediately before**
`PE_create_console()`.

This candidate keeps:

- first diagnostic kprintf removed
- device bootargs without `serial=3`
- the same XNU kernel

and only moves the probe to immediately after `PE_create_console()`.

No reset therefore localizes the stop inside `PE_create_console()`.

## Candidate

```text
IMG     04b28605fa218c5e6e688065e928aa2cd04e015f231b1ab2884cfd2a78032db4
LK      50eab388b75c7e10efb06a394daf7fb3991ff98857632228b3e8e0b56430e6b1
XNU     7ce00bb5ee8ada6a9f11d5b11cb253d045d0308910c8ab56c544f995088614cd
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
