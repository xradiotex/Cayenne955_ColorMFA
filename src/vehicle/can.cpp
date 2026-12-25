// CAN bus driver and VAG PQ / EDC16CP34 broadcast parser.
//
// The ESP32-S3 has a single TWAI controller, so only one of the two Cayenne
// 955 buses can be connected at a time:
//   * Drive Train CAN (500 kbit/s) - engine/ABS/Kombi data (default).
//   * Comfort CAN (100 kbit/s) - J527 steering column / stalk buttons.
// Use Serial 'K' to cycle the bitrate and '1'/'2'/'3' to learn a button frame.

#include <Arduino.h>
#include <Preferences.h>
#include <math.h>
#include <string.h>

#include "driver/twai.h"
#include "can.h"
#include "../ui/app.h"
#include "vehicle.h"

static const uint32_t CAN_CFG_MAGIC = 0x43414E31UL;  // "CAN1"
static const uint32_t CAN_RECENT_MAX = 32;
static const uint32_t CAN_CACHE_MAX = 48;

struct RecentFrame {
  uint32_t ms;
  uint32_t id;
  uint8_t dlc;
  uint8_t data[8];
};

struct IdCache {
  uint32_t id;
  uint8_t dlc;
  uint8_t data[8];
  uint32_t ms;
  uint32_t byteChangeMs[8];  // last time each data byte changed
};

static CanConfig s_cfg;
static bool s_installed = false;
static bool s_ready = false;
static uint32_t s_frames = 0;
static uint32_t s_driveFrames = 0;
static uint32_t s_lastRxMs = 0;
static uint32_t s_lastDriveMs = 0;
static uint32_t s_lastRecoveryMs = 0;

static RecentFrame s_recent[CAN_RECENT_MAX];
static uint8_t s_recentHead = 0;
static IdCache s_cache[CAN_CACHE_MAX];
static uint8_t s_cacheCount = 0;

// Decoded engine/vehicle state helpers.
static bool s_have280 = false;
static bool s_have320Speed = false;
static bool s_have1A0Speed = false;
static bool s_have420Oil = false;
static float s_maxTorque = 430.0f;

// Button hold/repeat state.
static uint8_t s_btnHeld = 0;  // 0 none, 1 UP, 2 DOWN, 3 RESET
static uint32_t s_btnDownMs = 0;
static uint32_t s_btnRepeatMs = 0;
static uint32_t s_btnLastFrameMs = 0;
static uint8_t s_btnFrameCount = 0;
static bool s_btnLongSent = false;
static uint32_t s_learnStartMs = 0;

// ------------------------------------------------------------------ config
static void configDefaults() {
  memset(&s_cfg, 0, sizeof(s_cfg));
  s_cfg.magic = CAN_CFG_MAGIC;
  s_cfg.bitrate = 0;       // 500 kbit/s Drive Train CAN
  s_cfg.listenOnly = 0;
  s_cfg.btnId = 0;         // not learned yet
  s_cfg.btnByte = 0;
  s_cfg.btnMask = 0x07;
  s_cfg.btnUp = 1;
  s_cfg.btnDown = 2;
  s_cfg.btnReset = 4;
  s_cfg.monitor = 0;
  s_cfg.learnBtn = 0;
}

static void configLoad() {
  configDefaults();
  Preferences p;
  if (p.begin("cmfcan", true)) {
    CanConfig tmp;
    if (p.getBytesLength("cfg") == sizeof(tmp) &&
        p.getBytes("cfg", &tmp, sizeof(tmp)) == sizeof(tmp) &&
        tmp.magic == CAN_CFG_MAGIC) {
      s_cfg = tmp;
      s_cfg.learnBtn = 0;  // never resume learn mode after reboot
    }
    p.end();
  }
}

void canSaveConfig() {
  s_cfg.magic = CAN_CFG_MAGIC;
  s_cfg.learnBtn = 0;
  Preferences p;
  if (p.begin("cmfcan", false)) {
    p.putBytes("cfg", &s_cfg, sizeof(s_cfg));
    p.end();
  }
}

const CanConfig &canConfig() { return s_cfg; }

static const char *bitrateName(uint8_t b) {
  switch (b) {
    case 1: return "100 kbit/s";
    case 2: return "250 kbit/s";
    default: return "500 kbit/s";
  }
}

