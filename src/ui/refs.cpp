#include "refs.h"

#include <LittleFS.h>
#include <FS.h>
#include <JPEGDEC.h>
#include <stdio.h>
#include <string.h>

#include "display.h"
#include "refs_data.h"

static bool s_ready = false;
static JPEGDEC s_jpeg;

static int jpegDrawCb(JPEGDRAW *pDraw) {
  gfx->draw16bitRGBBitmap(pDraw->x, pDraw->y, (uint16_t *)pDraw->pPixels,
                          pDraw->iWidth, pDraw->iHeight);
  return 1;
}

bool refsInit() {
  s_ready = LittleFS.begin(true);
  if (!s_ready) {
    Serial.println("[FS] LittleFS mount failed");
    return false;
  }
  Serial.printf("[FS] LittleFS mounted, total=%u used=%u, refs=%d\n",
                (unsigned)LittleFS.totalBytes(), (unsigned)LittleFS.usedBytes(),
                REF_IMAGES_COUNT);
  return true;
}

bool refsReady() { return s_ready; }
int refCount() { return REF_IMAGES_COUNT; }

int refFind(const char *stem) {
  if (!stem) return -1;
  char name[48];
  snprintf(name, sizeof(name), "%s.jpg", stem);
  for (int i = 0; i < REF_IMAGES_COUNT; i++) {
    if (strcmp(REF_IMAGES[i].file, name) == 0) return i;
  }
  return -1;
}

const char *refFile(int idx) {
  if (idx < 0 || idx >= REF_IMAGES_COUNT) return "";
  return REF_IMAGES[idx].file;
}

const char *refTitle(int idx) {
  if (idx < 0 || idx >= REF_IMAGES_COUNT) return "";
  return REF_IMAGES[idx].title;
}

bool refDraw(int idx) {
  if (!s_ready || idx < 0 || idx >= REF_IMAGES_COUNT) return false;
  char path[64];
  snprintf(path, sizeof(path), "/ref/%s", REF_IMAGES[idx].file);
  File f = LittleFS.open(path, "r");
  if (!f) {
    Serial.printf("[REF] missing %s\n", path);
    return false;
  }
  size_t sz = f.size();
  if (sz == 0 || sz > 512 * 1024) {
    Serial.printf("[REF] bad size %s (%u)\n", path, (unsigned)sz);
    f.close();
    return false;
  }
  // Keep the JPEG bytes in a persistent buffer: JPEGDEC reads from it while decoding.
  static uint8_t *s_buf = nullptr;
  static size_t s_cap = 0;
  if (sz > s_cap) {
    uint8_t *nb = (uint8_t *)ps_malloc(sz);
    if (!nb) nb = (uint8_t *)malloc(sz);
    if (!nb) {
      Serial.println("[REF] out of memory");
      f.close();
      return false;
    }
    if (s_buf) free(s_buf);
    s_buf = nb;
    s_cap = sz;
  }
  size_t rd = f.read(s_buf, sz);
  f.close();
  if (rd != sz) {
    Serial.printf("[REF] short read %s\n", path);
    return false;
  }

  bool ok = false;
  if (s_jpeg.openRAM(s_buf, (int)sz, jpegDrawCb)) {
    s_jpeg.setPixelType(RGB565_LITTLE_ENDIAN);
    int rc = s_jpeg.decode(0, 0, 0);
    ok = (rc != 0);
    if (!ok) {
      Serial.printf("[REF] decode error %s (err=%d)\n", path, s_jpeg.getLastError());
    }
    s_jpeg.close();
  } else {
    Serial.printf("[REF] open error %s (err=%d)\n", path, s_jpeg.getLastError());
  }
  return ok;
}
