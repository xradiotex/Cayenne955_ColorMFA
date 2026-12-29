// Cayenne955_ColorMFA 1.0.0 - main UI state machine, input, overlays and rendering.
//
// Controls: three ColorMFA buttons (UP / DOWN / RESET).
//   * Real hardware: CAN bus (see src/vehicle/can.*, IDs TBD) via uiPostButton().
//   * Invisible bench fallback: bottom touch zones (left = UP,
//     center = RESET, right = DOWN) plus direct row tapping in lists.
//   * Serial debug: u / d / r = click, U / D / R = long press.

#include <Arduino.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "app.h"
#include "display.h"
#include "gfx.h"
#include "touch.h"
#include "ui.h"
#include "../vehicle/can.h"

UiState g_ui;

// ---------------------------------------------------------------- input queue
struct BtnEvent {
  uint8_t btn;
  uint8_t ev;
};
static BtnEvent s_queue[48];
static volatile uint8_t s_qHead = 0, s_qTail = 0;

void uiPostButton(uint8_t btn, uint8_t ev) {
  uint8_t next = (uint8_t)((s_qHead + 1) % 48);
  if (next == s_qTail) return;
  s_queue[s_qHead].btn = btn;
  s_queue[s_qHead].ev = ev;
  s_qHead = next;
}
static bool popButton(uint8_t &btn, uint8_t &ev) {
  if (s_qTail == s_qHead) return false;
  btn = s_queue[s_qTail].btn;
  ev = s_queue[s_qTail].ev;
  s_qTail = (uint8_t)((s_qTail + 1) % 48);
  return true;
}

// ---------------------------------------------------------------- timers/state
static uint32_t s_splashMs = 0;
static uint32_t s_lastTouchPoll = 0;
static bool s_naviDismissed = false;
static uint32_t s_lastClickMs = 0;

void uiDirty() { g_ui.dirty = true; }
void requestRender() { g_ui.dirty = true; }

static uint8_t modIdx(int v, uint8_t n) {
  if (n == 0) return 0;
  int m = v % (int)n;
  if (m < 0) m += n;
  return (uint8_t)m;
}

// ---------------------------------------------------------------- brightness
uint8_t brightnessPercent() {
  if (g_cfg.brightnessMode == 0) return (uint8_t)constrain((int)g_cfg.brightnessManual, 0, 100);
  // Automatic mode: map ambient temperature (-20..+40 C) through calibration.
  int in = (int)((g_veh.st.ambient + 20.0f) * 100.0f / 60.0f);
  in = constrain(in, 0, 100);
  int lo = g_cfg.brightCalInMin, hi = g_cfg.brightCalInMax;
  if (hi <= lo) hi = lo + 1;
  in = constrain(in, lo, hi);
  int out = g_cfg.brightCalOutMin + (in - lo) * ((int)g_cfg.brightCalOutMax - (int)g_cfg.brightCalOutMin) / (hi - lo);
  return (uint8_t)constrain(out, 0, 100);
}

void applyBrightness(uint8_t percent) {
  if (percent > 100) percent = 100;
  g_ui.brightCurrent = percent;
  uint32_t duty = (uint32_t)percent * 255UL / 100UL;
  analogWrite(LCD_BL, (int)duty);
}

// ---------------------------------------------------------------- navigation
static void resetScreenRuntime() {
  g_ui.editRow = 0xff;
  g_ui.dialog.active = false;
  g_ui.editNameMode = false;
  g_ui.okFocus = false;
  g_ui.lastActivityMs = millis();
}

void uiSetScreen(uint16_t scr) {
  g_ui.overlay = OV_NONE;
  resetScreenRuntime();
  g_ui.screen = scr;
  g_ui.depth = 1;
  g_ui.nav[0].screen = scr;
  g_ui.nav[0].cursor = 0;
  g_ui.nav[0].page = 0;
  g_ui.nav[0].aux = 0;
  screensEnter(scr);
  if (scr == SCR_PICKER || isMenuScreen(scr)) menuEnter(scr, 1);
  g_ui.dirty = true;
}

void navPush(uint16_t scr) {
  if (g_ui.depth >= MAX_NAV_DEPTH) {
    uiSetScreen(scr);
    return;
  }
  g_ui.nav[g_ui.depth].screen = scr;
  g_ui.nav[g_ui.depth].cursor = 0;
  g_ui.nav[g_ui.depth].page = 0;
  g_ui.nav[g_ui.depth].aux = 0;
  g_ui.depth++;
  g_ui.screen = scr;
  g_ui.dialog.active = false;
  g_ui.editRow = 0xff;
  g_ui.lastActivityMs = millis();
  screensEnter(scr);
  if (scr == SCR_PICKER || isMenuScreen(scr)) menuEnter(scr, 1);
  g_ui.dirty = true;
}

void navPop() {
  if (g_ui.editNameMode) {
    g_ui.editNameMode = false;
    g_ui.dirty = true;
    return;
  }
  if (g_ui.depth <= 1) {
    uiSetScreen(SCR_MAIN);
    return;
  }
  g_ui.depth--;
  g_ui.screen = g_ui.nav[g_ui.depth - 1].screen;
  g_ui.dialog.active = false;
  g_ui.editRow = 0xff;
  g_ui.lastActivityMs = millis();
  screensEnter(g_ui.screen);
  if (g_ui.screen == SCR_PICKER || isMenuScreen(g_ui.screen)) menuEnter(g_ui.screen, 0);
  g_ui.dirty = true;
}

void navReplace(uint16_t scr) {
  if (g_ui.depth > 1) {
    g_ui.depth--;
    g_ui.nav[g_ui.depth - 1].screen = scr;
    g_ui.nav[g_ui.depth - 1].cursor = 0;
    g_ui.screen = scr;
    screensEnter(scr);
    if (scr == SCR_PICKER || isMenuScreen(scr)) menuEnter(scr, 1);
    g_ui.dirty = true;
  } else {
    uiSetScreen(scr);
  }
}

void openPicker(uint16_t kind, int16_t arg) {
  g_ui.picker.kind = kind;
  g_ui.picker.arg = arg;
  g_ui.picker.cursor = 0;
  g_ui.picker.scroll = 0;
  g_ui.picker.count = 0;
  g_ui.picker.multi = false;
  navPush(SCR_PICKER);
}

void closePicker() {
  if (g_ui.screen == SCR_PICKER) navPop();
}

// ---------------------------------------------------------------- dialogs/messages
void openDialog(const char *title, const char *text, uint16_t actionYes, int16_t arg) {
  DialogState &d = g_ui.dialog;
  d.active = true;
  snprintf(d.title, sizeof(d.title), "%s", title ? title : "");
  snprintf(d.text, sizeof(d.text), "%s", text ? text : "");
  d.actionYes = actionYes;
  d.arg = arg;
  d.choice = 0;  // Да / OK
  g_ui.dirty = true;
}

void pushMessage(uint8_t icon, const char *text, uint8_t prio, uint16_t timeoutSec, bool popup) {
  uint32_t now = millis();
  if (prio < 2 && timeoutSec == 0 && g_cfg.msgTimeoutEnabled) timeoutSec = g_cfg.msgTimeoutSec;
  if (g_ui.msgCount >= MAX_MESSAGES) {
    for (uint8_t i = 0; i + 1 < g_ui.msgCount; i++) g_ui.messages[i] = g_ui.messages[i + 1];
    g_ui.msgCount = MAX_MESSAGES - 1;
    if (g_ui.msgPopupIdx > 0) g_ui.msgPopupIdx--;
  }
  Message &m = g_ui.messages[g_ui.msgCount++];
  memset(&m, 0, sizeof(m));
  m.icon = icon;
  m.prio = prio;
  m.active = true;
  m.acked = !popup;
  m.popup = popup;
  snprintf(m.text, sizeof(m.text), "%s", text ? text : "");
  m.expireMs = (prio < 2 && timeoutSec > 0) ? now + (uint32_t)timeoutSec * 1000UL : 0;
  if (popup) {
    // Show immediately if nothing more important is on screen.
    if (g_ui.overlay == OV_NONE || g_ui.overlay == OV_DOORS || g_ui.overlay == OV_PDC ||
        g_ui.overlay == OV_SUSPENSION || g_ui.overlay == OV_LAUNCH) {
      if (g_ui.overlay != OV_NONE) closeOverlay();
      g_ui.msgPopupIdx = (uint8_t)(g_ui.msgCount - 1);
      openOverlay(OV_MSG_POPUP);
    }
  }
  g_ui.dirty = true;
}

static void removeMessage(uint8_t idx) {
  if (idx >= g_ui.msgCount) return;
  for (uint8_t i = idx; i + 1 < g_ui.msgCount; i++) g_ui.messages[i] = g_ui.messages[i + 1];
  g_ui.msgCount--;
  if (g_ui.msgCount == 0) g_ui.msgViewIdx = 0;
  else if (g_ui.msgViewIdx >= g_ui.msgCount) g_ui.msgViewIdx = g_ui.msgCount - 1;
  if (g_ui.overlay == OV_MSG_POPUP && g_ui.msgPopupIdx == idx) closeOverlay();
  else if (g_ui.msgPopupIdx > idx) g_ui.msgPopupIdx--;
}

// ---------------------------------------------------------------- overlays
void openOverlay(OverlayId ov) {
  uint32_t now = millis();
  g_ui.overlay = ov;
  g_ui.lastActivityMs = now;
  switch (ov) {
    case OV_BRIGHTNESS:
      g_ui.brightSlider = brightnessPercent();
      g_ui.brightHideMs = now;
      break;
    case OV_PROFILES:
      g_ui.profileCursor = 0;
      break;
    case OV_DOORS:
      g_ui.doorsOpenSinceMs = now;
      break;
    case OV_SUSPENSION:
      g_ui.suspCloseMs = 0;
      break;
    case OV_LAUNCH:
      g_ui.launchSeen = false;
      g_ui.launchStartMs = now;
      g_ui.launchMaxBoost = g_veh.st.boost;
      g_ui.launchLowSinceMs = 0;
      break;
    case OV_SCREENOFF:
      applyBrightness(0);
      break;
    case OV_SCREENSAVER:
      applyBrightness(4);
      break;
    case OV_MSG_POPUP:
      if (g_ui.msgPopupIdx >= g_ui.msgCount) g_ui.msgPopupIdx = 0;
      break;
    default:
      break;
  }
  g_ui.dirty = true;
}

void closeOverlay() {
  OverlayId old = g_ui.overlay;
  g_ui.overlay = OV_NONE;
  g_ui.lastActivityMs = millis();
  if (old == OV_SCREENOFF || old == OV_SCREENSAVER) applyBrightness(brightnessPercent());
  g_ui.dirty = true;
}

void wakeScreen() {
  g_ui.lastActivityMs = millis();
  if (g_ui.overlay == OV_SCREENOFF || g_ui.overlay == OV_SCREENSAVER) closeOverlay();
}

// ---------------------------------------------------------------- param lists
static uint8_t buildParamList(uint32_t mask, uint8_t *out, uint8_t maxOut, bool fallback) {
  uint8_t n = 0;
  for (uint8_t p = 1; p < P_COUNT && n < maxOut; p++) {
    if (paramEnabledInMask(mask, p)) out[n++] = p;
  }
  if (n == 0 && fallback && maxOut > 0) out[n++] = P_CUR_SPEED;
  return n;
}

static bool okCanFocus() {
  if (!g_cfg.okData || !g_cfg.okChangeable || g_ui.msgCount > 0) return false;
  uint8_t tmp[32];
  return buildParamList(g_cfg.okMask, tmp, 32, false) > 0;
}

