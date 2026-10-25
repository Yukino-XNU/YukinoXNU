#!/usr/bin/env python3
"""Generate or verify the local boot identity from the pinned BuildManifest."""
import argparse
import hashlib
import json
from pathlib import Path
import plistlib

ROOT = Path(__file__).resolve().parent.parent
HEADER = ROOT/'application/include/lk/ios_identity.h'


def identity(manifest, pin):
    raw = manifest.read_bytes()
    data = plistlib.loads(raw)
    if (data['ProductBuildVersion'] != pin['build'] or
            data['ProductVersion'] != pin['version'] or
            pin['product'] not in data['SupportedProductTypes'] or
            not any(item['Info']['DeviceClass'].lower() == pin['board'].lower()
                    for item in data['BuildIdentities'])):
        raise ValueError('boot identity manifest does not match firmware pin')
    digest = hashlib.sha384(raw).digest()
    lines = ['#pragma once',
             '/* Local iOS boot identity = SHA-384 of the pinned '+pin['build']+' BuildManifest.plist.',
             ' * This is NOT an authenticated iBoot/IM4M trust assertion. */',
             'static const unsigned char lk_ios_boot_manifest[48] = {']
    lines += ['    '+''.join('0x%02x, ' % b for b in digest[i:i+12]).rstrip()
              for i in range(0, len(digest), 12)]
    return '\n'.join(lines+['};', '']), digest.hex()


def verify(manifest, pin):
    header, digest = identity(manifest, pin)
    if HEADER.read_text() != header:
        raise ValueError('boot identity header differs; run build/ios-identity.py --write')
    return digest


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--write', action='store_true')
    args = p.parse_args()
    pin = json.loads((ROOT/'ipsw/source.json').read_text())
    path = ROOT/'ipsw/extracted'/pin['build']/'BuildManifest.plist'
    if args.write:
        header, _ = identity(path, pin)
        HEADER.write_text(header)
    print('Local boot identity SHA-384: '+verify(path, pin))


if __name__ == '__main__':
    main()
