#!/usr/bin/env python3
import struct, sys, json
MAGIC = 0x31445059
REC = struct.Struct('<IBBBBIIIQ16s32s')
assert REC.size == 76

def crc32(buf):
    c = 0xFFFFFFFF
    for b in buf:
        c ^= b
        for _ in range(8):
            c = (c >> 1) ^ (0xEDB88320 & (0 - (c & 1)))
    return (~c) & 0xFFFFFFFF

def parse(path):
    data = open(path, 'rb').read()
    out = []
    for at in range(0, len(data) - REC.size + 1):
        f = REC.unpack_from(data, at)
        magic, ver, stage, flags, plen, seq, session, stored, ticks, build, payload = f
        if magic != MAGIC or ver != 1 or plen > 32:
            continue
        body = bytearray(data[at:at + REC.size])
        body[16:20] = b'\0\0\0\0'
        ok = crc32(body) == stored
        out.append({'offset': at, 'stage': stage, 'flags': flags,
                    'payload_length': plen, 'sequence': seq,
                    'session': hex(session), 'crc32': hex(stored),
                    'crc_ok': ok, 'ticks': ticks,
                    'build': build.split(b'\0', 1)[0].decode('latin-1'),
                    'payload': payload.hex()})
    return out

if __name__ == '__main__':
    print(json.dumps(parse(sys.argv[1]), indent=2))