// ---------------------------------------------------------------- prototypes
static void renderAll(uint32_t now);
static void renderMain(uint32_t now);
static void renderOverlay(OverlayId ov, uint32_t now);
static void renderDialog();
static void renderNameEditor();
static void renderSplash(uint32_t now);
static void handleButton(uint8_t btn, uint8_t ev);
static void handleTouchTap(uint16_t x, uint16_t y);
static void initNameEditor();
static bool nameActive = false;
static void showNextPopup(uint32_t now);
static void ackPopup();
static void initNameEditor();

// ---------------------------------------------------------------- name editor
static const char *kNameChars =
    "АБВГДЕЖЗИЙКЛМНОПРСТУФХЦЧШЩЪЫЬЭЮЯ"
    "abcdefghijklmnopqrstuvwxyz0123456789 -_";
#define NAME_POS_MAX 10
static uint8_t s_nameCp[16];

static int cpCount(const char *s) {
  int n = 0;
  while (*s) {
    uint8_t c = (uint8_t)*s;
    if (c < 0x80) s += 1;
    else if ((c & 0xE0) == 0xC0) s += 2;
    else if ((c & 0xF0) == 0xE0) s += 3;
    else s += 4;
    n++;
  }
  return n;
}
static uint32_t cpAt(const char *s, int pos) {
  const char *p = s;
  uint32_t cp = 0;
  int idx = 0;
  while (*p) {
    uint8_t c = (uint8_t)*p;
    int len = 1;
    cp = c;
    if (c < 0x80) len = 1;
    else if ((c & 0xE0) == 0xC0) { len = 2; cp = c & 0x1F; }
    else if ((c & 0xF0) == 0xE0) { len = 3; cp = c & 0x0F; }
    else { len = 4; cp = c & 0x07; }
    for (int i = 1; i < len; i++) cp = (cp << 6) | ((uint8_t)p[i] & 0x3F);
    if (idx == pos) return cp;
    p += len;
    idx++;
  }
  return 0;
}
static int nameIdxForCp(uint32_t cp) {
  const char *p = kNameChars;
  int i = 0;
  while (*p) {
    uint8_t c = (uint8_t)*p;
    int len = c < 0x80 ? 1 : ((c & 0xE0) == 0xC0 ? 2 : 3);
    uint32_t v = c;
    if (len == 2) v = c & 0x1F;
    else if (len == 3) v = c & 0x0F;
    for (int k = 1; k < len; k++) v = (v << 6) | ((uint8_t)p[k] & 0x3F);
    if (v == cp) return i;
    p += len;
    i++;
  }
  return 0;  // default: first char
}
static int nameCpBytes(uint8_t idx) {
  const char *p = kNameChars;
  for (int i = 0; i < idx && *p; i++) {
    uint8_t c = (uint8_t)*p;
    p += c < 0x80 ? 1 : ((c & 0xE0) == 0xC0 ? 2 : 3);
  }
  if (!*p) return 1;
  uint8_t c = (uint8_t)*p;
  return c < 0x80 ? 1 : ((c & 0xE0) == 0xC0 ? 2 : 3);
}
static const char *nameCharPtr(uint8_t idx) {
  const char *p = kNameChars;
  for (int i = 0; i < idx && *p; i++) p += nameCpBytes((uint8_t)i);
  return p;
}
static int nameCharCount() {
  int n = 0;
  const char *p = kNameChars;
  while (*p) { p += nameCpBytes((uint8_t)n); n++; }
  return n;
}
static void initNameEditor() {
  const char *src = "Profile";
  if (g_ui.editNameProfile >= 0 && g_ui.editNameProfile < MAX_PROFILES)
    src = g_cfg.profiles[g_ui.editNameProfile].name;
  int cnt = cpCount(src);
  for (int i = 0; i < 16; i++) {
    if (i < cnt) s_nameCp[i] = (uint8_t)nameIdxForCp(cpAt(src, i));
    else s_nameCp[i] = (uint8_t)nameIdxForCp(' ');
  }
  if (g_ui.editNamePos > NAME_POS_MAX) g_ui.editNamePos = 0;
  g_ui.editNameCharIdx = s_nameCp[g_ui.editNamePos];
  nameActive = true;
}
static void nameToBytes(char *out, size_t n) {
  size_t o = 0;
  for (int i = 0; i <= NAME_POS_MAX && o + 4 < n; i++) {
    const char *cp = nameCharPtr(s_nameCp[i]);
    int len = nameCpBytes(s_nameCp[i]);
    for (int k = 0; k < len; k++) out[o++] = cp[k];
  }
  out[o] = 0;
}
static void saveNameEditor() {
  if (g_ui.editNameProfile >= 0 && g_ui.editNameProfile < MAX_PROFILES) {
    Profile &p = g_cfg.profiles[g_ui.editNameProfile];
    nameToBytes(p.name, sizeof(p.name));
    // trim trailing spaces
    size_t len = strlen(p.name);
    while (len > 0 && p.name[len - 1] == ' ') p.name[--len] = 0;
    if (!p.name[0]) snprintf(p.name, sizeof(p.name), "Profile %u", (unsigned)(g_ui.editNameProfile + 1));
    g_ui.cfgDirty = true;
  }
  g_ui.editNameMode = false;
  nameActive = false;
  g_ui.dirty = true;
}
static void handleNameEditor(uint8_t btn, uint8_t ev) {
  g_ui.editNameCharIdx = s_nameCp[g_ui.editNamePos];
  if (btn == BTN_UP || btn == BTN_DOWN) {
    if (btn == BTN_UP && ev == EV_LONG) {
      // Long UP cancels editing without saving.
      g_ui.editNameMode = false;
      nameActive = false;
      g_ui.dirty = true;
      return;
    }
    if (ev == EV_CLICK || ev == EV_REPEAT) {
      int cnt = nameCharCount();
      int v = (int)s_nameCp[g_ui.editNamePos] + (btn == BTN_UP ? -1 : 1);
      v %= cnt;
      if (v < 0) v += cnt;
      s_nameCp[g_ui.editNamePos] = (uint8_t)v;
      g_ui.editNameCharIdx = (uint8_t)v;
      g_ui.dirty = true;
    }
    return;
  }
  if (btn == BTN_RESET) {
    if (ev == EV_LONG) {
      saveNameEditor();
      return;
    }
    if (ev == EV_CLICK) {
      if (g_ui.editNamePos >= NAME_POS_MAX) {
        saveNameEditor();
      } else {
        g_ui.editNamePos++;
        g_ui.editNameCharIdx = s_nameCp[g_ui.editNamePos];
        g_ui.dirty = true;
      }
      return;
    }
  }
}

// ---------------------------------------------------------------- overlays input
#define PROFILE_BACK MAX_PROFILES

static void selectProfileStep(int dir) {
  int n = 0;
  int order[MAX_PROFILES + 1];
  for (uint8_t i = 0; i < MAX_PROFILES; i++)
    if (g_cfg.profiles[i].used) order[n++] = i;
  order[n++] = PROFILE_BACK;  // original profile overlay ends with "Назад"
  int cur = n - 1;
  for (int k = 0; k < n; k++) if (order[k] == g_ui.profileCursor) cur = k;
  cur = (cur + dir + n) % n;
  g_ui.profileCursor = (uint8_t)order[cur];
}

static void selectProfileInit() {
  for (uint8_t i = 0; i < MAX_PROFILES; i++)
    if (g_cfg.profiles[i].used) { g_ui.profileCursor = i; return; }
  g_ui.profileCursor = PROFILE_BACK;
}

static void ackPopup() {
  uint32_t now = millis();
  if (g_ui.msgPopupIdx < g_ui.msgCount) g_ui.messages[g_ui.msgPopupIdx].acked = true;
  closeOverlay();
  showNextPopup(now);
}

static void showNextPopup(uint32_t now) {
  if (g_ui.screen != SCR_MAIN || g_ui.overlay != OV_NONE) return;
  for (uint8_t i = 0; i < g_ui.msgCount; i++) {
    Message &m = g_ui.messages[i];
    if (!m.popup || m.acked) continue;
    if (m.expireMs != 0 && now >= m.expireMs) { m.acked = true; continue; }
    g_ui.msgPopupIdx = i;
    openOverlay(OV_MSG_POPUP);
    return;
  }
}

static bool overlayHandle(uint8_t btn, uint8_t ev, uint32_t now) {
  switch (g_ui.overlay) {
    case OV_BRIGHTNESS:
      if (btn == BTN_UP || btn == BTN_DOWN) {
        if ((ev == EV_CLICK || ev == EV_REPEAT) && g_cfg.brightnessMode == 0) {
          int v = (int)g_cfg.brightnessManual + (btn == BTN_UP ? 5 : -5);
          v = constrain(v, 0, 100);
          g_cfg.brightnessManual = (uint8_t)v;
          g_ui.brightSlider = (uint8_t)v;
          g_ui.brightHideMs = now;
          g_ui.cfgDirty = true;
          applyBrightness((uint8_t)v);
          g_ui.dirty = true;
        }
        return true;
      }
      if (btn == BTN_RESET) { closeOverlay(); return true; }
      return true;
    case OV_PROFILES:
      if (btn == BTN_UP || btn == BTN_DOWN) {
        if (ev == EV_CLICK || ev == EV_REPEAT) {
          selectProfileStep(btn == BTN_UP ? -1 : 1);
          g_ui.dirty = true;
        }
        return true;
      }
      if (btn == BTN_RESET) {
        if (ev == EV_LONG) { closeOverlay(); return true; }
        if (ev == EV_CLICK) {
          if (g_ui.profileCursor < MAX_PROFILES && g_cfg.profiles[g_ui.profileCursor].used) {
            profileRestore(g_ui.profileCursor);
            themeApply();
            applyBrightness(brightnessPercent());
            g_ui.cfgDirty = false;
            pushMessage(IC_INFO, "Профиль загружен", 0, 2, false);
          }
          closeOverlay();
          return true;
        }
        return true;
      }
      return true;
    case OV_MSG_POPUP:
      if (btn == BTN_RESET && (ev == EV_CLICK || ev == EV_LONG)) {
        ackPopup();
        return true;
      }
      return true;
    case OV_DOORS:
    case OV_PDC:
    case OV_SUSPENSION:
    case OV_NAVI:
    case OV_LAUNCH:
    case OV_WAITING:
    case OV_POWEROFF:
      if (btn == BTN_RESET && (ev == EV_CLICK || ev == EV_LONG)) { closeOverlay(); return true; }
      return true;
    default:
      return false;
  }
}

// ---------------------------------------------------------------- hotkeys / main screen input
static void doHotkey(uint8_t btn) {
  uint8_t hk = btn < BTN_COUNT ? g_cfg.hotkey[btn] : (uint8_t)HK_OFF;
  switch (hk) {
    case HK_NAVI:
      if (g_cfg.naviEnabled && g_veh.st.naviActive) {
        if (g_ui.overlay == OV_NAVI) closeOverlay();
        else openOverlay(OV_NAVI);
      } else {
        pushMessage(IC_INFO, "Нет данных навигации", 0, 2, false);
      }
      break;
    case HK_BRIGHTNESS:
      openOverlay(OV_BRIGHTNESS);
      break;
    case HK_PROFILES:
      openOverlay(OV_PROFILES);
      break;
    case HK_SCREENOFF:
      openOverlay(OV_SCREENOFF);
      break;
    default:
      break;
  }
}

