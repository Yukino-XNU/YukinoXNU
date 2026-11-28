# D4-LKHANDOFF-R1 real-device result

Date: 2026-11-28
Result: **FAILED BEFORE LK MENU — POCO logo loop; D0/D1 never emitted**

## Observation

- Only POCO logo.
- No LK menu.
- Repeated logo/reboot loop.
- Manual fastboot used to recover.
- No Volume Up observation possible.

## Menu-framebuffer-null control flow (offline)

In `lk_xnu_enter()`:

```c
if (lk_pmsg_diag_ready()) {
    const struct lk_framebuffer *mfb = lk_xnu_menu_framebuffer();
    if (!mfb) goto handoff_log_done;
    ... emit D0 and D1 ...
}
handoff_log_done:
lk_puts("YukinoXNU: entering XNU\n");
lk_xnu_jump(...);
```

If `mfb == NULL`, both D0 and D1 are skipped, no reset is introduced, and
the original jump path continues. This path was not reached on hardware
because the menu never appeared.

## Candidate

```text
IMG     0a7b320fa23b3a06d00c3e946139e8b75d22c03b3af690d6876134b8e8a78a2e
LK      4a7a535b019ca47c3b558a9fe7195b3edeb9242644d773c89626cbcce5a09278
XNU     b41bd8afba7af9c5ccf8baaae81365372f7a6a73facef9096c25c63de8f75ba7
RAMDISK ea604e0c80eb142d7456d787a1fc92795dda33a203fcb4e11ef5a02f56685303
```

## pstore

Baseline read before test failed (62-byte adb/error payload), so the baseline
bytes are unknown. After restore, pmsg remained:

```text
5512 B
sha256 62e63d2e236350578ae28a5d087cbd12196688e0e1676085564138047e0b1118
```

This is unchanged from the preceding baseline sample; no D0/D1 record exists
for this run because XNU and the LK pre-jump path never executed.

## Recovery

```text
slot=_b
boot_completed=1
boot_b=9138b74ebebf5286396ef4670d19e7b34da838b68d4ef47fe1fdc7d9a29a76b7
boot_a=b892a582891c15138e5e65a4d1508deaf8a422cfe86f281f0b7ac19874404829
pstore pmsg 5512 B
sha256 62e63d2e236350578ae28a5d087cbd12196688e0e1676085564138047e0b1118
```

No slot switch, AVB/vbmeta change, other partition write, retry.
