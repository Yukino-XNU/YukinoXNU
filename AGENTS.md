# Persistent Source Management

This repository is the authoritative source archive for the recovered CHOPIN LK
baseline and M68 marker-strip candidate.

## Rules

- Never keep the only copy of source in `/tmp` or any transient WSL path.
- Every candidate source change must be committed here before building a
  flashable image.
- Record the source commit, toolchain version, build commands, XNU kernel and
  payload hashes in `BUILD_MANIFEST.json`.
- Keep M65/M67/M68 cumulative patches under `patches/`.
- Push the working branch and an offline-pass tag to:
  `https://github.com/Yukino-XNU/YukinoXNU.git`.
- Generate a Git bundle in `source-archive/` after each frozen baseline.
- On WSL TLS failure, use Windows Git (`C:\Program Files\Git\cmd\git.exe`) and
  its credential manager; do not reinitialize or discard history.

## Baseline

- M67-R recovered source: commit `1f7c264`
- M68 marker strip: branch `m68-marker-strip`, tag `M68-OFFLINE-PASS`
- M65 remains UNPROVEN; M66 ABORTED; M67 PREFLIGHT_FAILED.

## Original Guide (mandatory)

- `docs/upstream/YukinoXNU-Agent-Porting-Guide.md` is the unmodified original guide (SHA256 `a0d358c73390108cd209f752e06c9c76bb79e98f0b06720f167e7abd7b2b6117`).
- All development must follow its A-F milestone order; M-numbered experiments are subtasks only.
- XNU modifications stay in the layered common -> SoC -> device patch mechanism; never edit `xnu/upstream`.
- Preserve M68-R1-REAL-STAGE19; do not overwrite historical tags.
