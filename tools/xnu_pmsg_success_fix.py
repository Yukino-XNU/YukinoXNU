from pathlib import Path
p = Path('/root/yx/m23b/out/xiaomi-chopin/xnu/linux-m67/source/osfmk/arm64/arm_vm_init.c')
s = p.read_text()
old = 'if (SecureDTGetProperty(e, "reg", &prop, &len) || len < 16) return;'
new = 'if (SecureDTGetProperty(e, "reg", &prop, &len) != kSuccess || len < 16) return;'
assert old in s, 'reg check not found'
p.write_text(s.replace(old, new, 1))
print('fixed reg check')
