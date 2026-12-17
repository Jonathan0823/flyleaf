#pragma once

#if defined(ARDUINO) || defined(ESP_PLATFORM)
#include <sdkconfig.h>
#endif

// The scalar kernels in ImageOps.cpp are the reference and are always built.
// The ESP32-S3 vector (PIE) variants are selected at build time on that target
// only. Define CROSSPOINT_ACCELERATED_IMAGES=0 to force the scalar path there.
#ifndef CROSSPOINT_ACCELERATED_IMAGES
#define CROSSPOINT_ACCELERATED_IMAGES 1
#endif

// The C++ and assembler preprocessors evaluate some tokens differently ("true" is 1 in C++ and 0 in assembly), so
// the raw value is never used in an #if. It is pasted between a prefix and a suffix: only the single tokens 0 and 1
// form a defined name. A multi-token value such as 0+true becomes "CP_ACCEL_VALID_0 + true_CP_END", where neither
// end is defined, so it either evaluates to 0 or is not a valid expression, and the build fails here. The backend is
// then selected from the same table, so both preprocessors see the same literal.
#define CP_ACCEL_VALID_0_CP_END 1
#define CP_ACCEL_VALID_1_CP_END 1
#define CP_ACCEL_VALUE_0_CP_END 0
#define CP_ACCEL_VALUE_1_CP_END 1
#define CP_ACCEL_PASTE_(prefix, x) prefix##x##_CP_END
#define CP_ACCEL_PASTE(prefix, x) CP_ACCEL_PASTE_(prefix, x)
#if !CP_ACCEL_PASTE(CP_ACCEL_VALID_, CROSSPOINT_ACCELERATED_IMAGES)
#error "CROSSPOINT_ACCELERATED_IMAGES must be 0 or 1"
#endif
#define CP_ACCEL_ENABLED CP_ACCEL_PASTE(CP_ACCEL_VALUE_, CROSSPOINT_ACCELERATED_IMAGES)

#if defined(CONFIG_IDF_TARGET_ESP32S3) && CONFIG_IDF_TARGET_ESP32S3
#define USE_SIMD_S3_PIE CP_ACCEL_ENABLED
#else
#define USE_SIMD_S3_PIE 0
#endif
