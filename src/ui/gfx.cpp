#include "gfx.h"

#include <Arduino.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <esp_heap_caps.h>

#include "display.h"
#include "../assets/assets.h"

const BitmapFont &F12 = font12;
const BitmapFont &F16 = font16;
const BitmapFont &F20 = font20;
// 2.0.0: main 24px font is the original extracted ColorMFA alpha font.
// Compact proportional fonts for menus and main-screen labels/text.
const BitmapFont &F24 = font24;
const BitmapFont &F24B = font24b;
const BitmapFont &F32 = font32;
const BitmapFont &F48 = font48;

static inline uint8_t cr(uint16_t c) { return (uint8_t)((c >> 11) & 0x1F) * 255 / 31; }
static inline uint8_t cg(uint16_t c) { return (uint8_t)((c >> 5) & 0x3F) * 255 / 63; }
static inline uint8_t cb(uint16_t c) { return (uint8_t)(c & 0x1F) * 255 / 31; }

static inline uint16_t rgba5551To565(uint16_t v) {
  uint16_t r = v & 31, g = (v >> 5) & 31, b = (v >> 10) & 31;
  uint16_t g6 = (uint16_t)((g << 1) | (g >> 4));
  return (uint16_t)((r << 11) | (g6 << 5) | b);
}

// Alpha blend directly into the canvas framebuffer. a = 0..31 (5-bit coverage).
static inline void blendPixel(int x, int y, uint16_t c, uint8_t a) {
  if ((unsigned)x >= UI_W || (unsigned)y >= UI_H || a == 0) return;
  uint16_t *fb = gfx->getFramebuffer();
  if (!fb) return;
  uint16_t &d = fb[y * UI_W + x];
  if (a >= 31) { d = c; return; }
  int dr = (d >> 11) & 31, dg = (d >> 5) & 63, db = d & 31;
  int sr = (c >> 11) & 31, sg = (c >> 5) & 63, sb = c & 31;
  int r = dr + (sr - dr) * a / 31;
  int g = dg + (sg - dg) * a / 31;
  int b = db + (sb - db) * a / 31;
  d = (uint16_t)((r << 11) | (g << 5) | b);
}

uint16_t blend565(uint16_t a, uint16_t b, uint8_t t) {
  int r = cr(a) + (cr(b) - cr(a)) * t / 255;
  int g = cg(a) + (cg(b) - cg(a)) * t / 255;
  int bl = cb(a) + (cb(b) - cb(a)) * t / 255;
  return C(r, g, bl);
}
uint16_t scale565(uint16_t c, uint8_t pct) {
  return C(cr(c) * pct / 100, cg(c) * pct / 100, cb(c) * pct / 100);
}

// ------------------------------------------------------------------ UTF-8
static const FontGlyph *findGlyph(const BitmapFont &f, uint32_t cp) {
  int lo = 0, hi = (int)f.count - 1;
  while (lo <= hi) {
    int mid = (lo + hi) >> 1;
    uint16_t c = f.glyphs[mid].cp;
    if (c == cp) return &f.glyphs[mid];
    if (c < cp) lo = mid + 1;
    else hi = mid - 1;
  }
  return nullptr;
}

static uint32_t nextCodepoint(const char *&s) {
  uint8_t c = (uint8_t)*s++;
  if (c < 0x80) return c;
  if ((c & 0xE0) == 0xC0) {
    uint32_t cp = (c & 0x1F) << 6;
    if (((uint8_t)*s & 0xC0) == 0x80) cp |= (*s++ & 0x3F);
    return cp;
  }
  if ((c & 0xF0) == 0xE0) {
    uint32_t cp = (c & 0x0F) << 12;
    if (((uint8_t)*s & 0xC0) == 0x80) cp |= (*s++ & 0x3F) << 6;
    if (((uint8_t)*s & 0xC0) == 0x80) cp |= (*s++ & 0x3F);
    return cp;
  }
  if ((c & 0xF8) == 0xF0) {
    uint32_t cp = (c & 0x07) << 18;
    for (int i = 0; i < 3; i++)
      if (((uint8_t)*s & 0xC0) == 0x80) cp |= (*s++ & 0x3F) << (6 * (2 - i));
    return cp;
  }
  return '?';
}

int textW(const char *s, const BitmapFont &f) {
  int w = 0;
  while (*s) {
    const FontGlyph *g = findGlyph(f, nextCodepoint(s));
    if (g) w += g->adv;
  }
  return w;
}

static void drawAlphaGlyph(int x, int y, const FontGlyph *g, const BitmapFont &f,
                           uint16_t color) {
  const uint8_t *bm = f.bitmap + g->off;
  int idx = 0;
  for (int yy = 0; yy < g->h; yy++) {
    for (int xx = 0; xx < g->w; xx++, idx++) {
      uint8_t nb = pgm_read_byte(bm + (idx >> 1));
      uint8_t a = (idx & 1) ? (uint8_t)(nb >> 4) : (uint8_t)(nb & 15);
      if (a) blendPixel(x + g->xoff + xx, y + g->yoff + yy, color, (uint8_t)(a * 2));
    }
  }
}

void text(int x, int y, const char *s, const BitmapFont &f, uint16_t color) {
  while (*s) {
    const FontGlyph *g = findGlyph(f, nextCodepoint(s));
    if (!g) continue;
    if (g->w && g->h) {
      if (f.alpha) drawAlphaGlyph(x, y, g, f, color);
      else gfx->drawBitmap(x + g->xoff, y + g->yoff, f.bitmap + g->off, g->w, g->h, color);
    }
    x += g->adv;
  }
}

void textC(int cx, int y, const char *s, const BitmapFont &f, uint16_t color) {
  text(cx - textW(s, f) / 2, y, s, f, color);
}
void textR(int rx, int y, const char *s, const BitmapFont &f, uint16_t color) {
  text(rx - textW(s, f), y, s, f, color);
}

void textScaledC(int cx, int y, const char *s, const BitmapFont &f, uint16_t color,
                 uint16_t scalePct) {
  if (!s || !*s) return;
  if (f.alpha || scalePct == 100) {
    textC(cx, y, s, f, color);
    return;
  }
  int total = 0;
  for (const char *p = s; *p;) {
    uint32_t cp = nextCodepoint(p);
    const FontGlyph *g = findGlyph(f, cp);
    if (g) total += (g->adv * scalePct + 50) / 100;
  }
  int x = cx - total / 2;
  for (const char *p = s; *p;) {
    uint32_t cp = nextCodepoint(p);
    const FontGlyph *g = findGlyph(f, cp);
    if (!g) continue;
    if (g->w && g->h) {
      int gx = x + (g->xoff * scalePct) / 100;
      int gy = y + (g->yoff * scalePct) / 100;
      const uint8_t *bm = f.bitmap + g->off;
      // The legacy bitmap fonts store rows byte-aligned (stride = ceil(w/8)).
      int stride = (g->w + 7) / 8;
      for (int sy = 0; sy < g->h; sy++) {
        int dy0 = gy + (sy * scalePct) / 100;
        int dy1 = gy + ((sy + 1) * scalePct) / 100;
        if (dy1 <= dy0) dy1 = dy0 + 1;
        for (int sx = 0; sx < g->w; sx++) {
          if (!(bm[sy * stride + (sx >> 3)] & (0x80 >> (sx & 7)))) continue;
          int dx0 = gx + (sx * scalePct) / 100;
          int dx1 = gx + ((sx + 1) * scalePct) / 100;
          if (dx1 <= dx0) dx1 = dx0 + 1;
          gfx->fillRect(dx0, dy0, dx1 - dx0, dy1 - dy0, color);
        }
      }
    }
    x += (g->adv * scalePct + 50) / 100;
  }
}

