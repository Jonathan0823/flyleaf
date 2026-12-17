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

// Token pasting accepts only the literal tokens 0 and 1, so "true" or "ON" fail in both the C++ and assembler
// preprocessors instead of being evaluated differently by each.
#define CP_ACCEL_VALID_0 1
#define CP_ACCEL_VALID_1 1
#define CP_ACCEL_CHECK_(x) CP_ACCEL_VALID_##x
#define CP_ACCEL_CHECK(x) CP_ACCEL_CHECK_(x)
#if !CP_ACCEL_CHECK(CROSSPOINT_ACCELERATED_IMAGES)
#error "CROSSPOINT_ACCELERATED_IMAGES must be 0 or 1"
#endif

#if defined(CONFIG_IDF_TARGET_ESP32S3) && CONFIG_IDF_TARGET_ESP32S3
#define USE_SIMD_S3_PIE CROSSPOINT_ACCELERATED_IMAGES
#else
#define USE_SIMD_S3_PIE 0
#endif