// ------------------------------------------------------------------ TWAI
void canRestart() {
#if CAN_ENABLE
  if (s_installed) {
    twai_stop();
    twai_driver_uninstall();
    s_installed = false;
  }
  s_ready = false;

  twai_general_config_t g = TWAI_GENERAL_CONFIG_DEFAULT(
      (gpio_num_t)CAN_TX_GPIO, (gpio_num_t)CAN_RX_GPIO,
      s_cfg.listenOnly ? TWAI_MODE_LISTEN_ONLY : TWAI_MODE_NORMAL);
  g.rx_queue_len = 64;
  g.tx_queue_len = 8;
  g.alerts_enabled = TWAI_ALERT_BUS_OFF | TWAI_ALERT_BUS_RECOVERED;

  twai_timing_config_t t;
  if (s_cfg.bitrate == 1) t = TWAI_TIMING_CONFIG_100KBITS();
  else if (s_cfg.bitrate == 2) t = TWAI_TIMING_CONFIG_250KBITS();
  else t = TWAI_TIMING_CONFIG_500KBITS();

  twai_filter_config_t f = TWAI_FILTER_CONFIG_ACCEPT_ALL();
  esp_err_t err = twai_driver_install(&g, &t, &f);
  if (err == ESP_OK) {
    s_installed = true;
    err = twai_start();
  }
  if (err == ESP_OK) {
    s_ready = true;
    Serial.printf("[CAN] TWAI started %s TX=%d RX=%d mode=%s\n",
                  bitrateName(s_cfg.bitrate), CAN_TX_GPIO, CAN_RX_GPIO,
                  s_cfg.listenOnly ? "listen-only" : "normal");
  } else {
    Serial.printf("[CAN] TWAI start failed: %d\n", (int)err);
  }
#else
  s_ready = false;
#endif
}

void canInit() {
  configLoad();
  s_frames = 0;
  s_driveFrames = 0;
  s_lastRxMs = 0;
  s_lastDriveMs = 0;
  s_recentHead = 0;
  s_cacheCount = 0;
  s_btnHeld = 0;
  s_have280 = false;
  s_have320Speed = false;
  s_have1A0Speed = false;
  s_have420Oil = false;
  s_maxTorque = 430.0f;
  canRestart();
  canPrintStatus();
}

bool canReady() { return s_ready; }
uint32_t canFramesSeen() { return s_frames; }
uint32_t canDriveFramesSeen() { return s_driveFrames; }

bool canDataLive() {
  return s_ready && s_driveFrames > 0 && s_lastDriveMs != 0 &&
         (millis() - s_lastDriveMs) < 2000;
}

// ------------------------------------------------------------------ helpers
static inline uint16_t u16le(const uint8_t *d, int i) {
  return (uint16_t)d[i] | ((uint16_t)d[i + 1] << 8);
}

static bool isKnownVehicleId(uint32_t id) {
  switch (id) {
    case 0x280: case 0x288: case 0x380: case 0x480: case 0x588: case 0x488:
    case 0x320: case 0x420: case 0x1A0: case 0x4A0: case 0x4A8: case 0x5A0:
    case 0x0C2: case 0x343: case 0x390: case 0x392: case 0x470: case 0x497:
    case 0x520: case 0x540: case 0x572: case 0x590: case 0x38A: case 0x388:
      return true;
    default:
      return false;
  }
}

static void recentPush(uint32_t now, uint32_t id, const uint8_t *data, uint8_t dlc) {
  RecentFrame &r = s_recent[s_recentHead];
  r.ms = now;
  r.id = id;
  r.dlc = dlc;
  memset(r.data, 0, sizeof(r.data));
  memcpy(r.data, data, dlc > 8 ? 8 : dlc);
  s_recentHead = (uint8_t)((s_recentHead + 1) % CAN_RECENT_MAX);
}

