from pathlib import Path
p=Path('/root/yx/m23b/out/xiaomi-chopin/xnu/linux-m67/source/osfmk/console/video_console.c')
s=p.read_text()
old='''\t\t\tkprintf("initialize_screen: b=%08llX, w=%08X, h=%08X, r=%08X, d=%08X\\n",                  /* (BRINGUP) */
\t\t\t    new_vinfo.v_physaddr, new_vinfo.v_width, new_vinfo.v_height, new_vinfo.v_rowbytes, new_vinfo.v_type);       /* (BRINGUP) */
'''
assert old in s, 'pattern missing'
p.write_text(s.replace(old,'',1))
print('removed')
