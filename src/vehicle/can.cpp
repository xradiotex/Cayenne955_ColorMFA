// CAN bus scaffold for Cayenne955_ColorMFA (see can.h).
//
// TWAI (ESP-IDF CAN) at 500 kbit/s on GPIO17/GPIO18. Disabled by default
// because the real steering wheel button CAN IDs / payloads are TBD.
// When enabled, canPoll() maps placeholder button bytes (1/2/4) to
// uiPostButton(BTN_x, EV_CLICK); long-press/repeat detection is handled by
// the UI for touch and serial input and can be extended here later.

#include <Arduino.h>
#include "driver/twai.h"
#include "can.h"
#include "../ui/app.h"

static bool s_canReady = false;
static uint32_t s_frames = 0;

void canInit() {
#if CAN_ENABLE
  twai_general_config_t g = TWAI_GENERAL_CONFIG_DEFAULT((gpio_num_t)CAN_TX_GPIO,
                                                       (gpio_num_t)CAN_RX_GPIO,
                                                       TWAI_MODE_NORMAL);
  // Keep polling non-blocking and allocate small queues.
  g.rx_queue_len = 32;
  g.tx_queue_len = 8;
  twai_timing_config_t t = TWAI_TIMING_CONFIG_500KBITS();
  twai_filter_config_t f = TWAI_FILTER_CONFIG_ACCEPT_ALL();
  if (twai_driver_install(&g, &t, &f) == ESP_OK && twai_start() == ESP_OK) {
    s_canReady = true;
    Serial.println("[CAN] TWAI started 500 kbit/s TX=17 RX=18");
  } else {
    s_canReady = false;
    Serial.println("[CAN] driver start failed");
  }
#else
  s_canReady = false;
#endif
}

bool canReady() { return s_canReady; }
uint32_t canFramesSeen() { return s_frames; }

void canPoll() {
#if CAN_ENABLE
  if (!s_canReady) return;
  twai_message_t msg;
  while (twai_receive(&msg, 0) == ESP_OK) {
    s_frames++;
    // TODO(ver1.1): replace the placeholder IDs below with the real
    // Cayenne 955 steering-wheel button messages once captured.
    if (msg.identifier == CAN_BTN_ID && !msg.rtr && msg.data_length_code > 0) {
      uint8_t v = msg.data[0] & CAN_BTN_MASK;
      if (v == 1) uiPostButton(BTN_UP, EV_CLICK);
      else if (v == 2) uiPostButton(BTN_DOWN, EV_CLICK);
      else if (v == 4) uiPostButton(BTN_RESET, EV_CLICK);
    }
  }
#endif
}
