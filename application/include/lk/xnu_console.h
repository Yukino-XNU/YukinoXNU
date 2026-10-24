#pragma once
#include <lk/simplefb.h>
/* Preparation installs final-kernel mappings without dereferencing them. */
typedef void *(*yukino_console_mapper)(lk_u64, lk_u64, int);
int yukino_console_prepare(yukino_console_mapper);
int yukino_console_activate(void);
int yukino_console_probe(void);
void yukino_console_putc(unsigned char);
void yukino_console_early_putc(unsigned char);
int yukino_console_stage(unsigned);
int yukino_display_prepare(yukino_console_mapper);
int yukino_display_activate(const struct lk_framebuffer *);
int yukino_display_present(void);
