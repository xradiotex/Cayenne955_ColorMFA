#include "touch.h"
#include <Arduino.h>
#include <Wire.h>
#include "display.h"

// AXS15231B touch: read one point (protocol verified on JC3248W535C_I_Y by F1ATB).
// Panel reports in its native portrait frame: rawX = 0..319, rawY = 0..479.
void touchInit() {
  Wire.begin(TOUCH_SDA, TOUCH_SCL);
  Wire.setClock(TOUCH_I2C_CLOCK);
  pinMode(TOUCH_INT, INPUT_PULLUP);
  Serial.println("[TOUCH] AXS15231B I2C 0x3B ready");
}

bool touchRead(uint16_t &x, uint16_t &y) {
  // 1 touch point -> 8 bytes of response (count + 6 data + padding)
  uint8_t data[8] = {0};
  const uint8_t cmd[11] = {0xB5, 0xAB, 0xA5, 0x5A, 0x00, 0x00,
                           (uint8_t)(sizeof(data) >> 8),
                           (uint8_t)(sizeof(data) & 0xFF),
                           0x00, 0x00, 0x00};

  Wire.beginTransmission(TOUCH_ADDR);
  Wire.write(cmd, sizeof(cmd));
  if (Wire.endTransmission() != 0) return false;
  if (Wire.requestFrom((int)TOUCH_ADDR, (int)sizeof(data)) != (int)sizeof(data)) {
    return false;
  }
  for (uint8_t i = 0; i < sizeof(data); i++) data[i] = Wire.read();

  uint8_t count = data[1];
  if (count == 0 || count > 1) return false;

  uint16_t rawX = ((data[2] & 0x0F) << 8) | data[3];
  uint16_t rawY = ((data[4] & 0x0F) << 8) | data[5];
  if (rawX > 500 || rawY > 500) return false;

#if TOUCH_SWAP_XY
  uint16_t tx = rawY, ty = rawX;
#else
  uint16_t tx = rawX, ty = rawY;
#endif
#if TOUCH_INVERT_X
  tx = (LCD_W > 1 ? LCD_W - 1 : 0) - tx;
#endif
#if TOUCH_INVERT_Y
  ty = (LCD_H > 1 ? LCD_H - 1 : 0) - ty;
#endif
  if (tx >= LCD_W) tx = LCD_W - 1;
  if (ty >= LCD_H) ty = LCD_H - 1;

  x = tx;
  y = ty;
  return true;
}