static uint8_t midCount() {
  uint8_t tmp[32];
  return buildParamList(g_cfg.midMask, tmp, 32, true);
}

static void mainCycleParam(int dir, uint32_t now) {
  uint8_t n = midCount();
  if (n == 0) return;
  g_ui.mainParamIdx = modIdx((int)g_ui.mainParamIdx + dir, n);
  g_ui.mainEffect = 1;
  g_ui.animMs = now;
  g_ui.dirty = true;
}

static void mainCycleOk(int dir) {
  uint8_t tmp[32];
  uint8_t n = buildParamList(g_cfg.okMask, tmp, 32, false);
  if (n == 0) return;
  g_ui.okParamIdx = modIdx((int)g_ui.okParamIdx + dir, n);
  g_ui.okFocusMs = millis();
  g_ui.dirty = true;
}

static void mainHandle(uint8_t btn, uint8_t ev, uint32_t now) {
  if (btn == BTN_UP || btn == BTN_DOWN) {
    int dir = btn == BTN_UP ? -1 : 1;
    if (ev == EV_LONG) {
      if (g_ui.okFocus) { g_ui.okFocus = false; g_ui.dirty = true; }
      else doHotkey(btn);
      return;
    }
    if (ev == EV_CLICK || ev == EV_REPEAT) {
      if (g_ui.okFocus) mainCycleOk(dir);
      else mainCycleParam(dir, now);
      return;
    }
    return;
  }
  if (btn == BTN_RESET) {
    if (ev == EV_LONG) {
      if (g_ui.okFocus) { g_ui.okFocus = false; g_ui.dirty = true; }
      else doHotkey(BTN_RESET);
      return;
    }
    if (ev == EV_CLICK) {
      if (g_ui.okFocus) {
        g_ui.okFocus = false;
        navPush(SCR_MENU_MAIN);
      } else if (okCanFocus()) {
        g_ui.okFocus = true;
        g_ui.okFocusMs = now;
        g_ui.dirty = true;
      } else {
        navPush(SCR_MENU_MAIN);
      }
    }
  }
}

// ---------------------------------------------------------------- dialog input
static void dialogHandle(uint8_t btn, uint8_t ev) {
  DialogState &d = g_ui.dialog;
  bool two = d.actionYes != 0;
  if (btn == BTN_UP || btn == BTN_DOWN) {
    if ((ev == EV_CLICK || ev == EV_REPEAT) && two) {
      d.choice = d.choice ? 0 : 1;
      g_ui.dirty = true;
    }
    return;
  }
  if (btn == BTN_RESET) {
    if (ev == EV_LONG) {
      d.active = false;
      g_ui.dirty = true;
      return;
    }
    if (ev == EV_CLICK) {
      uint16_t act = d.actionYes;
      int16_t arg = d.arg;
      uint8_t choice = d.choice;
      d.active = false;
      g_ui.dirty = true;
      if (act != 0 && choice == 0) executeAction(act, arg, 0);
    }
  }
}

// ---------------------------------------------------------------- button dispatch
static void handleButton(uint8_t btn, uint8_t ev) {
  uint32_t now = millis();
  if (btn >= BTN_COUNT) return;
  if (g_ui.editNameMode && !nameActive) initNameEditor();
  if (!g_ui.editNameMode) nameActive = false;

  // Splash: any press skips it.
  if (g_ui.screen == SCR_SPLASH) {
    if (ev == EV_CLICK || ev == EV_LONG) {
      uiSetScreen(SCR_MAIN);
    }
    return;
  }

  // Screen off / screensaver: any click wakes and is consumed.
  if (g_ui.overlay == OV_SCREENOFF || g_ui.overlay == OV_SCREENSAVER) {
    if (ev == EV_CLICK || ev == EV_LONG) {
      wakeScreen();
      g_ui.lastActivityMs = now;
    }
    return;
  }

  if (g_ui.overlay != OV_NONE) {
    if (overlayHandle(btn, ev, now)) {
      g_ui.lastActivityMs = now;
      return;
    }
  }

  if (g_ui.dialog.active) {
    dialogHandle(btn, ev);
    g_ui.lastActivityMs = now;
    return;
  }

  if (g_ui.editNameMode) {
    handleNameEditor(btn, ev);
    g_ui.lastActivityMs = now;
    return;
  }

  if (g_ui.screen == SCR_MAIN) {
    mainHandle(btn, ev, now);
  } else if (g_ui.screen == SCR_PICKER) {
    pickerHandle(btn, ev);
  } else if (isMenuScreen(g_ui.screen)) {
    menuHandle(btn, ev);
  } else if (isCustomListScreen(g_ui.screen)) {
    screensHandle(btn, ev);
  }
  g_ui.lastActivityMs = now;
}

// ---------------------------------------------------------------- touch input
static bool s_tDown = false;
static bool s_tDock = false;
static bool s_tLongSent = false;
static uint8_t s_tBtn = 0xff;
static uint16_t s_tX = 0, s_tY = 0;
static uint32_t s_tStart = 0, s_tRepeat = 0;

static void touchTapRow(int y) {
  if (g_ui.screen == SCR_PICKER) {
    if (y >= LIST_Y && y < LIST_Y + VIS_ROWS * ROW_H) {
      int row = g_ui.mv.scroll + (y - LIST_Y) / ROW_H;
      pickerSelectIndex(row, true);
    }
    return;
  }
  if (isMenuScreen(g_ui.screen)) {
    if (y >= LIST_Y && y < LIST_Y + VIS_ROWS * ROW_H) {
      int row = g_ui.mv.scroll + (y - LIST_Y) / ROW_H;
      menuSelectIndex(row, true);
    }
    return;
  }
  // Custom screens: tapping the upper half of the content area acts as UP,
  // the lower half acts as DOWN (handy for pages.
  if (y >= TITLE_H && y < DOCK_Y - 26) {
    uint8_t b = (y < (TITLE_H + DOCK_Y - 26) / 2) ? BTN_UP : BTN_DOWN;
    handleButton(b, EV_CLICK);
  }
}

static void handleTouchTap(uint16_t x, uint16_t y) {
  uint32_t now = millis();
  // Dialog buttons.
  if (g_ui.overlay == OV_NONE && g_ui.dialog.active && !g_ui.editNameMode) {
    if (y >= 326 && y <= 386) {
      bool two = g_ui.dialog.actionYes != 0;
      if (two) {
        g_ui.dialog.choice = (x < UI_W / 2) ? 0 : 1;
      }
      if (x >= 16 && x <= UI_W - 16) {
        DialogState &d = g_ui.dialog;
        uint16_t act = d.actionYes;
        int16_t arg = d.arg;
        uint8_t choice = d.choice;
        d.active = false;
        g_ui.dirty = true;
        if (act != 0 && choice == 0) executeAction(act, arg, 0);
      }
    }
    return;
  }
  // Name editor char grid + done row.
  if (g_ui.overlay == OV_NONE && g_ui.editNameMode) {
    if (y >= 176 && y < 396) {
      int col = (x - 2) / 35;
      int row = (y - 176) / 27;
      int idx = row * 9 + col;
      if (col >= 0 && col < 9 && idx >= 0 && idx < nameCharCount()) {
        g_ui.editNameCharIdx = (uint8_t)idx;
        s_nameCp[g_ui.editNamePos] = (uint8_t)idx;
        g_ui.dirty = true;
        if (g_ui.editNamePos < NAME_POS_MAX) {
          g_ui.editNamePos++;
          g_ui.editNameCharIdx = s_nameCp[g_ui.editNamePos];
          g_ui.dirty = true;
        }
      }
    } else if (y >= 78 && y < 126) {
      // Tap on the name field: move cursor position based on x.
      int pos = (x - 23) / 23;
      if (pos < 0) pos = 0;
      if (pos > NAME_POS_MAX) pos = NAME_POS_MAX;
      g_ui.editNamePos = (uint8_t)pos;
      g_ui.editNameCharIdx = s_nameCp[g_ui.editNamePos];
      g_ui.dirty = true;
    }
    return;
  }
  // Overlay tap handling (simple actions).
  if (g_ui.overlay != OV_NONE) {
    switch (g_ui.overlay) {
      case OV_MSG_POPUP:
        ackPopup();
        break;
      case OV_BRIGHTNESS:
        if (g_cfg.brightnessMode == 0 && y >= 190 && y <= 250 && x >= 50 && x <= 270) {
          int v = (int)(x - 60) * 100 / 200;
          v = constrain(v, 0, 100);
          g_cfg.brightnessManual = (uint8_t)v;
          g_ui.brightSlider = (uint8_t)v;
          g_ui.brightHideMs = now;
          g_ui.cfgDirty = true;
          applyBrightness((uint8_t)v);
          g_ui.dirty = true;
        } else {
          closeOverlay();
        }
        break;
      case OV_PROFILES: {
        int n = 0;
        bool hit = false;
        for (uint8_t i = 0; i < MAX_PROFILES; i++) {
          if (!g_cfg.profiles[i].used) continue;
          int ry = 154 + n * 40;
          if (y >= ry && y < ry + 36) {
            g_ui.profileCursor = i;
            profileRestore(i);
            themeApply();
            applyBrightness(brightnessPercent());
            closeOverlay();
            hit = true;
            break;
          }
          n++;
        }
        if (!hit && y < 150) closeOverlay();
        break;
      }
      default:
        closeOverlay();
        break;
    }
    g_ui.lastActivityMs = now;
    return;
  }
  // Main screen middle tap: next parameter.
  if (g_ui.screen == SCR_MAIN) {
    if (y >= 70 && y < 310) {
      if (g_ui.dialog.active) return;
      if (okCanFocus() && g_ui.okFocus) {
        if (x < UI_W / 2) mainCycleOk(-1); else mainCycleOk(+1);
      } else {
        if (x < UI_W / 2) mainCycleParam(-1, now); else mainCycleParam(+1, now);
      }
      g_ui.lastActivityMs = now;
    }
    return;
  }
  if (g_ui.screen == SCR_SPLASH) { uiSetScreen(SCR_MAIN); return; }
  touchTapRow(y);
  g_ui.lastActivityMs = now;
}

static void pollTouch(uint32_t now) {
  if (now - s_lastTouchPoll < 20) return;
  s_lastTouchPoll = now;
  uint16_t x = 0, y = 0;
  bool pressed = touchRead(x, y);
  if (pressed) {
    if (!s_tDown) {
      s_tDown = true;
      s_tX = x;
      s_tY = y;
      s_tStart = now;
      s_tRepeat = now;
      s_tLongSent = false;
      s_tBtn = 0xff;
      s_tDock = false;
      // Bottom dock: left = UP, center = RESET, right = DOWN.
      if (y >= DOCK_Y - 4) {
        s_tDock = true;
        s_tBtn = (x < 76) ? BTN_UP : (x > 244 ? BTN_DOWN : BTN_RESET);
      } else {
        handleTouchTap(x, y);
      }
    } else if (s_tDock) {
      if (!s_tLongSent && now - s_tStart >= 650) {
        s_tLongSent = true;
        s_tRepeat = now;
        handleButton(s_tBtn, EV_LONG);
      } else if (s_tLongSent && now - s_tStart >= 900 && now - s_tRepeat >= 140) {
        s_tRepeat = now;
        handleButton(s_tBtn, EV_REPEAT);
      }
    }
  } else if (s_tDown) {
    s_tDown = false;
    if (s_tDock && !s_tLongSent) handleButton(s_tBtn, EV_CLICK);
    s_tDock = false;
    s_tBtn = 0xff;
  }
}

