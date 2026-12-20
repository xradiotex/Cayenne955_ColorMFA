// Cayenne955_ColorMFA - test UI skeleton
// Target: JC3248W535C_I_Y (ESP32-S3, AXS15231B QSPI 320x480, 16MB flash, 8MB PSRAM)
// Input: touch (test mode). Steering wheel buttons will come via CAN (500 kbit/s).
//
// See docs/HARDWARE.md and docs/INTERFACE_SPEC.md.

#include <Arduino.h>
#include "ui/ui.h"

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println();
  Serial.println("=== Cayenne955_ColorMFA test skeleton ===");
  uiInit();
}

void loop() {
  uiLoop();
}
