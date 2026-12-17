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

#if CROSSPOINT_ACCELERATED_IMAGES != 0 && CROSSPOINT_ACCELERATED_IMAGES != 1
#error "CROSSPOINT_ACCELERATED_IMAGES must be 0 or 1"
#endif

#if defined(CONFIG_IDF_TARGET_ESP32S3) && CONFIG_IDF_TARGET_ESP32S3
#define USE_SIMD_S3_PIE CROSSPOINT_ACCELERATED_IMAGES
#else
#define USE_SIMD_S3_PIE 0
#endif
