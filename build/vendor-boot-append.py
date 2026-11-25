#!/usr/bin/env python3
"""Append an extra vendor ramdisk fragment to a captured vendor_boot.

The corot loader refuses gunzip outputs past roughly 15 MiB and treats
boot-image ramdisk slots as small (the stock GKI layout), so the only
proven path for a multi-megabyte payload is the vendor ramdisk section
the stock image itself carries at 39.6 MiB. This tool rebuilds the
partition with one extra fragment: the payload is wrapped in the same
LZ4-legacy container the stock fragments use, a second vendor ramdisk
table entry (type DLKM) describes it, and the DTB/table sections shift
behind the grown ramdisk. The header keeps every stock field except
the sizes and offsets that must move.

The MTK table entry layout observed on this device is 108 bytes:
size (LE64), type (LE32), name (32 bytes), offset (LE64), board id
(16 bytes), vendor custom (44 bytes). The first entry is copied and
only its size, type, name and offset change, so board identity and any
vendor custom data survive verbatim.
"""
import argparse
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from boot_image import lz4_legacy_payload, region  # noqa: E402

ENTRY_SIZE = 108


def lz4_legacy_decode_len(stream):
    """Byte length a legacy literal-only stream decodes to, for checks."""
    total = 0
    pos = 4
    while pos + 4 <= len(stream):
        block = struct.unpack_from("<I", stream, pos)[0]
        pos += 4
        if block == 0:
            break
        if block & 0x80000000:
            total += block & 0x7FFFFFFF
            pos += block & 0x7FFFFFFF
            continue
        token = stream[pos]
        pos += 1
        literals = token >> 4
        while literals == 15:
            more = stream[pos]
            pos += 1
            literals += more
            if more != 255:
                break
        total += literals
        pos += literals
        # Skip the match section of a compressed block.
        if pos + 2 <= len(stream):
            pos += 2
            match = token & 15
            while match == 15:
                more = stream[pos]
                pos += 1
                match += more
                if more != 255:
                    break
    return total


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--vendor-boot", type=Path, required=True)
    parser.add_argument("--fragment", type=Path, required=True,
                        help="raw payload bytes; wrapped in LZ4-legacy here")
    parser.add_argument("--name", default="yukino_payload")
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()

    vendor = args.vendor_boot.read_bytes()
    if vendor[:8] != b"VNDRBOOT":
        raise SystemExit("vendor_boot magic missing")
    version, page, kernel_addr, ramdisk_addr, ramdisk_size = \
        struct.unpack_from("<5I", vendor, 8)
    header_size, dtb_size, dtb_address = struct.unpack_from("<IIQ", vendor, 2096)
    # v4 additions start at 2112: the 8-byte dtb_addr ends there.
    table_size, entry_num, entry_stride, bootconfig_size = \
        struct.unpack_from("<4I", vendor, 2112)
    if version != 4 or header_size != 2128 or entry_stride != ENTRY_SIZE:
        raise SystemExit("unexpected vendor_boot layout")
    align = lambda n: (n + page - 1) // page * page

    table_off = align(header_size) + align(ramdisk_size) + align(dtb_size)
    bootconfig_off = table_off + align(table_size)
    table = region(vendor, table_off, entry_num * entry_stride)
    entries = [table[i * entry_stride:(i + 1) * entry_stride]
               for i in range(entry_num)]
    entry0 = bytearray(entries[0])
    if len(entry0) != ENTRY_SIZE:
        raise SystemExit("first table entry truncated")
    stock_offset = struct.unpack_from("<Q", entry0, 44)[0]
    if stock_offset != 0:
        raise SystemExit("stock fragment does not start at region offset 0")

    fragment = lz4_legacy_payload(args.fragment.read_bytes())
    if len(fragment) >= 16 << 20:
        raise SystemExit("fragment too large for the spare partition space")

    new_offset = ramdisk_size  # append behind the stock region, no padding
    new_entry = bytearray(entry0)
    struct.pack_into("<Q", new_entry, 0, len(fragment))
    struct.pack_into("<I", new_entry, 8, 3)  # VENDOR_RAMDISK_TYPE_DLKM
    name = args.name.encode()
    new_entry[12:44] = name[:32].ljust(32, b"\0")
    struct.pack_into("<Q", new_entry, 44, new_offset)
    entries.append(bytes(new_entry))

    ramdisk = region(vendor, align(header_size), ramdisk_size)
    dtb = region(vendor, align(header_size) + align(ramdisk_size), dtb_size)
    bootconfig = region(vendor, bootconfig_off, bootconfig_size) \
        if bootconfig_size else b""

    out = bytearray()
    out += vendor[:header_size]
    out += bytes((-len(out)) % page)
    out += ramdisk
    out += fragment
    out += bytes((-len(out)) % page)
    out += dtb
    out += bytes((-len(out)) % page)
    out += b"".join(entries)
    out += bytes((-len(out)) % page)
    out += bootconfig

    new_ramdisk_size = ramdisk_size + len(fragment)
    new_table_size = len(entries) * entry_stride
    struct.pack_into("<I", out, 24, new_ramdisk_size)
    struct.pack_into("<I", out, 2112, new_table_size)
    struct.pack_into("<I", out, 2116, len(entries))

    total = len(out)
    if args.output == args.vendor_boot:
        raise SystemExit("refusing to overwrite the stock capture")
    args.output.write_bytes(out)
    print(f"vendor_boot: ramdisk {ramdisk_size} -> {new_ramdisk_size} "
          f"({new_ramdisk_size / 1048576:.2f} MiB), fragments {entry_num} -> "
          f"{len(entries)}, image {total} bytes ({total / 1048576:.2f} MiB)")
    print(f"fragment {args.fragment.name}: {len(fragment)} bytes LZ4-legacy "
          f"appended at region offset {new_offset:#x}, table "
          f"{new_table_size} bytes, type DLKM")


if __name__ == "__main__":
    main()
