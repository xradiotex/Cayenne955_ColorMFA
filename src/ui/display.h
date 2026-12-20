// Display bring-up for JC3248W535C_I_Y (AXS15231B, QSPI, 320x480 portrait).
#pragma once

#include <Arduino_GFX_Library.h>

#define LCD_W 320
#define LCD_H 480

// Board pins (see docs/HARDWARE.md)
#define LCD_CS   45
#define LCD_CLK  47
#define LCD_D0   21
#define LCD_D1   48
#define LCD_D2   40
#define LCD_D3   39
#define LCD_TE   38
#define LCD_BL   1

extern Arduino_Canvas *gfx;

void displayInit();