static bool cacheUpdate(uint32_t now, uint32_t id, const uint8_t *data,
                        uint8_t dlc, uint8_t *oldData, uint32_t *oldChangeMs,
                        bool &hadOld) {
  hadOld = false;
  memset(oldData, 0, 8);
  if (oldChangeMs) memset(oldChangeMs, 0, sizeof(uint32_t) * 8);
  uint8_t n = dlc > 8 ? 8 : dlc;
  for (uint8_t i = 0; i < s_cacheCount; i++) {
    if (s_cache[i].id == id) {
      hadOld = true;
      memcpy(oldData, s_cache[i].data, 8);
      if (oldChangeMs) memcpy(oldChangeMs, s_cache[i].byteChangeMs, sizeof(uint32_t) * 8);
      bool changed = s_cache[i].dlc != dlc ||
                     memcmp(s_cache[i].data, data, n) != 0;
      for (uint8_t b = 0; b < 8; b++) {
        uint8_t nv = b < n ? data[b] : 0;
        if (s_cache[i].data[b] != nv) s_cache[i].byteChangeMs[b] = now;
      }
      s_cache[i].dlc = dlc;
      memset(s_cache[i].data, 0, sizeof(s_cache[i].data));
      memcpy(s_cache[i].data, data, n);
      s_cache[i].ms = now;
      return changed;
    }
  }
  IdCache *c = nullptr;
  if (s_cacheCount < CAN_CACHE_MAX) {
    c = &s_cache[s_cacheCount++];
  } else {
    // Evict the oldest entry.
    uint8_t oldest = 0;
    for (uint8_t i = 1; i < CAN_CACHE_MAX; i++)
      if (s_cache[i].ms < s_cache[oldest].ms) oldest = i;
    c = &s_cache[oldest];
  }
  c->id = id;
  c->dlc = dlc;
  memset(c->data, 0, sizeof(c->data));
  memcpy(c->data, data, n);
  c->ms = now;
  memset(c->byteChangeMs, 0, sizeof(c->byteChangeMs));
  return false;
}

static void postButton(uint8_t b) {
  if (b == 1) uiPostButton(BTN_UP, EV_CLICK);
  else if (b == 2) uiPostButton(BTN_DOWN, EV_CLICK);
  else if (b == 3) uiPostButton(BTN_RESET, EV_CLICK);
}

static void handleButtonFrame(uint32_t now, const uint8_t *d, uint8_t dlc) {
  if (s_cfg.btnId == 0 || s_cfg.btnByte >= dlc || s_cfg.btnMask == 0) return;
  uint8_t v = d[s_cfg.btnByte] & s_cfg.btnMask;
  uint8_t b = 0;
  if (v != 0) {
    if (v == (s_cfg.btnUp & s_cfg.btnMask)) b = 1;
    else if (v == (s_cfg.btnDown & s_cfg.btnMask)) b = 2;
    else if (v == (s_cfg.btnReset & s_cfg.btnMask)) b = 3;
  }
  if (b != 0) {
    s_btnLastFrameMs = now;
    if (b != s_btnHeld) {
      s_btnHeld = b;
      s_btnFrameCount = 1;
      s_btnDownMs = now;
      s_btnRepeatMs = now;
      s_btnLongSent = false;
      postButton(b);
    } else if (s_btnFrameCount < 255) {
      s_btnFrameCount++;
    }
  } else if (s_btnHeld != 0) {
    s_btnHeld = 0;
    s_btnFrameCount = 0;
  }
}

