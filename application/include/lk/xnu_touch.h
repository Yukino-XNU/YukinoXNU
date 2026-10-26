#pragma once
#include <lk/goodix.h>
int yukino_touch_open(void (*delay_ms)(unsigned));
int yukino_touch_poll(struct lk_touch_frame *);
void yukino_touch_bounds(lk_u32 *,lk_u32 *);
