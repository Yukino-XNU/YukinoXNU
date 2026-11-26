# Hardware entropy: the platform TRNG backs the secure RNG provider.
PLATFORM_SOURCES += platform/mediatek/MT6985/entropy/entropy.c
PLATFORM_FLAGS += -DLK_PLATFORM_SECURE_RNG
