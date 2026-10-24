#pragma once
#include <lk/simplefb.h>
int yukino_console_probe(void);
void yukino_console_putc(unsigned char);
int yukino_display_init(const struct lk_framebuffer *);
int yukino_display_present(void);
