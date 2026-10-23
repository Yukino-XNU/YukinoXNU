#!/usr/bin/env python3
"""Verify the minimal lk entry under QEMU at both EL1 and EL2."""
import argparse
import os
from pathlib import Path
import shutil
import subprocess


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path)
    args = parser.parse_args()
    root = Path(__file__).resolve().parent.parent
    local = root / "build/tools/llvm/usr/bin/qemu-system-aarch64"
    qemu = os.environ.get("QEMU") or shutil.which("qemu-system-aarch64")
    if not qemu and local.exists():
        qemu = str(local)
    if not qemu:
        parser.exit(1, "qemu-system-aarch64 required for smoke tests; set QEMU to its path\n")
    environment = os.environ.copy()
    if Path(qemu) == local:
        libraries = str(root / "build/tools/llvm/usr/lib/x86_64-linux-gnu")
        environment["LD_LIBRARY_PATH"] = libraries + ":" + environment.get("LD_LIBRARY_PATH", "")
    for level, virt in ((1, "off"), (2, "on")):
        command = [qemu, "-machine", f"virt,virtualization={virt}",
                   "-cpu", "cortex-a57", "-m", "128M", "-smp", "1",
                   "-display", "none", "-monitor", "none", "-serial", "stdio",
                   "-nic", "none", "-kernel", str(args.image.resolve())]
        proc = subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                env=environment)
        try:
            output, _ = proc.communicate(timeout=3)
        except subprocess.TimeoutExpired:
            proc.terminate()
            try:
                output, _ = proc.communicate(timeout=3)
            except subprocess.TimeoutExpired:
                proc.kill()
                output, _ = proc.communicate()
        log = args.image.parent / f"smoke-el{level}.log"
        log.write_bytes(output)
        if (f"lk: entered at EL{level}".encode() not in output or
                b"lk: bootloader FDT validated" not in output or
                b"lk: memory map planned (no allocation)" not in output or
                b"lk: awaiting XNU loader" not in output):
            parser.exit(1, f"EL{level} entry failed; see {log}\n")
        print(f"QEMU EL{level}: lk entry passed")


if __name__ == "__main__":
    main()
