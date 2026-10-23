"""Verify redundant YXS1 debug frames from an unmodified pstore capture."""
import itertools
import re
import zlib

HEADER = re.compile(rb"YXS1 ([0-4]) ([0-9a-f]{8}) ([0-9a-f]{8})\n")
MAX_SIZE = 16384


def decode(data):
    if len(data) > 1024 * 1024:
        raise ValueError("pstore capture exceeds 1 MiB")
    groups = {}
    for match in HEADER.finditer(data):
        length, crc = (int(value, 16) for value in match.group(2, 3))
        if length > MAX_SIZE:
            continue
        # Fixed column positions preserve alignment even if a newline flips.
        count = length * 2 + (length + 31) // 32
        encoded = data[match.end():match.end() + count]
        if len(encoded) != count:
            continue
        payload = bytearray()
        at = 0
        while len(payload) < length * 2:
            take = min(64, length * 2 - len(payload))
            payload.extend(encoded[at:at + take])
            at += take + 1
        key = length, crc
        groups.setdefault(key, []).append((int(match.group(1)), bytes(payload)))
    verified = {}

    def accept(encoded, length, crc, recovered):
        try:
            raw = bytes.fromhex(encoded.decode("ascii"))
        except (ValueError, UnicodeDecodeError):
            return
        if len(raw) != length or zlib.crc32(raw) != crc:
            return
        if any(byte not in (9, 10, 13) and not 32 <= byte <= 126 for byte in raw):
            return
        # Never publish a reconstruction unless the whole prefix passes CRC32.
        verified[raw] = verified.get(raw, True) and recovered

    for (length, crc), frames in groups.items():
        copies = {}
        for copy, encoded in frames:
            accept(encoded, length, crc, False)
            copies.setdefault(copy, []).append(encoded)
        # Conflicting occurrences for one copy are ambiguous, not extra votes.
        votes = [values[0] for values in copies.values() if len(values) == 1]
        for size in (5, 3):
            for subset in itertools.combinations(votes, size):
                majority = bytes(sum((sum((byte >> bit) & 1 for byte in column) > size // 2) << bit
                                     for bit in range(8)) for column in zip(*subset))
                accept(majority, length, crc, True)
    if len(verified) != 1:
        raise ValueError("no unique CRC-verified debug snapshot; retain the raw capture")
    raw, recovered = next(iter(verified.items()))
    return {"integrity": "crc32-verified", "recovered": recovered,
            "length": len(raw), "crc32": f"{zlib.crc32(raw):08x}", "text": raw.decode("ascii")}
