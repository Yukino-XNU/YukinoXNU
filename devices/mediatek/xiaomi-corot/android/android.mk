# Chainload: the Android payload trailer logic. The inherited-UFS GPT reader
# (android_storage.c) builds unconditionally from device.mk, because the XNU
# payload path reads its container through it as well.
DEVICE_SOURCES += devices/mediatek/xiaomi-corot/android/android.c
