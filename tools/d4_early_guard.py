from pathlib import Path
p=Path('/root/yx/m23b/out/xiaomi-chopin/xnu/linux-m67/source/osfmk/arm/arm_init.c')
s=p.read_text()
if 'if (serial_exists) kprintf("kprintf initialized\\n");' not in s:
    s=s.replace('\tkprintf("kprintf initialized\\n");','\tif (serial_exists) kprintf("kprintf initialized\\n");',1)
s=s.replace('\tyukino_psci_probe_reset();\n\tPE_create_console();','\tPE_create_console();\n\tyukino_psci_probe_reset();',1)
p.write_text(s)
print('guard', 'if (serial_exists) kprintf' in s, 'probe', s.count('yukino_psci_probe_reset();'))
