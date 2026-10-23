#pragma once

#define LK_FONT_WIDTH 8U
#define LK_FONT_HEIGHT 16U

/* Embedded printable ASCII U+0020..U+007E, one MSB-left byte per row. */
extern const unsigned char lk_font_8x16[95][16] __attribute__((visibility("hidden")));
