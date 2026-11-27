#!/usr/bin/env python3
import re, sys
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]
FILES = list(ROOT.glob('application/include/lk/*.h')) + list(ROOT.glob('platform/mediatek/MT6893/include/platform/*.h'))
NAMES = re.compile(r'#define\s+((?:LK_PMSG_STAGE_|STAGE_|KEYPROBE_|SVC_|P20_)[A-Z0-9_]+)\s+(0x[0-9A-Fa-f]+)u?')
seen = {}
for path in FILES:
    for line in path.read_text(errors='ignore').splitlines():
        m = NAMES.search(line)
        if not m: continue
        name, value = m.group(1), int(m.group(2), 16)
        if value in seen and seen[value] != name:
            print(f'CONFLICT 0x{value:02X}: {seen[value]} vs {name}')
            sys.exit(1)
        seen[value] = name
print(f'PASS {len(seen)} unique stage/pseudo-stage values')
