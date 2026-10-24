#pragma once
#include <lk/memory_map.h>
#include <lk/simplefb.h>
#include <lk/smp.h>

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
struct lk_xnu_segment { lk_u64 address, size, file_offset, file_size; lk_u32 protection; char name[16]; };
struct lk_xnu_image {
    lk_u64 virtual_base, size, entry;
    lk_u32 count;
    struct lk_xnu_segment segments[LK_XNU_MAX_SEGMENTS];
};
struct lk_xnu_boot {
    int status;
    lk_u64 physical_base, size, entry;
    const char *unavailable;
    lk_u64 virtual_base, allocation_size, memory_size;
    lk_u64 args, adt, ramdisk, ramdisk_size, stack_top;
    lk_u32 adt_size;
    int ready;
};
struct lk_xnu_environment {
    lk_u64 actual_ram;
    lk_u64 boot_affinity;
    const struct lk_framebuffer *framebuffer;
    const struct lk_smp_result *smp;
};
struct lk_xnu_profile {
    const char *model, *compatible;
    /* NULL only after this platform's real XNU interrupt/timer/MMU port is
     * available. An accepted Mach-O is not evidence of platform compatibility. */
    const char *unavailable;
};
void lk_platform_xnu_profile(struct lk_xnu_profile *profile);
/* No physical access; output is cleared on failure. Input must remain immutable
 * through copying. This is structural validation, not signature verification. */
int lk_xnu_inspect(const void *source, lk_u64 size, struct lk_xnu_image *image);
/* Revalidates source and claims destination before any write. Source must be
 * inside a reserved RAM bank, destination must be usable RAM. On error no RAM
 * or map is changed. Copies file-backed segments, zeroes BSS and image holes.
 * Destination is never released/reused while a menu can reference it. */
int lk_xnu_load(const void *source, lk_u64 source_size, struct lk_memory_map *map,
                 lk_u64 physical_base, struct lk_xnu_boot *boot);
int lk_xnu_load_with_tail(const void *source, lk_u64 source_size, struct lk_memory_map *map,
                           lk_u64 physical_base, lk_u64 tail_size, struct lk_xnu_boot *boot);
/* Called once before the menu. A loaded image alone is NOT a ready handoff:
 * Apple ADT, boot_args and secondary-CPU ownership are mandatory too. */
void lk_xnu_prepare(struct lk_memory_map *map, struct lk_memory_range source,
                          const struct lk_xnu_environment *environment, struct lk_xnu_boot *boot);
int lk_xnu_arch_check(void);
lk_u64 lk_xnu_arch_affinity(void);
/* Menu callback: no discovery, allocation, parsing or CPU_OFF here. */
_Noreturn void lk_xnu_enter(void *context) __attribute__((visibility("hidden")));
_Noreturn void lk_xnu_jump(lk_u64 entry, lk_u64 args, lk_u64 stack_top)
    __attribute__((visibility("hidden")));
