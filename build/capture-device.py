#!/usr/bin/env python3
"""Read corot's live FDT and boot headers via rooted ADB; never write partitions."""
import argparse
import base64
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import shlex


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--serial", default=os.environ.get("ANDROID_SERIAL"))
    parser.add_argument("--output", type=Path, default=Path("out/corot/inputs"))
    parser.add_argument("--bootloader", action="store_true",
                        help="also read and hash the active lk partition (at most 32 MiB)")
    args = parser.parse_args()
    adb = ["adb"] + (["-s", args.serial] if args.serial else [])

    def run(*command):
        result = subprocess.run(adb + list(command), stdout=subprocess.PIPE,
                                stderr=subprocess.PIPE, timeout=30)
        if result.returncode:
            raise RuntimeError("ADB read failed; check connection, root permission and device selection")
        return result.stdout

    def prop(name):
        return run("shell", "getprop", name).decode().strip()

    def root_bytes(command):
        # Some rooted su transports apply CRLF conversion even with exec-out.
        # Encode on-device so the transferred binary remains byte-for-byte intact.
        encoded = run("shell", "-T", "su", "-c",
                      shlex.quote(f"set -o pipefail; {command} | base64"))
        return base64.b64decode(b"".join(encoded.split()), validate=True)

    device, soc, slot = (prop(name) for name in (
        "ro.product.device", "ro.board.platform", "ro.boot.slot_suffix"))
    if device != "corot" or soc != "mt6985" or slot not in ("_a", "_b"):
        parser.exit(1, "expected corot / mt6985 with an A/B slot; no files captured\n")
    if b"uid=0(" not in run("shell", "su", "-c", "id"):
        parser.exit(1, "ADB shell su did not grant root\n")

    args.output.mkdir(parents=True, exist_ok=True)
    fdt = root_bytes("cat /sys/firmware/fdt")
    if (len(fdt) < 40 or fdt[:4] != b"\xd0\x0d\xfe\xed" or
            struct.unpack_from(">I", fdt, 4)[0] != len(fdt)):
        parser.exit(1, "invalid live FDT; not saved\n")
    (args.output / "live.dtb").write_bytes(fdt)
    report = {"device": device, "soc": soc, "slot": slot,
              "fdt": {"size": len(fdt), "sha256": hashlib.sha256(fdt).hexdigest()},
              "headers": {}}
    for name in ("boot", "vendor_boot", "init_boot", "dtbo"):
        data = root_bytes(f"dd if=/dev/block/by-name/{name}{slot} bs=4096 count=1 2>/dev/null")
        if len(data) != 4096:
            raise RuntimeError(f"short {name} partition header")
        (args.output / f"{name}{slot}.header").write_bytes(data)
        info = {"sha256": hashlib.sha256(data).hexdigest()}
        if name in ("boot", "init_boot") and data[:8] == b"ANDROID!":
            info.update(version=struct.unpack_from("<I", data, 40)[0],
                        kernel_size=struct.unpack_from("<I", data, 8)[0],
                        ramdisk_size=struct.unpack_from("<I", data, 12)[0])
        elif name == "vendor_boot" and data[:8] == b"VNDRBOOT":
            info.update(version=struct.unpack_from("<I", data, 8)[0],
                        page_size=struct.unpack_from("<I", data, 12)[0],
                        dtb_size=struct.unpack_from("<I", data, 2100)[0])
        report["headers"][name] = info
    if args.bootloader:
        partition = f"/dev/block/by-name/lk{slot}"
        size = int(root_bytes(f"blockdev --getsize64 {partition}").strip())
        if not 0 < size <= 32 * 1024 * 1024:
            raise RuntimeError("unexpected lk partition size; not read")
        image = root_bytes(f"cat {partition}")
        expected_hash = root_bytes(f"sha256sum {partition}").split()[0].decode("ascii")
        actual_hash = hashlib.sha256(image).hexdigest()
        if len(image) != size or actual_hash != expected_hash:
            raise RuntimeError("lk partition transfer size or SHA256 mismatch; not saved")
        path = args.output / f"lk{slot}.img"
        path.write_bytes(image)
        report["bootloader"] = {"partition": f"lk{slot}", "size": size,
                                "sha256": actual_hash}
    (args.output / "device.json").write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