static void handleLearn(uint32_t now, uint32_t id, const uint8_t *d, uint8_t dlc,
                        const uint8_t *oldData, const uint32_t *oldChangeMs,
                        bool hadOld, bool changed) {
  if (s_cfg.learnBtn == 0 || dlc == 0) return;
  if (isKnownVehicleId(id)) return;
  int byteIdx = -1;
  uint8_t mask = 0;
  if (hadOld && changed) {
    // Prefer a byte that was stable for >= 250 ms before this change.  This
    // filters out rolling counters and checksum bytes that change every frame.
    for (uint8_t i = 0; i < dlc && i < 8; i++) {
      uint8_t diff = oldData[i] ^ d[i];
      if (diff == 0) continue;
      if (now - oldChangeMs[i] >= 250) {
        byteIdx = i;
        mask = diff;
        break;
      }
    }
    if (byteIdx < 0) {
      // Fallback: any changed byte except the last one (often a checksum).
      for (uint8_t i = 0; i + 1 < dlc && i < 8; i++) {
        uint8_t diff = oldData[i] ^ d[i];
        if (diff != 0) {
          byteIdx = i;
          mask = diff;
          break;
        }
      }
    }
  } else if (!hadOld && now - s_learnStartMs >= 150) {
    // Event-triggered frame: first time this ID is seen after learn started.
    // Use the first non-zero byte; mask covers the bits that are set.
    for (uint8_t i = 0; i < dlc && i < 8; i++) {
      if (d[i] != 0) {
        byteIdx = i;
        mask = d[i];
        break;
      }
    }
  }
  if (byteIdx < 0 || mask == 0) return;

  if (s_cfg.btnId != id || s_cfg.btnByte != (uint8_t)byteIdx) {
    s_cfg.btnId = id;
    s_cfg.btnByte = (uint8_t)byteIdx;
    s_cfg.btnMask = mask;
    s_cfg.btnUp = s_cfg.btnDown = s_cfg.btnReset = 0;
  } else {
    s_cfg.btnMask |= mask;
  }
  uint8_t val = d[byteIdx] & s_cfg.btnMask;
  if (s_cfg.learnBtn == 1) s_cfg.btnUp = val;
  else if (s_cfg.learnBtn == 2) s_cfg.btnDown = val;
  else if (s_cfg.learnBtn == 3) s_cfg.btnReset = val;
  uint8_t learned = s_cfg.learnBtn;
  s_cfg.learnBtn = 0;
  canSaveConfig();
  Serial.printf("[CAN] learned %s: id=0x%03lX byte=%u mask=0x%02X value=0x%02X "
                "(up=0x%02X down=0x%02X reset=0x%02X)\n",
                learned == 1 ? "UP" : (learned == 2 ? "DOWN" : "RESET"),
                (unsigned long)id, (unsigned)byteIdx, s_cfg.btnMask, val,
                s_cfg.btnUp, s_cfg.btnDown, s_cfg.btnReset);
}

