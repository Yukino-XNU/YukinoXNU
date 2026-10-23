#pragma once

/* Required by compiler-generated freestanding C structure copies. */
void *memcpy(void *destination, const void *source, __SIZE_TYPE__ size);
void *memset(void *destination, int value, __SIZE_TYPE__ size);
