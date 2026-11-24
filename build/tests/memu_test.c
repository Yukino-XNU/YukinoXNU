#include <lk/memu.h>
#include <assert.h>

static int actions;

static void action(void *context)
{
    (void)context;
    ++actions;
}

static void boot(void *context)
{
    (void)context;
}

static const char *value(void *context)
{
    (void)context;
    return "On";
}

int main(void)
{
    struct lk_memu_entry entries[4] = {
        {.name = "toggle", .action = action, .value = value},
        {.name = "ready", .boot = boot, .kernel_present = 1},
        {.name = "blocked", .unavailable = "missing", .boot = boot},
        {.name = "settings", .action = action},
    };
    struct lk_memu menu;

    assert(lk_memu_open(&menu, entries, 4) == 0);
    assert(menu.page == 0 && menu.selected == 0);
    assert(lk_memu_step(&menu, LK_MEMU_CONFIRM) == LK_MEMU_ACTION);
    assert(!menu.committed);

    menu.page = 1;
    assert(lk_memu_step(&menu, LK_MEMU_DOWN) == LK_MEMU_REDRAW);
    assert(menu.selected == 1);
    assert(menu.page == 1);
    assert(lk_memu_step(&menu, LK_MEMU_CONFIRM) == LK_MEMU_BOOT);
    assert(menu.committed);
    assert(lk_memu_step(&menu, LK_MEMU_DOWN) == LK_MEMU_IDLE);

    assert(lk_memu_open(&menu, entries, 4) == 0);
    assert(lk_memu_step(&menu, LK_MEMU_DOWN) == LK_MEMU_REDRAW);
    assert(lk_memu_step(&menu, LK_MEMU_DOWN) == LK_MEMU_REDRAW);
    assert(lk_memu_step(&menu, LK_MEMU_CONFIRM) == LK_MEMU_BLOCKED);

    assert(lk_memu_open(&menu, entries, 0) != 0);
    entries[1].action = 0;
    entries[1].boot = 0;
    entries[1].unavailable = 0;
    assert(lk_memu_open(&menu, entries, 4) != 0);
    assert(actions == 0);
    return 0;
}
