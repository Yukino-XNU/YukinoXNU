#include <lk/memory.h>

void *memcpy(void *destination, const void *source, __SIZE_TYPE__ size)
{
    volatile unsigned char *d = destination;
    const volatile unsigned char *s = source;
    for (__SIZE_TYPE__ i = 0; i < size; ++i) {
        d[i] = s[i];
    }
    return destination;
}

void *memset(void *destination, int value, __SIZE_TYPE__ size)
{
    volatile unsigned char *d = destination;
    for (__SIZE_TYPE__ i = 0; i < size; ++i) {
        d[i] = (unsigned char)value;
    }
    return destination;
}
