// Original ColorMFA assets extracted from _sharan_flash_.fdata (version 2.0.0).
#pragma once

#include <Arduino.h>
#include <stdint.h>

struct AssetBlob {
  const uint8_t *data;   // LZ4 block in PROGMEM
  uint32_t compSize;
  uint32_t rawSize;
};

struct MaskIcon {
  uint16_t id;           // record number in .fdata
  uint8_t w, h;
  const uint8_t *mask;   // 5-bit alpha mask, row-major
};

enum OrigStringId : uint8_t {
  ORIG_STR_GAUGES = 0,
  ORIG_STR_SETTINGS,
  ORIG_STR_BACKGROUND,
  ORIG_STR_LANGUAGE,
  ORIG_STR_COLORS,
  ORIG_STR_MENU,
  ORIG_STR_BRIGHTNESS,
  ORIG_STR_MAIN_SCREEN,
  ORIG_STR_RESET,
  ORIG_STR_SYSTEM,
  ORIG_STR_ABOUT,
  ORIG_STR_VERSION,
  ORIG_STR_PROFILE,
  ORIG_STR_DARK,
  ORIG_STR_NO_PATTERN,
  ORIG_STR_CAR_TOP,
  ORIG_STR_CAR_SIDE,
  ORIG_STR_NO_CAR,
  ORIG_STR_COUNT
};

// Decode standard LZ4 block from PROGMEM into RAM.
bool assetsLz4Decode(uint8_t *dst, uint32_t rawSize, const uint8_t *src, uint32_t compSize);

extern const AssetBlob g_bgAssets[12];
extern const uint16_t g_gaugeFaceIds[8];
extern const AssetBlob g_gaugeFaceAssets[8];
extern const AssetBlob g_carAssets[2];
extern const MaskIcon g_maskIcons[];
extern const uint16_t g_maskIconCount;
extern const char *const g_origStrings[ORIG_STR_COUNT];