// Original main-screen "Отражение": vertically mirrored copy of the value,
// limited to the lower half of the digit height and fading to background.
void textScaledReflectC(int cx, int y, const char *s, const BitmapFont &f,
                        uint16_t color, uint16_t scalePct) {
  if (!s || !*s || scalePct == 0) return;
  int sc = f.alpha ? 100 : (int)scalePct;

  int total = 0;
  for (const char *p = s; *p;) {
    const FontGlyph *g = findGlyph(f, nextCodepoint(p));
    if (g) total += (g->adv * sc + 50) / 100;
  }
  int xStart = cx - total / 2;

  int inkTop = 1000000, inkBottom = -1000000;
  for (const char *p = s; *p;) {
    const FontGlyph *g = findGlyph(f, nextCodepoint(p));
    if (!g || !g->w || !g->h) continue;
    int gy = y + (g->yoff * sc) / 100;
    int bottom = gy + (g->h * sc) / 100;
    if (gy < inkTop) inkTop = gy;
    if (bottom > inkBottom) inkBottom = bottom;
  }
  if (inkBottom <= inkTop) return;
  int height = (inkBottom - inkTop) / 2;
  if (height < 1) height = 1;
  int axis = inkBottom;
  int reflEnd = axis + height;
  if (axis >= UI_H) return;

  // Row alpha 18..0 (about 58% at the top, fading out at half height).
  auto rowAlpha = [&](int yy) -> uint8_t {
    int offs = yy - axis;
    if (offs < 0 || offs >= height) return 0;
    return (uint8_t)(18 * (height - offs) / height);
  };

  int x = xStart;
  for (const char *p = s; *p;) {
    const FontGlyph *g = findGlyph(f, nextCodepoint(p));
    if (!g) continue;
    if (g->w && g->h) {
      int gx = x + (g->xoff * sc) / 100;
      int gy = y + (g->yoff * sc) / 100;
      const uint8_t *bm = f.bitmap + g->off;
      if (f.alpha) {
        int idx = 0;
        for (int sy = 0; sy < g->h; sy++) {
          int dy0 = gy + (sy * sc) / 100;
          int dy1 = gy + ((sy + 1) * sc) / 100;
          if (dy1 <= dy0) dy1 = dy0 + 1;
          int ry0 = 2 * axis - dy1;
          int ry1 = 2 * axis - dy0;
          for (int sx = 0; sx < g->w; sx++, idx++) {
            uint8_t nb = pgm_read_byte(bm + (idx >> 1));
            uint8_t ga = (idx & 1) ? (uint8_t)(nb >> 4) : (uint8_t)(nb & 15);
            if (!ga) continue;
            int dx0 = gx + (sx * sc) / 100;
            int dx1 = gx + ((sx + 1) * sc) / 100;
            if (dx1 <= dx0) dx1 = dx0 + 1;
            for (int yy = ry0; yy < ry1; yy++) {
              uint8_t ra = rowAlpha(yy);
              if (!ra) continue;
              uint8_t a = (uint8_t)(ga * ra / 15);
              for (int xx = dx0; xx < dx1; xx++) blendPixel(xx, yy, color, a);
            }
          }
        }
      } else {
        int stride = (g->w + 7) / 8;
        for (int sy = 0; sy < g->h; sy++) {
          int dy0 = gy + (sy * sc) / 100;
          int dy1 = gy + ((sy + 1) * sc) / 100;
          if (dy1 <= dy0) dy1 = dy0 + 1;
          int ry0 = 2 * axis - dy1;
          int ry1 = 2 * axis - dy0;
          if (ry1 <= axis || ry0 >= reflEnd) continue;
          for (int sx = 0; sx < g->w; sx++) {
            if (!(bm[sy * stride + (sx >> 3)] & (0x80 >> (sx & 7)))) continue;
            int dx0 = gx + (sx * sc) / 100;
            int dx1 = gx + ((sx + 1) * sc) / 100;
            if (dx1 <= dx0) dx1 = dx0 + 1;
            for (int yy = ry0; yy < ry1; yy++) {
              uint8_t ra = rowAlpha(yy);
              if (!ra) continue;
              for (int xx = dx0; xx < dx1; xx++) blendPixel(xx, yy, color, ra);
            }
          }
        }
      }
    }
    x += (g->adv * sc + 50) / 100;
  }
}

static int glyphAdv(const BitmapFont &f, uint32_t cp) {
  const FontGlyph *g = findGlyph(f, cp);
  return g ? g->adv : 0;
}

int textWClamp(const char *s, const BitmapFont &f, int maxW) {
  int w = 0;
  while (*s) {
    int a = glyphAdv(f, nextCodepoint(s));
    if (w + a > maxW) break;
    w += a;
  }
  return w;
}

void drawEllipsis(int x, int y, int maxW, const char *s, const BitmapFont &f,
                  uint16_t color) {
  if (textW(s, f) <= maxW) {
    text(x, y, s, f, color);
    return;
  }
  char buf[128];
  int len = (int)strlen(s);
  if (len > (int)sizeof(buf) - 2) len = sizeof(buf) - 2;
  memcpy(buf, s, len);
  buf[len] = 0;
  while (len > 0) {
    // Cut at a UTF-8 boundary.
    while (len > 0 && ((uint8_t)buf[len] & 0xC0) == 0x80) len--;
    buf[len] = 0;
    char tmp[132];
    snprintf(tmp, sizeof(tmp), "%s…", buf);
    if (textW(tmp, f) <= maxW) {
      text(x, y, tmp, f, color);
      return;
    }
    if (len == 0) break;
    len--;
  }
}
void drawEllipsisC(int cx, int y, int maxW, const char *s, const BitmapFont &f,
                   uint16_t color) {
  int w = textW(s, f);
  if (w <= maxW) {
    textC(cx, y, s, f, color);
    return;
  }
  drawEllipsis(cx - maxW / 2, y, maxW, s, f, color);
}
void drawEllipsisR(int rx, int y, int maxW, const char *s, const BitmapFont &f,
                   uint16_t color) {
  int w = textW(s, f);
  if (w <= maxW) {
    textR(rx, y, s, f, color);
    return;
  }
  // Draw a right-aligned truncated copy.
  char buf[128];
  int len = (int)strlen(s);
  if (len > (int)sizeof(buf) - 2) len = sizeof(buf) - 2;
  memcpy(buf, s, len);
  buf[len] = 0;
  while (len > 0) {
    while (len > 0 && ((uint8_t)buf[len] & 0xC0) == 0x80) len--;
    buf[len] = 0;
    char tmp[132];
    snprintf(tmp, sizeof(tmp), "…%s", buf + (len > 12 ? len - 12 : 0));
    if (textW(tmp, f) <= maxW) {
      textR(rx, y, tmp, f, color);
      return;
    }
    if (len == 0) break;
    len--;
  }
}

int drawWrapped(int x, int y, int maxW, const char *s, const BitmapFont &f,
                uint16_t color, int lineGap, int maxLines) {
  if (!s || !*s) return 0;
  int lines = 0;
  const char *p = s;
  while (*p && (maxLines <= 0 || lines < maxLines)) {
    while (*p == ' ') p++;
    const char *lineStart = p;
    const char *lastSpace = nullptr;
    const char *q = p;
    int w = 0;
    while (*q) {
      const char *cpStart = q;
      uint32_t cp = nextCodepoint(q);
      int a = glyphAdv(f, cp);
      if (w + a > maxW && q > lineStart) {
        if (lastSpace && lastSpace > lineStart) {
          q = lastSpace;
          p = lastSpace + 1;
        } else {
          p = cpStart;
        }
        break;
      }
      if (cp == ' ') lastSpace = cpStart;
      w += a;
      if (cp == '\n') {
        p = cpStart + 1;
        q = p;
        break;
      }
      p = q;
      if (!*q) break;
    }
    if (q == lineStart) {  // avoid infinite loop on a very long word
      uint32_t cp = nextCodepoint(p);
      (void)cp;
    }
    char line[160];
    int n = (int)(p - lineStart);
    if (n > (int)sizeof(line) - 1) n = sizeof(line) - 1;
    memcpy(line, lineStart, n);
    line[n] = 0;
    // Trim trailing spaces.
    while (n > 0 && line[n - 1] == ' ') line[--n] = 0;
    if (n > 0) {
      text(x, y, line, f, color);
      y += f.lineHeight + lineGap;
      lines++;
    }
    if (p <= lineStart) break;
  }
  return lines;
}

