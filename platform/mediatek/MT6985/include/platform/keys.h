#pragma once
#include <platform/pmif.h>
int mt6985_keypad_state(lk_u32 *state);
int mt6985_pmif_open(struct lk_pmif *bus);
