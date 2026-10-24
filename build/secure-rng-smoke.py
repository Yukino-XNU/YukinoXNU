#!/usr/bin/env python3
"""QEMU-only SMC32/64 transport tests. Deterministic responses are not entropy."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import select
import shutil
import subprocess
import time

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path)
    parser.add_argument("--firmware", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    root = Path(__file__).resolve().parent.parent
    local = root / "build/tools/llvm/usr/bin/qemu-system-aarch64"
    qemu = os.environ.get("QEMU") or shutil.which("qemu-system-aarch64") or str(local)
    env = os.environ.copy()
    if Path(qemu) == local:
        env["LD_LIBRARY_PATH"] = str(local.parent.parent / "lib/x86_64-linux-gnu") + ":" + env.get("LD_LIBRARY_PATH", "")
    args.output.mkdir(parents=True, exist_ok=True)
    report = {"passed": False, "hardware_tested": False, "entropy_verified": False,
              "scope": "SMC32/64 ABI, argument/register preservation, deterministic protocol failures and EL2 refusal",
              "image_sha256": hashlib.sha256(args.image.read_bytes()).hexdigest(), "cases": []}
    try:
        for secure in (True, False):
            label = "ns-el1" if secure else "el2-refusal"
            cmd = [qemu, "-machine", "virt,gic-version=3,virtualization=on" + (",secure=on" if secure else ""),
                   "-cpu", "cortex-a57", "-m", "128M", "-display", "none", "-monitor", "none",
                   "-serial", "stdio", "-nic", "none", "-no-reboot"]
            cmd += (["-bios", str(args.firmware.resolve()), "-device",
                     f"loader,file={args.image.resolve()},addr=0x40200000,force-raw=on"] if secure else
                    ["-kernel", str(args.image.resolve())])
            output = bytearray()
            marker = b"SMC32 fixture PASS" if secure else b"SMC32/64 fixture EL2 refused"
            with subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, env=env) as proc:
                try:
                    deadline = time.monotonic() + 10
                    while marker not in output:
                        if proc.poll() is not None or time.monotonic() > deadline:
                            raise ValueError(f"{label}: expected result missing")
                        if select.select([proc.stdout], [], [], .1)[0]:
                            output.extend(os.read(proc.stdout.fileno(), 4096))
                        if b"FAILED" in output or b"YukinoXNU: exception" in output or len(output) > 65536:
                            raise ValueError(f"{label}: unexpected failure")
                    if secure and b"SMC64 fixture PASS" not in output:
                        raise ValueError("SMC64 fixture result missing")
                    report["cases"].append({"label": label, "passed": True})
                    print(label + ": PASS (transport only)", flush=True)
                finally:
                    proc.terminate()
                    try: tail, _ = proc.communicate(timeout=2)
                    except subprocess.TimeoutExpired:
                        proc.kill(); tail, _ = proc.communicate()
                    (args.output / (label + ".log")).write_bytes(output + tail)
        report["passed"] = True
    finally:
        (args.output / "validation.json").write_text(json.dumps(report, indent=2) + "\n")

if __name__ == "__main__":
    main()
