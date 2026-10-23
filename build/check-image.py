#!/usr/bin/env python3
"""Validate our raw AArch64 boot payload; this does not validate Android boot.img."""
import argparse
from pathlib import Path
import struct


def validate(data):
    if len(data) < 64:
        raise ValueError("truncated ARM64 Image header")
    code0, code1, offset, size, flags, r2, r3, r4, magic, pe = struct.unpack_from(
        "<IIQQQQQQII", data
    )
    if code0 & 0xFC000000 != 0x14000000:
        raise ValueError("entry is not an AArch64 immediate branch")
    displacement = code0 & 0x03FFFFFF
    if displacement & (1 << 25):
        displacement -= 1 << 26
    target = displacement * 4
    if not 64 <= target < len(data):
        raise ValueError("entry branch is outside executable payload")
    if magic != 0x644D5241 or size != len(data):
        raise ValueError("invalid ARM64 magic or image_size")
    if offset != 0x80000 or flags != 8:
        raise ValueError("unexpected load offset or flags")
    if any((code1, r2, r3, r4, pe)):
        raise ValueError("reserved header fields must be zero")
    return size


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path)
    args = parser.parse_args()
    try:
        size = validate(args.image.read_bytes())
    except (ValueError, OSError) as error:
        parser.exit(1, f"{error}\n")
    print(f"ARM64 Image validated: {size} bytes")


if __name__ == "__main__":
    main()