// ---------------------------------------------------------------- serial debug
static void pollSerial() {
  while (Serial.available() > 0) {
    int c = Serial.read();
    if (c < 0) break;
    switch (c) {
      case 'u': uiPostButton(BTN_UP, EV_CLICK); break;
      case 'd': uiPostButton(BTN_DOWN, EV_CLICK); break;
      case 'r': uiPostButton(BTN_RESET, EV_CLICK); break;
      case 'U': uiPostButton(BTN_UP, EV_LONG); break;
      case 'D': uiPostButton(BTN_DOWN, EV_LONG); break;
      case 'R': uiPostButton(BTN_RESET, EV_LONG); break;
      case 'i':
        g_veh.toggleIgnition();
        g_ui.dirty = true;
        Serial.printf("[DBG] ignition=%d\n", g_veh.st.ignition ? 1 : 0);
        break;
      case 's': {
        Scenario sc = (Scenario)((g_veh.scenario() + 1) % SC_COUNT);
        g_veh.setScenario(sc);
        g_ui.dirty = true;
        Serial.printf("[DBG] scenario=%u\n", (unsigned)sc);
        break;
      }
      case 'm':
        pushMessage(IC_WARN, "Проверьте давление в шинах", 1, 5, true);
        break;
      case 'c':
        pushMessage(IC_OIL, "Низкое давление масла! Остановите двигатель", 2, 0, true);
        break;
      case 'o':
        if (g_veh.st.doors.anyDoor()) g_veh.closeAllDoors();
        else { g_veh.setDoor(0, true); g_veh.setDoor(1, true); }
        g_ui.dirty = true;
        break;
      case 'p':
        g_veh.setPdc(!g_veh.st.pdcActive);
        g_ui.dirty = true;
        break;
      case 'n':
        g_veh.setNavi(!g_veh.st.naviActive);
        g_ui.dirty = true;
        break;
      case 'x':
        settingsSave();
        g_veh.saveTrips();
        g_ui.cfgDirty = false;
        Serial.println("[DBG] saved");
        break;
      case '0':
        uiSetScreen(SCR_MAIN);
        break;
      default:
        canSerialCommand(c);  // CAN monitor/bitrate/learn keys; ignores CR/LF
        break;
    }
  }
}

// ================================================================ main screen rendering
static uint8_t paramIcon(uint8_t p) {
  switch (p) {
    case P_CUR_CONSUMP:
    case P_AVG_CONSUMP:
    case P_FUEL_REMAIN:
    case P_RANGE: return IC_FUEL;
    case P_CUR_SPEED:
    case P_AVG_SPEED:
    case P_DISTANCE: return IC_SPEED;
    case P_TRIP_TIME: return IC_CLOCK;
    case P_BOOST: return IC_BOOST;
    case P_COOLANT:
    case P_INTAKE: return IC_TEMP;
    case P_OIL_TEMP:
    case P_OIL_LEVEL: return IC_OIL;
    case P_AMBIENT: return IC_THERMO;
    case P_BATTERY: return IC_BATT;
    case P_TORQUE: return IC_TORQUE;
    case P_STEERING: return IC_GEAR;
    case P_RPM: return IC_RPM;
    case P_THROTTLE: return IC_ACCEL;
    default: return IC_INFO;
  }
}

static void fmtValueUnit(uint8_t p, char *val, size_t vn, char *unit, size_t un) {
  val[0] = 0;
  unit[0] = 0;
  if (p == P_NONE) return;
  paramFormatValue(p, val, vn, unit, un);
}

static const BitmapFont *fontBySize(uint8_t idx) {
  switch (idx) {
    case 0: return &F12;
    case 1: return &F16;
    case 2: return &F20;
    case 3: return &F24;
    default: return &F32;
  }
}

static int clampIconSize(uint8_t v) {
  if (v < 12 || v > 48) return 28;
  return v;
}

static uint16_t areaColor(uint8_t idx) { return paletteColor(idx); }

static const uint8_t kDigitScalePct[5] = {75, 100, 125, 150, 175};

static uint8_t areaIconKind(uint8_t p, uint8_t overrideKind) {
  return overrideKind ? overrideKind : paramIcon(p);
}

// Top-line parameter block: left slot = icon at far left, then value/unit;
// right slot = value/unit, then icon at far right (maximally at the edges).
static void drawTopParamEdge(bool right, int slotW, uint8_t p, uint8_t iconOverride) {
  if (p == P_NONE) return;
  char val[32], unit[16], comb[48];
  fmtValueUnit(p, val, sizeof(val), unit, sizeof(unit));
  if (unit[0]) snprintf(comb, sizeof(comb), "%s %s", val, unit);
  else snprintf(comb, sizeof(comb), "%s", val);
  const BitmapFont &tf = *fontBySize(g_cfg.topTextSize);
  int iconSz = clampIconSize(g_cfg.topIconSize);
  bool showIcon = g_cfg.topIcons != 0;
  int gap = showIcon ? 5 : 0;
  int iconArea = showIcon ? iconSz + gap : 0;
  int maxTextW = slotW - iconArea;
  if (maxTextW < 20) maxTextW = 20;
  int ty = (TITLE_H - tf.lineHeight) / 2 + 1;
  int iconCy = TITLE_H / 2;
  uint16_t tcol = areaColor(g_cfg.topTextColor);
  uint16_t icol = areaColor(g_cfg.topIconColor);
  uint8_t ik = areaIconKind(p, iconOverride);
  if (!right) {
    if (showIcon) drawIcon(ik, 8 + iconSz / 2, iconCy, iconSz, icol);
    drawEllipsis(8 + iconArea, ty, maxTextW, comb, tf, tcol);
  } else {
    if (showIcon) drawIcon(ik, UI_W - 8 - iconSz / 2, iconCy, iconSz, icol);
    drawEllipsisR(UI_W - 8 - iconArea, ty, maxTextW, comb, tf, tcol);
  }
}

static int clampBarLen(uint8_t v) {
  if (v < 40 || v > 240) return 180;
  return v;
}

static int clampBarWidth(uint8_t v) {
  if (v < 3 || v > 24) return 8;
  return v;
}

// Vertical progress bar at the left/right edge of the middle area.
// It reflects the normalized value of the corresponding top-line parameter.
static void drawMidProgressBar(bool right, uint8_t p, int len, int width, uint16_t color) {
  if (p == P_NONE) return;
  float frac = paramNormalized(p);
  int y0 = 184 - len / 2;
  if (y0 + len > 310) y0 = 310 - len;
  if (y0 < 56) y0 = 56;
  int x = right ? (UI_W - 8 - width) : 8;
  uint16_t track = scale565(color, 28);
  uint16_t edge = scale565(color, 65);
  gfx->fillRect(x, y0, width, len, track);
  int maxFill = len - 2;
  int fillH = (int)(frac * maxFill + 0.5f);
  if (frac > 0.0f && fillH < 1) fillH = 1;
  if (fillH > maxFill) fillH = maxFill;
  if (fillH > 0) gfx->fillRect(x + 1, y0 + 1 + (maxFill - fillH), width - 2, fillH, color);
  gfx->drawRect(x, y0, width, len, edge);
}

// Red divider under the top line: shortened on both sides and fading out
// smoothly toward the ends.
static void drawTopSeparator() {
  const int inset = 30;  // ~5 mm on the 320x480 panel
  const int w = UI_W - inset * 2;
  const int fadeW = 64;
  hlineFade(inset, TITLE_H, w, g_theme.accentDark, fadeW);
  hlineFade(inset, TITLE_H + 1, w, blend565(g_theme.accentDark, g_theme.accent, 128), fadeW);
  hlineFade(inset, TITLE_H + 2, w, g_theme.accent, fadeW);
  hlineFade(inset, TITLE_H + 3, w, g_theme.accentHi, fadeW);
  hlineFade(inset, TITLE_H + 4, w, C(18, 18, 18), fadeW);
}

static void drawCruiseMiddle() {
  const VehicleState &s = g_veh.st;
  char b[32];
  uint16_t col = s.cruiseEngaged ? g_theme.ok : g_theme.dim;
  drawIcon(IC_SPEED, 160, 128, 30, col);
  textC(160, 146, "КРУИЗ-КОНТРОЛЬ", F20, g_theme.accentHi);
  snprintf(b, sizeof(b), "%u", (unsigned)s.cruiseSetSpeed);
  textC(160, 176, b, F48, g_theme.text);
  textC(160, 234, "км/ч", F20, g_theme.dim);
  textC(160, 270, s.cruiseEngaged ? "Активен" : "Ожидание", F24B, col);
  snprintf(b, sizeof(b), "Текущая: %.0f км/ч", s.speed);
  textC(160, 306, b, F16, g_theme.dim);
}

static void drawNaviMiddle() {
  const VehicleState &s = g_veh.st;
  char b[64];
  int dir = s.naviTurn == 1 ? 2 : (s.naviTurn == 2 ? 3 : (s.naviTurn == 3 ? 1 : 0));
  drawIcon(IC_NAVI, 160, 120, 24, g_theme.ok);
  drawArrow(160, 182, 50, dir, g_theme.accentHi);
  if (s.naviDistM >= 1000) snprintf(b, sizeof(b), "%.1f км", s.naviDistM / 1000.0f);
  else snprintf(b, sizeof(b), "%u м", (unsigned)s.naviDistM);
  textC(160, 228, b, F32, g_theme.text);
  drawEllipsisC(160, 270, UI_W - 24, s.naviStreet, F24B, g_theme.text);
  snprintf(b, sizeof(b), "Осталось %u км, %u мин", (unsigned)((s.naviRemainM + 500) / 1000),
           (unsigned)s.naviEtaMin);
  textC(160, 310, b, F16, g_theme.dim);
}

