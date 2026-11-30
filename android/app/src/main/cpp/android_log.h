// Force-included into every source file of the Android build (see
// CMakeLists.txt). stdout goes nowhere on Android, so send printf() to logcat
// instead: `adb logcat -s biolab`

#ifndef BIOLAB_ANDROID_LOG_H
#define BIOLAB_ANDROID_LOG_H

#include <stdio.h>
#include <android/log.h>

#define printf(...) __android_log_print(ANDROID_LOG_INFO, "biolab", __VA_ARGS__)

#endif
