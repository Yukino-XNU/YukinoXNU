# M68-R1 boot regression root cause and minimal recovery

Date: 2026-11-27
Status: offline candidate built; no real-device flash

## 1. Evidence

M68 real device: only LOGO, infinite reboot, no LK menu.

Pre-menu function comparison M65 (known 0x30) vs M68:

| function | M65 | M68 | R1 |
|---|---:|---:|---:|
| `lk_main` | 0xe4 | 0xe4 | 0xe4 |
| `main_continue` | 0x1414 | 0x1414 | 0x1414 |
| `lk_simplefb_bind` | 0x24c | **0x2dc** | 0x258 |
| `xnu_early_trace` | 0x2ec | 0x384 | 0x384 |

`lk_main` and `main_continue` are byte-for-byte instruction-equivalent. The
only pre-menu behavioral change in M68 is the added strip write inside
`lk_simplefb_bind`:

```c
for (y = 0; y < fb->height; ++y)
    fill_pixels(mapping + y*stride + x, 32*bytes, ...);
```

This executes before LK menu and before any proven display write path. M65 did
not write the framebuffer in bind. M68's logo loop is therefore attributed to
the bind-time strip initialization, not to XNU D/E markers (which run after the
menu).

Android Boot Image header (M65 vs M68) is identical except kernel_size; page
size, load addresses, ramdisk, tags, DTB, header version all match. LK ARM64
Image header is byte-identical. BSS/stack addresses are unchanged. So image
packing is not the regression.

## 2. Minimal recovery

M68-R1 removes the bind-time strip write and moves marker-area clearing into
`xnu_trace_marker()` at the first marker (after LK menu/XNU handoff). The
32px text reservation is retained. No XNU changes, no new features.

R1 bind size returns near M65 (0x258), and no framebuffer write occurs before
menu.

## 3. Offline verification

QEMU max full regression passed; QEMU A-E capture (E boundary) all 1024 px.

Candidate:

```text
IMG    40043fab9c14fad0f7256fb825b1daa92f178c32f1935c0f922c918d27b0a905
LK     5f2cec6bba0b73857fb79809ec099e0b8f965ac2d2f2d1868d308fedd7da3c81
FREEZE 7e47cd20e9d5e23494ce25efd197f37925ede51e2ca29270533ecf82e9f2d0a2
```

## 4. M68 SHA correspondence

| build | kernel | payload | LK | image |
|---|---|---|---|---|
| M67 initial no D/E | `8ce48ea2...` | `7947b663...` | `3d05c89c...` | `48e66f73...` |
| M67 final E no D | `c3e7081a...` | `c932fb99...` | `183d5197...` | `b8badfe3...` |
| M68 D+E | `6167963b...` | `827b7013...` | `46550474...` | `84c2fffc...` |
| M68-R1 recovery | same XNU | same XNU | `5f2cec6b...` | `40043fab...` |

M68-R1 uses the same XNU D/E payload; only LK bind initialization changed.

## 5. GitHub

M68 FAILED result and R1 source committed:

- branch `m68-r1-recovery`
- tag `M68-R1-OFFLINE`
- commit `363f1e05d38fd3c75e963fd3d97f7b2fcc88ccfb`
- remote branch/tag verified identical

M68-OFFLINE-PASS history remains unchanged on `m68-marker-strip`.