// ------------------------------------------------------------------ primitives
void hline(int x, int y, int w, uint16_t c) { gfx->drawFastHLine(x, y, w, c); }

// Horizontal line whose alpha fades smoothly to zero at both ends.
void hlineFade(int x, int y, int w, uint16_t c, int fadeW) {
  if (w <= 0) return;
  if (fadeW < 1) fadeW = 1;
  if (fadeW > w / 2) fadeW = w / 2;
  for (int i = 0; i < w; i++) {
    int d = i;
    int dr = w - 1 - i;
    int edge = d < dr ? d : dr;
    int a;
    if (edge >= fadeW) {
      a = 31;
    } else {
      // smoothstep 0..1, mapped to 5-bit coverage
      int t = edge * 255 / fadeW;
      int s = t * t * (3 * 255 - 2 * t) / (255 * 255);
      a = s * 31 / 255;
    }
    blendPixel(x + i, y, c, (uint8_t)a);
  }
}

void vline(int x, int y, int h, uint16_t c) { gfx->drawFastVLine(x, y, h, c); }

void vgradient(int x, int y, int w, int h, uint16_t top, uint16_t bottom) {
  if (h <= 0) return;
  for (int i = 0; i < h; i++) {
    uint16_t c = blend565(top, bottom, (uint8_t)(i * 255 / (h > 1 ? h - 1 : 1)));
    gfx->drawFastHLine(x, y + i, w, c);
  }
}

void roundFrame(int x, int y, int w, int h, int r, uint16_t border, uint16_t fill) {
  gfx->fillRoundRect(x, y, w, h, r, fill);
  gfx->drawRoundRect(x, y, w, h, r, border);
}

void drawArrow(int x, int y, int size, int dir, uint16_t color) {
  int h = size / 2;
  switch (dir) {
    case 0:  // up
      gfx->fillTriangle(x, y - h, x - h, y + h, x + h, y + h, color);
      break;
    case 1:  // down
      gfx->fillTriangle(x, y + h, x - h, y - h, x + h, y - h, color);
      break;
    case 2:  // left
      gfx->fillTriangle(x - h, y, x + h, y - h, x + h, y + h, color);
      break;
    default:  // right
      gfx->fillTriangle(x + h, y, x - h, y - h, x - h, y + h, color);
      break;
  }
}

void drawCheck(int x, int y, int size, uint16_t color) {
  int s = size;
  gfx->drawLine(x + s * 15 / 100, y + s * 52 / 100, x + s * 40 / 100, y + s * 78 / 100, color);
  gfx->drawLine(x + s * 16 / 100, y + s * 53 / 100, x + s * 41 / 100, y + s * 79 / 100, color);
  gfx->drawLine(x + s * 40 / 100, y + s * 78 / 100, x + s * 86 / 100, y + s * 20 / 100, color);
  gfx->drawLine(x + s * 41 / 100, y + s * 79 / 100, x + s * 87 / 100, y + s * 21 / 100, color);
}

void drawCross(int x, int y, int size, uint16_t color) {
  int h = size / 2;
  gfx->drawLine(x - h, y - h, x + h, y + h, color);
  gfx->drawLine(x - h, y + h, x + h, y - h, color);
}

// ------------------------------------------------------------------ background
void drawBackground(uint8_t style) {
  // 2.0.0: original ColorMFA backgrounds (decoded straight into the canvas buffer).
  if (style >= 3 && style < BG_STYLE_COUNT) {
    int idx = (int)style - 3;
    uint8_t *fb = (uint8_t *)gfx->getFramebuffer();
    if (fb && idx < 12 &&
        assetsLz4Decode(fb, g_bgAssets[idx].rawSize, g_bgAssets[idx].data,
                        g_bgAssets[idx].compSize)) {
      return;
    }
  }
  gfx->fillScreen(g_theme.bg);
  if (style == 2) return;
  // Subtle diagonal panels, similar to the original ColorMFA background.
  uint16_t d1 = blend565(g_theme.bg, C(50, 50, 55), 28);
  uint16_t d2 = blend565(g_theme.bg, C(32, 32, 38), 22);
  gfx->fillTriangle(0, 110, 210, 480, 0, 480, d2);
  gfx->fillTriangle(320, 40, 320, 430, 90, 480, d1);
  gfx->fillTriangle(0, 0, 320, 0, 0, 120, d2);
  if (style == 0) {
    uint16_t dot = blend565(g_theme.bg, C(70, 70, 76), 32);
    for (int y = 8; y < UI_H; y += 9) {
      for (int x = (y / 9) % 2 ? 4 : 8; x < UI_W; x += 12) {
        gfx->drawPixel(x, y, dot);
      }
    }
  }
}

void drawHeader(const char *title, bool backArrow, const char *right) {
  gfx->fillRect(0, 0, UI_W, TITLE_H, C(0, 0, 0));
  // Original ColorMFA headers have no back arrow: title is centred and
  // navigation is done with the stalk RESET/back button.
  (void)backArrow;
  if (title && *title) {
    int cx = UI_W / 2;
    // Original headers: 20x28 ColorMFA UI font, lower in the 48px title bar
    // (ink rows ~17..42, red rule at 47..53).
    drawEllipsisC(cx, (TITLE_H - F20.lineHeight) / 2 + 5, UI_W - 60, title,
                  F20, g_theme.text);
  }
  if (right && *right) {
    textR(UI_W - 8, 14, right, F16, g_theme.dim);
  }
  vgradient(0, TITLE_H, UI_W, 3, g_theme.accentDark, g_theme.accent);
  hline(0, TITLE_H + 3, UI_W, g_theme.accentHi);
  hline(0, TITLE_H + 4, UI_W, C(20, 20, 20));
}

void drawDock(const char *centerLabel, bool upEnabled, bool downEnabled) {
  // Original ColorMFA Sharan UI has no on-screen touch dock: control comes
  // from the steering-column stalk buttons over CAN (touch zones remain as an
  // invisible bench fallback in pollTouch()).
  (void)centerLabel;
  (void)upEnabled;
  (void)downEnabled;
}

void drawHint(const char *text) {
  // Original UI gives no persistent key hints on screen.
  (void)text;
}

void drawScrollbar(int y, int h, int total, int visible, int first) {
  if (total <= visible) return;
  int trackX = UI_W - 6;
  gfx->fillRect(trackX, y, 4, h, C(38, 38, 42));
  int thumbH = h * visible / total;
  if (thumbH < 18) thumbH = 18;
  int maxFirst = total - visible;
  int ty = y + (h - thumbH) * (maxFirst > 0 ? first : 0) / (maxFirst > 0 ? maxFirst : 1);
  gfx->fillRect(trackX, ty, 4, thumbH, g_theme.accent);
}

