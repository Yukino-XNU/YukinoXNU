#!/usr/bin/env python3
"""Verify the minimal lk entry under QEMU at both EL1 and EL2."""
import argparse
import importlib.util
import json
import os
from pathlib import Path
import shutil
import socket
import struct
import subprocess
import tempfile


def snapshot(qmp_path, destination, image):
    # These addresses describe QEMU virt's arm64 -kernel loader, never corot.
    data = image.read_bytes()
    text_offset, size = struct.unpack_from("<QQ", data, 8)
    if size != len(data) or size > 0x100000 or text_offset != 0x80000:
        raise ValueError("unexpected QEMU test Image layout")
    with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as connection:
        connection.settimeout(3)
        connection.connect(str(qmp_path))
        with connection.makefile("rwb", buffering=0) as stream:
            greeting = json.loads(stream.readline())
            if "QMP" not in greeting: raise ValueError("missing QMP greeting")

            def execute(command, arguments=None):
                stream.write((json.dumps({"execute": command, "arguments": arguments or {}}) + "\n").encode())
                while True:
                    response = json.loads(stream.readline())
                    if "error" in response: raise ValueError(str(response["error"]))
                    if "return" in response: return response["return"]

            execute("qmp_capabilities")
            execute("stop")
            execute("pmemsave", {"val": 0x40000000 + text_offset, "size": size,
                                "filename": str(destination.resolve())})


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path)
    parser.add_argument("--exception", action="store_true", help="test the isolated BRK fixture")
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
    spec = importlib.util.spec_from_file_location("read_log", root / "build/read-log.py")
    decoder = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(decoder)
    prefix = "exception" if args.exception else "smoke"
    for level, virt in ((1, "off"), (2, "on")):
        dump = args.image.parent / f"{prefix}-el{level}.ram"
        with tempfile.TemporaryDirectory(prefix="lk-qmp-", dir="/tmp") as temporary:
            qmp_path = Path(temporary) / "qmp.sock"
            command = [qemu, "-machine", f"virt,virtualization={virt}",
                       "-cpu", "cortex-a57", "-m", "128M", "-smp", "1",
                       "-display", "none", "-monitor", "none", "-serial", "stdio",
                       "-qmp", f"unix:{qmp_path},server=on,wait=off",
                       "-nic", "none", "-kernel", str(args.image.resolve())]
            proc = subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                    env=environment)
            error = None
            try:
                try:
                    proc.communicate(timeout=3)
                    raise ValueError("QEMU exited before the RAM snapshot")
                except subprocess.TimeoutExpired:
                    snapshot(qmp_path, dump, args.image)
            except (OSError, ValueError, struct.error) as failure:
                error = failure
            finally:
                proc.terminate()
                try:
                    output, _ = proc.communicate(timeout=3)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    output, _ = proc.communicate()
                (args.image.parent / f"{prefix}-el{level}.log").write_bytes(output)
            if error:
                parser.exit(1, f"EL{level} snapshot failed: {error}\n")
        try:
            record = decoder.decode(dump.read_bytes())
            if record["dropped"]: raise ValueError("RAM log overflowed")
            text = record["text"]
            if args.exception:
                expected = (f"lk: exception fixture EL{level}",
                            "lk: exception esr=0x00000000f2000123 elr=0x")
                serial_text = text.split("lk: exception esr=", 1)[0]
            else:
                expected = (f"lk: entered at EL{level}", "lk: bootloader FDT validated",
                            "lk: memory map planned (no allocation)", "lk: awaiting XNU loader")
                serial_text = text
            if any(line not in text for line in expected):
                raise ValueError("missing boot stages in RAM log")
            if not output.startswith(serial_text.replace("\n", "\r\n").encode()):
                raise ValueError("serial output and RAM log differ")
            if args.exception and b"lk: exception esr=" in output:
                raise ValueError("exception handler unexpectedly used the console")
            (args.image.parent / f"{prefix}-el{level}.json").write_text(json.dumps(record, indent=2) + "\n")
        except (OSError, ValueError) as error:
            parser.exit(1, f"EL{level} entry failed: {error}\n")
        mode = "exception" if args.exception else "entry"
        print(f"QEMU EL{level}: {mode} and exported RAM log passed")


if __name__ == "__main__":
    main()