static void renderMain(uint32_t now) {
  const VehicleState &s = g_veh.st;
  drawBackground(g_cfg.bgMain);
  char b[64], val[32], unit[16];

  // ---------------------------------------------------------- top area (0..52)
  bool radioMode = g_cfg.topRadio && s.radioOn;
  int barW = clampBarWidth(g_cfg.midBarWidth);
  bool showTopBars = g_cfg.midBars != 0 && !radioMode &&
                     (g_cfg.topParam1 != P_NONE || g_cfg.topParam2 != P_NONE);
  if (radioMode) {
    uint16_t rcol = areaColor(g_cfg.topTextColor);
    text(8, 13, s.radioLeft, F20, rcol);
    textR(UI_W - 8, 13, s.radioRight, F20, rcol);
  } else {
    int iconSz = clampIconSize(g_cfg.topIconSize);
    int heaterCount = 0;
    for (uint8_t i = 0; i < 4; i++) if ((g_cfg.topHeater >> i) & 1) heaterCount++;
    int reserve = (g_cfg.topHeater && heaterCount) ? heaterCount * (iconSz + 4) + 6 : 0;
    int slotW = (UI_W - 16 - reserve) / 2;
    if (slotW < 64) slotW = 64;
    drawTopParamEdge(false, slotW, g_cfg.topParam1, g_cfg.topIcon1);
    drawTopParamEdge(true, slotW, g_cfg.topParam2, g_cfg.topIcon2);
    if (g_cfg.topHeater && heaterCount) {
      // Original top-bar heater/status icons (shown only when radio is off).
      static const uint8_t kHeaterIcons[4] = {IC_WEBASTO, IC_HEAT_WHEEL, IC_HEAT_MIRROR, IC_HEAT_WIND};
      int spacing = iconSz + 4;
      int total = heaterCount * spacing - 4;
      int cx0 = UI_W / 2 - total / 2 + iconSz / 2;
      uint16_t hcol = areaColor(g_cfg.topIconColor);
      int n = 0;
      for (uint8_t i = 0; i < 4; i++) {
        if ((g_cfg.topHeater >> i) & 1) {
          drawIcon(kHeaterIcons[i], cx0 + n * spacing, TITLE_H / 2, iconSz, hcol);
          n++;
        }
      }
    }
  }
  // accent line (original: bright red line under the top bar), shortened and faded
  drawTopSeparator();

  // ---------------------------------------------------------- middle area (54..312)
  bool naviVisible = s.naviActive && g_cfg.naviEnabled;
  if (s.cruiseActive) {
    drawCruiseMiddle();
  } else if (naviVisible && g_cfg.naviAuto) {
    drawNaviMiddle();
  } else {
    uint8_t list[32];
    uint8_t n = buildParamList(g_cfg.midMask, list, 32, true);
    g_ui.mainParamIdx = modIdx(g_ui.mainParamIdx, n);
    uint8_t p = list[g_ui.mainParamIdx];
    fmtValueUnit(p, val, sizeof(val), unit, sizeof(unit));

    // Parameter label: compact selectable font with two-line fallback.
    const char *lbl = paramName(p, false);
    char l1[48] = "", l2[48] = "";
    const BitmapFont &labelFont = *fontBySize(g_cfg.midTextSize);
    const int maxLabelW = UI_W - 28 - (showTopBars ? barW * 2 : 0);
    if (textW(lbl, labelFont) > maxLabelW) {
      const char *first = strchr(lbl, ' ');
      if (first && first != lbl) {
        size_t n1 = (size_t)(first - lbl);
        if (n1 >= sizeof(l1)) n1 = sizeof(l1) - 1;
        memcpy(l1, lbl, n1);
        l1[n1] = 0;
        snprintf(l2, sizeof(l2), "%s", first + 1);
      } else snprintf(l1, sizeof(l1), "%s", lbl);
    } else {
      snprintf(l1, sizeof(l1), "%s", lbl);
    }
    if (l2[0]) {
      int blockH = labelFont.lineHeight * 2 + 2;
      int ly = 110 - blockH / 2;
      textC(160, ly, l1, labelFont, g_theme.text);
      textC(160, ly + labelFont.lineHeight + 2, l2, labelFont, g_theme.text);
    } else {
      textC(160, 110 - labelFont.lineHeight / 2, l1, labelFont, g_theme.text);
    }

    bool big = g_cfg.midBigSpeed && p == P_CUR_SPEED;
    // NOTE: original rec25 47px font layout is not fully decoded yet; keep
    // stable legacy F48 for the value to avoid garbled rendering.
    const BitmapFont *vf = &F48;
    uint8_t digitIdx = g_cfg.midDigitSize < 5 ? g_cfg.midDigitSize : 2;
    int scalePct = kDigitScalePct[digitIdx];
    int unitW = unit[0] ? textW(unit, F20) + 10 : 0;
    int valW = textW(val, *vf) * scalePct / 100;
    int vh = vf->lineHeight;
    int scaledH = vh * scalePct / 100;
    int vy = 210 - scaledH / 2;
    if (big) vy -= 4;
    int groupX = 160 - (valW + unitW) / 2;
    int cxVal = groupX + valW / 2;
    auto drawVal = [&](int yy, uint16_t col) {
      textScaledC(cxVal, yy, val, *vf, col, (uint16_t)scalePct);
    };
    if (g_cfg.midEffects && g_ui.mainEffect && now - g_ui.animMs < 180) {
      uint8_t t = (uint8_t)((now - g_ui.animMs) * 255 / 180);
      drawVal(vy + 4, blend565(g_theme.bg, g_theme.text, t));
    } else {
      drawVal(vy, g_theme.text);
    }
    int inkBottom = vy + scaledH;
    if (unit[0]) {
      text(groupX + valW + 10, inkBottom - F20.lineHeight + 2, unit, F20, g_theme.text);
    }
    if (g_cfg.midReflect) {
      // Original "Отражение": vertically mirrored lower half of the digits.
      textScaledReflectC(cxVal, vy, val, *vf, g_theme.text, (uint16_t)scalePct);
    }
  }
  if (showTopBars) {
    int len = clampBarLen(g_cfg.midBarLen);
    uint16_t bcol = areaColor(g_cfg.midBarColor);
    drawMidProgressBar(false, g_cfg.topParam1, len, barW, bcol);
    drawMidProgressBar(true, g_cfg.topParam2, len, barW, bcol);
  }
  if (naviVisible && !g_cfg.naviAuto && !s.cruiseActive) {
    textR(UI_W - 8 - (showTopBars ? barW + 4 : 0), 56, "NAVI", F16, g_theme.ok);
  }

  // ---------------------------------------------------------- OK area (314..362)
  bool blinkOn = !g_cfg.blinkIcons || ((now / 450) % 2 == 0);
  if (g_ui.msgCount > 0) {
    int show = g_ui.msgCount > 4 ? 4 : g_ui.msgCount;
    int spacing = 46;
    int x0 = 160 - (show - 1) * spacing / 2;
    for (int i = 0; i < show; i++) {
      const Message &m = g_ui.messages[i];
      uint16_t col = m.prio >= 2 ? g_theme.danger : (m.prio == 1 ? g_theme.warn : g_theme.icon);
      if (!blinkOn) col = blend565(g_theme.bg, col, 35);
      drawIcon(m.icon, x0 + i * spacing, 334, 0, col);
    }
    if (g_ui.msgCount > show) {
      snprintf(b, sizeof(b), "+%u", (unsigned)(g_ui.msgCount - show));
      textR(UI_W - 8, 326, b, F16, g_theme.dim);
    }
  } else {
    uint8_t tmp[32];
    uint8_t okN = buildParamList(g_cfg.okMask, tmp, 32, false);
    if (g_cfg.okData && okN > 0) {
      g_ui.okParamIdx = modIdx(g_ui.okParamIdx, okN);
      uint8_t p = tmp[g_ui.okParamIdx];
      fmtValueUnit(p, val, sizeof(val), unit, sizeof(unit));
      bool canChange = g_cfg.okChangeable && okN > 1;
      if (canChange && g_ui.okFocus) {
        drawArrow(22, 328, 10, 0, g_theme.yellow);
        drawArrow(22, 344, 10, 1, g_theme.yellow);
      }
      if (g_cfg.okIcons) drawIcon(paramIcon(p), 40, 334, 0, g_theme.icon);
      textC(160, 316, val, F20, g_theme.text);
      if (unit[0]) textC(160, 340, unit, F12, g_theme.dim);
    } else {
      textC(160, 322, "ОК", F20, g_theme.ok);
    }
  }

  // ---------------------------------------------------------- bottom area (366..480)
  // Original UI: thin red line separates OK area from the bottom strip.
  vgradient(0, 364, UI_W, 3, g_theme.accentDark, g_theme.accent);
  hline(0, 367, UI_W, g_theme.accentHi);
  hline(0, 368, UI_W, C(18, 18, 18));
  // corner parameters:
  //   left  = icon at far left, then value/unit
  //   right = value/unit, then icon at far right
  {
    const BitmapFont &bf = *fontBySize(g_cfg.bottomTextSize);
    int bIconSz = clampIconSize(g_cfg.bottomIconSize);
    int blockW = (UI_W - 76) / 2 - 8;
    if (blockW < 70) blockW = 70;
    uint16_t bTxt = areaColor(g_cfg.bottomTextColor);
    uint16_t bIcon = areaColor(g_cfg.bottomIconColor);
    const uint8_t overrides[4] = {g_cfg.bottomIconTL, g_cfg.bottomIconBL,
                                  g_cfg.bottomIconTR, g_cfg.bottomIconBR};
    for (uint8_t k = 0; k < 4; k++) {
      uint8_t p = P_NONE;
      bool right = false;
      int y = 371;
      switch (k) {
        case 0: p = g_cfg.bottomTL; y = 371; right = false; break;
        case 1: p = g_cfg.bottomBL; y = 413; right = false; break;
        case 2: p = g_cfg.bottomTR; y = 371; right = true; break;
        default: p = g_cfg.bottomBR; y = 413; right = true; break;
      }
      if (p == P_NONE) continue;
      fmtValueUnit(p, val, sizeof(val), unit, sizeof(unit));
      char comb[48];
      if (unit[0]) snprintf(comb, sizeof(comb), "%s %s", val, unit);
      else snprintf(comb, sizeof(comb), "%s", val);
      bool showIcon = g_cfg.bottomIcons != 0;
      int gap = showIcon ? 4 : 0;
      int iconArea = showIcon ? bIconSz + gap : 0;
      int maxTextW = blockW - iconArea;
      if (maxTextW < 20) maxTextW = 20;
      int cy = y + (bf.lineHeight > bIconSz ? bf.lineHeight : bIconSz) / 2;
      uint8_t ik = areaIconKind(p, overrides[k]);
      if (right) {
        if (showIcon) drawIcon(ik, UI_W - 8 - bIconSz / 2, cy, bIconSz, bIcon);
        drawEllipsisR(UI_W - 8 - iconArea, y, maxTextW, comb, bf, bTxt);
      } else {
        if (showIcon) drawIcon(ik, 8 + bIconSz / 2, cy, bIconSz, bIcon);
        drawEllipsis(8 + iconArea, y, maxTextW, comb, bf, bTxt);
      }
    }
  }

  // center gear selector
  {
    const int gx = 124, gy = 374, gw = 72, gh = 62;
    bool eco = g_cfg.ecoEnabled && s.speed > 20.0f && s.consL100 > 0.0f &&
               s.consL100 <= g_cfg.ecoLimitX10 / 10.0f;
    if (eco) {
      gfx->drawRoundRect(gx - 3, gy - 3, gw + 6, gh + 6, 10, g_theme.green);
      gfx->drawRoundRect(gx - 2, gy - 2, gw + 4, gh + 4, 10, g_theme.green);
    }
    roundFrame(gx, gy, gw, gh, 8, g_theme.accentDark, g_theme.panel);
    char gear[8] = "N";
    uint16_t gcol = g_theme.text;
    uint8_t gnum = (s.actualGear >= 1 && s.actualGear <= 6) ? s.actualGear : 1;
    if (s.gearboxAuto) {
      uint8_t lv = s.autoLever < 5 ? s.autoLever : 2;
      if (lv == 3) snprintf(gear, sizeof(gear), "D%u", (unsigned)gnum);
      else if (lv == 4) snprintf(gear, sizeof(gear), "M%u", (unsigned)gnum);
      else {
        static const char kLever[3] = {'P', 'R', 'N'};
        snprintf(gear, sizeof(gear), "%c", kLever[lv]);
      }
    } else {
      if (s.actualGear >= 1 && s.actualGear <= 6)
        snprintf(gear, sizeof(gear), "M%u", (unsigned)s.actualGear);
      else snprintf(gear, sizeof(gear), "N");
    }
    if (s.lowRangeFault) gcol = ((now / 300) % 2) ? g_theme.danger : g_theme.text;
    textC(160, 384, gear, F32, gcol);
    if (s.lowRange || s.lowRangeFault) {
      uint16_t lc = s.lowRangeFault ? (((now / 300) % 2) ? g_theme.danger : g_theme.dim) : g_theme.yellow;
      text(gx + 5, gy + 3, "LOW", F12, lc);
    }
    // gear shift assist arrows
    if (g_cfg.gearAssistEnabled && !s.gearboxAuto && s.rpm >= 800.0f) {
      bool on = ((now / 300) % 2) == 0;
      if (s.rpm >= g_cfg.gearCritRpm) {
        if (on) drawArrow(gx - 12, gy + gh / 2, 16, 0, g_theme.danger);
      } else if (s.rpm >= g_cfg.gearUpRpm && s.actualGear > 0 && s.actualGear < 6) {
        if (on) drawArrow(gx - 12, gy + gh / 2, 16, 0, g_theme.accentHi);
      } else if (s.rpm <= g_cfg.gearDownRpm && s.actualGear > 1) {
        if (on) drawArrow(gx - 12, gy + gh / 2, 16, 1, g_theme.yellow);
      }
    }
  }

  // Original main screen has no on-screen touch dock.
}

