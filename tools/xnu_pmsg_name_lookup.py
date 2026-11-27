from pathlib import Path
p = Path('/root/yx/m23b/out/xiaomi-chopin/xnu/linux-m67/source/osfmk/arm64/arm_vm_init.c')
s = p.read_text()
old = 'SecureDTFindEntry("compatible", "yukino,pmsg-ring", &e) != kSuccess'
new = 'SecureDTFindEntry("name", "yukino-pmsg", &e) != kSuccess'
if old not in s:
    raise SystemExit('pattern not found')
p.write_text(s.replace(old, new, 1))
print('lookup switched to name')
