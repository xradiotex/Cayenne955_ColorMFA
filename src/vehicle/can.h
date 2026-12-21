// CAN bus scaffold for Cayenne955_ColorMFA.
//
// Hardware: external WVCMCU-230 (SN65HVD230) transceiver on the ESP32-S3:
//   ESP32 TX = GPIO17, RX = GPIO18, 500 kbit/s.
// Steering wheel buttons (UP / DOWN / RESET) are expected on the vehicle CAN
// bus, but the exact arbitration IDs and payload layout are still unknown.
// Until they are confirmed the driver stays disabled behind CAN_ENABLE.
#pragma once

#include <stdint.h>

#define CAN_TX_GPIO 17
#define CAN_RX_GPIO 18
#define CAN_BITRATE 500000

// Set to 1 once the button CAN IDs / data bytes below are confirmed.
#ifndef CAN_ENABLE
#define CAN_ENABLE 0
#endif

// Placeholder button frame descriptions (TBD - do not rely on these).
#define CAN_BTN_ID 0x000
#define CAN_BTN_MASK 0x07

void canInit();
void canPoll();
bool canReady();
uint32_t canFramesSeen();
