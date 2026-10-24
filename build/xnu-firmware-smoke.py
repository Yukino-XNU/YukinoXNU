#!/usr/bin/env python3
"""Exercise the real Mach-O SMC path using deterministic QEMU-only firmware."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import select
import subprocess
import time


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path)
    parser.add_argument("--firmware", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    root = Path(__file__).resolve().parent.parent
    qemu = root / "build/tools/llvm/usr/bin/qemu-system-aarch64"
    env = os.environ.copy()
    env["LD_LIBRARY_PATH"] = str(qemu.parent.parent / "lib/x86_64-linux-gnu") + ":" + env.get("LD_LIBRARY_PATH", "")
    args.output.mkdir(parents=True, exist_ok=True)
    report = {"passed": False, "hardware_tested": False, "entropy_verified": False,
              "ios_booted": False, "scope": "real Mach-O SMC32, single CPU and Group1 timer protocol",
              "image_sha256": hashlib.sha256(args.image.read_bytes()).hexdigest()}
    output = bytearray()
    command = [os.environ.get("QEMU", str(qemu)), "-machine", "virt,gic-version=3,virtualization=on,secure=on",
               "-cpu", "max", "-m", "512M", "-smp", "1", "-display", "none", "-monitor", "none",
               "-serial", "stdio", "-nic", "none", "-no-reboot", "-bios", str(args.firmware.resolve()),
               "-device", f"loader,file={args.image.resolve()},addr=0x40200000,force-raw=on"]
    try:
        with subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                              stderr=subprocess.STDOUT, env=env) as proc:
            def until(marker):
                deadline = time.monotonic() + 20
                while marker not in output:
                    if time.monotonic() > deadline or proc.poll() is not None or len(output) > 256 * 1024:
                        raise ValueError(f"missing {marker!r}; see firmware-kernel.log")
                    if select.select([proc.stdout], [], [], .1)[0]:
                        chunk = os.read(proc.stdout.fileno(), 4096)
                        if not chunk: raise ValueError("QEMU EOF")
                        output.extend(chunk)
            try:
                until(b"Volume +/-: select | Power: boot\r\n")
                if b"real XNU prepared before menu" not in output or b"entering XNU" in output:
                    raise ValueError("menu preparation order")
                proc.stdin.write(b"\r"); proc.stdin.flush()
                until(b"image4 interface not available")
                for marker in (b"Darwin Kernel Version", b"firmware/RNDRRS; corecrypto absent",
                               b"XNU Group1 timer IRQ selftest PASS delivered>=3"):
                    if marker not in output: raise ValueError(f"missing {marker!r}")
                if b"Kernel data abort" in output or output.count(b"panic(cpu") != 1:
                    raise ValueError("unexpected kernel failure")
                report.update(passed=True, kernel_entered=True,
                              stop_reason="image4 interface not available", kernel_boot_completed=False)
            finally:
                proc.terminate()
                try: tail, _ = proc.communicate(timeout=3)
                except subprocess.TimeoutExpired:
                    proc.kill(); tail, _ = proc.communicate()
                output.extend(tail)
    finally:
        (args.output / "firmware-kernel.log").write_bytes(output)
        (args.output / "validation.json").write_text(json.dumps(report, indent=2) + "\n")
    print("Real XNU SMC32 and Group1 timer passed; deterministic fixture is not entropy certification")


if __name__ == "__main__":
    main()
