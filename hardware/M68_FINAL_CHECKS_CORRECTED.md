# M68 final checks — corrected PTE analysis

Date: 2026-11-27
Decision basis: QEMU/GDB only; real MTK behavior not validated.

## 1. TCR correction

```text
TCR_EL1 = 0x226511a511
TG0[15:14] = 0b10 -> 16 KiB
TG1[31:30] = 0b01 -> 16 KiB
T0SZ = 17, T1SZ = 17
```

Both TTBR0 and TTBR1 use 16 KiB granules. The earlier TTBR1-as-4K walk was
wrong and is withdrawn.

## 2. LK mapping

At E, TTBR0 16K walk to framebuffer VA 0x453ec000:

```text
L2 entry @ 0x4b114110 = 0x60000044000605
```

Decode:

- valid block descriptor;
- 32 MiB block;
- PA base 0x44000000;
- offset 0x013ec000 -> PA 0x453ec000;
- AttrIndx = 1 -> MAIR byte 1 = 0x44 = Normal non-cacheable;
- SH = 2 (outer shareable);
- AP = 0 (EL1 RW);
- AF = 1.

So the marker mapping is Normal-NC identity coverage of the framebuffer.
`dc civac` is architecturally permitted on Normal memory; on Normal-NC it is
effectively not required for visibility, and `dsb` is the ordering primitive.
Calling it "always a no-op" would be too strong; it is safe here but not the
visibility mechanism.

## 3. XNU native VC mapping

At `PE_create_console` after `initialize_screen`:

```text
PE_state.video.v_baseAddr = 0x00000000453ec000
TTBR0_EL1 = 0x4bbfc000  (16K)
TTBR1_EL1 = 0x4bc00000  (16K)
SCTLR_EL1 = 0x3454593d
MAIR_EL1  = 0x0c08044f00bb44ff
```

The framebuffer base remains the physical 0x453ec000; no distinct XNU high VA
for the framebuffer was exposed by `PE_state`. A 32 MiB TTBR1 table dump was
scanned for the framebuffer PA with the 16K mask and no independent PTE was
found in the captured window.

Conclusion for the captured QEMU path: markers are written through the LK
Normal-NC block mapping before native VC state is established; no concurrent
second alias was observed. This does **not** prove the real MTK TLB/cache
behavior, and the full post-VC lifecycle still needs real-device observation.

## 4. dc civac / dsb

- `dc civac` on the LK Normal-NC mapping is allowed; it does not introduce the
  M65-style full-frame Normal-WB clean.
- `dsb sy` is required and sufficient for ordering on the Normal-NC path.
- On real MTK hardware, cacheability/TLB behavior must be confirmed; QEMU TCG
  does not model it.

## 5. M67 SHA correspondence

| build | kernel | payload | LK | image |
|---|---|---|---|---|
| M67 initial, no D/E | `8ce48ea2...` | `7947b663...` | `3d05c89c...` | `48e66f73...` |
| M67 final E, no D | `c3e7081a...` | `c932fb99...` | `183d5197...` | `b8badfe3...` |
| M68 D+E | `6167963b...` | `827b7013...` | `46550474...` | `84c2fffc...` |

These are different historical builds; M68 is the only D+E candidate.

## 6. GitHub

Windows Git push complete:

```text
commit c1b81213a50ab858d2658e6767b176750702a596
branch m68-marker-strip
tag M68-OFFLINE-PASS
```

Local/remote branch and tag verified identical. Bundle:
`source-archive/m67-r0-M68-OFFLINE-PASS.bundle`.

## 7. Decision

QEMU-side A/B/C/D/E marker and mapping checks pass for the captured path, with
the explicit limitation that real MTK cache/TLB behavior is unverified.
M68 final authorization request is submitted; no image rebuild.
