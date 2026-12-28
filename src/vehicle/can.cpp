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

// CAN2 also migrates old configs to the PQ stalk default (GRA_Neu 0x38A).
static const uint32_t CAN_CFG_MAGIC = 0x43414E32UL;  // "CAN2"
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
  // PQ GRA_Neu (0x38A, 4 bytes): byte 0 checksum, byte 1 has
  // GRA_Abbrechen bit1, GRA_Down_kurz bit2, GRA_Up_kurz bit3.
  // This is the steering-column stalk frame on PQ / 7L / 955.
  s_cfg.btnId = 0x38A;
  s_cfg.btnByte = 1;
  s_cfg.btnMask = 0x0E;
  s_cfg.btnUp = 0x08;
  s_cfg.btnDown = 0x04;
  s_cfg.btnReset = 0x02;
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

// All broadcast IDs from the PQ / 7L / Cayenne 955 CAN matrix.  They are
// filtered from button learning so pressing a stalk button while monitor is
// off cannot accidentally bind a rolling data frame.
static bool isKnownVehicleId(uint32_t id) {
  switch (id) {
    // Powertrain / engine / gearbox / ABS / steering / dash
    case 0x050: case 0x0C0: case 0x0C2: case 0x0C4: case 0x0D0: case 0x0D2:
    case 0x100: case 0x102: case 0x104: case 0x106: case 0x10C: case 0x112:
    case 0x1A0: case 0x1A8: case 0x1AC: case 0x260: case 0x280: case 0x284:
    case 0x288: case 0x2A0: case 0x2A8: case 0x2C0: case 0x320: case 0x343:
    case 0x360: case 0x366: case 0x368: case 0x380: case 0x384: case 0x388:
    case 0x38A: case 0x390: case 0x392: case 0x3A0: case 0x3BA: case 0x3D0:
    case 0x3D2: case 0x3D4: case 0x420: case 0x440: case 0x448: case 0x470:
    case 0x480: case 0x488: case 0x497: case 0x4A0: case 0x4A8: case 0x500:
    case 0x512: case 0x514: case 0x520: case 0x52C: case 0x52E: case 0x530:
    case 0x534: case 0x538: case 0x53C: case 0x548: case 0x550: case 0x56A:
    case 0x570: case 0x572: case 0x578: case 0x580: case 0x588: case 0x590:
    case 0x598: case 0x5A0: case 0x5B7: case 0x5B8: case 0x5BE: case 0x5C0:
    case 0x5D0: case 0x5D2: case 0x5D8: case 0x5DC: case 0x5DE: case 0x5E0:
    case 0x60E: case 0x700: case 0x704: case 0x712: case 0x7C0: case 0x7C2:
    case 0x7D0:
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
  uint8_t b = 0;
  if (s_cfg.btnId == 0x38A && s_cfg.btnByte == 1) {
    // GRA_Neu: byte 1 bit1 = Abbrechen, bit2/bit3 = Down/Up kurz,
    // bit4/bit5 = Down/Up lang.  Treat short and long bits as the same key;
    // hold/long-press is generated by the repeat timer below.
    if (d[1] & 0x28) b = 1;       // Up kurz (0x08) or lang (0x20)
    else if (d[1] & 0x14) b = 2;  // Down kurz (0x04) or lang (0x10)
    else if (d[1] & 0x02) b = 3;  // Abbrechen
  } else {
    uint8_t v = d[s_cfg.btnByte] & s_cfg.btnMask;
    if (v != 0) {
      if (v == (s_cfg.btnUp & s_cfg.btnMask)) b = 1;
      else if (v == (s_cfg.btnDown & s_cfg.btnMask)) b = 2;
      else if (v == (s_cfg.btnReset & s_cfg.btnMask)) b = 3;
    }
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
  // Data broadcasts are not button frames, but GRA/GRA_Neu and EPB are valid
  // stalk/button candidates and may be re-learned if needed.
  if (isKnownVehicleId(id) && id != 0x38A && id != 0x388 && id != 0x5C0)
    return;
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
// Decodes the broadcast frames from the VAG PQ / Touareg 7L / Cayenne 955
// CAN matrix (see vw_pq.dbc).  Bit/byte offsets below follow the DBC signal
// table exactly; `d` is always zero-padded to 8 bytes so short frames are safe.
static bool parseFrame(uint32_t id, const uint8_t *d, uint8_t dlc) {
  (void)dlc;
  VehicleState &s = g_veh.st;
  switch (id) {
    case 0x280: {  // Motor_1 [8]
      s_have280 = true;
      s.rpm = u16le(d, 2) * 0.25f;          // Motordrehzahl @16|16
      s.throttle = d[5] * 0.4f;             // Fahrpedalwert @40|8
      float torquePct = d[1] * 0.39f;       // inneres_Motor_Moment @8|8
      s.torque = torquePct / 100.0f * s_maxTorque;
      s.clutch = (d[0] & 0x08) != 0;        // Kupplungsschalter @3
      s.engineOn = s.rpm > 300.0f;
      if (s.engineOn) s.ignition = true;
      return true;
    }
    case 0x288: {  // Motor_2 [8]
      s.coolant = d[1] * 0.75f - 48.0f;     // MO2_Kuehlm_T @8|8
      s.brake = (d[2] & 0x01) != 0;         // MO2_BLS @16
      s.cruiseActive = ((d[2] >> 6) & 0x03) != 0;  // MO2_Sta_GRA @22|2
      s.cruiseEngaged = (d[3] & 0x04) != 0;        // MO2_GRAregelt @26
      s.cruiseSetSpeed = (uint8_t)lroundf(d[4] * 1.28f);  // GRA_Soll @32|8
      return true;
    }
    case 0x380: {  // Motor_3 [8]
      s.intake = d[1] * 0.75f - 48.0f;      // MO3_Offsentemp @8|8
      if (!s_have280) s.throttle = d[2] * 0.4f;  // MO3_Pedalwert @16|8
      return true;
    }
    case 0x480: {  // Motor_5 [8]
      // MO5_Verbrauch @16|15 * 1 uL (per 0.1 s) -> L/h = raw * 0.036.
      uint16_t raw = (uint16_t)d[2] | ((uint16_t)(d[3] & 0x7F) << 8);
      s.fuelFlowLph = raw * 0.036f;
      return true;
    }
    case 0x588: {  // Motor_7 [8]
      s.boost = d[4] * 0.01f;               // Ladedruck @32|8 bar relative
      if (!s_have420Oil) s.oilTemp = (float)d[7];  // Oltemperatur @56|8
      return true;
    }
    case 0x488: {  // Motor_6 [8]
      if (!s_have280) {
        float pct = d[2] * 0.39f;           // Istmoment_f_r_Getriebe @16|8
        s.torque = pct / 100.0f * s_maxTorque;
      }
      return true;
    }
    case 0x284: {  // Motor_Bremse [6] - brake/ESP torque request
      if (d[0] & 0x0F) s.brake = true;
      return true;
    }
    case 0x320: {  // Kombi_1 [8]
      s.fuelL = (float)(d[2] & 0x7F);       // Tankinhalt @16|7
      s.doors.fl = (d[0] & 0x01) != 0;      // Fahrertuer @0
      uint16_t sp = (uint16_t)((d[3] >> 1) & 0x7F) | ((uint16_t)d[4] << 7);
      s.speed = sp * 0.01f;                 // Geschwindigkeit @25|15
      s_have320Speed = true;
      if (s.speed > 1.0f) s.ignition = true;
      return true;
    }
    case 0x420: {  // Kombi_2 [8]
      s.ambient = d[1] * 0.5f - 50.0f;      // Aussentemp_gefiltert @8|8
      s.oilTemp = (float)d[3] - 60.0f;      // Oeltemperatur @24|8
      s.coolant = d[4] * 0.75f - 48.0f;     // Kuehlmitteltemp @32|8
      s_have420Oil = true;
      return true;
    }
    case 0x1A0: {  // Bremse_1 [8]
      if (!s_have320Speed) {
        uint16_t sp = (uint16_t)((d[2] >> 1) & 0x7F) | ((uint16_t)d[3] << 7);
        s.speed = sp * 0.01f;               // BR1_Rad_kmh @17|15
        s_have1A0Speed = true;
      }
      if ((d[1] & 0x08) || (d[2] & 0x01)) s.brake = true;  // Lichtschalt / BKV
      return true;
    }
    case 0x4A0: {  // Bremse_3 [8] - four wheel speeds
      uint16_t vl = (uint16_t)((d[0] >> 1) | ((uint16_t)d[1] << 7)) & 0x7FFF;
      uint16_t vr = (uint16_t)((d[2] >> 1) | ((uint16_t)d[3] << 7)) & 0x7FFF;
      uint16_t hl = (uint16_t)((d[4] >> 1) | ((uint16_t)d[5] << 7)) & 0x7FFF;
      uint16_t hr = (uint16_t)((d[6] >> 1) | ((uint16_t)d[7] << 7)) & 0x7FFF;
      if (!s_have320Speed && !s_have1A0Speed) s.speed = (vl + vr + hl + hr) * 0.0025f;
      return true;
    }
    case 0x4A8: {  // Bremse_5 [8]
      if (d[5] & 0x08) s.brake = true;      // BR5_Bremslicht @43
      s.autoHold = (d[4] & 0x40) != 0;      // ESP_Autohold_active @38
      return true;
    }
    case 0x5A0: {  // Bremse_2 [8] - impulse/timestamp frame
      return true;
    }
    case 0x0C2: {  // Lenkwinkel_1 [8]
      uint16_t raw = (uint16_t)(d[0] | ((uint16_t)d[1] << 8)) & 0x7FFF;
      float ang = raw * 0.04375f;           // LW1_LRW @0|15
      if (d[1] & 0x80) ang = -ang;          // LW1_LRW_Sign @15
      s.steering = ang;
      return true;
    }
    case 0x343: {  // RDK_Status [3]
      s.tpmsEnabled = (d[1] & 0x20) == 0;   // RKS_System_Aus @13
      return true;
    }
    case 0x470: {  // BSG_Kombi [5]
      s.doors.fl = (d[1] & 0x01) != 0;      // @8
      s.doors.fr = (d[1] & 0x02) != 0;      // @9
      s.doors.rl = (d[1] & 0x04) != 0;      // @10
      s.doors.rr = (d[1] & 0x08) != 0;      // @11
      s.doors.hood = (d[1] & 0x10) != 0;    // @12
      s.doors.trunk = (d[1] & 0x20) != 0;   // @13
      return false;
    }
    case 0x497: {  // Parkhilfe_01 [8]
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
    case 0x520: {  // Kombi_3 [8]
      uint32_t odo = (uint32_t)d[5] | ((uint32_t)d[6] << 8) |
                     ((uint32_t)(d[7] & 0x0F) << 16);
      if (odo > 0) g_veh.odometerKm = (float)odo;  // Kilometerstand @40|20
      return false;
    }
    case 0x540: {  // Getriebe_2 [8]
      uint8_t gd = d[7] & 0x0F;             // Ganganzeige_Kombi @56|4
      uint8_t ge = (d[7] >> 4) & 0x0F;      // eingelegte_Fahrstufe @60|4
      s.actualGear = (ge >= 1 && ge <= 6) ? ge
                   : ((gd >= 1 && gd <= 6) ? gd : 0);
      return true;
    }
    case 0x440: {  // Getriebe_1 [8]
      uint8_t ziel = d[1] & 0x0F;           // GE1_Zielgang @8|4
      if (ziel >= 1 && ziel <= 6) s.targetGear = ziel;
      s.launchControl = (d[6] & 0x01) != 0; // GE1_LaunchControl @48
      return true;
    }
    case 0x448: {  // Waehlhebel_1 [4]
      uint8_t pos = (d[0] >> 4) & 0x0F;     // Waehlhebelposition @4|4
      if (pos <= 4) s.autoLever = pos;
      return true;
    }
    case 0x548: {  // Getriebe_4 [3]
      s.handbrake = (d[0] & 0x02) != 0;     // Handbremserinnerung @1
      return true;
    }
    case 0x572: {  // ZAS_1 [2]
      s.ignition = (d[0] & 0x0A) != 0;      // Klemme 15 / 50
      return false;
    }
    case 0x590: {  // Niveau_1 [6]
      s.suspensionChanging = (d[3] & 0x02) != 0;   // Verstellung_aktiv @25
      s.suspensionCompressor = (d[3] & 0x01) != 0; // Kompressorlauf @24
      uint8_t lvl = d[2] & 0x0F;                   // Niveaustati @16|4
      if (lvl <= 4) s.suspensionLevel = lvl;
      return false;
    }
    case 0x2C0: {  // Allrad_1 [5]
      s.allradFault = (d[0] & 0x01) != 0;   // Fehler_Allrad_Kupplung @0
      s.allradWarn = (d[0] & 0x20) != 0;    // Allrad_Warnlampe @5
      s.allradLocked = (d[0] & 0x08) == 0;  // Kupplung_komplett_offen @3
      s.allradClutchPct = d[4] * 0.7874f;   // Kupplungssteifigkeit_Hinten @32
      return true;
    }
    case 0x3D0: {  // Lenkhilfe_1 [2]
      s.steeringAssistPct = d[4] * 0.5f;    // LH1_ULeistung @32|8
      s.steeringAssistTemp = (float)d[5] - 70.0f;  // LH1_ECU_Temp @40|8
      return true;
    }
    case 0x5E0: {  // Klima_1 [8]
      s.heatedFrontWindow = (d[0] & 0x08) != 0;  // Heizbare_Frontscheibe @3
      s.heatedRearWindow = (d[0] & 0x04) != 0;   // Heizbare_Heckscheibe @2
      s.auxHeaterRequest = (d[0] & 0x02) != 0;   // Fahrerwunsch_Zuheizer @1
      s.acOn = (d[0] & 0x10) != 0;               // Kompressorzustand @4
      s.blowerPct = (uint8_t)lroundf(d[4] * 0.4f);  // Geblaeselast @32|8
      return true;
    }
    case 0x5C0: {  // EPB_1 [8]
      s.epb = (d[0] & 0x40) != 0;           // EP1_Sta_EPB @6
      s.autoHold = (d[4] & 0x08) != 0;      // EP1_AutoHold_aktiv @35
      if (d[4] & 0x80) s.brake = true;      // EP1_Bremslicht @39
      return false;
    }
    case 0x530: {  // Navigation_1 [7]
      uint8_t dist = (d[6] & 0x3F) * 5;     // Entfernung_bis_Kreuzung @48|6
      s.naviDistM = dist;
      s.naviTurn = (d[6] >> 6) & 0x03;      // Kreuzungstyp @54|2
      if (dist > 0) s.naviActive = true;
      return true;
    }
    case 0x56A: {  // ACC_GRA_Anzeige [8] - keep cruise state alive
      return true;
    }
    case 0x368: {  // ACC_System [8]
      return true;
    }
    case 0x578: {  // BatMan_1 [1] - power management status
      return true;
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

    uint8_t frame[8] = {0};
    memcpy(frame, msg.data, dlc);
    if (parseFrame(id, frame, dlc)) {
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
