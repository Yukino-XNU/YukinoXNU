#!/usr/bin/env python3
"""Run real XNU to its current explicit dependency boundary; never flash a phone."""
import argparse
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import select
import shutil
import subprocess
import time

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "out/xnu/linux-smoke"


def exercise(qemu, env, image, payload, level, cpu):
    label = f"el{level}-" + ("real-kernel" if cpu == "max" else "no-entropy")
    output = bytearray()
    command = [qemu, "-machine", f"virt,gic-version=3,virtualization={'on' if level == 2 else 'off'}",
               "-cpu", cpu, "-m", "512M", "-smp", "1", "-display", "none", "-monitor", "none",
               "-serial", "stdio", "-nic", "none", "-no-reboot", "-kernel", str(image), "-initrd", str(payload)]
    with subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, env=env) as proc:
        def until(marker):
            deadline = time.monotonic() + 15
            while marker not in output:
                if time.monotonic() > deadline or proc.poll() is not None:
                    raise ValueError(f"{label}: missing {marker!r}; see {OUT / (label + '.log')}")
                if len(output) > 256 * 1024:
                    raise ValueError(f"{label}: excessive console output")
                if select.select([proc.stdout], [], [], .1)[0]:
                    data = os.read(proc.stdout.fileno(), 4096)
                    if not data:
                        raise ValueError(f"{label}: unexpected EOF")
                    output.extend(data)
        try:
            if cpu != "max":
                until(b"real-kernel probe blocked: hardware entropy unavailable\r\n")
                if b"entering XNU" in output or b"[ready]" in output:
                    raise ValueError("unsupported entropy exposed a ready kernel")
                return {"entropy_refusal_passed": True, "kernel_entered": False}
            until(b"Volume +/-: select | Power: boot\r\n")
            if b"entering XNU" in output or b"real XNU prepared before menu" not in output:
                raise ValueError("kernel entry preceded preparation or confirmation")
            proc.stdin.write(b"\r"); proc.stdin.flush()
            # This is an expected missing-dependency failure, NOT a completed
            # kernel boot. Do not turn arbitrary panics into passing checks.
            until(b"image4 interface not available")
            expected = (f"real-kernel probe EL{level}".encode(), b"Darwin Kernel Version 22.6.0:",
                        b"VM bootstrap done:", b"Firehose configured:", b"standard timeslicing quantum",
                        b"iBoot version: YukinoXNU",
                        b"YukinoXNU: XNU Group1 timer IRQ selftest PASS delivered>=3",
                        b"YukinoXNU: hardware random bootstrap ready (RNDRRS; corecrypto absent)")
            if (not all(marker in output for marker in expected) or b"Kernel data abort" in output or
                    output.count(b"panic(cpu") != 1):
                raise ValueError("real kernel did not pass the expected initialization checkpoints")
            return {"kernel_entered": True, "vm_bootstrap_passed": True,
                    "group1_timer_irq_passed": True,
                    "hardware_random_bootstrap_passed": True,
                    "stop_reason": "image4 interface not available", "kernel_boot_completed": False}
        finally:
            proc.terminate()
            try:
                tail, _ = proc.communicate(timeout=3)
            except subprocess.TimeoutExpired:
                proc.kill(); tail, _ = proc.communicate()
            output.extend(tail)
            (OUT / (label + ".log")).write_bytes(output)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path)
    args = parser.parse_args()
    local = ROOT / "build/tools/llvm/usr/bin/qemu-system-aarch64"
    qemu = os.environ.get("QEMU") or shutil.which("qemu-system-aarch64") or (str(local) if local.is_file() else None)
    if not qemu:
        parser.error("qemu-system-aarch64 required")
    env = os.environ.copy()
    if Path(qemu) == local:
        env["LD_LIBRARY_PATH"] = str(local.parent.parent / "lib/x86_64-linux-gnu") + ":" + env.get("LD_LIBRARY_PATH", "")
    OUT.mkdir(parents=True, exist_ok=True)
    kernel = ROOT / "out/xnu/linux/kernel"
    spec = importlib.util.spec_from_file_location("pack_xnu", ROOT / "build/pack-xnu.py")
    packer = importlib.util.module_from_spec(spec); spec.loader.exec_module(packer)
    payload = OUT / "payload.bin"
    payload.write_bytes(packer.pack(kernel.read_bytes(), command_line="-v serial=3 debug=0x8 keepsyms=1 -noprogress yukino-irq-test=1"))
    report = {"passed": False, "hardware_tested": False, "ios_booted": False,
              "scope": "early initialization and explicit missing-dependency boundary",
              "kernel_boot_completed": False,
              "probe_sha256": hashlib.sha256(args.image.read_bytes()).hexdigest(),
              "payload_sha256": hashlib.sha256(payload.read_bytes()).hexdigest(),
              "kernel_sha256": hashlib.sha256(kernel.read_bytes()).hexdigest(), "cases": {}}
    try:
        for level in (1, 2):
            for cpu in ("max", "cortex-a57"):
                label = f"el{level}-" + ("real-kernel" if cpu == "max" else "no-entropy")
                report["cases"][label] = exercise(qemu, env, args.image.resolve(), payload, level, cpu)
                print(f"{label}: expected early-boot boundary verified", flush=True)
        report["passed"] = True
    finally:
        (OUT / "validation.json").write_text(json.dumps(report, indent=2) + "\n")
    print("Real XNU passed hardware random bootstrap; Image4 and full corecrypto remain missing. No iOS boot claim.")


if __name__ == "__main__":
    main()