void drawRow(int y, int h, const char *label, const char *value, bool selected,
             uint8_t checkStyle, bool checked, bool enabled, bool editing, uint8_t icon,
             const char *sub) {
  if (selected) {
    // Original selected row: flat dark red fill with slightly brighter edges.
    gfx->fillRect(0, y, UI_W, h, C(128, 22, 24));
    hline(0, y, UI_W, C(166, 38, 38));
    hline(0, y + h - 1, UI_W, C(72, 8, 10));
  } else if (((y / h) & 1) == 0) {
    hline(0, y + h - 1, UI_W, blend565(g_theme.bg, C(60, 60, 64), 30));
  }
  int x = 38;
  uint16_t txt = enabled ? (selected ? g_theme.white : g_theme.text) : g_theme.dim;
  if (checkStyle == 2) {  // radio
    gfx->drawCircle(x - 12, y + h / 2, 8, selected ? g_theme.white : g_theme.dim);
    if (checked) gfx->fillCircle(x - 12, y + h / 2, 4, selected ? g_theme.white : g_theme.accent);
    x += 8;
  } else if (checkStyle == 1) {  // checkbox
    if (checked) {
      gfx->fillRoundRect(12, y + (h - 18) / 2, 18, 18, 3, selected ? g_theme.white : g_theme.accent);
      drawCheck(14, y + (h - 18) / 2 + 1, 14, selected ? g_theme.accentDark : g_theme.white);
    } else {
      gfx->drawRoundRect(12, y + (h - 18) / 2, 18, 18, 3, selected ? g_theme.white : g_theme.dim);
    }
    x += 4;
  }
  if (icon) {
    drawIcon(icon, 22, y + h / 2, 20, txt);
    x = 50;
  }
  int valueW = value && *value ? textW(value, F20) + 8 : 0;
  int maxLabel = UI_W - x - 12 - valueW;
  if (sub && *sub) {
    drawEllipsis(x, y + 1, maxLabel, label, F20, txt);
    drawEllipsis(x + 2, y + 20, maxLabel, sub, F20, g_theme.dim);
  } else {
    drawEllipsis(x, y + (h - F20.lineHeight) / 2, maxLabel, label, F20, txt);
  }
  if (value && *value) {
    if (editing) {
      int vw = textW(value, F20) + 10;
      gfx->fillRect(UI_W - 10 - vw, y + 3, vw, h - 7, g_theme.yellow);
      textR(UI_W - 15, y + (h - F20.lineHeight) / 2, value, F20, C(0, 0, 0));
    } else {
      textR(UI_W - 10, y + (h - F20.lineHeight) / 2, value, F20,
            selected ? g_theme.white : g_theme.text);
    }
  }
}

