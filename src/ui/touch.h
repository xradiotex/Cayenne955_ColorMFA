// AXS15231B capacitive touch over I2C (test input for the skeleton).
#pragma once
#include <stdint.h>

// Pinout (see docs/HARDWARE.md)
#define TOUCH_SDA 4
#define TOUCH_SCL 8
#define TOUCH_INT 3
#define TOUCH_ADDR 0x3B
#define TOUCH_I2C_CLOCK 400000

// If touch axes are rotated on a particular panel revision, tune these:
#define TOUCH_SWAP_XY 0
#define TOUCH_INVERT_X 0
#define TOUCH_INVERT_Y 0

void touchInit();
bool touchRead(uint16_t &x, uint16_t &y);
