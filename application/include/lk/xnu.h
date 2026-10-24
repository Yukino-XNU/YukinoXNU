#pragma once
#include <lk/memory_map.h>

/* Plain, already linked ARM64 Mach-O only. Compressed kernelcaches, arm64e,
 * filesets and unresolved relocations must be handled before this interface.
 * Constants describe our bounded loader, not MT6985 physical addresses. */
#define LK_XNU_MAX_SEGMENTS 32U
#define LK_XNU_MAX_IMAGE (512ULL * 1024 * 1024)
#define LK_XNU_PAGE_SIZE 16384ULL
#define LK_XNU_BASE_ALIGN (32ULL * 1024 * 1024)
enum lk_xnu_status {
    LK_XNU_OK, LK_XNU_INVALID = -1, LK_XNU_UNSUPPORTED = -2,
    LK_XNU_NO_MEMORY = -3, LK_XNU_NO_KERNEL = -4, LK_XNU_HANDOFF_MISSING = -5,
};
struct lk_xnu_segment { lk_u64 address, size, file_offset, file_size; lk_u32 protection; };
struct lk_xnu_image {
    lk_u64 virtual_base, size, entry;
    lk_u32 count;
    struct lk_xnu_segment segments[LK_XNU_MAX_SEGMENTS];
};
struct lk_xnu_boot {
    int status;
    lk_u64 physical_base, size, entry;
    const char *unavailable;
};
/* No physical access; output is cleared on failure. Input must remain immutable
 * through copying. This is structural validation, not signature verification. */
int lk_xnu_inspect(const void *source, lk_u64 size, struct lk_xnu_image *image);
/* Revalidates source and claims destination before any write. Source must be
 * inside a reserved RAM bank, destination must be usable RAM. On error no RAM
 * or map is changed. Copies file-backed segments, zeroes BSS and image holes.
 * Destination is never released/reused while a menu can reference it. */
int lk_xnu_load(const void *source, lk_u64 source_size, struct lk_memory_map *map,
                 lk_u64 physical_base, struct lk_xnu_boot *boot);
/* Called once before the menu. A loaded image alone is NOT a ready handoff:
 * Apple ADT, boot_args and secondary-CPU ownership are mandatory too. */
void lk_xnu_prepare(struct lk_memory_map *map, struct lk_memory_range source,
                     struct lk_xnu_boot *boot);
