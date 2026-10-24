#include <lk/xnu.h>

void lk_xnu_prepare(struct lk_memory_map *map, struct lk_memory_range source,
                     struct lk_xnu_boot *boot)
{
    if (!boot) return;
    *boot = (struct lk_xnu_boot){.status = LK_XNU_NO_KERNEL,
        .unavailable = "XNU kernel payload missing"};
    if (!source.size) return;
    if (!map || !source.base || source.size > ~(lk_u64)0 - source.base ||
        map->bank_count > LK_MEMORY_MAX_BANKS || map->reserved_count > LK_MEMORY_MAX_RESERVED) {
        boot->status = LK_XNU_INVALID; boot->unavailable = "XNU payload RAM bounds invalid"; return;
    }
    int ram = 0, reserved = 0;
    for (lk_u32 i = 0; i < map->bank_count; ++i)
        if (lk_memory_range_contains(&map->banks[i], &source)) ram = 1;
    for (lk_u32 i = 0; i < map->reserved_count; ++i)
        if (lk_memory_range_contains(&map->reserved[i], &source)) reserved = 1;
    if (!ram || !reserved) {
        boot->status = LK_XNU_INVALID; boot->unavailable = "XNU payload is not reserved RAM"; return;
    }
    struct lk_xnu_image image;
    int status = lk_xnu_inspect((const void *)(lk_uptr)source.base, source.size, &image);
    if (status) {
        boot->status = status;
        boot->unavailable = status == LK_XNU_UNSUPPORTED ? "XNU payload format or relocations unsupported" :
                                                         "XNU Mach-O validation failed";
        return;
    }
    lk_u64 base;
    if (lk_memory_find(map, image.size, LK_XNU_BASE_ALIGN, LK_XNU_BASE_ALIGN, ~(lk_u64)0, &base)) {
        boot->status = LK_XNU_NO_MEMORY; boot->unavailable = "No safe RAM range for XNU"; return;
    }
    status = lk_xnu_load((const void *)(lk_uptr)source.base, source.size, map, base, boot);
    if (status) {
        boot->status = status; boot->unavailable = "XNU memory claim or load refused"; return;
    }
    /* Do not expose an executable menu action until the MT6985 XNU port has
     * its Apple ADT/boot_args and a verified secondary-CPU shutdown contract.
     * lk_boot_status is a debugger record and must never be passed as boot_args.
     * No fake Apple SoC ID, guessed peripheral map or unchecked branch. */
    boot->status = LK_XNU_HANDOFF_MISSING;
    boot->unavailable = "XNU loaded; Apple ADT / boot_args / CPU handoff not ready";
}