// ------------------------------------------------------------------ VAG PQ parser
static bool parseFrame(uint32_t id, const uint8_t *d, uint8_t dlc) {
  VehicleState &s = g_veh.st;
  if (dlc < 8) {
    // Most PQ broadcast frames are 8 bytes; accept shorter only for IDs that
    // are known to be shorter (BSG_Kombi 5, GRA_Neu 4, GRA 3, RDK_Status 3).
    if (id != 0x343 && id != 0x497 && id != 0x470 && id != 0x38A &&
        id != 0x388) return false;
  }
  switch (id) {
    case 0x280: {  // Motor_1
      s_have280 = true;
      s.rpm = u16le(d, 2) * 0.25f;
      s.throttle = d[5] * 0.4f;
      float torquePct = d[1] * 0.39f;
      s.torque = torquePct / 100.0f * s_maxTorque;
      s.clutch = (d[0] & 0x08) != 0;
      s.engineOn = s.rpm > 300.0f;
      if (s.engineOn) s.ignition = true;
      return true;
    }
    case 0x288: {  // Motor_2
      s.coolant = d[1] * 0.75f - 48.0f;
      s.brake = (d[2] & 0x01) != 0;
      uint8_t gra = (d[2] >> 6) & 0x03;
      s.cruiseActive = gra != 0;
      s.cruiseEngaged = (d[3] & 0x04) != 0;
      s.cruiseSetSpeed = (uint8_t)lroundf(d[4] * 1.28f);
      return true;
    }
    case 0x380: {  // Motor_3
      s.intake = d[1] * 0.75f - 48.0f;
      if (!s_have280) s.throttle = d[2] * 0.4f;
      return true;
    }
    case 0x480: {  // Motor_5
      uint16_t raw = (uint16_t)d[2] | ((uint16_t)(d[3] & 0x7F) << 8);
      s.fuelFlowLph = raw * 0.036f;
      if ((d[0] >> 6) == 0) {
        uint16_t mt = (uint16_t)(d[0] & 0x3F) * 10;
        if (mt >= 100 && mt <= 630) s_maxTorque = (float)mt;
      }
      return true;
    }
    case 0x588: {  // Motor_7
      // Ladedruck is relative charge pressure (0.01 bar/LSB, 0 = atmospheric).
      s.boost = d[4] * 0.01f;
      // Oltemperatur in this PQ variant is raw degrees C; Kombi_2 (0x420)
      // carries the offset -60 value and takes priority when present.
      if (!s_have420Oil) s.oilTemp = (float)d[7];
      return true;
    }
    case 0x488: {  // Motor_6
      if (!s_have280) {
        float pct = d[2] * 0.39f;
        s.torque = pct / 100.0f * s_maxTorque;
      }
      return true;
    }
    case 0x320: {  // Kombi_1
      s.fuelL = (float)(d[2] & 0x7F);
      s.doors.fl = (d[0] & 0x01) != 0;
      uint16_t sp = (uint16_t)((d[3] >> 1) & 0x7F) | ((uint16_t)d[4] << 7);
      s.speed = sp * 0.01f;
      s_have320Speed = true;
      if (s.speed > 1.0f) s.ignition = true;
      return true;
    }
    case 0x420: {  // Kombi_2
      s.ambient = d[1] * 0.5f - 50.0f;
      s.oilTemp = (float)d[3] - 60.0f;
      s.coolant = d[4] * 0.75f - 48.0f;
      s_have420Oil = true;
      return true;
    }
    case 0x1A0: {  // Bremse_1
      if (!s_have320Speed) {
        uint16_t sp = (uint16_t)((d[2] >> 1) & 0x7F) | ((uint16_t)d[3] << 7);
        s.speed = sp * 0.01f;
        s_have1A0Speed = true;
      }
      // BR1_Lichtschalt (bit 11) = brake light switch, BR1_BKV_active (bit 16).
      if ((d[1] & 0x08) || (d[2] & 0x01)) s.brake = true;
      return true;
    }
    case 0x4A0: {  // Bremse_3 - four wheel speeds
      uint16_t vl = (uint16_t)((d[0] >> 1) | ((uint16_t)d[1] << 7)) & 0x7FFF;
      uint16_t vr = (uint16_t)((d[2] >> 1) | ((uint16_t)d[3] << 7)) & 0x7FFF;
      uint16_t hl = (uint16_t)((d[4] >> 1) | ((uint16_t)d[5] << 7)) & 0x7FFF;
      uint16_t hr = (uint16_t)((d[6] >> 1) | ((uint16_t)d[7] << 7)) & 0x7FFF;
      if (!s_have320Speed && !s_have1A0Speed) {
        s.speed = (vl + vr + hl + hr) * 0.0025f;
      }
      return true;
    }
    case 0x4A8: {  // Bremse_5
      if (d[5] & 0x08) s.brake = true;
      return true;
    }
    case 0x5A0: {  // Bremse_2
      s.lateralG = d[0] * 0.01f - 1.27f;
      return true;
    }
    case 0x0C2: {  // Lenkwinkel_1
      uint16_t raw = (uint16_t)(d[0] | ((uint16_t)d[1] << 8)) & 0x7FFF;
      float ang = raw * 0.04375f;
      if (d[1] & 0x80) ang = -ang;
      s.steering = ang;
      return true;
    }
    case 0x343: {  // RDK_Status
      s.tpmsEnabled = (d[1] & 0x20) == 0;
      return true;
    }
    case 0x470: {  // BSG_Kombi
      s.doors.fl = (d[1] & 0x01) != 0;
      s.doors.fr = (d[1] & 0x02) != 0;
      s.doors.rl = (d[1] & 0x04) != 0;
      s.doors.rr = (d[1] & 0x08) != 0;
      s.doors.hood = (d[1] & 0x10) != 0;
      s.doors.trunk = (d[1] & 0x20) != 0;
      return false;  // comfort/body frame, not a Drive CAN liveness source
    }
    case 0x497: {  // Parkhilfe_01
      // PH_Opt_Anzeige_V/H_ein (bits 16/17), PH_Trigger_Bildaufschaltung (48),
      // PH_BerErk_vorn/hinten (bits 52-53 / 54-55, 0=none .. 3=close).
      bool active = (d[2] & 0x03) != 0 || (d[6] & 0x01) != 0;
      uint8_t frontLvl = (d[6] >> 4) & 0x03;
      uint8_t rearLvl = (d[6] >> 6) & 0x03;
      if (frontLvl || rearLvl) active = true;
      s.pdcActive = active;
      if (active) {
        static const uint8_t kDist[4] = {200, 120, 70, 30};
        for (uint8_t i = 0; i < 4; i++) {
          s.pdcFront[i] = kDist[frontLvl];
          s.pdcRear[i] = kDist[rearLvl];
        }
      }
      return false;
    }
    case 0x520: {  // Kombi_3
      uint32_t odo = (uint32_t)d[5] | ((uint32_t)d[6] << 8) |
                     ((uint32_t)(d[7] & 0x0F) << 16);
      if (odo > 0) g_veh.odometerKm = (float)odo;
      return false;
    }
    case 0x540: {  // Getriebe_2
      uint8_t gd = d[7] & 0x0F;
      uint8_t ge = (d[7] >> 4) & 0x0F;
      uint8_t g = (gd >= 1 && gd <= 6) ? gd : ((ge >= 1 && ge <= 6) ? ge : 0);
      s.actualGear = g;
      return true;
    }
    case 0x572: {  // ZAS_1
      // Klemme 15 (bit 1) or Klemme 50 (bit 3) = ignition on.
      s.ignition = (d[0] & 0x0A) != 0;
      return false;
    }
    case 0x590: {  // Niveau_1
      s.suspensionChanging = (d[3] & 0x02) != 0;
      s.suspensionCompressor = (d[3] & 0x01) != 0;
      uint8_t lvl = d[2] & 0x0F;
      if (lvl <= 4) s.suspensionLevel = lvl;
      return false;
    }
    default:
      return false;
  }
}

