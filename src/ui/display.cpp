#include "display.h"

static Arduino_DataBus *s_bus =
    new Arduino_ESP32QSPI(LCD_CS, LCD_CLK, LCD_D0, LCD_D1, LCD_D2, LCD_D3);
static Arduino_GFX *s_panel =
    new Arduino_AXS15231B(s_bus, GFX_NOT_DEFINED, 0, false, LCD_W, LCD_H);

Arduino_Canvas *gfx = new Arduino_Canvas(LCD_W, LCD_H, s_panel, 0, 0, 0);

void displayInit() {
  // AXS15231B needs canvas mode (direct panel writes are garbled on this board).
  // Default panel clock is 32 MHz (known-good on JC3248W535). For faster flushes
  // gfx->begin(40000000UL) can be tried; lower it if the image tears or corrupts.
  if (!gfx->begin()) {
    Serial.println("[LCD] begin() failed");
  }
  gfx->setRotation(0);  // native portrait 320x480 (ColorMFA layout)
  pinMode(LCD_BL, OUTPUT);
  digitalWrite(LCD_BL, HIGH);
  gfx->fillScreen(0x0000);
  gfx->flush();
  Serial.println("[LCD] AXS15231B QSPI 320x480 ready");
}
