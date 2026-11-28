# LK-side payload decompression: a shared gzip inflate and the cached decode
# window (identity-mapped, D-cache on) that makes multi-megabyte streams viable.
MODULE_SOURCES += application/compress/gzip.c \
    application/compress/window.c
