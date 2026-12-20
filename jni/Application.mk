# Galaxy Pocket (GT-S5300): ARM11 / ARMv6, Android 2.3.6 (API 10)
APP_ABI := armeabi
APP_PLATFORM := android-9
APP_STL := gnustl_static
APP_OPTIM := release
APP_CFLAGS := -O2 -march=armv6 -mfpu=vfp -mfloat-abi=softfp
APP_CPPFLAGS := -fno-exceptions -fno-rtti
