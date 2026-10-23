#!/usr/bin/env python3
"""Read corot FDT, headers and optional full-slot backups; never write partitions."""
import argparse
import base64
import hashlib
import importlib.util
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
    parser.add_argument("--pstore", action="store_true",
                        help="also save the old ramoops console, when available (read only)")
    parser.add_argument("--images", nargs="+", choices=("boot", "vendor_boot", "init_boot", "dtbo", "vbmeta"),
                        default=[], help="also capture complete slot images (read only, at most 128 MiB each)")
    parser.add_argument("--slots", choices=("active", "a", "b", "both"), default="active",
                        help="slots for --images; headers and live FDT always describe the running slot")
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

    if (args.images or args.pstore) and (args.output / "device.json").exists():
        parser.exit(1, "choose a fresh output directory; existing backup metadata must not be overwritten\n")
    args.output.mkdir(parents=True, exist_ok=True)
    fdt = root_bytes("cat /sys/firmware/fdt")
    if (len(fdt) < 40 or fdt[:4] != b"\xd0\x0d\xfe\xed" or
            struct.unpack_from(">I", fdt, 4)[0] != len(fdt)):
        parser.exit(1, "invalid live FDT; not saved\n")
    (args.output / "live.dtb").write_bytes(fdt)
    report = {"device": device, "soc": soc, "slot": slot,
              "fdt": {"size": len(fdt), "sha256": hashlib.sha256(fdt).hexdigest()},
              "headers": {}}
    report["verified_boot"] = {name: prop(name) for name in (
        "ro.boot.flash.locked", "ro.boot.verifiedbootstate", "ro.boot.vbmeta.device_state")}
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
    if args.pstore:
        path = args.output / "console-ramoops-0"
        if path.exists():
            raise RuntimeError("refusing to overwrite a previously captured pstore console")
        try:
            data = root_bytes("dd if=/sys/fs/pstore/console-ramoops-0 bs=4096 count=257 2>/dev/null")
        except RuntimeError:
            report["pstore"] = {"status": "unavailable"}
        else:
            if len(data) > 1024 * 1024:
                raise RuntimeError("unexpected pstore console size; not saved")
            with path.open("xb") as file:
                file.write(data)
                file.flush()
                os.fsync(file.fileno())
            report["pstore"] = {"status": "captured", "size": len(data),
                                "sha256": hashlib.sha256(data).hexdigest(),
                                "lk_diagnostic_marker": any(marker in data for marker in (
                                    b"YukinoXNU: corot ramoops diagnostic v1 attached\n",
                                    b"lk: corot ramoops diagnostic v1 attached\n"))}
            report["pstore"]["non_ascii_or_control_bytes"] = sum(
                byte not in (9, 10, 13) and not 32 <= byte <= 126 for byte in data)
            report["pstore"]["debug_snapshot"] = {"status": "not_detected"}
            if b"YXS1 " in data:
                spec = importlib.util.spec_from_file_location("pstore_log", Path(__file__).with_name("pstore_log.py"))
                decoder = importlib.util.module_from_spec(spec)
                spec.loader.exec_module(decoder)
                try:
                    verified = decoder.decode(data)
                except ValueError:
                    report["pstore"]["debug_snapshot"] = {"status": "unverified"}
                else:
                    text = verified.pop("text").encode("ascii")
                    verified_path = args.output / "console-ramoops-0.verified.txt"
                    with verified_path.open("xb") as file:
                        file.write(text)
                        file.flush()
                        os.fsync(file.fileno())
                    report["pstore"]["debug_snapshot"] = dict(verified, status="verified",
                        file=verified_path.name, sha256=hashlib.sha256(text).hexdigest())
                    report["pstore"]["lk_diagnostic_marker"] |= (
                        b"YukinoXNU: corot ramoops diagnostic v1 attached\n" in text)
            # A missing marker does not prove non-entry; RAM may not survive reset.
    report["images"] = {}
    slots = ("_a", "_b") if args.slots == "both" else (slot if args.slots == "active" else "_" + args.slots,)
    report["captured_slots"] = list(slots)
    for name, image_slot in ((name, image_slot) for image_slot in slots for name in dict.fromkeys(args.images)):
        partition = f"/dev/block/by-name/{name}{image_slot}"
        size = int(root_bytes(f"blockdev --getsize64 {partition}").strip())
        if not 0 < size <= 128 * 1024 * 1024:
            raise RuntimeError("unexpected partition size; full image not read")
        expected_hash = root_bytes(f"sha256sum {partition}").split()[0].decode("ascii")
        path = args.output / f"{name}{image_slot}.img"
        if path.exists():
            raise RuntimeError(f"refusing to overwrite existing backup: {path}")
        temporary = path.with_suffix(".img.partial")
        digest = hashlib.sha256()
        created = False
        try:
            with temporary.open("xb") as file:
                created = True
                for offset in range(0, size, 4 * 1024 * 1024):
                    count = min(4, (size - offset + 1048575) // 1048576)
                    data = root_bytes(f"dd if={partition} bs=1048576 skip={offset // 1048576} count={count} 2>/dev/null")
                    if len(data) != min(4 * 1024 * 1024, size - offset):
                        raise RuntimeError("short partition transfer; image not saved")
                    file.write(data)
                    digest.update(data)
                file.flush()
                os.fsync(file.fileno())
            if digest.hexdigest() != expected_hash:
                raise RuntimeError("partition SHA256 mismatch; image not saved")
            after_hash = root_bytes(f"sha256sum {partition}").split()[0].decode("ascii")
            if expected_hash != after_hash:
                raise RuntimeError("partition changed during capture; image not saved")
            os.link(temporary, path)  # Atomic publication without replacing another backup.
        finally:
            if created:
                temporary.unlink(missing_ok=True)
        key = name if args.slots == "active" else f"{name}{image_slot}"
        report["images"][key] = {"partition": f"{name}{image_slot}", "size": size,
                                  "sha256": digest.hexdigest()}
        # Keep a usable manifest even if a later partition transfer fails.
        (args.output / "device.json").write_text(json.dumps(report, indent=2) + "\n")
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
