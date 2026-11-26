# Display pipeline. The panel path is only needed with the
# ramoops-display diagnostic, which drives early bring-up output.
ifeq ($(DIAGNOSTIC),ramoops-display)
PLATFORM_SOURCES += platform/mediatek/MT6985/display/display.c \
    platform/mediatek/MT6985/display/display_resources.c
endif
XNU_PLATFORM_SOURCES += platform/mediatek/MT6985/display/display.c \
    platform/mediatek/MT6985/include/platform/display.h
