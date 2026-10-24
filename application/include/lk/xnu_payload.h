#pragma once
#include <lk/types.h>

#define LK_XNU_PAYLOAD_HEADER 96U
#define LK_XNU_MAX_RAMDISK (128ULL * 1024 * 1024)
struct lk_xnu_payload {
    const void *kernel, *ramdisk;
    lk_u64 kernel_size, ramdisk_size;
    const char *command_line;
};
/* Immutable RAM only. Accept raw Mach-O or YUKXNU01 v1 (kernel, optional
 * ramdisk, NUL-terminated command line). No physical pointers from payload. */
int lk_xnu_payload_open(const void *data, lk_u64 size, struct lk_xnu_payload *payload);
