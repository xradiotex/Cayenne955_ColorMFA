// Cayenne955_ColorMFA 1.0.0 - main screen UI replica for Porsche Cayenne 955.
// Target: JC3248W535C_I_Y (ESP32-S3, AXS15231B QSPI 320x480, 16MB flash, 8MB PSRAM)
// Input: touch dock (test stand-in) and CAN steering-wheel buttons (scaffold).
//
// See docs/HARDWARE.md and docs/INTERFACE_SPEC.md.

#include <Arduino.h>
#include "app/settings.h"
#include "ui/ui.h"

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println();
  Serial.println("=== " FW_NAME " v" FW_VERSION " ===");
  uiInit();
}

void loop() {
  uiLoop();
}
