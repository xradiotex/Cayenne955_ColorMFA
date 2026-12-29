#include "settings.h"

#include <Arduino.h>
#include <Preferences.h>
#include <string.h>

Settings g_cfg;
Theme g_theme;

// ------------------------------------------------------------------ palette
static const char *kPaletteNames[COLOR_PALETTE_COUNT] = {
    "Белый", "Красный", "Зеленый", "Синий", "Оранжевый", "Желтый",
    "Голубой", "Пурпурный", "Серый", "Темно-серый", "Черный", "Темно-синий"};
static const uint32_t kPaletteRGB[COLOR_PALETTE_COUNT] = {
    0xF0F0F0, 0xE02020, 0x20D050, 0x3080FF, 0xFF8010, 0xFFD020,
    0x20D0D0, 0xD040D0, 0x909090, 0x505050, 0x000000, 0x101828};

const char *paletteName(uint8_t idx) {
  return kPaletteNames[idx % COLOR_PALETTE_COUNT];
}

uint16_t paletteColor(uint8_t idx) {
  uint32_t c = kPaletteRGB[idx % COLOR_PALETTE_COUNT];
  return rgb565((c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF);
}

// ------------------------------------------------------------------ theme
static uint16_t lighten(uint16_t c, int add) {
  int r = ((c >> 11) & 0x1F) * 255 / 31 + add;
  int g = ((c >> 5) & 0x3F) * 255 / 63 + add;
  int b = (c & 0x1F) * 255 / 31 + add;
  if (r < 0) r = 0;
  if (r > 255) r = 255;
  if (g < 0) g = 0;
  if (g > 255) g = 255;
  if (b < 0) b = 0;
  if (b > 255) b = 255;
  return rgb565((uint8_t)r, (uint8_t)g, (uint8_t)b);
}

void themeApply() {
  uint32_t accentRGB = 0xB41616;
  switch (g_cfg.colorPreset) {
    case 0: accentRGB = 0xB41616; break;
    case 1: accentRGB = 0x16A040; break;
    case 2: accentRGB = 0x2060D8; break;
    case 3: accentRGB = 0xE07010; break;
    case 4: accentRGB = 0xC8C8C8; break;
    default: {
      uint32_t c = kPaletteRGB[g_cfg.customAccent % COLOR_PALETTE_COUNT];
      accentRGB = c;
      break;
    }
  }
  uint16_t accent = rgb565((accentRGB >> 16) & 0xFF, (accentRGB >> 8) & 0xFF, accentRGB & 0xFF);
  uint16_t textCol = rgb565(0xF0, 0xF0, 0xF0);
  uint16_t iconCol = accent;
  if (g_cfg.colorPreset == 5) {
    textCol = paletteColor(g_cfg.customFont);
    iconCol = paletteColor(g_cfg.customIcon);
    accent = paletteColor(g_cfg.customAccent);
  }
  g_theme.black = rgb565(0, 0, 0);
  g_theme.white = rgb565(0xF8, 0xF8, 0xF8);
  g_theme.bg = rgb565(8, 8, 9);
  g_theme.bg2 = rgb565(20, 20, 22);
  g_theme.panel = rgb565(26, 26, 28);
  g_theme.panelHi = rgb565(44, 44, 48);
  g_theme.line = rgb565(70, 70, 74);
  g_theme.text = textCol;
  g_theme.dim = rgb565(145, 145, 150);
  g_theme.accent = accent;
  g_theme.icon = iconCol;
  g_theme.accentHi = lighten(accent, 36);
  g_theme.accentDark = lighten(accent, -90);
  g_theme.ok = rgb565(70, 210, 110);
  g_theme.warn = rgb565(255, 170, 30);
  g_theme.danger = rgb565(255, 55, 45);
  g_theme.green = rgb565(60, 215, 95);
  g_theme.yellow = rgb565(255, 205, 55);
  g_theme.blue = rgb565(60, 150, 255);
}

// ------------------------------------------------------------------ defaults
static void initProfile(Profile &p, uint8_t n) {
  memset(&p, 0, sizeof(p));
  p.used = 0;
  snprintf(p.name, sizeof(p.name), "Profile %u", (unsigned)(n + 1));
  p.saveMain = p.saveColors = p.saveBright = 1;
}

void settingsDefaults() {
  memset(&g_cfg, 0, sizeof(g_cfg));
  g_cfg.magic = FW_MAGIC;
  g_cfg.version = FW_VER_NUM;
  g_cfg.structSize = (uint16_t)sizeof(Settings);

  g_cfg.language = LANG_RU;
  g_cfg.unitsMode = UNITS_EU;
  g_cfg.uDist = UD_KM; g_cfg.uVol = UV_L; g_cfg.uTemp = UT_C;
  g_cfg.uCurCons = UCC_LH; g_cfg.uAvgCons = UAC_L100;
  g_cfg.uPress = UP_BAR; g_cfg.uTorque = UTQ_NM;

  g_cfg.colorPreset = 0;
  g_cfg.customFont = 0; g_cfg.customIcon = 0; g_cfg.customAccent = 1; g_cfg.customBg = 10;
  g_cfg.bgMain = 3; g_cfg.bgMenu = 10;  // original VW blue / Radar backgrounds
  g_cfg.topRadio = 0; g_cfg.topIcons = 1; g_cfg.topHeater = 0;
  g_cfg.topParam1 = P_COOLANT; g_cfg.topParam2 = P_BOOST;
  g_cfg.topIconSize = 28; g_cfg.topTextSize = 2;
  g_cfg.topTextColor = 0; g_cfg.topIconColor = 0;
  g_cfg.topIcon1 = 0; g_cfg.topIcon2 = 0;
  g_cfg.midMask = 0x000FFFFEUL;  // all built-in parameters P_CUR_CONSUMP..P_THROTTLE
  g_cfg.midBigSpeed = 1; g_cfg.midEffects = 1; g_cfg.midReflect = 0;
  g_cfg.midTextSize = 3; g_cfg.midDigitSize = 2;  // 24 px label, 125% digits
  g_cfg.midBars = 1; g_cfg.midBarLen = 180; g_cfg.midBarWidth = 8; g_cfg.midBarColor = 1;
  g_cfg.okMask = (1UL << P_COOLANT) | (1UL << P_INTAKE) | (1UL << P_OIL_TEMP) |
                 (1UL << P_OIL_LEVEL) | (1UL << P_BATTERY) | (1UL << P_TORQUE) |
                 (1UL << P_BOOST) | (1UL << P_RPM);
  g_cfg.okData = 0; g_cfg.okChangeable = 1; g_cfg.okIcons = 1; g_cfg.okParam = P_BATTERY;
  g_cfg.okEffects = 1; g_cfg.okReflect = 0;
  g_cfg.bottomIcons = 1;
  g_cfg.bottomTL = P_COOLANT; g_cfg.bottomBL = P_BATTERY;
  g_cfg.bottomTR = P_AMBIENT; g_cfg.bottomBR = P_BOOST;
  g_cfg.bottomIconSize = 28; g_cfg.bottomTextSize = 2;
  g_cfg.bottomTextColor = 0; g_cfg.bottomIconColor = 0;
  g_cfg.bottomIconTL = 0; g_cfg.bottomIconBL = 0;
  g_cfg.bottomIconTR = 0; g_cfg.bottomIconBR = 0;
  g_cfg.hotkey[BTN_UP] = HK_BRIGHTNESS;
  g_cfg.hotkey[BTN_DOWN] = HK_PROFILES;
  g_cfg.hotkey[BTN_RESET] = HK_NAVI;
  g_cfg.splashEnabled = 1; g_cfg.splashStyle = SPLASH_COLORMFA;
  g_cfg.poweroffMode = PO_TRIP1; g_cfg.poweroffStyle = 0;
  g_cfg.screensaverEnabled = 0; g_cfg.screensaverSec = 60;
  g_cfg.waitingMask = 0x0F;
  g_cfg.brightnessMode = 0; g_cfg.brightnessManual = 75;
  g_cfg.brightCalInMin = 10; g_cfg.brightCalInMax = 100;
  g_cfg.brightCalOutMin = 20; g_cfg.brightCalOutMax = 100;
  g_cfg.carStyle = 0;

  for (uint8_t i = 0; i < MAX_PROFILES; i++) initProfile(g_cfg.profiles[i], i);

  g_cfg.speedLimitEnabled = 0; g_cfg.speedLimitSound = 1; g_cfg.speedLimitKmh = 120;
  g_cfg.tireIndexEnabled = 0; g_cfg.tireIndexSound = 1; g_cfg.tireIndexKmh = 190;
  g_cfg.ecoEnabled = 0; g_cfg.ecoLimitX10 = 90;

  g_cfg.batteryCorrX10 = 0;
  g_cfg.speedSource = 0;
  g_cfg.speedCorr = 100;
  g_cfg.cruiseCorr = 100;
  g_cfg.consCoeffX1000 = 1000;
  g_cfg.boostMode = 0;
  g_cfg.finalDrive = 3.889f;
  g_cfg.gearRatios[0] = 3.778f;
  g_cfg.gearRatios[1] = 2.176f;
  g_cfg.gearRatios[2] = 1.429f;
  g_cfg.gearRatios[3] = 1.091f;
  g_cfg.gearRatios[4] = 0.889f;
  g_cfg.gearRatios[5] = 0.702f;
  g_cfg.autoGearMode = 0;
  g_cfg.gearAssistEnabled = 0;
  g_cfg.gearUpRpm = 4500; g_cfg.gearDownRpm = 1200; g_cfg.gearCritRpm = 6000;
  g_cfg.naviEnabled = 1; g_cfg.naviAuto = 0;
  g_cfg.coffeeTimeEnabled = 0; g_cfg.coffeeTimeMin = 120;
  g_cfg.coffeeDistEnabled = 0; g_cfg.coffeeDistKm = 500;
  g_cfg.menuTimeoutEnabled = 0; g_cfg.menuTimeoutSec = 8;
  g_cfg.msgTimeoutEnabled = 1; g_cfg.msgTimeoutSec = 3;
  g_cfg.blinkIcons = 1;
  g_cfg.seatbeltWarn = 0;
  g_cfg.mirrorControl = 0;

  g_cfg.comingHomeSec = 10; g_cfg.leavingHomeSec = 10;
  g_cfg.comfortTurns = 1; g_cfg.daytimeLights = 1; g_cfg.footwellBright = 50;
  g_cfg.wiperFront = 1; g_cfg.wiperRear = 1; g_cfg.comfortWindows = 1; g_cfg.doorLocks = 0;

  g_cfg.tpmsEnabled = 1;
  g_cfg.suspensionEnabled = 1;
  g_cfg.pdcEnabled = 1;
  g_cfg.canMonMask = 0x01;
  g_cfg.debugVisible = 1;  // test firmware: Debug visible by default
  g_cfg.obdEnabled = 1;

  for (uint8_t i = 0; i < OBD_PARAMS; i++) {
    g_cfg.obd[i].enabled = 0;
    g_cfg.obd[i].ecu = 0; g_cfg.obd[i].group = 1; g_cfg.obd[i].field = 1;
    g_cfg.obd[i].textIdx = 0; g_cfg.obd[i].iconIdx = 0;
  }
  g_cfg.obd[0].enabled = 1; g_cfg.obd[0].ecu = 0; g_cfg.obd[0].group = 2; g_cfg.obd[0].field = 3;
  g_cfg.obd[0].textIdx = 0; g_cfg.obd[0].iconIdx = 0;
  g_cfg.obd[1].enabled = 1; g_cfg.obd[1].ecu = 1; g_cfg.obd[1].group = 19; g_cfg.obd[1].field = 1;
  g_cfg.obd[1].textIdx = 1; g_cfg.obd[1].iconIdx = 1;

  static const struct { const char *n; uint8_t en, hr; float iv, rem, wr; } kSvc[MAX_SERVICES] = {
      {"Плановый осмотр", 1, 0, 15000, 14969, 900},
      {"Замена масла", 1, 0, 7500, 6420, 1000},
      {"Коробка передач", 1, 0, 30000, 27650, 1000},
      {"Тормоза", 0, 0, 40000, 40000, 1000},
      {"Ремни", 1, 0, 60000, 58820, 1000},
      {"Фильтры", 0, 0, 30000, 30000, 1000},
      {"Свечи", 0, 0, 30000, 30000, 1000},
      {"Моточасы", 0, 1, 500, 500, 72},
  };
  for (uint8_t i = 0; i < MAX_SERVICES; i++) {
    memset(&g_cfg.services[i], 0, sizeof(ServiceItem));
    snprintf(g_cfg.services[i].name, sizeof(g_cfg.services[i].name), "%s", kSvc[i].n);
    g_cfg.services[i].enabled = kSvc[i].en;
    g_cfg.services[i].byHours = kSvc[i].hr;
    g_cfg.services[i].interval = kSvc[i].iv;
    g_cfg.services[i].remaining = kSvc[i].rem;
    g_cfg.services[i].warn = kSvc[i].wr;
  }
}

// ------------------------------------------------------------------ NVS
void settingsLoad() {
  Preferences prefs;
  if (!prefs.begin("cmfa", true)) {
    settingsDefaults();
    return;
  }
  Settings tmp;
  size_t n = prefs.getBytesLength("cfg");
  bool ok = false;
  if (n == sizeof(Settings)) {
    if (prefs.getBytes("cfg", &tmp, sizeof(tmp)) == sizeof(tmp)) {
      if (tmp.magic == FW_MAGIC && tmp.version == FW_VER_NUM &&
          tmp.structSize == (uint16_t)sizeof(Settings)) {
        g_cfg = tmp;
        ok = true;
      }
    }
  }
  prefs.end();
  if (!ok) {
    settingsDefaults();
    settingsSave();
  }
  themeApply();
}

void settingsSave() {
  g_cfg.magic = FW_MAGIC;
  g_cfg.version = FW_VER_NUM;
  g_cfg.structSize = (uint16_t)sizeof(Settings);
  Preferences prefs;
  if (prefs.begin("cmfa", false)) {
    prefs.putBytes("cfg", &g_cfg, sizeof(g_cfg));
    prefs.end();
  }
}

// ------------------------------------------------------------------ profiles
static void profileApplyColors(const Profile &p) {
  g_cfg.colorPreset = p.colorPreset;
  g_cfg.customFont = p.customFont; g_cfg.customIcon = p.customIcon;
  g_cfg.customAccent = p.customAccent; g_cfg.customBg = p.customBg;
  g_cfg.bgMain = p.bgMain; g_cfg.bgMenu = p.bgMenu;
  themeApply();
}

static void profileApplyMain(const Profile &p) {
  g_cfg.topRadio = p.topRadio; g_cfg.topIcons = p.topIcons; g_cfg.topHeater = p.topHeater;
  g_cfg.topParam1 = p.topParam[0]; g_cfg.topParam2 = p.topParam[1];
  g_cfg.topIconSize = p.topIconSize; g_cfg.topTextSize = p.topTextSize;
  g_cfg.topTextColor = p.topTextColor; g_cfg.topIconColor = p.topIconColor;
  g_cfg.topIcon1 = p.topIcon1; g_cfg.topIcon2 = p.topIcon2;
  g_cfg.midMask = p.midMask; g_cfg.midBigSpeed = p.midBigSpeed;
  g_cfg.midEffects = p.midEffects; g_cfg.midReflect = p.midReflect;
  g_cfg.midTextSize = p.midTextSize; g_cfg.midDigitSize = p.midDigitSize;
  g_cfg.midBars = p.midBars; g_cfg.midBarLen = p.midBarLen;
  g_cfg.midBarWidth = p.midBarWidth; g_cfg.midBarColor = p.midBarColor;
  g_cfg.okMask = p.okMask; g_cfg.okData = p.okData; g_cfg.okChangeable = p.okChangeable;
  g_cfg.okIcons = p.okIcons; g_cfg.okParam = p.okParam;
  g_cfg.okEffects = p.okEffects; g_cfg.okReflect = p.okReflect;
  g_cfg.bottomIcons = p.bottomIcons;
  g_cfg.bottomTL = p.bottomTL; g_cfg.bottomBL = p.bottomBL;
  g_cfg.bottomTR = p.bottomTR; g_cfg.bottomBR = p.bottomBR;
  g_cfg.bottomIconSize = p.bottomIconSize; g_cfg.bottomTextSize = p.bottomTextSize;
  g_cfg.bottomTextColor = p.bottomTextColor; g_cfg.bottomIconColor = p.bottomIconColor;
  g_cfg.bottomIconTL = p.bottomIconTL; g_cfg.bottomIconBL = p.bottomIconBL;
  g_cfg.bottomIconTR = p.bottomIconTR; g_cfg.bottomIconBR = p.bottomIconBR;
  memcpy(g_cfg.hotkey, p.hotkey, sizeof(g_cfg.hotkey));
  g_cfg.carStyle = p.carStyle;
}

static void profileApplyBright(const Profile &p) {
  g_cfg.brightnessMode = p.brightnessMode;
  g_cfg.brightnessManual = p.brightnessManual;
}

bool profileRestore(uint8_t idx) {
  if (idx >= MAX_PROFILES || !g_cfg.profiles[idx].used) return false;
  Profile &p = g_cfg.profiles[idx];
  if (p.saveColors) profileApplyColors(p);
  if (p.saveMain) profileApplyMain(p);
  if (p.saveBright) profileApplyBright(p);
  settingsSave();
  return true;
}

void profileSave(uint8_t idx) {
  if (idx >= MAX_PROFILES) return;
  Profile &p = g_cfg.profiles[idx];
  p.used = 1;
  p.colorPreset = g_cfg.colorPreset;
  p.customFont = g_cfg.customFont; p.customIcon = g_cfg.customIcon;
  p.customAccent = g_cfg.customAccent; p.customBg = g_cfg.customBg;
  p.bgMain = g_cfg.bgMain; p.bgMenu = g_cfg.bgMenu;
  p.topRadio = g_cfg.topRadio; p.topIcons = g_cfg.topIcons; p.topHeater = g_cfg.topHeater;
  p.topParam[0] = g_cfg.topParam1; p.topParam[1] = g_cfg.topParam2;
  p.topIconSize = g_cfg.topIconSize; p.topTextSize = g_cfg.topTextSize;
  p.topTextColor = g_cfg.topTextColor; p.topIconColor = g_cfg.topIconColor;
  p.topIcon1 = g_cfg.topIcon1; p.topIcon2 = g_cfg.topIcon2;
  p.midMask = g_cfg.midMask; p.midBigSpeed = g_cfg.midBigSpeed;
  p.midEffects = g_cfg.midEffects; p.midReflect = g_cfg.midReflect;
  p.midTextSize = g_cfg.midTextSize; p.midDigitSize = g_cfg.midDigitSize;
  p.midBars = g_cfg.midBars; p.midBarLen = g_cfg.midBarLen;
  p.midBarWidth = g_cfg.midBarWidth; p.midBarColor = g_cfg.midBarColor;
  p.okMask = g_cfg.okMask; p.okData = g_cfg.okData; p.okChangeable = g_cfg.okChangeable;
  p.okIcons = g_cfg.okIcons; p.okParam = g_cfg.okParam;
  p.okEffects = g_cfg.okEffects; p.okReflect = g_cfg.okReflect;
  p.bottomIcons = g_cfg.bottomIcons;
  p.bottomTL = g_cfg.bottomTL; p.bottomBL = g_cfg.bottomBL;
  p.bottomTR = g_cfg.bottomTR; p.bottomBR = g_cfg.bottomBR;
  p.bottomIconSize = g_cfg.bottomIconSize; p.bottomTextSize = g_cfg.bottomTextSize;
  p.bottomTextColor = g_cfg.bottomTextColor; p.bottomIconColor = g_cfg.bottomIconColor;
  p.bottomIconTL = g_cfg.bottomIconTL; p.bottomIconBL = g_cfg.bottomIconBL;
  p.bottomIconTR = g_cfg.bottomIconTR; p.bottomIconBR = g_cfg.bottomIconBR;
  memcpy(p.hotkey, g_cfg.hotkey, sizeof(p.hotkey));
  p.carStyle = g_cfg.carStyle;
  p.brightnessMode = g_cfg.brightnessMode;
  p.brightnessManual = g_cfg.brightnessManual;
  settingsSave();
}

void profileDelete(uint8_t idx) {
  if (idx >= MAX_PROFILES) return;
  g_cfg.profiles[idx].used = 0;
  settingsSave();
}

// ------------------------------------------------------------------ units
void unitsApplyPreset() {
  switch (g_cfg.unitsMode) {
    case UNITS_EU:
      g_cfg.uDist = UD_KM; g_cfg.uVol = UV_L; g_cfg.uTemp = UT_C;
      g_cfg.uCurCons = UCC_LH; g_cfg.uAvgCons = UAC_L100;
      g_cfg.uPress = UP_BAR; g_cfg.uTorque = UTQ_NM;
      break;
    case UNITS_UK:
      g_cfg.uDist = UD_MI; g_cfg.uVol = UV_L; g_cfg.uTemp = UT_C;
      g_cfg.uCurCons = UCC_LH; g_cfg.uAvgCons = UAC_MPG_UK;
      g_cfg.uPress = UP_PSI; g_cfg.uTorque = UTQ_FTLB;
      break;
    case UNITS_US:
      g_cfg.uDist = UD_MI; g_cfg.uVol = UV_USGAL; g_cfg.uTemp = UT_F;
      g_cfg.uCurCons = UCC_USGH; g_cfg.uAvgCons = UAC_MPG_US;
      g_cfg.uPress = UP_PSI; g_cfg.uTorque = UTQ_FTLB;
      break;
    default:
      break;
  }
}

void unitsCurrent(uint8_t &dist, uint8_t &vol, uint8_t &temp, uint8_t &curCons,
                  uint8_t &avgCons, uint8_t &press, uint8_t &torque) {
  if (g_cfg.unitsMode == UNITS_CUSTOM) {
    dist = g_cfg.uDist; vol = g_cfg.uVol; temp = g_cfg.uTemp; curCons = g_cfg.uCurCons;
    avgCons = g_cfg.uAvgCons; press = g_cfg.uPress; torque = g_cfg.uTorque;
  } else {
    switch (g_cfg.unitsMode) {
      case UNITS_UK:
        dist = UD_MI; vol = UV_L; temp = UT_C; curCons = UCC_LH; avgCons = UAC_MPG_UK;
        press = UP_PSI; torque = UTQ_FTLB; break;
      case UNITS_US:
        dist = UD_MI; vol = UV_USGAL; temp = UT_F; curCons = UCC_USGH; avgCons = UAC_MPG_US;
        press = UP_PSI; torque = UTQ_FTLB; break;
      default:
        dist = UD_KM; vol = UV_L; temp = UT_C; curCons = UCC_LH; avgCons = UAC_L100;
        press = UP_BAR; torque = UTQ_NM; break;
    }
  }
}