// ------------------------------------------------------------------ polling
void canPoll() {
#if CAN_ENABLE
  if (!s_ready) return;
  uint32_t now = millis();

  twai_status_info_t info;
  if (twai_get_status_info(&info) == ESP_OK) {
    if (info.state == TWAI_STATE_BUS_OFF) {
      if (now - s_lastRecoveryMs > 1000) {
        s_lastRecoveryMs = now;
        Serial.println("[CAN] bus-off, initiating recovery");
        twai_initiate_recovery();
      }
    } else if (info.state == TWAI_STATE_STOPPED) {
      if (now - s_lastRecoveryMs > 1000) {
        s_lastRecoveryMs = now;
        Serial.println("[CAN] controller stopped, restarting");
        twai_start();
      }
    }
  }

  twai_message_t msg;
  int guard = 0;
  while (guard++ < 64 && twai_receive(&msg, 0) == ESP_OK) {
    if (msg.rtr) continue;
    uint32_t id = msg.identifier;
    uint8_t dlc = msg.data_length_code > 8 ? 8 : msg.data_length_code;
    s_frames++;
    s_lastRxMs = now;
    recentPush(now, id, msg.data, dlc);

    if (s_cfg.monitor) {
      char line[80];
      int pos = snprintf(line, sizeof(line), "[CAN] %8lu %0*lX [%u]",
                         (unsigned long)now, msg.extd ? 8 : 3,
                         (unsigned long)id, (unsigned)dlc);
      for (uint8_t i = 0; i < dlc && pos < (int)sizeof(line) - 4; i++)
        pos += snprintf(line + pos, sizeof(line) - pos, " %02X", msg.data[i]);
      Serial.println(line);
    }

    uint8_t oldData[8];
    uint32_t oldChangeMs[8];
    bool hadOld = false;
    bool changed = cacheUpdate(now, id, msg.data, dlc, oldData, oldChangeMs, hadOld);
    handleLearn(now, id, msg.data, dlc, oldData, oldChangeMs, hadOld, changed);

    if (s_cfg.btnId != 0 && id == s_cfg.btnId) {
      handleButtonFrame(now, msg.data, dlc);
    }

    if (parseFrame(id, msg.data, dlc)) {
      s_driveFrames++;
      s_lastDriveMs = now;
    }
  }

  // Button hold: long press after 650 ms, repeat after 900 ms every 140 ms.
  // Long press/repeat only when the held value was seen in at least two frames
  // (cyclic button frame); one-shot event frames still produce a click.
  if (s_btnHeld != 0) {
    if (now - s_btnLastFrameMs > 700) {
      s_btnHeld = 0;  // one-shot frame or bus lost
      s_btnFrameCount = 0;
    } else if (s_btnFrameCount >= 2 && !s_btnLongSent &&
               now - s_btnDownMs >= 650) {
      s_btnLongSent = true;
      s_btnRepeatMs = now;
      uint8_t b = s_btnHeld;
      if (b == 1) uiPostButton(BTN_UP, EV_LONG);
      else if (b == 2) uiPostButton(BTN_DOWN, EV_LONG);
      else if (b == 3) uiPostButton(BTN_RESET, EV_LONG);
    } else if (s_btnLongSent && now - s_btnDownMs >= 900 &&
               now - s_btnRepeatMs >= 140) {
      s_btnRepeatMs = now;
      uint8_t b = s_btnHeld;
      if (b == 1) uiPostButton(BTN_UP, EV_REPEAT);
      else if (b == 2) uiPostButton(BTN_DOWN, EV_REPEAT);
      else if (b == 3) uiPostButton(BTN_RESET, EV_REPEAT);
    }
  }
#endif
}

