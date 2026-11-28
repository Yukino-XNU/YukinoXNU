# D4-CLEAREND-R1 real-device result

Date: 2026-11-28
Result: **0x12 captured; last readable stage 0x30; garble followed; automatic reset about 6 s after key; attribution undetermined**

## Candidate

```text
IMG     7ef9fad26f707fa68a544673d20f989743f6c6ba18fb5b062758513384a11dd1
LK      49ebca842d08f6b9758e82eae1180e4f521b79b7907e0117c5832972f633f554
XNU     efb6715161b911699dcf00890468a8a721fdac22455d530cd7e67101d2253274
RAMDISK ea604e0c80eb142d7456d787a1fc92795dda33a203fcb4e11ef5a02f56685303
```

## Observation

- LK menu appeared normally.
- One Volume Up press.
- 0x12 A/B/C captured:
  A=0x0000000078e0c000
  B=0x0000000000001100
  C=0x0000043800000960
- Last readable stage in the screenshot: **0x30**.
- 0x19 was not readable in the archived screenshot; it may be too fast.
- Then screen garbled.
- About **6 s after the Volume Up key**, automatic reset. The garble occurred before the reset; the exact garble-to-reset interval was not measured.
- Manual fastboot used to recover.

## Interpretation

The clear-completion probe would reset immediately after the full clear loop, before VC text.  
Key-to-reset was about 6 s, with the garble occurring before reset. This is
compatible with a reset source that waits about 6 s, but the probe wait would
start only after the full clear, and the exact garble-to-reset interval is not
measured. A watchdog or another reset source cannot be excluded. No conclusion
that the clear loop completed is made.

## Recovery

```text
slot=_b
boot_completed=1
boot_b=9138b74ebebf5286396ef4670d19e7b34da838b68d4ef47fe1fdc7d9a29a76b7
boot_a=b892a582891c15138e5e65a4d1508deaf8a422cfe86f281f0b7ac19874404829
pstore pmsg 6815 B
sha256 110652f0fae5487a8984542c0990bb95709c8dc352f89e8a6ba06f52c3cbf903
```

No slot switch, AVB/vbmeta change, other partition write, retry.
