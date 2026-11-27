from pathlib import Path
p = Path('/root/yx/m23b/out/xiaomi-chopin/xnu/linux-m67/source/osfmk/arm64/arm_vm_init.c')
s = p.read_text()
old = '''    if (yukino_fb && yukino_console_activate() != 1)
        panic("YukinoXNU: final console activation failed");
    yukino_trace_fault_leave();'''
new = '''    if (yukino_fb && yukino_console_activate() != 1)
        panic("YukinoXNU: final console activation failed");
    yukino_trace_stage(0x35);
    yukino_trace_fault_leave();'''
assert old in s
p.write_text(s.replace(old, new, 1))
print('D added')
