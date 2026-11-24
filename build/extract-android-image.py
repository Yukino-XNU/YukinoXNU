#!/usr/bin/env python3
"""Extract the raw arm64 Image from a stock Android boot image.

MTK GKI boot images carry the kernel as an LZ4-legacy stream (magic
0x184C2102 once, then [u32 compressed size][block data] blocks). The
chainload contract embeds the decompressed Image, so decode it here at
build time and validate the arm64 header before anything links it."""
import argparse
import struct
import sys
from pathlib import Path


def lz4_block_decode(src):
    out = bytearray()
    i, n = 0, len(src)
    while i < n:
        token = src[i]; i += 1
        literals = token >> 4
        if literals == 15:
            while True:
                more = src[i]; i += 1; literals += more
                if more != 255: break
        out += src[i:i + literals]; i += literals
        if i >= n: break
        offset = src[i] | src[i + 1] << 8; i += 2
        match = token & 15
        if match == 15:
            while True:
                more = src[i]; i += 1; match += more
                if more != 255: break
        match += 4
        start = len(out) - offset
        if not offset or start < 0:
            raise ValueError(f"corrupt sequence at byte {i}")
        for _ in range(match):
            out.append(out[start]); start += 1
    return bytes(out)


def decode_legacy(stream):
    if stream[:4] != struct.pack("<I", 0x184C2102):
        raise ValueError("not an LZ4-legacy stream")
    position, blocks, out = 4, 0, bytearray()
    while position + 4 <= len(stream):
        compressed = struct.unpack_from("<I", stream, position)[0]
        if compressed == 0:
            position += 4; break
        if position + 4 + compressed > len(stream):
            raise ValueError(f"truncated block {blocks} at {position:#x}")
        out += lz4_block_decode(stream[position + 4:position + 4 + compressed])
        position += 4 + compressed
        blocks += 1
    if position != len(stream):
        raise ValueError(f"trailing {len(stream) - position} bytes after last block")
    return out, blocks


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path, help="stock Android boot image")
    parser.add_argument("output", type=Path, help="raw arm64 Image destination")
    parser.add_argument("--lz4", action="store_true",
                        help="write the stock LZ4-legacy kernel stream instead of the raw Image")
    args = parser.parse_args()

    data = args.image.read_bytes()
    if data[:8] != b"ANDROID!":
        sys.exit("not an Android boot image")
    header_version = struct.unpack_from("<I", data, 40)[0]
    kernel_size = struct.unpack_from("<I", data, 8)[0]
    if header_version not in (3, 4) or not kernel_size:
        sys.exit(f"unsupported boot header v{header_version} (kernel {kernel_size})")
    page_size = 4096
    kernel = data[page_size:page_size + kernel_size]
    image, blocks = decode_legacy(kernel)

    magic = struct.unpack_from("<I", image, 56)[0]
    text_offset = struct.unpack_from("<Q", image, 8)[0]
    image_size = struct.unpack_from("<Q", image, 16)[0]
    if magic != 0x644D5241:
        sys.exit(f"decompressed kernel is not an arm64 Image (magic {magic:#x})")
    if text_offset > 0x200000:
        sys.exit(f"implausible text_offset {text_offset:#x}")
    if image_size < 0x100000 or image_size > 16 * len(image):
        sys.exit(f"implausible image_size {image_size} for {len(image)} bytes")

    payload = kernel if args.lz4 else image
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_bytes(payload)
    print(f"boot v{header_version}: kernel {kernel_size} bytes, {blocks} LZ4 blocks")
    print(f"raw Image: {len(image)} bytes, text_offset {text_offset:#x}, "
          f"image_size {image_size}")
    print(f"written: {args.output} ({len(payload)} bytes"
          f"{', LZ4-legacy stream' if args.lz4 else ', raw Image'})")


if __name__ == "__main__":
    main()
