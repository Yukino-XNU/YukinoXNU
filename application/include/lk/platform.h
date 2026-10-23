#pragma once

/* Never touch an MMIO address until a platform implementation verifies it. */
void lk_platform_puts(const char *text);
