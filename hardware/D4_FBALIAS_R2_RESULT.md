# D4-FBALIAS-R2 real-device result

Date: 2026-11-28
Result: **SCREEN TAKEOVER — LK menu replaced by black screen; no Darwin text**

## Observation

- LK menu appeared.
- One Volume Up press.
- LK menu disappeared and the physical screen went black.
- Photo evidence: `evidence/chopin-d4-fbalias-real-2026-11-28/screen-black.jpg`
  - sha256 `fe39f2ca437cfea2579908f4b9382814f34f5621588c0f91f0382c48610d85b4`
- No Darwin text, no visible stage output.
- No automatic reboot observed before manual fastboot.

## Meaning

This is the first CHOPIN run where the physical panel changed from the LK menu to
a black XNU-owned screen, so the inherited framebuffer alias reached the display
path. It is not a full Native VC success: Darwin text did not appear.

Remaining suspects:

1. `vc_initialize` clears the framebuffer but does not draw through the new VA;
2. console output path still disabled after `PE_initialize_console`;
3. backlight/DSI panel state persists but no scanout update;
4. cache/WCOMB visibility of CPU writes.

## Candidate

```text
IMG     cdc98b9a8a5477564f3d95a58d64319d9afe2ee368fe184da13f63b3b161d058
LK      8bd03ba1f5c085fed64a9405d67d614259ef0c049fdc903473403a6e0e55322e
XNU     a539e58ea9bdb83a41543533e34a2438906443e5f1d40514dcd8bc09de45d3f3
RAMDISK ea604e0c80eb142d7456d787a1fc92795dda33a203fcb4e11ef5a02f56685303
```

## Recovery

```text
slot=_b
boot_completed=1
boot_b=9138b74ebebf5286396ef4670d19e7b34da838b68d4ef47fe1fdc7d9a29a76b7
boot_a=b892a582891c15138e5e65a4d1508deaf8a422cfe86f281f0b7ac19874404829
pstore pmsg=5512 B
sha256=d816a22fa616913cee23dea7b38abe8f7ad262d80390331dbbc50aa1d910c984
```

No slot switch, AVB/vbmeta change, other partition write, retry.
