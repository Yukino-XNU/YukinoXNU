from pathlib import Path
import difflib
up=Path('/root/yx/m23b/xnu/upstream/osfmk/arm/pmap/pmap.c')
orig=up.read_text()
marker='\tvaddr = virt;\n\tpaddr = start;'
formal='''\tif ((start == 0x78E0C000ULL || start == 0x453EC000ULL) &&
\t    (end - start) == 0x9F8000ULL) {
\t\tunsigned check_pages = 0, check_missing = 0, check_valid = 0;
\t\tunsigned check_invalid = 0, check_compressed = 0, check_abnormal = 0;
\t\tfor (vm_offset_t pv = virt, pp = start; pp < end; pv += PAGE_SIZE, pp += PAGE_SIZE) {
\t\t\tpt_entry_t *pre = pmap_pte(kernel_pmap, pv);
\t\t\tcheck_pages++;
\t\t\tif (pre == PT_ENTRY_NULL) { check_missing++; continue; }
\t\t\tpt_entry_t e = *pre;
\t\t\tunsigned type = (unsigned)(e & ARM_PTE_TYPE);
\t\t\tif (ARM_PTE_IS_COMPRESSED(e, pre)) check_compressed++;
\t\t\telse if (type == 0) check_invalid++;
\t\t\telse if (type == ARM_PTE_TYPE_VALID) check_valid++;
\t\t\telse check_abnormal++;
\t\t}
\t\tint pre_hvc = 0;
\t\tPE_parse_boot_argn("yukino-psci-hvc", &pre_hvc, sizeof(pre_hvc));
\t\textern void yukino_psci_precheck_reset(unsigned, int);
\t\tunsigned pre_delay = 6u;
\t\tif (check_missing || check_compressed || check_abnormal || check_pages != 638u)
\t\t\tpre_delay = check_missing ? 12u : 15u;
\t\telse if (check_valid)
\t\t\tpre_delay = 9u;
\t\tyukino_psci_precheck_reset(pre_delay, pre_hvc);
\t}
'''
base=orig.replace(marker, formal+marker,1)
old='\t\tunsigned pre_delay = 6u;'
force='''\t\tint pre_force = 0;
\t\tPE_parse_boot_argn("yukino-pte-force", &pre_force, sizeof(pre_force));
\t\tif (pre_force == 1) { check_valid = 1; check_invalid = 637; }
\t\telse if (pre_force == 2) { check_missing = 1; check_invalid = 637; }
\t\telse if (pre_force == 3) { check_compressed = 1; check_invalid = 637; }
'''+old
mod=base.replace(old, force,1)
out=Path('/root/yx/m23b/devices/mediatek/xiaomi-chopin/xnu/8796/0099-qemu-pte-force.patch')
out.write_text(''.join(difflib.unified_diff(base.splitlines(True),mod.splitlines(True),fromfile='a/osfmk/arm/pmap/pmap.c',tofile='b/osfmk/arm/pmap/pmap.c')))
print('force patch fixed', out)
