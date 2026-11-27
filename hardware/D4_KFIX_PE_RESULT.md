# D4-KFIX-PE-R1 real-device result

Date: 2026-11-27
Result: **NO RESET — early kprintf no-op fix alone did not restore PE_create_console**

## Observation

- LK menu appeared.
- Last Stage: **19**.
- No new kernel text.
- No automatic 6 s reset.
- Device remained at Stage 19; manual fastboot.

## Fix tried

- `serial_init()` false → `PE_kputc` set to no-op, avoiding uninitialized video console.
- `PE_create_console()` calls `PE_enable_kprintf_console()` after native screen init.
- Probe placed after `PE_create_console()` return.

QEMU HVC validation passed 6.35 s, but CHOPIN real device did not reach the probe.

## Conclusion

The early uninitialized-console hypothesis was insufficient. The stop is still in:

```text
STARTUP_SUB_KPRINTF init
→ first/early kprintf path
→ PE_create_console
→ probe
```

No conclusion yet whether `PE_create_console` is entered and hangs, or whether another
call before PE stops. Next probe must be placed **after the early kprintf/no-op path and
immediately before `PE_create_console()`** with this same fix enabled.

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