// ------------------------------------------------------------------ icons
static void iconWarn(int cx, int cy, int s, uint16_t c) {
  int h = s / 2;
  gfx->drawLine(cx, cy - h, cx - h, cy + h - 2, c);
  gfx->drawLine(cx, cy - h, cx + h, cy + h - 2, c);
  gfx->drawLine(cx - h, cy + h - 2, cx + h, cy + h - 2, c);
  gfx->fillRect(cx - 1, cy - h / 2, 3, h, c);
  gfx->fillRect(cx - 1, cy + h / 2 - 1, 3, 3, c);
}
static void iconOil(int cx, int cy, int s, uint16_t c) {
  int w = s * 3 / 4, h = s / 2;
  gfx->drawRoundRect(cx - w / 2, cy - h / 2, w, h, 3, c);
  gfx->drawLine(cx + w / 2, cy - h / 2, cx + w / 2 + 4, cy - h / 2 - 4, c);
  gfx->fillTriangle(cx - w / 2 + 4, cy + h / 2 + 3, cx - w / 2 + 8, cy + h / 2 + 8,
                    cx - w / 2 + 1, cy + h / 2 + 8, c);
}
static void iconWrench(int cx, int cy, int s, uint16_t c) {
  int h = s / 2;
  gfx->drawLine(cx - h + 3, cy + h - 3, cx + h - 6, cy - h + 6, c);
  gfx->drawLine(cx - h + 4, cy + h - 2, cx + h - 5, cy - h + 7, c);
  gfx->drawCircle(cx - h + 3, cy + h - 3, 4, c);
  gfx->drawCircle(cx + h - 5, cy - h + 5, 4, c);
}
static void iconGear(int cx, int cy, int s, uint16_t c) {
  int r = s / 2 - 2;
  for (int i = 0; i < 8; i++) {
    float a = i * PI / 4;
    int x1 = cx + cosf(a) * (r - 3), y1 = cy + sinf(a) * (r - 3);
    int x2 = cx + cosf(a) * (r + 1), y2 = cy + sinf(a) * (r + 1);
    gfx->drawLine(x1, y1, x2, y2, c);
    gfx->drawLine(x1 + 1, y1, x2 + 1, y2, c);
  }
  gfx->drawCircle(cx, cy, r - 3, c);
  gfx->drawCircle(cx, cy, r / 3, c);
}
static void iconBelt(int cx, int cy, int s, uint16_t c) {
  int r = s / 3;
  gfx->drawCircle(cx - r, cy + r / 2, r, c);
  gfx->drawCircle(cx + r, cy - r / 2, r, c);
  gfx->drawLine(cx - r * 2, cy + r / 2 + r, cx + r * 2, cy - r / 2 - r, c);
}
static void iconBrake(int cx, int cy, int s, uint16_t c) {
  int r = s / 2 - 2;
  gfx->drawCircle(cx, cy, r, c);
  gfx->drawCircle(cx, cy, r * 2 / 3, c);
  gfx->fillCircle(cx, cy, 2, c);
  for (int i = 0; i < 6; i++) {
    float a = i * PI / 3;
    gfx->drawPixel(cx + cosf(a) * r * 5 / 6, cy + sinf(a) * r * 5 / 6, c);
  }
}
static void iconFilter(int cx, int cy, int s, uint16_t c) {
  int w = s * 2 / 3, h = s / 2;
  gfx->drawRoundRect(cx - w / 2, cy - h / 2, w, h, 3, c);
  for (int i = -1; i <= 1; i++) gfx->drawLine(cx - w / 2 + 4, cy + i * 4, cx + w / 2 - 4, cy + i * 4, c);
}
static void iconFuel(int cx, int cy, int s, uint16_t c) {
  int w = s / 2, h = s * 2 / 3;
  gfx->drawRoundRect(cx - w / 2 - 3, cy - h / 2, w, h, 2, c);
  gfx->drawLine(cx + w / 2 - 3, cy - h / 2 + 3, cx + w / 2 + 5, cy - h / 2 + 3, c);
  gfx->drawLine(cx + w / 2 + 5, cy - h / 2 + 3, cx + w / 2 + 5, cy + h / 2 - 3, c);
  gfx->drawLine(cx - w / 2 + 3, cy - h / 2, cx - w / 2 + 3, cy - h / 2 - 4, c);
}
static void iconTemp(int cx, int cy, int s, uint16_t c) {
  int h = s * 2 / 3;
  gfx->drawRoundRect(cx - 3, cy - h / 2, 6, h, 3, c);
  gfx->fillCircle(cx, cy + h / 2 - 2, 5, c);
  gfx->fillRect(cx - 1, cy - h / 2 + 5, 2, h - 8, c);
}
static void iconBatt(int cx, int cy, int s, uint16_t c) {
  int w = s * 2 / 3, h = s / 2;
  gfx->drawRect(cx - w / 2, cy - h / 2, w, h, c);
  gfx->fillRect(cx + w / 2, cy - 3, 3, 6, c);
  gfx->drawLine(cx - w / 2 + 4, cy - h / 2 + 4, cx - w / 2 + 8, cy, c);
  gfx->drawLine(cx - w / 2 + 8, cy, cx - w / 2 + 4, cy + h / 2 - 4, c);
}
static void iconBoost(int cx, int cy, int s, uint16_t c) {
  int r = s / 2 - 1;
  for (int i = 0; i <= 20; i++) {
    float a = (200 + i * 7) * PI / 180;
    gfx->drawPixel(cx + cosf(a) * r, cy + sinf(a) * r, c);
  }
  gfx->drawLine(cx, cy, cx + r * 0.7f, cy - r * 0.5f, c);
  gfx->fillCircle(cx, cy, 2, c);
}
static void iconSpeed(int cx, int cy, int s, uint16_t c) {
  int r = s / 2 - 1;
  iconBoost(cx, cy, s, c);
  gfx->drawLine(cx, cy, cx - r * 0.4f, cy - r * 0.7f, c);
}
static void iconRpm(int cx, int cy, int s, uint16_t c) {
  int r = s / 2 - 1;
  for (int i = 0; i <= 24; i++) {
    float a = (180 + i * 7.5f) * PI / 180;
    gfx->drawPixel(cx + cosf(a) * r, cy + sinf(a) * r, c);
  }
  gfx->drawLine(cx, cy, cx, cy - r + 4, c);
}
static void iconTorque(int cx, int cy, int s, uint16_t c) {
  int r = s / 2 - 1;
  gfx->drawCircle(cx, cy, r, c);
  gfx->drawCircle(cx, cy, r - 3, c);
  gfx->fillTriangle(cx + r - 2, cy - 2, cx + r + 3, cy - 7, cx + r - 7, cy - 7, c);
}
static void iconDoor(int cx, int cy, int s, uint16_t c) {
  int w = s / 2, h = s * 2 / 3;
  gfx->drawRoundRect(cx - w / 2, cy - h / 2, w, h, 4, c);
  gfx->drawLine(cx - w / 2, cy - h / 4, cx - w / 2 - 5, cy - h / 4, c);
  gfx->drawLine(cx - w / 2, cy + h / 4, cx - w / 2 - 5, cy + h / 4, c);
  gfx->drawLine(cx - w / 2 - 5, cy - h / 4, cx - w / 2 - 5, cy + h / 4, c);
}
static void iconSeatbelt(int cx, int cy, int s, uint16_t c) {
  gfx->drawCircle(cx, cy - s / 4, s / 6, c);
  gfx->drawLine(cx, cy - s / 6, cx, cy + s / 4, c);
  gfx->drawLine(cx, cy + s / 4, cx - s / 4, cy + s / 2, c);
  gfx->drawLine(cx, cy + s / 4, cx + s / 4, cy + s / 2, c);
  gfx->drawLine(cx - s / 3, cy - s / 6, cx + s / 3, cy + s / 6, c);
}
static void iconTpms(int cx, int cy, int s, uint16_t c) {
  int r = s / 2 - 1;
  gfx->drawCircle(cx, cy, r, c);
  gfx->drawCircle(cx, cy, r - 4, c);
  gfx->fillRect(cx - 1, cy - r + 2, 2, 4, c);
  gfx->fillRect(cx - 1, cy + r - 6, 2, 4, c);
}
static void iconNavi(int cx, int cy, int s, uint16_t c) {
  gfx->fillTriangle(cx, cy - s / 2, cx - s / 3, cy + s / 2, cx, cy + s / 4, c);
  gfx->fillTriangle(cx, cy - s / 2, cx + s / 3, cy + s / 2, cx, cy + s / 4, c);
}
static void iconInfo(int cx, int cy, int s, uint16_t c) {
  int r = s / 2 - 1;
  gfx->drawCircle(cx, cy, r, c);
  gfx->fillRect(cx - 1, cy - r / 2, 2, 2, c);
  gfx->fillRect(cx - 1, cy - 2, 2, r - 3, c);
}
static void iconEngine(int cx, int cy, int s, uint16_t c) {
  int w = s * 2 / 3, h = s / 2;
  gfx->drawRect(cx - w / 2, cy - h / 2 + 2, w, h - 4, c);
  gfx->drawLine(cx - w / 2 - 4, cy - 2, cx - w / 2, cy - 2, c);
  gfx->drawLine(cx + w / 2, cy - 2, cx + w / 2 + 4, cy - 2, c);
  gfx->drawLine(cx - w / 4, cy - h / 2 + 2, cx - w / 4, cy - h / 2 - 3, c);
  gfx->drawLine(cx + w / 4, cy - h / 2 + 2, cx + w / 4, cy - h / 2 - 3, c);
}
static void iconLock(int cx, int cy, int s, uint16_t c) {
  int w = s / 2, h = s / 3;
  gfx->drawRoundRect(cx - w / 2, cy - 1, w, h + 3, 2, c);
  gfx->drawCircle(cx, cy - 4, w / 2 - 1, c);
  gfx->fillRect(cx - 1, cy + 3, 2, 4, c);
}
static void iconLight(int cx, int cy, int s, uint16_t c) {
  int r = s / 3;
  gfx->fillCircle(cx - 2, cy, r, c);
  for (int i = -1; i <= 1; i++) {
    gfx->drawLine(cx + r, cy + i * 5, cx + s / 2, cy + i * 7, c);
  }
}
static void iconWiper(int cx, int cy, int s, uint16_t c) {
  gfx->drawLine(cx - s / 3, cy + s / 4, cx + s / 3, cy - s / 4, c);
  gfx->drawLine(cx - s / 3, cy + s / 4, cx - s / 3, cy + s / 3, c);
  gfx->drawCircle(cx - s / 3, cy + s / 4, 2, c);
}
static void iconWindow(int cx, int cy, int s, uint16_t c) {
  gfx->drawRect(cx - s / 3, cy - s / 3, s * 2 / 3, s * 2 / 3, c);
  gfx->drawLine(cx - s / 3, cy, cx + s / 3, cy, c);
  gfx->drawLine(cx, cy - s / 3, cx, cy + s / 3, c);
}
static void iconSusp(int cx, int cy, int s, uint16_t c) {
  gfx->drawLine(cx - s / 3, cy + s / 4, cx + s / 3, cy + s / 4, c);
  gfx->drawLine(cx - s / 3, cy + s / 4, cx - s / 3, cy - s / 4, c);
  gfx->drawLine(cx + s / 3, cy + s / 4, cx + s / 3, cy - s / 4, c);
  drawArrow(cx, cy - s / 3, s / 3, 0, c);
  drawArrow(cx, cy + s / 3, s / 3, 1, c);
}
static void iconPdc(int cx, int cy, int s, uint16_t c) {
  for (int i = 1; i <= 3; i++) {
    int r = s * i / 6;
    for (int a = 200; a <= 340; a += 10) {
      float rad = a * PI / 180;
      gfx->drawPixel(cx + cosf(rad) * r, cy + sinf(rad) * r, c);
    }
  }
  gfx->fillCircle(cx, cy + s / 4, 2, c);
}
static void iconClock(int cx, int cy, int s, uint16_t c) {
  int r = s / 2 - 1;
  gfx->drawCircle(cx, cy, r, c);
  gfx->drawLine(cx, cy, cx, cy - r / 2, c);
  gfx->drawLine(cx, cy, cx + r / 2, cy + r / 4, c);
}
static void iconAccel(int cx, int cy, int s, uint16_t c) {
  gfx->drawLine(cx - s / 3, cy + s / 3, cx + s / 3, cy - s / 3, c);
  gfx->drawLine(cx - s / 3, cy + s / 3, cx + s / 3, cy + s / 3, c);
  gfx->drawLine(cx + s / 3, cy - s / 3, cx + s / 3, cy + s / 3, c);
}

// Original ColorMFA icon record for each IconKind (0 = procedural fallback).
// Mappings are best-effort from original Sharan asset inspection; unresolved
// kinds intentionally keep procedural fallback.
static const uint16_t kIconAssetMap[IC_COUNT] = {
    0,    // IC_NONE
    361,  // IC_WARN
    502,  // IC_OIL (26x26 oil can)
    798,  // IC_WRENCH
    797,  // IC_GEAR
    795,  // IC_BELT
    512,  // IC_BRAKE
    802,  // IC_FILTER
    507,  // IC_FUEL (26x26 fuel pump)
    535,  // IC_TEMP (26x26 coolant/thermometer)
    487,  // IC_BATT (26x26 battery with +/-)
    506,  // IC_BOOST
    646,  // IC_SPEED
    529,  // IC_RPM/tach-like
    0,    // IC_TORQUE
    0,    // IC_DOOR (no confirmed original door mask in extracted subset)
    388,  // IC_SEATBELT
    374,  // IC_TPMS
    0,    // IC_NAVI
    798,  // IC_SERVICE
    0,    // IC_INFO
    377,  // IC_ENGINE
    526,  // IC_LOCK
    363,  // IC_LIGHT
    0,    // IC_WIPER
    0,    // IC_WINDOW
    398,  // IC_SUSP
    0,    // IC_PDC
    647,  // IC_CLOCK
    535,  // IC_THERMO
    0,    // IC_ACCEL
    530,  // IC_HEAT_WHEEL (steering wheel)
    484,  // IC_HEAT_SEAT (seat with heat waves)
    520,  // IC_HEAT_WIND / heat waves
    497,  // IC_HEAT_MIRROR (two mirrors with heat waves)
    523,  // IC_WEBASTO (car with heat waves)
};

