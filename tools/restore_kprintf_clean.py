from pathlib import Path
# pe_kprintf: restore original fallback
p=Path('/root/yx/m23b/out/xiaomi-chopin/xnu/linux-m67/source/pexpert/arm/pe_kprintf.c')
s=p.read_text()
s=s.replace('static void serial_putc_crlf(char c);\nstatic void kprintf_noop(char c) { (void)c; }','static void serial_putc_crlf(char c);')
old='''\t\t/* CHOPIN has no early UART.  Do not call the video console before
\t\t * PE_create_console initializes it; a no-op sink is replaced when
\t\t * the native console is acquired. */
\t\tPE_kputc = kprintf_noop;
\t\t/* kprintf() takes the os_log path while disable_serial_output is true.
\t\t * That path assumes a registered console; keep early kprintf on the
\t\t * no-op PE sink until PE_create_console enables the real console. */
\t\tdisable_serial_output = false;'''
assert old in s
s=s.replace(old,'\t\tPE_kputc = console_write_unbuffered;',1)
s=s.replace('''void
PE_enable_kprintf_console(void)
{
\tPE_kputc = console_write_unbuffered;
}
''','')
p.write_text(s)
# pe_init: remove enable declaration/call
q=Path('/root/yx/m23b/out/xiaomi-chopin/xnu/linux-m67/source/pexpert/arm/pe_init.c')
t=q.read_text()
t=t.replace('\textern void PE_enable_kprintf_console(void);\n','')
t=t.replace('\tPE_enable_kprintf_console();\n','')
q.write_text(t)
# video_console: restore removed log
v=Path('/root/yx/m23b/out/xiaomi-chopin/xnu/linux-m67/source/osfmk/console/video_console.c')
w=v.read_text()
needle='''\t\t\tnew_vinfo.v_physaddr = boot_vinfo->v_baseAddr & ~3UL;           /* Get the physical address */
#ifndef __LP64__
\t\t\tnew_vinfo.v_physaddr |= (((uint64_t) boot_vinfo->v_baseAddrHigh) << 32);
#endif
'''
assert needle in w
w=w.replace(needle, needle+'''\t\t\tkprintf("initialize_screen: b=%08llX, w=%08X, h=%08X, r=%08X, d=%08X\\n",                  /* (BRINGUP) */
\t\t\t    new_vinfo.v_physaddr, new_vinfo.v_width, new_vinfo.v_height, new_vinfo.v_rowbytes, new_vinfo.v_type);       /* (BRINGUP) */
''',1)
v.write_text(w)
# arm_init: unconditional first kprintf + probe immediately after it
a=Path('/root/yx/m23b/out/xiaomi-chopin/xnu/linux-m67/source/osfmk/arm/arm_init.c')
u=a.read_text()
u=u.replace('\tif (serial_exists) kprintf("kprintf initialized\\n");','\tkprintf("kprintf initialized\\n");\n\tyukino_psci_probe_reset();',1)
# ensure no probe after PE
u=u.replace('\tPE_create_console();\n\tyukino_psci_probe_reset();','\tPE_create_console();',1)
a.write_text(u)
print('restored; probe count',u.count('yukino_psci_probe_reset();'))