// ================================================================ overlays rendering
static void drawKVRow(int y, const char *label, const char *value, const BitmapFont &vf) {
  text(14, y + (vf.lineHeight > 22 ? 2 : 0), label, F20, g_theme.dim);
  drawEllipsisR(UI_W - 14, y, UI_W / 2, value, vf, g_theme.text);
}

static void renderBrightOverlay() {
  roundFrame(40, 146, 240, 156, 10, g_theme.accent, C(10, 10, 12));
  textC(160, 156, "ЯРКОСТЬ", F20, g_theme.accentHi);
  gfx->drawRect(60, 190, 200, 24, C(140, 140, 146));
  int w = g_ui.brightSlider * 196 / 100;
  if (w > 0) vgradient(62, 192, w, 20, g_theme.accentHi, g_theme.accentDark);
  char b[24];
  snprintf(b, sizeof(b), "%u%%", (unsigned)g_ui.brightSlider);
  textC(160, 220, b, F24B, g_theme.text);
  textC(160, 252, g_cfg.brightnessMode == 0 ? "Ручной режим" : "Автоматический режим", F16,
        g_theme.dim);
  textC(160, 274, g_cfg.brightnessMode == 0 ? "ВВЕРХ/ВНИЗ - изменить" : "Только просмотр", F12,
        g_cfg.brightnessMode == 0 ? g_theme.yellow : g_theme.dim);
}

static void renderProfilesOverlay() {
  // Original profile selector: rounded dark panel with red border, list of
  // profiles and a final "Назад" entry.
  int nProf = 0;
  for (uint8_t i = 0; i < MAX_PROFILES; i++) if (g_cfg.profiles[i].used) nProf++;
  int rows = nProf + 1;  // + "Назад"
  int rh = 38;
  int ph = rows * rh + 22;
  int py = 56;
  if (py + ph > 420) py = 420 - ph;
  if (py < 56) py = 56;
  // Panel: dark fill, red border, inner dark red outline (original selector).
  gfx->fillRoundRect(28, py, 264, ph, 6, C(34, 34, 36));
  gfx->drawRoundRect(28, py, 264, ph, 6, C(158, 28, 30));
  gfx->drawRoundRect(30, py + 2, 260, ph - 4, 5, C(158, 28, 30));
  gfx->drawRoundRect(32, py + 4, 256, ph - 8, 4, C(92, 14, 16));
  int n = 0;
  for (uint8_t i = 0; i < MAX_PROFILES; i++) {
    if (!g_cfg.profiles[i].used) continue;
    int y = py + 11 + n * rh;
    bool sel = i == g_ui.profileCursor;
    if (sel) {
      gfx->fillRect(40, y, 240, rh - 2, C(128, 22, 24));
      hline(40, y, 240, C(176, 44, 44));
      hline(40, y + rh - 3, 240, C(90, 12, 14));
    }
    drawEllipsisC(160, y + 4, 220, g_cfg.profiles[i].name, F20,
                  sel ? g_theme.white : g_theme.text);
    n++;
  }
  {
    int y = py + 11 + n * rh;
    bool sel = g_ui.profileCursor == PROFILE_BACK;
    if (sel) {
      gfx->fillRect(40, y, 240, rh - 2, C(128, 22, 24));
      hline(40, y, 240, C(176, 44, 44));
      hline(40, y + rh - 3, 240, C(90, 12, 14));
    }
    drawEllipsisC(160, y + 4, 220, "Назад", F20, sel ? g_theme.white : g_theme.text);
  }
}

static void renderMsgPopup(uint32_t now) {
  drawBackground(g_cfg.bgMain);
  drawHeader("Сообщение", false);
  if (g_ui.msgPopupIdx >= g_ui.msgCount) return;
  const Message &m = g_ui.messages[g_ui.msgPopupIdx];
  uint16_t col = m.prio >= 2 ? g_theme.danger : (m.prio == 1 ? g_theme.warn : g_theme.text);
  drawIcon(m.icon, 160, 152, 84, col);
  drawWrapped(22, 226, UI_W - 44, m.text, F24B, col, 7, 5);
  if (m.prio < 2 && m.expireMs != 0) {
    uint32_t left = m.expireMs > now ? (m.expireMs - now + 999) / 1000 : 0;
    char b[48];
    snprintf(b, sizeof(b), "Закроется через %u с", (unsigned)left);
    textC(160, 372, b, F16, g_theme.dim);
  } else if (m.prio >= 2) {
    textC(160, 368, "Критическое сообщение", F16, g_theme.danger);
  }
  drawHint("СБРОС - подтвердить");
  drawDock("ПОНЯТНО", true, true);
}

static void renderScreensaver(uint32_t now) {
  drawBackground(g_cfg.bgMain);
  uint32_t sec = g_veh.st.clockSec;
  char b[24];
  snprintf(b, sizeof(b), "%02u:%02u:%02u", (unsigned)((sec / 3600) % 24), (unsigned)((sec / 60) % 60),
           (unsigned)(sec % 60));
  textC(160, 150, "ColorMFA", F32, blend565(g_theme.bg, g_theme.accent, 130));
  textC(160, 210, b, F48, blend565(g_theme.bg, g_theme.text, 170));
  // slowly moving balance dot
  int phase = (int)((now / 30) % 360);
  float rx = 70.0f * cosf(phase * PI / 180.0f);
  gfx->fillCircle(160 + (int)rx, 300, 3, blend565(g_theme.bg, g_theme.accent, 150));
  textC(160, 372, "Нажмите любую кнопку", F16, g_theme.dim);
}

static void renderPoweroff() {
  drawBackground(g_cfg.bgMenu);
  if (g_cfg.poweroffMode == PO_IMAGE) {
    drawHeader("Cayenne 955", false);
    drawCarSide(160, 220, 280, 220, g_theme.text, true);
    textC(160, 310, "Porsche Cayenne 955", F24B, g_theme.accentHi);
    textC(160, 344, "ColorMFA " FW_VERSION, F16, g_theme.dim);
    drawHint("СБРОС - назад");
    drawDock("СБРОС", true, true);
    return;
  }
  uint8_t which = g_cfg.poweroffMode == PO_TRIP2 ? 1 : 0;
  TripData &t = which == 0 ? g_veh.trip1 : g_veh.trip2;
  drawHeader(which == 0 ? "Данные БК 1" : "Данные БК 2", false);
  char b[48];
  int y = 84;
  snprintf(b, sizeof(b), "%.0f км/ч", t.avgSpeed());
  drawKVRow(y, "Средняя скорость", b, F24B); y += 42;
  snprintf(b, sizeof(b), "%.1f л/100км", t.avgCons());
  drawKVRow(y, "Средний расход", b, F24B); y += 42;
  snprintf(b, sizeof(b), "%.1f км", (float)t.distanceKm);
  drawKVRow(y, "Пробег", b, F24B); y += 42;
  fmtTime(t.timeTotalS, b, sizeof(b));
  drawKVRow(y, "Время", b, F24B); y += 42;
  fmtTime(t.timeMovingS, b, sizeof(b));
  drawKVRow(y, "В движении", b, F24B); y += 42;
  snprintf(b, sizeof(b), "%.1f л", (float)t.fuelL);
  drawKVRow(y, "Израсходовано", b, F24B); y += 42;
  snprintf(b, sizeof(b), "%.0f км/ч", t.maxSpeed);
  drawKVRow(y, "Макс. скорость", b, F24B); y += 42;
  snprintf(b, sizeof(b), "%.0f об/мин", t.maxRpm);
  drawKVRow(y, "Макс. обороты", b, F24B); y += 42;
  drawHint("СБРОС - назад");
  drawDock("СБРОС", true, true);
}

static void renderWaiting(uint32_t now) {
  drawBackground(g_cfg.bgMenu);
  drawHeader("Ожидание", false);
  uint8_t ids[4];
  int n = 0;
  for (uint8_t i = 0; i < 4; i++)
    if ((g_cfg.waitingMask >> i) & 1) ids[n++] = i;
  int which = n > 0 ? ids[(now / 4000) % n] : 0;
  static const uint8_t icons[4] = {IC_TEMP, IC_OIL, IC_BOOST, IC_BATT};
  static const char *labels[4] = {"Темп. ОЖ", "Темп. масла", "Давление наддува", "Напряжение"};
  const VehicleState &s = g_veh.st;
  char b[32];
  switch (which) {
    case 0: snprintf(b, sizeof(b), "%.0f °C", s.coolant); break;
    case 1: snprintf(b, sizeof(b), "%.1f °C", s.oilTemp); break;
    case 2: snprintf(b, sizeof(b), "%.2f bar", s.boost); break;
    default: snprintf(b, sizeof(b), "%.1f В", s.battery + g_cfg.batteryCorrX10 / 10.0f); break;
  }
  // animated circular loader
  for (int i = 0; i < 10; i++) {
    int a = (now / 12 + i * 36) % 360;
    float rad = a * PI / 180.0f;
    int x = 160 + (int)(cosf(rad) * 62);
    int y = 186 + (int)(sinf(rad) * 62);
    uint16_t c = blend565(g_theme.bg, g_theme.accent, (uint8_t)(30 + i * 22));
    gfx->fillCircle(x, y, 3, c);
  }
  drawIcon(icons[which], 160, 186, 72, g_theme.accentHi);
  textC(160, 268, labels[which], F24B, g_theme.text);
  textC(160, 302, b, F24, g_theme.dim);
  textC(160, 360, "Зажигание выключено", F16, g_theme.dim);
  drawHint("СБРОС - назад");
  drawDock("СБРОС", true, true);
}

static void renderDoors() {
  drawBackground(g_cfg.bgMenu);
  drawHeader("Двери", false);
  drawCarTop(160, 224, 240, 288, g_veh.st.doors, false, nullptr, nullptr, true);
  textC(160, 378, g_veh.st.doors.any() ? "Открытые двери выделены красным" : "Все двери закрыты",
        F16, g_theme.dim);
  drawHint("СБРОС - назад");
  drawDock("СБРОС", true, true);
}

static void renderPdc() {
  drawBackground(g_cfg.bgMenu);
  drawHeader("Парктроник", false);
  drawCarTop(160, 232, 250, 230, g_veh.st.doors, true, g_veh.st.pdcFront, g_veh.st.pdcRear, false);
  char b[40];
  snprintf(b, sizeof(b), "Перед: %u см   Зад: %u см", (unsigned)g_veh.st.pdcFront[0],
           (unsigned)g_veh.st.pdcRear[0]);
  textC(160, 386, b, F16, g_theme.dim);
  drawHint("СБРОС - назад");
  drawDock("СБРОС", true, true);
}