const char *iconKindName(uint8_t kind) {
  static const char *const kNames[IC_COUNT] = {
      "Нет", "Внимание", "Масло", "Ключ", "Передача", "Ремень", "Тормоз",
      "Фильтр", "Топливо", "Температура", "АКБ", "Наддув", "Скорость", "Обороты",
      "Момент", "Двери", "Ремень", "Шины", "Навигация", "Сервис",
      "Инфо", "Двигатель", "Замок", "Свет", "Дворник", "Окно", "Подвеска",
      "Парктроник", "Часы", "Термометр", "Разгон",
      "Руль", "Сиденье", "Стекло", "Зеркала", "Вебасто"};
  if (kind >= IC_COUNT) return "?";
  return kNames[kind];
}

static const MaskIcon *findMaskIcon(uint16_t id) {
  for (uint16_t i = 0; i < g_maskIconCount; i++) {
    if (g_maskIcons[i].id == id) return &g_maskIcons[i];
  }
  return nullptr;
}

void drawOriginalIconId(uint16_t id, int cx, int cy, int maxDim, uint16_t color) {
  const MaskIcon *a = findMaskIcon(id);
  if (!a) return;
  int dw = a->w;
  int dh = a->h;
  if (maxDim > 0) {
    if (a->w >= a->h) {
      dw = maxDim;
      dh = maxDim * a->h / a->w;
      if (dh < 1) dh = 1;
    } else {
      dh = maxDim;
      dw = maxDim * a->w / a->h;
      if (dw < 1) dw = 1;
    }
  }
  int x0 = cx - dw / 2, y0 = cy - dh / 2;
  for (int y = 0; y < dh; y++) {
    int sy = y * a->h / dh;
    for (int x = 0; x < dw; x++) {
      int sx = x * a->w / dw;
      uint8_t v = pgm_read_byte(a->mask + sy * a->w + sx) & 31;
      if (v) blendPixel(x0 + x, y0 + y, color, v);
    }
  }
}

static void drawOriginalIcon(uint16_t id, int cx, int cy, int s, uint16_t color) {
  drawOriginalIconId(id, cx, cy, s, color);
}

void drawIcon(uint8_t kind, int cx, int cy, int s, uint16_t c) {
  if (kind < IC_COUNT && kIconAssetMap[kind]) {
    // s==0 => native pixels. s>0 => scale to max dimension preserving aspect.
    drawOriginalIconId(kIconAssetMap[kind], cx, cy, s, c);
    return;
  }
  switch (kind) {
    case IC_WARN: iconWarn(cx, cy, s, c); break;
    case IC_OIL: iconOil(cx, cy, s, c); break;
    case IC_WRENCH: iconWrench(cx, cy, s, c); break;
    case IC_GEAR: iconGear(cx, cy, s, c); break;
    case IC_BELT: iconBelt(cx, cy, s, c); break;
    case IC_BRAKE: iconBrake(cx, cy, s, c); break;
    case IC_FILTER: iconFilter(cx, cy, s, c); break;
    case IC_FUEL: iconFuel(cx, cy, s, c); break;
    case IC_TEMP: iconTemp(cx, cy, s, c); break;
    case IC_BATT: iconBatt(cx, cy, s, c); break;
    case IC_BOOST: iconBoost(cx, cy, s, c); break;
    case IC_SPEED: iconSpeed(cx, cy, s, c); break;
    case IC_RPM: iconRpm(cx, cy, s, c); break;
    case IC_TORQUE: iconTorque(cx, cy, s, c); break;
    case IC_DOOR: iconDoor(cx, cy, s, c); break;
    case IC_SEATBELT: iconSeatbelt(cx, cy, s, c); break;
    case IC_TPMS: iconTpms(cx, cy, s, c); break;
    case IC_NAVI: iconNavi(cx, cy, s, c); break;
    case IC_SERVICE: iconWrench(cx, cy, s, c); break;
    case IC_INFO: iconInfo(cx, cy, s, c); break;
    case IC_ENGINE: iconEngine(cx, cy, s, c); break;
    case IC_LOCK: iconLock(cx, cy, s, c); break;
    case IC_LIGHT: iconLight(cx, cy, s, c); break;
    case IC_WIPER: iconWiper(cx, cy, s, c); break;
    case IC_WINDOW: iconWindow(cx, cy, s, c); break;
    case IC_SUSP: iconSusp(cx, cy, s, c); break;
    case IC_PDC: iconPdc(cx, cy, s, c); break;
    case IC_CLOCK: iconClock(cx, cy, s, c); break;
    case IC_THERMO: iconTemp(cx, cy, s, c); break;
    case IC_ACCEL: iconAccel(cx, cy, s, c); break;
    case IC_HEAT_WHEEL: iconTemp(cx, cy, s, c); break;
    case IC_HEAT_SEAT: iconTemp(cx, cy, s, c); break;
    case IC_HEAT_WIND: iconTemp(cx, cy, s, c); break;
    case IC_HEAT_MIRROR: iconTemp(cx, cy, s, c); break;
    case IC_WEBASTO: iconTemp(cx, cy, s, c); break;
    default: break;
  }
}

// ------------------------------------------------------------------ car views
static uint16_t *s_carBuf = nullptr;
static int s_carVariant = -1;

static bool loadCarSprite(uint8_t variant) {
  if (variant > 1) variant = 0;
  if (!s_carBuf) {
    s_carBuf = (uint16_t *)heap_caps_malloc(124 * 81 * 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!s_carBuf) s_carBuf = (uint16_t *)malloc(124 * 81 * 2);
  }
  if (!s_carBuf) return false;
  if (s_carVariant == variant) return true;
  const AssetBlob &b = g_carAssets[variant];
  if (!assetsLz4Decode((uint8_t *)s_carBuf, b.rawSize, b.data, b.compSize)) return false;
  s_carVariant = variant;
  return true;
}

