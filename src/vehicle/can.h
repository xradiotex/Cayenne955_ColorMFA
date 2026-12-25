// CAN bus driver for Cayenne955_ColorMFA.
//
// Hardware: external WVCMCU-230 (SN65HVD230) transceiver on the ESP32-S3:
//   ESP32 TX = GPIO17, RX = GPIO18.
//
// Cayenne 955 / Touareg 7L has two relevant CAN buses:
//   * Drive Train CAN, 500 kbit/s: EDC16CP34 engine, transmission, ABS/ESP,
//     steering angle, etc.  Standard VAG PQ broadcast IDs are parsed below.
//   * Comfort CAN, 100 kbit/s: J527 steering column module (wiper stalk
//     trip/reset buttons), doors, PDC, etc.
// One TWAI controller + one transceiver can listen to only one bus at a time.
// The bitrate can be switched from Serial ('K') or by changing the saved
// configuration; button frames can be learned from Serial ('1'/'2'/'3').
#pragma once

#include <stdint.h>

#define CAN_TX_GPIO 17
#define CAN_RX_GPIO 18
#define CAN_BITRATE 500000

// Enabled by default: the driver is passive unless a known frame arrives, and
// the simulator keeps running until real Drive CAN data is detected.
#ifndef CAN_ENABLE
#define CAN_ENABLE 1
#endif

struct CanConfig {
  uint32_t magic;
  uint8_t bitrate;     // 0 = 500 kbit/s, 1 = 100 kbit/s, 2 = 250 kbit/s
  uint8_t listenOnly;  // 1 = TWAI listen-only mode (no ACK)
  uint32_t btnId;      // 0 = button frame not configured
  uint8_t btnByte;     // data byte index 0..7
  uint8_t btnMask;     // bit mask inside the byte
  uint8_t btnUp;       // masked value for UP
  uint8_t btnDown;     // masked value for DOWN
  uint8_t btnReset;    // masked value for RESET
  uint8_t monitor;     // 1 = print received frames to Serial
  uint8_t learnBtn;    // 0 = off, 1 = UP, 2 = DOWN, 3 = RESET
};

void canInit();
void canPoll();
bool canReady();
bool canDataLive();
uint32_t canFramesSeen();
uint32_t canDriveFramesSeen();
const CanConfig &canConfig();
void canSaveConfig();
void canRestart();
void canCycleBitrate();
void canToggleListenOnly();
void canToggleMonitor();
void canStartLearn(uint8_t btn);
void canClearButtons();
void canPrintStatus();
void canDumpRecent();
bool canSerialCommand(int c);
