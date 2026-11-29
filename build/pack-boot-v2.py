#!/usr/bin/env python3
"""Build a self-contained diagnostic boot v2 with the captured vendor DTB.

This preserves the DT table bytes and load addresses from vendor_boot; a live
FDT, when supplied, is used for compatibility checks, never embedded as-is.
No signatures are forged, and bootloader acceptance requires user testing.
"""
import argparse
import hashlib
import json
from pathlib import Path
from boot_image import avbtool_resign, overlay_on_base, pack_v2


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--header", type=Path, required=True)
    parser.add_argument("--kernel", type=Path, required=True)
    parser.add_argument("--vendor-boot", type=Path, required=True)
    parser.add_argument("--live-fdt", type=Path)
    parser.add_argument("--ramdisk", type=Path, help="optional lk payload; defaults to an empty gzip cpio")
    parser.add_argument("--trailer", type=Path,
                        help="Android Image trailer past all declared ranges, read back by LK over UFS")
    parser.add_argument("--initramfs", type=Path,
                        help="stock initramfs placed in the trailer ahead of the payload")
    parser.add_argument("--trailer-offset", type=int,
                        help="fixed partition offset for the trailer; keeps the stock AVB tail intact")
    parser.add_argument("--vbmeta-offset", type=int,
                        help="captured partition offset of the stock vbmeta; the image carries a valid "
                             "empty blob there so the loader's AVB parse succeeds")
    parser.add_argument("--avb-key", type=Path,
                        help="self-sign the image with the AOSP avbtool using this RSA key; "
                             "produces a real SHA256_RSA2048 vbmeta with a hash descriptor "
                             "(rejected by the OEM-key-verifying loader; do not use)")
    parser.add_argument("--base", type=Path,
                        help="factory boot partition image to overlay onto; its stock AVB "
                             "vbmeta and footer are preserved byte-for-byte, which is the only "
                             "metadata the loader accepts")
    parser.add_argument("--compression", choices=("gzip", "none", "lz4"), default="gzip")
    parser.add_argument("--partition-size", type=int, help="captured device boot partition size in bytes")
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--report", type=Path)
    args = parser.parse_args()
    try:
        inputs = (args.header, args.kernel, args.vendor_boot, args.live_fdt, args.ramdisk,
                  args.trailer, args.initramfs, args.base)
        outputs = (args.output, args.report)
        if any(out.resolve() == source.resolve() for out in outputs if out for source in inputs if source):
            raise ValueError("output must not overwrite an input")
        if args.report and args.report.resolve() == args.output.resolve():
            raise ValueError("image and report need different paths")
        data = {"header": args.header.read_bytes(), "kernel": args.kernel.read_bytes(),
                "vendor": args.vendor_boot.read_bytes()}
        live = args.live_fdt.read_bytes() if args.live_fdt else None
        trailer = args.trailer.read_bytes() if args.trailer else None
        initramfs = args.initramfs.read_bytes() if args.initramfs else None
        avb = None
        avb_signature = False
        if args.base:
            # Preserve the factory AVB chain: overlay only our boot front and
            # the Android trailer, leaving the stock vbmeta and footer as the
            # loader reads them.
            if args.avb_key:
                parser.exit(1, "--base preserves the stock AVB metadata; drop --avb-key\n")
            base = args.base.read_bytes()
            if args.partition_size is not None and len(base) != args.partition_size:
                raise ValueError("base image size differs from the captured partition size")
            front, source = pack_v2(**data, live_fdt=live,
                                    ramdisk=args.ramdisk.read_bytes() if args.ramdisk else None,
                                    compression=args.compression)
            image, avb = overlay_on_base(base, front, trailer=trailer,
                                         trailer_offset=args.trailer_offset)
        else:
            image, source = pack_v2(**data, live_fdt=live,
                                    ramdisk=args.ramdisk.read_bytes() if args.ramdisk else None,
                                    compression=args.compression, partition_size=args.partition_size,
                                    trailer=trailer, initramfs=initramfs,
                                    trailer_offset=args.trailer_offset,
                                    vbmeta_offset=args.vbmeta_offset)
            if args.avb_key:
                if not (args.vbmeta_offset and args.partition_size):
                    parser.exit(1, "--avb-key needs --vbmeta-offset and --partition-size\n")
                if not (args.trailer_offset and args.trailer_offset > args.vbmeta_offset):
                    parser.exit(1, "--avb-key needs a trailer offset past the vbmeta blob\n")
                image = avbtool_resign(image, args.vbmeta_offset, args.trailer_offset,
                                       len(trailer), args.avb_key, args.partition_size)
                avb_signature = True
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_bytes(image)
        report = {"header_version": 2, "size": len(image), "sha256": hashlib.sha256(image).hexdigest(),
                  "inputs": {key: hashlib.sha256(value).hexdigest() for key, value in data.items()},
                  "vendor_layout": source, "live_fdt_sha256": hashlib.sha256(live).hexdigest() if live else None,
                  "ramdisk": "provided" if args.ramdisk else "empty-gzip-cpio",
                  "trailer": {"size": len(trailer), "sha256": hashlib.sha256(trailer).hexdigest(),
                              "offset": args.trailer_offset}
                             if trailer else None,
                  "initramfs": {"size": len(initramfs),
                                "sha256": hashlib.sha256(initramfs).hexdigest()}
                               if initramfs else None,
                  "kernel_compression": args.compression,
                  "vbmeta_offset": args.vbmeta_offset,
                  "partition_size": args.partition_size,
                  "base_image": hashlib.sha256(args.base.read_bytes()).hexdigest() if args.base else None,
                  "stock_avb": avb,
                  "avb_signature": avb_signature, "device_acceptance": "not tested"}
        if args.report:
            args.report.parent.mkdir(parents=True, exist_ok=True)
            args.report.write_text(json.dumps(report, indent=2) + "\n")
        print(f"Experimental standalone v2 image: {args.output} ({len(image)} bytes)")
    except (OSError, ValueError) as error:
        parser.exit(1, f"{error}\n")


if __name__ == "__main__":
    main()
