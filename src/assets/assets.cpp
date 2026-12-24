#include "assets.h"

#include <Arduino.h>

bool assetsLz4Decode(uint8_t *dst, uint32_t rawSize, const uint8_t *src, uint32_t compSize) {
  uint32_t si = 0, di = 0;
  while (si < compSize) {
    uint8_t tok = pgm_read_byte(src + si++);
    uint32_t lit = tok >> 4;
    if (lit == 15) {
      uint8_t b;
      do {
        if (si >= compSize) return false;
        b = pgm_read_byte(src + si++);
        lit += b;
      } while (b == 255);
    }
    if (di + lit > rawSize || si + lit > compSize) return false;
    for (uint32_t i = 0; i < lit; i++) dst[di++] = pgm_read_byte(src + si++);
    if (si >= compSize) break;
    if (si + 2 > compSize) return false;
    uint16_t off = (uint16_t)pgm_read_byte(src + si) |
                   ((uint16_t)pgm_read_byte(src + si + 1) << 8);
    si += 2;
    uint32_t ml = tok & 15;
    if (ml == 15) {
      uint8_t b;
      do {
        if (si >= compSize) return false;
        b = pgm_read_byte(src + si++);
        ml += b;
      } while (b == 255);
    }
    ml += 4;
    if (off == 0 || off > di || di + ml > rawSize) return false;
    for (uint32_t i = 0; i < ml; i++) {
      dst[di] = dst[di - off];
      di++;
    }
  }
  return di == rawSize;
}
