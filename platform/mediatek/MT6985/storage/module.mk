# Storage: the inherited UFS link also serves the Android payload
# trailer and the native XNU kernel.
PLATFORM_SOURCES += platform/mediatek/MT6985/storage/ufs_resources.c \
    platform/mediatek/MT6985/storage/ufs.c
XNU_PLATFORM_SOURCES += platform/mediatek/MT6985/storage/ufs.c \
    platform/mediatek/MT6985/include/platform/ufs.h
XNU_SOURCE_MAP += platform/mediatek/MT6985/storage/ufs.c=libkern/yukino/platform_ufs.c