void drawCarTop(int cx, int cy, int w, int h, const DoorState &doors, bool pdc,
                const uint8_t *front, const uint8_t *rear, bool redDoors) {
  uint8_t variant = (uint8_t)(g_cfg.carStyle == 1 ? 1 : 0);
  if (loadCarSprite(variant)) {
    // Original ColorMFA top-view car (rec 1269/1280, left 124x81 sprite).
    const int sx0 = 22, sy0 = 4, sw = 80, sh = 77;
    int dw, dh;
    if ((long)w * sh <= (long)h * sw) {
      dw = w;
      dh = (int)((long)w * sh / sw);
    } else {
      dh = h;
      dw = (int)((long)h * sw / sh);
    }
    if (dw < 1) dw = 1;
    if (dh < 1) dh = 1;
    int x = cx - dw / 2, y = cy - dh / 2;
    uint16_t *fb = gfx->getFramebuffer();
    if (fb) {
      for (int yy = 0; yy < dh; yy++) {
        int sy = sy0 + yy * sh / dh;
        int py = y + yy;
        if ((unsigned)py >= UI_H) continue;
        for (int xx = 0; xx < dw; xx++) {
          int sx = sx0 + xx * sw / dw;
          uint16_t v = s_carBuf[sy * 124 + sx];
          if (!(v & 0x8000)) continue;
          int px = x + xx;
          if ((unsigned)px >= UI_W) continue;
          fb[py * UI_W + px] = rgba5551To565(v);
        }
      }
    }
    // Open doors / hood / trunk indicators over the original car sprite.
    uint16_t dc = redDoors ? C(220, 30, 30) : C(190, 60, 60);
    int bx0 = x + dw * 17 / 100, bx1 = x + dw * 83 / 100;
    if (doors.fl) {
      gfx->fillTriangle(bx0, y + dh * 24 / 100, x + dw * 1 / 100, y + dh * 14 / 100,
                        bx0, y + dh * 44 / 100, dc);
    }
    if (doors.fr) {
      gfx->fillTriangle(bx1, y + dh * 24 / 100, x + dw * 99 / 100, y + dh * 14 / 100,
                        bx1, y + dh * 44 / 100, dc);
    }
    if (doors.rl) {
      gfx->fillTriangle(bx0, y + dh * 55 / 100, x + dw * 1 / 100, y + dh * 45 / 100,
                        bx0, y + dh * 76 / 100, dc);
    }
    if (doors.rr) {
      gfx->fillTriangle(bx1, y + dh * 55 / 100, x + dw * 99 / 100, y + dh * 45 / 100,
                        bx1, y + dh * 76 / 100, dc);
    }
    if (doors.hood) gfx->fillRect(bx0, y - 4, bx1 - bx0, 4, dc);
    if (doors.trunk) gfx->fillRect(bx0, y + dh, bx1 - bx0, 4, dc);
    if (pdc && front && rear) {
      for (int i = 0; i < 4; i++) {
        int col = front[i] < 35 ? C(255, 40, 40) : front[i] < 80 ? C(255, 190, 40) : C(90, 200, 90);
        for (int k = 1; k <= 3; k++) {
          int r = 12 + k * 12;
          for (int a = 205; a <= 335; a += 12) {
            float rad = a * PI / 180;
            gfx->drawPixel(cx + cosf(rad) * r, y - 4 + sinf(rad) * r, col);
          }
        }
        int col2 = rear[i] < 35 ? C(255, 40, 40) : rear[i] < 80 ? C(255, 190, 40) : C(90, 200, 90);
        for (int k = 1; k <= 3; k++) {
          int r = 12 + k * 12;
          for (int a = 25; a <= 155; a += 12) {
            float rad = a * PI / 180;
            gfx->drawPixel(cx + cosf(rad) * r, y + dh + 4 + sinf(rad) * r, col2);
          }
        }
      }
    }
    return;
  }
  // Procedural fallback (if PSRAM/RAM allocation failed).
  uint16_t body = C(190, 190, 190);
  uint16_t glass = C(55, 60, 70);
  int bw = w * 44 / 100;
  int bh = h;
  int x = cx - bw / 2, y = cy - bh / 2;
  gfx->fillRoundRect(x, y, bw, bh, 12, body);
  gfx->fillRoundRect(x + bw / 6, y + bh / 6, bw * 2 / 3, bh / 4, 6, glass);
  gfx->fillRoundRect(x + bw / 6, y + bh / 2, bw * 2 / 3, bh / 4, 6, glass);
  gfx->fillRoundRect(x + bw / 5, y + bh / 3, bw * 3 / 5, bh / 3, 6, C(210, 210, 210));
  gfx->fillRoundRect(x - 5, y + bh / 5, 6, bh / 5, 3, C(25, 25, 25));
  gfx->fillRoundRect(x + bw - 1, y + bh / 5, 6, bh / 5, 3, C(25, 25, 25));
  gfx->fillRoundRect(x - 5, y + bh * 3 / 5, 6, bh / 5, 3, C(25, 25, 25));
  gfx->fillRoundRect(x + bw - 1, y + bh * 3 / 5, 6, bh / 5, 3, C(25, 25, 25));
}

void drawCarSide(int cx, int cy, int w, int h, uint16_t color, bool arrowUp) {
  int bw = w * 70 / 100, bh = h * 35 / 100;
  int x = cx - bw / 2, y = cy - bh / 2;
  gfx->drawRoundRect(x, y, bw, bh, 8, color);
  gfx->drawLine(x + bw / 6, y, x + bw / 4, y - bh / 3, color);
  gfx->drawLine(x + bw / 4, y - bh / 3, x + bw * 3 / 5, y - bh / 3, color);
  gfx->drawLine(x + bw * 3 / 5, y - bh / 3, x + bw * 3 / 4, y, color);
  gfx->drawCircle(x + bw / 5, y + bh, bh / 4, color);
  gfx->drawCircle(x + bw * 4 / 5, y + bh, bh / 4, color);
  gfx->fillRect(x, y + bh + bh / 4 + 4, bw, 2, g_theme.accent);
  if (arrowUp) drawArrow(cx, y - bh / 2 - 16, 14, 0, g_theme.accent);
  else drawArrow(cx, y - bh / 2 - 16, 14, 1, g_theme.accent);
}

// ------------------------------------------------------------------ gauges
static void gaugePoint(int cx, int cy, float r, float frac, int &x, int &y) {
  float a = (135.0f + 270.0f * frac) * PI / 180.0f;
  x = cx + cosf(a) * r;
  y = cy + sinf(a) * r;
}

static uint16_t *s_faceBuf = nullptr;
static int s_faceId = -1;

static bool ensureGaugeFace(uint16_t id) {
  int idx = -1;
  for (int i = 0; i < (int)(sizeof(g_gaugeFaceIds) / sizeof(g_gaugeFaceIds[0])); i++)
    if (g_gaugeFaceIds[i] == id) { idx = i; break; }
  if (idx < 0) return false;
  if (!s_faceBuf) {
    s_faceBuf = (uint16_t *)heap_caps_malloc(286 * 286 * 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!s_faceBuf) s_faceBuf = (uint16_t *)malloc(286 * 286 * 2);
  }
  if (!s_faceBuf) return false;
  if (s_faceId == (int)id) return true;
  const AssetBlob &b = g_gaugeFaceAssets[idx];
  if (!assetsLz4Decode((uint8_t *)s_faceBuf, b.rawSize, b.data, b.compSize)) return false;
  s_faceId = id;
  return true;
}

static void drawGaugeFaceScaled(int cx, int cy, int diam) {
  uint16_t *fb = gfx->getFramebuffer();
  if (!fb || !s_faceBuf) return;
  int x0 = cx - diam / 2, y0 = cy - diam / 2;
  for (int dy = 0; dy < diam; dy++) {
    int sy = dy * 286 / diam;
    int py = y0 + dy;
    if ((unsigned)py >= UI_H) continue;
    for (int dx = 0; dx < diam; dx++) {
      int sx = dx * 286 / diam;
      uint16_t v = s_faceBuf[sy * 286 + sx];
      if (!(v & 0x8000)) continue;
      int px = x0 + dx;
      if ((unsigned)px >= UI_W) continue;
      fb[py * UI_W + px] = rgba5551To565(v);
    }
  }
}

