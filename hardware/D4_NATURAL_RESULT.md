# D4-NATURAL-R1 build record

Baseline: ae1a trace candidate.
Removed: 0012 pre-store diagnostic reset.
Kept: 0019 XNU trace 0x12 and LK A/B/C print.
No PMSG, no alternate stop, no extra display write.

IMG      2b5f9b5dc94051d993d509a47c9dcd8619dc206682fb60b3501963f624597ff7
LK       ce493fec5d5102a89fdb7df02419353264f5b232436080714b58a84343b1af90
XNU      175119324f829036f2225d7b3d44384b9ac703fbb9b50a18f329d09bce622c6d
RAMDISK  ea604e0c80eb142d7456d787a1fc92795dda33a203fcb4e11ef5a02f56685303

Offline: no `yukino_psci_probe_reset` call in initialize_screen; clear loop
has vector `stp` stores and normal `ret`. Exact first visible text not
proven until real-device test.