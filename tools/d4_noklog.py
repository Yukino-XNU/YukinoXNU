from pathlib import Path
p=Path('/root/yx/m23b/out/xiaomi-chopin/xnu/linux-m67/source/osfmk/arm/arm_init.c')
s=p.read_text()
s=s.replace('\tkprintf("kprintf initialized\\n");\n','',1)
if 'yukino_psci_probe_reset();' not in s:
    s=s.replace('\tPE_create_console();','\tyukino_psci_probe_reset();\n\tPE_create_console();',1)
p.write_text(s)
print('probe',s.count('yukino_psci_probe_reset();'),'kprintf',s.count('kprintf initialized'))
