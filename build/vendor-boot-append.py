#!/usr/bin/env python3
"""Extend the stock vendor_boot ramdisk with the Android chainload payload.

Why this channel: the corot loader is proven to decompress the stock
vendor ramdisk section (41,525,890 bytes of LZ4-legacy that inflate to
84,408,064 bytes) on every boot, while the boot-image kernel and ramdisk
slots are capped near 15 MiB of gunzip output. The payload therefore
rides inside the vendor ramdisk frame.

Why one fragment and one frame: the loader is not documented to split the
ramdisk section per table entry. Appending a *second* LZ4 frame behind the
stock one (the earlier attempt) leaves a stream where the next 4-byte size
word is the frame magic 0x184C2102, i.e. a 406 MiB block -- every
conforming decoder, whole-section or per-entry, dies right there. This
tool instead appends literal-only blocks to the stock frame itself and
keeps exactly one table entry (type 1, offset 0) whose size covers the
whole section, so both interpretations decode to the same bytes.

The appended bytes are a valid newc cpio archive holding the YKAL payload
file, so the kernel's initramfs parser sees a second archive after the
stock trailer instead of junk. LK finds the payload by scanning the
initrd for the YKAL magic; the 28-byte header lets it skip the cpio
framing without decoding anything.
"""
import argparse
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from boot_image import region  # noqa: E402

ENTRY_SIZE = 108
PARTITION_SIZE = 64 << 20
BLOCK = 8 << 20
YKAL_HEADER = 28


def lz4_literal_blocks(data):
    """LZ4-legacy blocks (no frame magic) of literal-only sequences."""
    out = bytearray()
    for offset in range(0, len(data), BLOCK):
        block = data[offset:offset + BLOCK]
        sequence = bytearray()
        literals = len(block)
        if literals < 15:
            sequence.append(literals << 4)
        else:
            sequence.append(15 << 4)
            remaining = literals - 15
            while remaining >= 255:
                sequence.append(255)
                remaining -= 255
            sequence.append(remaining)
        sequence += block
        out += struct.pack("<I", len(sequence)) + sequence
    return bytes(out)


def newc_entry(name, data):
    name = name.encode() + b"\0"
    fields = [1, 0o100644, 0, 0, 1, 0, len(data), 0, 0, 0, 0, len(name), 0]
    header = b"070701" + b"".join(f"{value:08x}".encode() for value in fields)
    out = bytearray(header) + name
    out += bytes((-len(out)) % 4)
    out += data
    out += bytes((-len(out)) % 4)
    return bytes(out)


def cpio_archive(name, data):
    trailer = b"TRAILER!!!\0"
    fields = [0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, len(trailer), 0]
    tail = b"070701" + b"".join(f"{value:08x}".encode() for value in fields) + trailer
    tail += bytes((-len(tail)) % 4)
    return newc_entry(name, data) + tail


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--vendor-boot", type=Path, required=True)
    parser.add_argument("--payload", type=Path, required=True,
                        help="YKAL + LZMA1 payload bytes")
    parser.add_argument("--name", default="android_payload")
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--partition-size", type=lambda s: int(s, 0),
                        default=PARTITION_SIZE)
    args = parser.parse_args()

    vendor = args.vendor_boot.read_bytes()
    if vendor[:8] != b"VNDRBOOT":
        raise SystemExit("vendor_boot magic missing")
    version, page = struct.unpack_from("<2I", vendor, 8)
    ramdisk_size = struct.unpack_from("<I", vendor, 24)[0]
    header_size, dtb_size = struct.unpack_from("<II", vendor, 2096)
    table_size, entry_num, entry_stride, bootconfig_size = \
        struct.unpack_from("<4I", vendor, 2112)
    if version != 4 or header_size != 2128 or entry_stride != ENTRY_SIZE:
        raise SystemExit("unexpected vendor_boot layout")
    if entry_num != 1 or table_size != ENTRY_SIZE:
        raise SystemExit("expected exactly one stock vendor ramdisk fragment")
    align = lambda n: (n + page - 1) // page * page

    ramdisk_off = align(header_size)
    ramdisk = region(vendor, ramdisk_off, ramdisk_size)
    dtb = region(vendor, ramdisk_off + align(ramdisk_size), dtb_size)
    table_off = ramdisk_off + align(ramdisk_size) + align(dtb_size)
    entry = bytearray(region(vendor, table_off, ENTRY_SIZE))
    if struct.unpack_from("<I", entry, 8)[0] != 1:
        raise SystemExit("stock fragment is not type 1 (platform)")
    if struct.unpack_from("<Q", entry, 44)[0] != 0:
        raise SystemExit("stock fragment does not start at region offset 0")
    if struct.unpack_from("<Q", entry, 0)[0] != ramdisk_size:
        raise SystemExit("stock table size and header ramdisk size disagree")

    payload = args.payload.read_bytes()
    if payload[:4] != b"YKAL" or len(payload) != YKAL_HEADER + \
            struct.unpack_from("<Q", payload, 20)[0]:
        raise SystemExit("payload is not a YKAL + LZMA1 stream")

    archive = cpio_archive(args.name, payload)
    extension = lz4_literal_blocks(archive)

    out = bytearray()
    out += vendor[:header_size]
    out += bytes((-len(out)) % page)
    out += ramdisk
    out += extension
    out += bytes((-len(out)) % page)
    out += dtb
    out += bytes((-len(out)) % page)
    new_ramdisk_size = ramdisk_size + len(extension)
    struct.pack_into("<Q", entry, 0, new_ramdisk_size)
    out += entry
    out += bytes((-len(out)) % page)
    if bootconfig_size:
        raise SystemExit("stock bootconfig unexpected on this device")
    if len(out) > args.partition_size:
        raise SystemExit("patched vendor_boot exceeds the partition size")

    struct.pack_into("<I", out, 24, new_ramdisk_size)
    out += bytes(args.partition_size - len(out))

    if args.output == args.vendor_boot:
        raise SystemExit("refusing to overwrite the stock capture")
    args.output.write_bytes(out)
    print(f"vendor_boot: ramdisk {ramdisk_size} -> {new_ramdisk_size} "
          f"({new_ramdisk_size / 1048576:.2f} MiB), one platform fragment, "
          f"image {len(out)} bytes ({len(out) / 1048576:.2f} MiB)")
    print(f"appended {len(extension)} bytes of LZ4 blocks that inflate to a "
          f"{len(archive)}-byte cpio holding {args.name} ({len(payload)} bytes)")


if __name__ == "__main__":
    main()