void drawGauge(int cx, int cy, int r, float minV, float maxV, float value,
               const char *title, const char *unit, uint8_t decimals,
               bool hasMax, float maxVMark, bool hasRecent, float recentMark,
               uint16_t accent) {
  bool origFace = false;
  if (title && !strcmp(title, "Boost")) origFace = ensureGaugeFace(575);
  else if (title && !strcmp(title, "RPM")) origFace = ensureGaugeFace(587);
  else if (title && !strcmp(title, "Coolant")) origFace = ensureGaugeFace(583);
  else if (title && !strcmp(title, "Oil Temp")) origFace = ensureGaugeFace(585);
  else if (title && !strcmp(title, "Voltage")) origFace = ensureGaugeFace(595);
  else if (title && !strcmp(title, "Torque")) origFace = ensureGaugeFace(591);
  else if (title && !strcmp(title, "Accelerator")) origFace = ensureGaugeFace(597);

  if (origFace) {
    gfx->fillCircle(cx, cy, r, C(12, 12, 14));
    drawGaugeFaceScaled(cx, cy, r * 2);
  } else {
    gfx->fillCircle(cx, cy, r, C(12, 12, 14));
    gfx->drawCircle(cx, cy, r, C(80, 80, 86));
    gfx->drawCircle(cx, cy, r - 2, C(38, 38, 42));
    // ticks
    for (int i = 0; i <= 40; i++) {
      float f = i / 40.0f;
      int x1, y1, x2, y2;
      bool major = (i % 5 == 0);
      gaugePoint(cx, cy, r - 4, f, x1, y1);
      gaugePoint(cx, cy, r - (major ? 15 : 9), f, x2, y2);
      gfx->drawLine(x1, y1, x2, y2, major ? C(230, 230, 230) : C(130, 130, 135));
    }
    // scale labels (0, 25, 50, 75, 100%)
    for (int i = 0; i <= 4; i++) {
      float f = i / 4.0f;
      int x, y;
      gaugePoint(cx, cy, r - 27, f, x, y);
      char b[16];
      snprintf(b, sizeof(b), "%d", (int)lroundf(minV + (maxV - minV) * f));
      textC(x, y - 7, b, F12, C(210, 210, 210));
    }
  }
  // markers
  if (hasMax) {
    int x1, y1, x2, y2;
    float f = (maxVMark - minV) / (maxV - minV);
    if (f < 0) f = 0;
    if (f > 1) f = 1;
    gaugePoint(cx, cy, r - 6, f, x1, y1);
    gaugePoint(cx, cy, r - 20, f, x2, y2);
    gfx->drawLine(x1, y1, x2, y2, C(240, 40, 40));
  }
  if (hasRecent) {
    int x1, y1, x2, y2;
    float f = (recentMark - minV) / (maxV - minV);
    if (f < 0) f = 0;
    if (f > 1) f = 1;
    gaugePoint(cx, cy, r - 4, f, x1, y1);
    gaugePoint(cx, cy, r - 18, f, x2, y2);
    gfx->drawLine(x1, y1, x2, y2, C(255, 70, 70));
    gfx->drawLine(x1 + 1, y1, x2 + 1, y2, C(255, 70, 70));
  }
  // needle
  float f = (value - minV) / (maxV - minV);
  if (f < 0) f = 0;
  if (f > 1) f = 1;
  int nx, ny;
  gaugePoint(cx, cy, r - 16, f, nx, ny);
  gfx->drawLine(cx, cy, nx, ny, C(240, 40, 40));
  gfx->drawLine(cx + 1, cy, nx + 1, ny, C(240, 40, 40));
  gfx->drawLine(cx, cy + 1, nx, ny + 1, C(240, 40, 40));
  gfx->fillCircle(cx, cy, 5, C(200, 30, 30));
  gfx->fillCircle(cx, cy, 2, C(255, 220, 220));
  // digital value
  char val[24];
  if (decimals == 0) snprintf(val, sizeof(val), "%d", (int)lroundf(value));
  else snprintf(val, sizeof(val), "%.*f", decimals, value);
  textC(cx, cy + r / 4, val, F24B, g_theme.text);
  if (!origFace) {
    if (title && *title) textC(cx, cy + r / 4 + 30, title, F16, g_theme.dim);
    if (unit && *unit) textC(cx, cy + r / 4 + 48, unit, F12, g_theme.dim);
  }
}

void drawGForce(int cx, int cy, int r, float lat, float lon, float maxLat,
                float maxLon) {
  gfx->fillCircle(cx, cy, r, C(12, 12, 14));
  if (ensureGaugeFace(598)) drawGaugeFaceScaled(cx, cy, r * 2);
  for (int i = 1; i <= 3; i++) gfx->drawCircle(cx, cy, r * i / 3, C(70, 70, 76));
  gfx->drawCircle(cx, cy, r, C(110, 110, 116));
  gfx->drawFastHLine(cx - r, cy, r * 2, C(60, 60, 66));
  gfx->drawFastVLine(cx, cy - r, r * 2, C(60, 60, 66));
  float px = cx + (lon / (maxLon > 0.01f ? maxLon : 1.0f)) * (r - 10);
  float py = cy - (lat / (maxLat > 0.01f ? maxLat : 1.0f)) * (r - 10);
  if (px < cx - r + 6) px = cx - r + 6;
  if (px > cx + r - 6) px = cx + r - 6;
  if (py < cy - r + 6) py = cy - r + 6;
  if (py > cy + r - 6) py = cy + r - 6;
  gfx->fillCircle((int)px, (int)py, 5, g_theme.yellow);
  textC(cx, cy + r + 8, "G-Force", F16, g_theme.text);
  char b[16];
  snprintf(b, sizeof(b), "%.2f", lat);
  textC(cx - r / 2, cy + r / 3, b, F16, g_theme.dim);
  snprintf(b, sizeof(b), "%.2f", lon);
  textC(cx + r / 2, cy + r / 3, b, F16, g_theme.dim);
}

void drawBars(int x, int y, int w, int h, const uint16_t *hist, uint8_t n,
              const char *const *labels, uint16_t accent) {
  if (!hist || n == 0) return;
  uint16_t mx = 1;
  for (int i = 0; i < n; i++)
    if (hist[i] > mx) mx = hist[i];
  gfx->drawRect(x, y, w, h, C(80, 80, 86));
  int gap = 2;
  int bw = (w - gap * (n + 1)) / n;
  for (int i = 0; i < n; i++) {
    int bh = (h - 22) * hist[i] / mx;
    int bx = x + gap + i * (bw + gap);
    int by = y + h - 20 - bh;
    gfx->fillRect(bx, by, bw, bh, accent);
    gfx->drawRect(bx, by, bw, bh, blend565(accent, C(255, 255, 255), 40));
    if (labels && labels[i]) textC(bx + bw / 2, y + h - 17, labels[i], F12, g_theme.dim);
  }
}

void drawGraph(int x, int y, int w, int h, const int16_t *const *series,
               const uint16_t *colors, uint8_t count, uint16_t samples,
               uint16_t cursor, bool paused) {
  gfx->fillRect(x, y, w, h, C(10, 10, 12));
  gfx->drawRect(x, y, w, h, C(70, 70, 76));
  for (int i = 1; i < 4; i++) {
    hline(x + 1, y + h * i / 4, w - 2, C(35, 35, 40));
    vline(x + w * i / 4, y + 1, h - 2, C(35, 35, 40));
  }
  uint16_t show = samples;
  if (show > (uint16_t)(w - 2)) show = w - 2;
  if (show < 2) return;
  uint16_t start = samples > show ? samples - show : 0;
  for (uint8_t s = 0; s < count; s++) {
    if (!series[s]) continue;
    int prevX = -1, prevY = -1;
    for (uint16_t i = 0; i < show; i++) {
      int16_t v = series[s][start + i];
      if (v < 0) {
        prevX = -1;
        continue;
      }
      int px = x + 1 + (int)i * (w - 2) / (show - 1);
      int py = y + h - 2 - (int)v * (h - 4) / 1000;
      if (prevX >= 0) gfx->drawLine(prevX, prevY, px, py, colors[s]);
      prevX = px;
      prevY = py;
    }
  }
  if (paused && cursor < samples) {
    int cx = x + 1 + (int)cursor * (w - 2) / (show > 1 ? show - 1 : 1);
    if (cursor >= start) vline(cx, y + 1, h - 2, C(240, 240, 240));
  }
}

// ------------------------------------------------------------------ time
const char *fmtTime(uint32_t sec, char *buf, size_t n) {
  if (sec >= 3600) snprintf(buf, n, "%02u:%02u", (unsigned)(sec / 3600), (unsigned)((sec / 60) % 60));
  else snprintf(buf, n, "%02u:%02u", (unsigned)(sec / 60), (unsigned)(sec % 60));
  return buf;
}
const char *fmtTimeHMS(uint32_t sec, char *buf, size_t n) {
  snprintf(buf, n, "%02u:%02u:%02u", (unsigned)(sec / 3600), (unsigned)((sec / 60) % 60),
           (unsigned)(sec % 60));
  return buf;
}