static void renderSuspension() {
  const VehicleState &s = g_veh.st;
  drawBackground(g_cfg.bgMenu);
  drawHeader("Пневмоподвеска", false);
  drawCarSide(160, 196, 260, 180, g_theme.text, s.suspensionCompressor);
  static const char *lvl[5] = {"Низкий -2", "Низкий -1", "Нормальный", "Высокий +1", "Высокий +2"};
  textC(160, 262, "Уровень", F16, g_theme.dim);
  textC(160, 282, s.suspensionLevel < 5 ? lvl[s.suspensionLevel] : "?", F32, g_theme.accentHi);
  textC(160, 326, s.suspensionAxle == 0 ? "Изменение: передняя ось" : "Изменение: задняя ось", F20,
        s.suspensionChanging ? g_theme.yellow : g_theme.dim);
  uint16_t cc = s.suspensionCompressor ? g_theme.green : g_theme.dim;
  drawIcon(IC_SUSP, 76, 358, 24, cc);
  text(96, 348, s.suspensionCompressor ? "Компрессор работает" : "Компрессор выключен", F16, cc);
  drawHint("СБРОС - назад");
  drawDock("СБРОС", true, true);
}

static void renderNaviOverlay() {
  const VehicleState &s = g_veh.st;
  drawBackground(g_cfg.bgMenu);
  drawHeader("Навигация", false);
  int dir = s.naviTurn == 1 ? 2 : (s.naviTurn == 2 ? 3 : (s.naviTurn == 3 ? 1 : 0));
  drawArrow(160, 148, 60, dir, g_theme.accentHi);
  char b[64];
  if (s.naviDistM >= 1000) snprintf(b, sizeof(b), "%.1f км", s.naviDistM / 1000.0f);
  else snprintf(b, sizeof(b), "%u м", (unsigned)s.naviDistM);
  textC(160, 196, b, F48, g_theme.text);
  drawWrapped(24, 256, UI_W - 48, s.naviStreet, F24B, g_theme.text, 4, 2);
  snprintf(b, sizeof(b), "Осталось: %u км", (unsigned)((s.naviRemainM + 500) / 1000));
  textC(160, 326, b, F20, g_theme.dim);
  snprintf(b, sizeof(b), "В пути: %u мин", (unsigned)s.naviEtaMin);
  textC(160, 354, b, F20, g_theme.dim);
  drawHint("СБРОС - назад");
  drawDock("СБРОС", true, true);
}

static void renderLaunch(uint32_t now) {
  const VehicleState &s = g_veh.st;
  drawBackground(g_cfg.bgMain);
  bool moving = s.speed > 2.0f;
  drawHeader("Launch Control", false);
  if (moving) {
    uint16_t tc = s.rpm > 4300.0f ? g_theme.green : g_theme.warn;
    gfx->fillRect(0, TITLE_H + 5, UI_W, 44, blend565(g_theme.bg, tc, 70));
    gfx->drawRect(0, TITLE_H + 5, UI_W, 44, tc);
    textC(160, TITLE_H + 14, "ПЕРЕКЛЮЧАЙТЕ ПЕРЕДАЧУ!", F20, tc);
  } else {
    textC(160, 86, "Газ в пол, держите тормоз", F16, g_theme.dim);
  }
  char b[48];
  snprintf(b, sizeof(b), "%.0f", s.rpm);
  textC(160, 132, b, F48, g_theme.text);
  textC(160, 186, "об/мин", F20, g_theme.dim);

  bool atMax = s.boost >= g_ui.launchMaxBoost - 0.005f;
  if (atMax) {
    gfx->fillRect(0, 324, UI_W, 102, g_theme.danger);
  }
  uint16_t bc = atMax ? g_theme.white : g_theme.text;
  snprintf(b, sizeof(b), "%.2f bar", s.boost);
  textC(160, 224, b, F32, bc);
  snprintf(b, sizeof(b), "Макс. наддув: %.2f bar", g_ui.launchMaxBoost);
  textC(160, 268, b, F16, atMax ? g_theme.white : g_theme.dim);
  if (atMax) textC(160, 344, "МАКСИМАЛЬНЫЙ НАДДУВ", F24B, g_theme.white);
  snprintf(b, sizeof(b), "%.0f км/ч", s.speed);
  textC(160, atMax ? 380 : 344, b, F24, atMax ? g_theme.white : g_theme.dim);
  (void)now;
  drawHint("СБРОС - назад");
  drawDock("СБРОС", true, true);
}

static void renderOverlay(OverlayId ov, uint32_t now) {
  switch (ov) {
    case OV_BRIGHTNESS:
      renderMain(now);
      renderBrightOverlay();
      break;
    case OV_PROFILES:
      renderMain(now);
      renderProfilesOverlay();
      break;
    case OV_MSG_POPUP: renderMsgPopup(now); break;
    case OV_SCREENOFF: gfx->fillScreen(0x0000); break;
    case OV_SCREENSAVER: renderScreensaver(now); break;
    case OV_POWEROFF: renderPoweroff(); break;
    case OV_WAITING: renderWaiting(now); break;
    case OV_DOORS: renderDoors(); break;
    case OV_PDC: renderPdc(); break;
    case OV_SUSPENSION: renderSuspension(); break;
    case OV_NAVI: renderNaviOverlay(); break;
    case OV_LAUNCH: renderLaunch(now); break;
    default: break;
  }
}

// ================================================================ dialog / splash
static void renderDialog() {
  const DialogState &d = g_ui.dialog;
  // Original ColorMFA confirmation dialog: the current screen stays visible
  // behind a dark bordered panel with a two-line question and Да / Нет buttons.
  if (isMenuScreen(g_ui.screen)) menuRender();
  else if (g_ui.screen == SCR_MAIN) renderMain(millis());
  else drawBackground(g_cfg.bgMenu);
  const int px = 17, py = 55, pw = 286, ph = 158;
  gfx->fillRect(px, py, pw, ph, C(42, 42, 44));
  gfx->drawRect(px, py, pw, ph, C(158, 28, 30));
  gfx->drawRect(px + 1, py + 1, pw - 2, ph - 2, C(158, 28, 30));
  gfx->drawRect(px + 2, py + 2, pw - 4, ph - 4, C(108, 16, 18));

  // Split question by '\n', centre each line in the original 20x28 UI font.
  char buf[180];
  snprintf(buf, sizeof(buf), "%s", d.text);
  const char *lines[4];
  int nLines = 0;
  char *p = buf;
  while (p && *p && nLines < 4) {
    lines[nLines++] = p;
    char *nl = strchr(p, '\n');
    if (nl) { *nl = 0; p = nl + 1; }
    else break;
  }
  int ty = py + 10;
  for (int i = 0; i < nLines; i++) {
    drawEllipsisC(160, ty, pw - 24, lines[i], F20, g_theme.white);
    ty += 32;
  }

  bool two = d.actionYes != 0;
  int by = py + 104, bh = 36;
  if (two) {
    for (int k = 0; k < 2; k++) {
      int x = k == 0 ? 80 : 158;
      int w = k == 0 ? 60 : 100;
      bool sel = (d.choice == k);
      if (sel) {
        gfx->fillRect(x, by, w, bh, C(150, 24, 26));
        gfx->drawRect(x, by, w, bh, C(196, 56, 56));
      }
      textC(x + w / 2, by + (bh - F20.lineHeight) / 2,
            k == 0 ? "Да" : "Нет", F20,
            sel ? g_theme.white : C(224, 64, 64));
    }
  } else {
    int x = 110, w = 100;
    gfx->fillRect(x, by, w, bh, C(150, 24, 26));
    gfx->drawRect(x, by, w, bh, C(196, 56, 56));
    textC(160, by + (bh - F20.lineHeight) / 2, "OK", F20, g_theme.white);
  }
}

static void drawNameChar(int x, int y, uint8_t idx) {
  const char *p = nameCharPtr(idx);
  int len = nameCpBytes(idx);
  char b[6];
  if (len > 5) len = 5;
  for (int i = 0; i < len; i++) b[i] = p[i];
  b[len] = 0;
  textC(x, y, b, F16, g_theme.text);
}

static void renderNameEditor() {
  if (!g_ui.editNameMode) return;
  if (!nameActive) initNameEditor();
  drawBackground(g_cfg.bgMenu);
  drawHeader("Имя профиля", false);
  // Name field
  roundFrame(16, 78, UI_W - 32, 46, 8, g_theme.accentDark, C(14, 14, 16));
  for (int i = 0; i <= NAME_POS_MAX; i++) {
    int cx = 34 + i * 23;
    if (i == g_ui.editNamePos)
      gfx->fillRoundRect(cx - 11, 86, 22, 30, 4, g_theme.accent);
    drawNameChar(cx, 91, s_nameCp[i]);
  }
  char b[40];
  snprintf(b, sizeof(b), "Позиция %u из %u", (unsigned)(g_ui.editNamePos + 1), (unsigned)(NAME_POS_MAX + 1));
  textC(160, 132, b, F16, g_theme.dim);
  textC(160, 152, "СБРОС - следующий символ, удержание - готово", F12, g_theme.yellow);

  // Charset grid: 9 columns
  int cnt = nameCharCount();
  for (int i = 0; i < cnt; i++) {
    int col = i % 9, row = i / 9;
    int x = 2 + col * 35, y = 176 + row * 27;
    bool sel = (i == (int)s_nameCp[g_ui.editNamePos]);
    if (sel) gfx->fillRoundRect(x + 1, y + 1, 32, 24, 4, g_theme.accentDark);
    drawNameChar(x + 17, y + 3, (uint8_t)i);
  }
  drawDock("ДАЛЕЕ", true, true);
}

static void renderSplash(uint32_t now) {
  drawBackground(g_cfg.bgMain);
  // top accent bar
  vgradient(0, 0, UI_W, 4, g_theme.accentDark, g_theme.accent);
  if (g_cfg.splashStyle == SPLASH_CAR) {
    drawCarSide(160, 190, 290, 220, g_theme.text, true);
    textC(160, 276, "Cayenne 955", F32, g_theme.accentHi);
  } else if (g_cfg.splashStyle == SPLASH_LOGO) {
    // stylized shield
    gfx->drawRoundRect(90, 110, 140, 170, 20, g_theme.accent);
    gfx->drawRoundRect(96, 116, 128, 158, 16, g_theme.accentHi);
    textC(160, 150, "CM", F48, g_theme.accentHi);
    textC(160, 232, "ColorMFA", F20, g_theme.text);
    textC(160, 300, "Cayenne 955", F24B, g_theme.text);
  } else {
    drawEllipsisC(160, 150, UI_W - 16, "ColorMFA", F48, g_theme.accentHi);
    textC(160, 222, "Cayenne 955", F24B, g_theme.text);
    gfx->fillRect(70, 262, 180, 2, g_theme.accentDark);
  }
  textC(160, 340, "v" FW_VERSION, F20, g_theme.dim);
  // progress bar
  uint32_t t = now - s_splashMs;
  int w = t >= 1800 ? 180 : (int)(t * 180 / 1800);
  gfx->drawRect(70, 380, 180, 10, g_theme.line);
  gfx->fillRect(71, 381, w, 8, g_theme.accent);
  textC(160, 404, "тестовая прошивка · имитация CAN", F12, g_theme.dim);
}