// ------------------------------------------------------------------ serial commands
void canCycleBitrate() {
  s_cfg.bitrate = (uint8_t)((s_cfg.bitrate + 1) % 3);
  canSaveConfig();
  canRestart();
  canPrintStatus();
}

void canToggleListenOnly() {
  s_cfg.listenOnly = s_cfg.listenOnly ? 0 : 1;
  canSaveConfig();
  canRestart();
  canPrintStatus();
}

void canToggleMonitor() {
  s_cfg.monitor = s_cfg.monitor ? 0 : 1;
  canSaveConfig();
  Serial.printf("[CAN] monitor %s\n", s_cfg.monitor ? "ON" : "OFF");
}

void canStartLearn(uint8_t btn) {
  if (btn < 1 || btn > 3) return;
  s_cfg.learnBtn = btn;
  s_learnStartMs = millis();
  Serial.printf("[CAN] learn %s: press the stalk button now "
                "(waiting for a changed non-PQ frame)...\n",
                btn == 1 ? "UP" : (btn == 2 ? "DOWN" : "RESET"));
}

void canClearButtons() {
  s_cfg.btnId = 0;
  s_cfg.btnByte = 0;
  s_cfg.btnMask = 0x07;
  s_cfg.btnUp = 1;
  s_cfg.btnDown = 2;
  s_cfg.btnReset = 4;
  s_cfg.learnBtn = 0;
  canSaveConfig();
  Serial.println("[CAN] button mapping cleared");
}

void canPrintStatus() {
  Serial.printf("[CAN] ready=%d bitrate=%s mode=%s frames=%lu drive=%lu live=%d\n",
                s_ready ? 1 : 0, bitrateName(s_cfg.bitrate),
                s_cfg.listenOnly ? "listen-only" : "normal",
                (unsigned long)s_frames, (unsigned long)s_driveFrames,
                canDataLive() ? 1 : 0);
  Serial.printf("[CAN] buttons: id=0x%03lX byte=%u mask=0x%02X up=0x%02X "
                "down=0x%02X reset=0x%02X monitor=%d learn=%u\n",
                (unsigned long)s_cfg.btnId, (unsigned)s_cfg.btnByte,
                s_cfg.btnMask, s_cfg.btnUp, s_cfg.btnDown, s_cfg.btnReset,
                s_cfg.monitor, (unsigned)s_cfg.learnBtn);
}

void canDumpRecent() {
  Serial.printf("[CAN] last %lu frames (oldest first):\n",
                (unsigned long)(s_frames < CAN_RECENT_MAX ? s_frames : CAN_RECENT_MAX));
  uint8_t count = (uint8_t)(s_frames < CAN_RECENT_MAX ? s_frames : CAN_RECENT_MAX);
  uint8_t start = (uint8_t)((s_recentHead + CAN_RECENT_MAX - count) % CAN_RECENT_MAX);
  for (uint8_t n = 0; n < count; n++) {
    const RecentFrame &r = s_recent[(start + n) % CAN_RECENT_MAX];
    char line[80];
    int pos = snprintf(line, sizeof(line), "[CAN] %8lu %03lX [%u]",
                       (unsigned long)r.ms, (unsigned long)r.id, (unsigned)r.dlc);
    for (uint8_t i = 0; i < r.dlc && pos < (int)sizeof(line) - 4; i++)
      pos += snprintf(line + pos, sizeof(line) - pos, " %02X", r.data[i]);
    Serial.println(line);
  }
}

bool canSerialCommand(int c) {
  switch (c) {
    case 'k': canToggleMonitor(); return true;
    case 'K': canCycleBitrate(); return true;
    case 'C': canPrintStatus(); return true;
    case 'f': canDumpRecent(); return true;
    case 'L': canToggleListenOnly(); return true;
    case 'z': canClearButtons(); return true;
    case '1': canStartLearn(1); return true;
    case '2': canStartLearn(2); return true;
    case '3': canStartLearn(3); return true;
    default: return false;
  }
}
