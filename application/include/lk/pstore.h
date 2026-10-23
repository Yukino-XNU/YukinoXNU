#pragma once

#include <lk/types.h>

/* Linux ramoops console ABI: little-endian DBGC, u32 start, u32 size, bytes.
 * Caller owns and validates a mapped RAM zone with ECC disabled and visible
 * stores (the ARM64 entry currently requires MMU and D-cache off). Binding
 * requires a valid existing header, replaces only this zone's old console,
 * and does not clear its unused data. Single CPU, append-only until full.
 * NULL/0 detaches. Other invalid inputs detach without writing the mapping.
 * RAM retention across bootloader/reset/power loss is not guaranteed.
 */
int lk_pstore_console_bind(volatile void *mapping, lk_u32 zone_size);
void lk_pstore_console_write(const char *text);

#ifdef LK_DEBUG
/* Read-only prefix comparison before reset: 0 match, -2 mismatch, -1 unavailable.
 * A fault disables this mapping before the exception handler can reuse it.
 */
int lk_pstore_console_check(const volatile unsigned char *expected, lk_u32 length);
#endif
