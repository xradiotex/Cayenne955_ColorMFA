// Drawing helpers for the ColorMFA replica UI (320x480 portrait).
#pragma once

#include <Arduino_GFX_Library.h>
#include <stdint.h>

#include "font_data.h"
#include "../app/settings.h"
#include "../vehicle/vehicle.h"

#define UI_W 320
#define UI_H 480
#define TITLE_H 48
#define CONTENT_Y 56
#define LIST_Y 68
#define DOCK_Y 430
#define DOCK_H 50
#define ROW_H 38
#define VIS_ROWS 10
#define BG_STYLE_COUNT 15  // 0..2 procedural, 3..14 original ColorMFA backgrounds

extern Arduino_Canvas *gfx;

static inline uint16_t C(uint8_t r, uint8_t g, uint8_t b) {
  return rgb565(r, g, b);
}

extern const BitmapFont font_orig;  // original ColorMFA 24x28 alpha font
extern const BitmapFont font_ui;    // original ColorMFA 20x28 UI/menu font
extern const BitmapFont font_big;   // original ColorMFA 47px big font
extern const BitmapFont &F12;
extern const BitmapFont &F16;
extern const BitmapFont &F20;
extern const BitmapFont &F24;
extern const BitmapFont &F24B;
extern const BitmapFont &F32;
extern const BitmapFont &F48;

// ---- text -------------------------------------------------------------
int textW(const char *s, const BitmapFont &f);
int textWClamp(const char *s, const BitmapFont &f, int maxW);
void text(int x, int y, const char *s, const BitmapFont &f, uint16_t color);
void textC(int cx, int y, const char *s, const BitmapFont &f, uint16_t color);
void textR(int rx, int y, const char *s, const BitmapFont &f, uint16_t color);
// Scaled text for 1-bit bitmap fonts (nearest-neighbour), scale in percent
// (e.g. 125 = x1.25). Used for the original large main-screen value.
void textScaledC(int cx, int y, const char *s, const BitmapFont &f, uint16_t color,
                 uint16_t scalePct);
// Vertically mirrored, fading reflection of scaled text: half a digit tall,
// starting right below the source text baseline.
void textScaledReflectC(int cx, int y, const char *s, const BitmapFont &f,
                        uint16_t color, uint16_t scalePct);
int drawWrapped(int x, int y, int maxW, const char *text, const BitmapFont &f,
                uint16_t color, int lineGap, int maxLines);
void drawEllipsis(int x, int y, int maxW, const char *s, const BitmapFont &f,
                  uint16_t color);
void drawEllipsisC(int cx, int y, int maxW, const char *s, const BitmapFont &f,
                   uint16_t color);
void drawEllipsisR(int rx, int y, int maxW, const char *s, const BitmapFont &f,
                   uint16_t color);

// ---- primitives -------------------------------------------------------
void vgradient(int x, int y, int w, int h, uint16_t top, uint16_t bottom);
void hline(int x, int y, int w, uint16_t c);
void hlineFade(int x, int y, int w, uint16_t c, int fadeW);
void vline(int x, int y, int h, uint16_t c);
void roundFrame(int x, int y, int w, int h, int r, uint16_t border, uint16_t fill);
void drawArrow(int x, int y, int size, int dir, uint16_t color);  // dir: 0 up,1 down,2 left,3 right
void drawCheck(int x, int y, int size, uint16_t color);
void drawCross(int x, int y, int size, uint16_t color);

// ---- screens ----------------------------------------------------------
void drawBackground(uint8_t style);
void drawHeader(const char *title, bool backArrow, const char *right = nullptr);
void drawDock(const char *centerLabel, bool upEnabled = true, bool downEnabled = true);
void drawHint(const char *text);
void drawScrollbar(int y, int h, int total, int visible, int first);
void drawRow(int y, int h, const char *label, const char *value, bool selected,
             uint8_t checkStyle, bool checked, bool enabled, bool editing, uint8_t icon,
             const char *sub = nullptr);

// ---- icons ------------------------------------------------------------
enum IconKind : uint8_t {
  IC_NONE = 0, IC_WARN, IC_OIL, IC_WRENCH, IC_GEAR, IC_BELT, IC_BRAKE,
  IC_FILTER, IC_FUEL, IC_TEMP, IC_BATT, IC_BOOST, IC_SPEED, IC_RPM,
  IC_TORQUE, IC_DOOR, IC_SEATBELT, IC_TPMS, IC_NAVI, IC_SERVICE,
  IC_INFO, IC_ENGINE, IC_LOCK, IC_LIGHT, IC_WIPER, IC_WINDOW, IC_SUSP,
  IC_PDC, IC_CLOCK, IC_THERMO, IC_ACCEL,
  IC_HEAT_WHEEL, IC_HEAT_SEAT, IC_HEAT_WIND, IC_HEAT_MIRROR, IC_WEBASTO,
  IC_COUNT
};
const char *iconKindName(uint8_t kind);
void drawIcon(uint8_t kind, int cx, int cy, int size, uint16_t color);
// Draw original icon record at native size (or scaled to maxDim when maxDim>0).
void drawOriginalIconId(uint16_t id, int cx, int cy, int maxDim, uint16_t color);

// ---- car / gauges -----------------------------------------------------
void drawCarTop(int cx, int cy, int w, int h, const DoorState &doors, bool pdc,
                const uint8_t *front, const uint8_t *rear, bool redDoors);
void drawCarSide(int cx, int cy, int w, int h, uint16_t color, bool arrowUp);
void drawGauge(int cx, int cy, int r, float minV, float maxV, float value,
               const char *title, const char *unit, uint8_t decimals,
               bool hasMax, float maxVMark, bool hasRecent, float recentMark,
               uint16_t accent);
void drawGForce(int cx, int cy, int r, float lat, float lon, float maxLat,
                float maxLon);
void drawBars(int x, int y, int w, int h, const uint16_t *hist, uint8_t n,
              const char *const *labels, uint16_t accent);
void drawGraph(int x, int y, int w, int h, const int16_t *const *series,
               const uint16_t *colors, uint8_t count, uint16_t samples,
               uint16_t cursor, bool paused);

// ---- misc -------------------------------------------------------------
const char *fmtTime(uint32_t sec, char *buf, size_t n);       // HH:MM or MM:SS
const char *fmtTimeHMS(uint32_t sec, char *buf, size_t n);    // HH:MM:SS
uint16_t blend565(uint16_t a, uint16_t b, uint8_t t);
uint16_t scale565(uint16_t c, uint8_t pct);
