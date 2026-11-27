from pathlib import Path
k=Path('/root/yx/m23b/out/xiaomi-chopin/xnu/linux-m67/source/pexpert/arm/pe_kprintf.c')
s=k.read_text()
if 'kprintf_noop' not in s:
    s=s.replace('static void serial_putc_crlf(char c);','static void serial_putc_crlf(char c);\nstatic void kprintf_noop(char c) { (void)c; }')
    s=s.replace('''		PE_kputc = console_write_unbuffered;''','''		/* CHOPIN has no early UART.  Do not call the video console before
		 * PE_create_console initializes it; a no-op sink is replaced when
		 * the native console is acquired. */
		PE_kputc = kprintf_noop;
		disable_serial_output = false;''',1)
    s += '\nvoid\nPE_enable_kprintf_console(void)\n{\n\tPE_kputc = console_write_unbuffered;\n}\n'
    k.write_text(s)
p=Path('/root/yx/m23b/out/xiaomi-chopin/xnu/linux-m67/source/pexpert/arm/pe_init.c')
t=p.read_text()
if 'PE_enable_kprintf_console' not in t:
    t=t.replace('void\nPE_create_console(void)\n{','void\nPE_create_console(void)\n{\n\textern void PE_enable_kprintf_console(void);',1)
    t=t.replace('\t\tinitialize_screen(NULL, kPEAcquireScreen);\n\t\treturn;','\t\tinitialize_screen(NULL, kPEAcquireScreen);\n\t\tPE_enable_kprintf_console();\n\t\treturn;',1)
    t=t.replace('\t} else {\n\t\tPE_initialize_console(&PE_state.video, kPETextMode);\n\t}\n}','\t} else {\n\t\tPE_initialize_console(&PE_state.video, kPETextMode);\n\t}\n\tPE_enable_kprintf_console();\n}',1)
    p.write_text(t)
print('kprintf fix')