static void renderAll(uint32_t now) {
  if (g_ui.screen == SCR_SPLASH) { renderSplash(now); return; }
  if (g_ui.overlay != OV_NONE) { renderOverlay(g_ui.overlay, now); return; }
  if (g_ui.dialog.active) { renderDialog(); return; }
  if (g_ui.editNameMode) { renderNameEditor(); return; }
  if (g_ui.screen == SCR_MAIN) { renderMain(now); return; }
  if (g_ui.screen == SCR_PICKER) { pickerRender(); return; }
  if (isMenuScreen(g_ui.screen)) { menuRender(); return; }
  if (isCustomListScreen(g_ui.screen)) { screensRender(); return; }
  renderMain(now);
}

// ================================================================ auto logic
static bool s_prevIgn = true;
static uint8_t s_prevDoorMask = 0;
static uint32_t s_doorsClosedMs = 0;
static bool s_launchArmed = true;
static bool s_autoInit = false;

static void autoUpdate(uint32_t now) {
  const VehicleState &s = g_veh.st;
  if (!s_autoInit) {
    s_autoInit = true;
    s_prevIgn = s.ignition;
    s_prevDoorMask = s.doors.mask();
    s_launchArmed = true;
  }

  // ---- ignition edges
  if (s.ignition != s_prevIgn) {
    bool was = s_prevIgn;
    s_prevIgn = s.ignition;
    if (was && !s.ignition) {
      g_ui.okFocus = false;
      g_veh.saveTrips();
      if (g_ui.screen == SCR_MAIN && g_ui.overlay == OV_NONE && !g_ui.dialog.active && !g_ui.editNameMode) {
        g_ui.lastActivityMs = now;
        if (g_cfg.poweroffMode != PO_OFF) openOverlay(OV_POWEROFF);
      }
    } else if (!was && s.ignition) {
      if (g_ui.overlay == OV_POWEROFF || g_ui.overlay == OV_WAITING || g_ui.overlay == OV_SCREENSAVER)
        closeOverlay();
      if (g_cfg.splashEnabled && g_ui.screen == SCR_MAIN && g_ui.overlay == OV_NONE &&
          !g_ui.dialog.active && !g_ui.editNameMode) {
        g_ui.screen = SCR_SPLASH;
        g_ui.editRow = 0xff;
        s_splashMs = now;
        g_ui.dirty = true;
      }
    }
  }

  // ---- splash timer
  if (g_ui.screen == SCR_SPLASH && now - s_splashMs >= 1800) uiSetScreen(SCR_MAIN);

  // ---- message popup: auto timeout and queue
  if (g_ui.overlay == OV_MSG_POPUP) {
    if (g_ui.msgPopupIdx >= g_ui.msgCount) {
      closeOverlay();
    } else {
      const Message &m = g_ui.messages[g_ui.msgPopupIdx];
      if (m.prio < 2 && m.expireMs != 0 && now >= m.expireMs) ackPopup();
    }
  }
  if (g_ui.screen == SCR_MAIN && g_ui.overlay == OV_NONE && !g_ui.dialog.active) showNextPopup(now);

  // ---- brightness overlay auto-hide
  if (g_ui.overlay == OV_BRIGHTNESS && now - g_ui.brightHideMs >= 3000) closeOverlay();

  // ---- OK area focus auto-return
  if (g_ui.okFocus && g_ui.screen == SCR_MAIN && now - g_ui.okFocusMs > 5000) {
    g_ui.okFocus = false;
    g_ui.dirty = true;
  }

  bool onMain = (g_ui.screen == SCR_MAIN);
  bool idleMain = onMain && g_ui.overlay == OV_NONE && !g_ui.dialog.active && !g_ui.editNameMode;

  // ---- doors
  uint8_t dm = s.doors.mask();
  if (dm != s_prevDoorMask) {
    s_prevDoorMask = dm;
    s_doorsClosedMs = (dm == 0) ? now : 0;
    if (dm != 0) {
      if (g_ui.overlay == OV_DOORS) g_ui.doorsOpenSinceMs = now;
      else if (idleMain) openOverlay(OV_DOORS);
    }
  }
  if (g_ui.overlay == OV_DOORS) {
    if (dm == 0) {
      if (s_doorsClosedMs == 0) s_doorsClosedMs = now;
    } else {
      s_doorsClosedMs = 0;
    }
    bool hide = false;
    if (!s.ignition) {
      if (now - g_ui.doorsOpenSinceMs >= 5000) hide = true;
    } else if (dm == 0) {
      if (s_doorsClosedMs && now - s_doorsClosedMs >= 3000) hide = true;
    } else if (now - g_ui.doorsOpenSinceMs >= 30000) {
      hide = true;
    }
    if (hide) closeOverlay();
  }

  // ---- parking sensors
  if (g_ui.overlay == OV_PDC) {
    if (!s.pdcActive || !g_cfg.pdcEnabled) closeOverlay();
  } else if (s.pdcActive && g_cfg.pdcEnabled && idleMain) {
    openOverlay(OV_PDC);
  }

  // ---- air suspension
  if (g_ui.overlay == OV_SUSPENSION) {
    if (!g_cfg.suspensionEnabled || s.speed >= 5.0f) {
      closeOverlay();
    } else if (!s.suspensionChanging) {
      if (g_ui.suspCloseMs == 0) g_ui.suspCloseMs = now;
      else if (now - g_ui.suspCloseMs >= 1500) closeOverlay();
    } else {
      g_ui.suspCloseMs = 0;
    }
  } else if (g_cfg.suspensionEnabled && s.suspensionChanging && s.speed < 5.0f && idleMain) {
    openOverlay(OV_SUSPENSION);
  }

  // ---- navigation
  if (g_ui.overlay == OV_NAVI) {
    if (!g_cfg.naviEnabled || !s.naviActive) closeOverlay();
  } else if (g_cfg.naviEnabled && g_cfg.naviAuto && s.naviActive && idleMain) {
    openOverlay(OV_NAVI);
  }

  // ---- launch control
  if (g_ui.overlay == OV_LAUNCH) {
    s_launchArmed = false;
    if (s.boost > g_ui.launchMaxBoost) g_ui.launchMaxBoost = s.boost;
    if (!s.ignition) {
      closeOverlay();
    } else if (s.speed < 2.0f && s.rpm < 1000.0f) {
      if (g_ui.launchLowSinceMs == 0) g_ui.launchLowSinceMs = now;
      else if (now - g_ui.launchLowSinceMs >= 3000) closeOverlay();
    } else {
      g_ui.launchLowSinceMs = 0;
    }
  } else {
    if (s.throttle < 90.0f || s.rpm < 2000.0f || s.speed > 2.0f) s_launchArmed = true;
    if (s_launchArmed && idleMain && s.ignition && s.speed < 0.5f && s.throttle >= 99.0f &&
        s.rpm >= 2000.0f) {
      openOverlay(OV_LAUNCH);
    }
  }

  // ---- screensaver
  if (g_ui.overlay != OV_SCREENSAVER && g_cfg.screensaverEnabled && g_cfg.screensaverSec > 0 &&
      idleMain && now - g_ui.lastActivityMs >= (uint32_t)g_cfg.screensaverSec * 1000UL) {
    openOverlay(OV_SCREENSAVER);
  }

  // ---- waiting screen after ignition off
  if (idleMain && !s.ignition && !s.engineOn && g_cfg.waitingMask != 0 && g_ui.msgCount == 0 &&
      now - g_ui.lastActivityMs >= 15000) {
    openOverlay(OV_WAITING);
  }

  // ---- menu auto-timeout
  if (g_cfg.menuTimeoutEnabled && g_ui.screen != SCR_MAIN && g_ui.screen != SCR_SPLASH &&
      g_ui.overlay == OV_NONE && !g_ui.dialog.active && !g_ui.editNameMode) {
    uint16_t sc = g_ui.screen;
    bool exempt = (sc == SCR_GROUP || sc == SCR_GROUP_GRAPH || sc == SCR_POWER || sc == SCR_ACCEL ||
                   sc == SCR_GRAPH_VIEW || sc == SCR_FAULT_DETAIL || sc == SCR_ECU_INFO ||
                   sc == SCR_DEBUG || sc == SCR_FIRMWARE || sc == SCR_MESSAGES);
    if (!exempt && now - g_ui.lastActivityMs >= (uint32_t)g_cfg.menuTimeoutSec * 1000UL) {
      uiSetScreen(SCR_MAIN);
    }
  }

  // ---- auto-save settings / periodic trip save
  if (g_ui.cfgDirty && now - g_ui.lastAutoSaveMs >= 2500) {
    settingsSave();
    g_ui.cfgDirty = false;
    g_ui.lastAutoSaveMs = now;
  } else if (now - g_ui.lastAutoSaveMs >= 30000) {
    g_veh.saveTrips();
    g_ui.lastAutoSaveMs = now;
  }
}

// ================================================================ init / loop
void uiInit() {
  memset(&g_ui, 0, sizeof(g_ui));
  g_ui.editRow = 0xff;
  displayInit();
  touchInit();
  settingsLoad();
  themeApply();
  g_veh.begin();
  graphInit();
  canInit();

  g_ui.editRow = 0xff;
  g_ui.screen = SCR_SPLASH;
  g_ui.overlay = OV_NONE;
  g_ui.depth = 0;
  g_ui.msgPopupIdx = 0;
  g_ui.editNameProfile = -1;
  g_ui.selectedFault = -1;
  g_ui.selectedService = -1;
  g_ui.selectedProfile = -1;
  g_ui.hotkeyIdx = -1;
  g_ui.mainParamIdx = 0;
  g_ui.okParamIdx = 0;
  g_ui.ecuSelected = 0;
  g_ui.groupNum = 0;
  g_ui.extMask[0] = (uint8_t)((1 << 0) | (1 << 1) | (1 << 3) | (1 << 5));  // boost, boost des, EGT, AFR
  selectProfileInit();

  uint32_t now = millis();
  s_splashMs = now;
  g_ui.lastActivityMs = now;
  g_ui.lastAutoSaveMs = now;
  g_ui.lastRenderMs = 0;
  g_ui.dirty = true;
  s_prevIgn = g_veh.st.ignition;
  s_prevDoorMask = g_veh.st.doors.mask();
  s_autoInit = true;

  applyBrightness(brightnessPercent());
  if (!g_cfg.splashEnabled) uiSetScreen(SCR_MAIN);

  Serial.println("=== " FW_NAME " v" FW_VERSION " ===");
  Serial.println("[UI] 320x480 portrait, original Sharan layout, CAN stalk buttons (touch fallback: bottom = UP/RESET/DOWN)");
  Serial.println("[DBG] serial keys: u/d/r click, U/D/R long, 0 home, i ignition, s scenario, o doors, p pdc, n navi, m warn msg, c critical msg, x save");
  Serial.println("[CAN] serial keys: k monitor, K bitrate, C status, f last frames, L listen-only, 1/2/3 learn UP/DOWN/RESET, z clear buttons");
}

void uiLoop() {
  uint32_t now = millis();
  canPoll();
  g_veh.update(now);
  pollSerial();
  pollTouch(now);

  uint8_t btn, ev;
  int guard = 0;
  while (popButton(btn, ev) && guard++ < 16) handleButton(btn, ev);

  autoUpdate(now);
  screensUpdate(now);

  // Values on the main screen and overlays change continuously, so repaint at
  // a steady low rate in addition to dirty-driven repaints.
  uint32_t interval = 250;
  if (g_ui.dirty || now - g_ui.lastRenderMs >= interval) {
    g_ui.dirty = false;
    g_ui.lastRenderMs = now;
    renderAll(now);
    gfx->flush();
  }
}


