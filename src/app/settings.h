// Cayenne955_ColorMFA - persistent settings, profiles and UI theme.
#pragma once

#include <stdint.h>
#include <stddef.h>

#define FW_NAME "Cayenne955_ColorMFA"
#define FW_VERSION "2.0.0"
#define FW_MAGIC 0x434D4631UL  // "CMF1"
#define FW_VER_NUM 203

enum ButtonId : uint8_t { BTN_UP = 0, BTN_DOWN = 1, BTN_RESET = 2, BTN_COUNT = 3 };

enum HotkeyAction : uint8_t {
  HK_OFF = 0,
  HK_NAVI,
  HK_BRIGHTNESS,
  HK_PROFILES,
  HK_SCREENOFF,
  HK_COUNT
};

// Parameter identifiers. Values 1..19 are built-in BK parameters,
// 20..29 are user-configured OBD parameters. Fits into a 32-bit mask.
enum ParamId : uint8_t {
  P_NONE = 0,
  P_CUR_CONSUMP = 1,
  P_AVG_CONSUMP = 2,
  P_CUR_SPEED = 3,
  P_AVG_SPEED = 4,
  P_TRIP_TIME = 5,
  P_DISTANCE = 6,
  P_FUEL_REMAIN = 7,
  P_RANGE = 8,
  P_BOOST = 9,
  P_COOLANT = 10,
  P_INTAKE = 11,
  P_OIL_TEMP = 12,
  P_AMBIENT = 13,
  P_OIL_LEVEL = 14,
  P_BATTERY = 15,
  P_TORQUE = 16,
  P_STEERING = 17,
  P_RPM = 18,
  P_THROTTLE = 19,
  P_OBD_BASE = 20,
  P_OBD_COUNT = 10,
  P_COUNT = 30
};

enum UnitsPreset : uint8_t { UNITS_EU = 0, UNITS_UK, UNITS_US, UNITS_CUSTOM };
enum UnitDist : uint8_t { UD_KM = 0, UD_MI };
enum UnitVol : uint8_t { UV_L = 0, UV_USGAL, UV_UKGAL };
enum UnitTemp : uint8_t { UT_C = 0, UT_F };
enum UnitCurCons : uint8_t { UCC_LH = 0, UCC_USGH, UCC_UKGH };
enum UnitAvgCons : uint8_t { UAC_L100 = 0, UAC_MPG_US, UAC_MPG_UK, UAC_KML };
enum UnitPress : uint8_t { UP_BAR = 0, UP_PSI };
enum UnitTorque : uint8_t { UTQ_NM = 0, UTQ_FTLB };

enum SplashStyle : uint8_t { SPLASH_COLORMFA = 0, SPLASH_CAR, SPLASH_LOGO, SPLASH_COUNT };
enum PoweroffMode : uint8_t { PO_OFF = 0, PO_TRIP1, PO_TRIP2, PO_IMAGE };
enum LanguageId : uint8_t {
  LANG_RU = 0, LANG_EN, LANG_DE, LANG_BG, LANG_UK, LANG_ES, LANG_PL, LANG_CS,
  LANG_IT, LANG_SL, LANG_FR, LANG_NL, LANG_RO, LANG_LT, LANG_SK, LANG_PT, LANG_COUNT
};

static const uint8_t MAX_PROFILES = 5;
static const uint8_t MAX_SERVICES = 8;
static const uint8_t OBD_PARAMS = 10;

struct Profile {
  uint8_t used;
  char name[16];
  uint8_t saveMain, saveColors, saveBright;
  // colors / backgrounds
  uint8_t colorPreset, customFont, customIcon, customAccent, customBg;
  uint8_t bgMain, bgMenu;
  // main screen
  uint8_t topRadio, topIcons, topHeater, topParam[2];
  uint8_t topIconSize, topTextSize, topTextColor, topIconColor;
  uint8_t topIcon1, topIcon2;
  uint32_t midMask;
  uint8_t midBigSpeed, midEffects, midReflect;
  uint8_t midTextSize, midDigitSize;
  uint8_t midBars, midBarLen, midBarWidth, midBarColor;
  uint32_t okMask;
  uint8_t okData, okChangeable, okIcons, okParam;
  uint8_t okEffects, okReflect;
  uint8_t bottomIcons, bottomTL, bottomBL, bottomTR, bottomBR;
  uint8_t bottomIconSize, bottomTextSize, bottomTextColor, bottomIconColor;
  uint8_t bottomIconTL, bottomIconBL, bottomIconTR, bottomIconBR;
  uint8_t hotkey[3];
  uint8_t carStyle;
  // brightness
  uint8_t brightnessMode, brightnessManual;
};

struct ServiceItem {
  char name[24];
  uint8_t enabled;
  uint8_t byHours;  // 0 = km, 1 = engine hours (моточасы)
  float interval;
  float remaining;
  float warn;
};

struct ObdParamCfg {
  uint8_t enabled;
  uint8_t ecu;
  uint8_t group;
  uint8_t field;
  uint8_t textIdx;
  uint8_t iconIdx;
};

struct Settings {
  uint32_t magic;
  uint16_t version;
  uint16_t structSize;

  // --- System ---
  uint8_t language;
  uint8_t unitsMode;
  uint8_t uDist, uVol, uTemp, uCurCons, uAvgCons, uPress, uTorque;

  // --- Design / Graphics ---
  uint8_t colorPreset;  // 0 red,1 green,2 blue,3 orange,4 white,5 custom
  uint8_t customFont, customIcon, customAccent, customBg;
  uint8_t bgMain, bgMenu;
  uint8_t topRadio, topIcons, topHeater, topParam1, topParam2;
  uint8_t topIconSize, topTextSize, topTextColor, topIconColor;
  uint8_t topIcon1, topIcon2;
  uint32_t midMask;
  uint8_t midBigSpeed, midEffects, midReflect;
  uint8_t midTextSize, midDigitSize;
  uint8_t midBars, midBarLen, midBarWidth, midBarColor;
  uint32_t okMask;
  uint8_t okData, okChangeable, okIcons, okParam;
  uint8_t okEffects, okReflect;
  uint8_t bottomIcons, bottomTL, bottomBL, bottomTR, bottomBR;
  uint8_t bottomIconSize, bottomTextSize, bottomTextColor, bottomIconColor;
  uint8_t bottomIconTL, bottomIconBL, bottomIconTR, bottomIconBR;
  uint8_t hotkey[3];
  uint8_t splashEnabled, splashStyle;
  uint8_t poweroffMode, poweroffStyle;
  uint8_t screensaverEnabled;
  uint16_t screensaverSec;
  uint8_t waitingMask;
  uint8_t brightnessMode;    // 0 manual, 1 auto
  uint8_t brightnessManual;  // 0..100 %
  uint8_t brightCalInMin, brightCalInMax, brightCalOutMin, brightCalOutMax;
  uint8_t carStyle;

  Profile profiles[MAX_PROFILES];

  // --- Settings: Огр. скорости / ЭКО ---
  uint8_t speedLimitEnabled, speedLimitSound;
  uint16_t speedLimitKmh;
  uint8_t tireIndexEnabled, tireIndexSound;
  uint16_t tireIndexKmh;
  uint8_t ecoEnabled;
  uint16_t ecoLimitX10;  // 0.1 l/100km

  // --- Settings: Калибровка ---
  int16_t batteryCorrX10;   // tenths of volt
  uint8_t speedSource;      // 0 dashboard, 1 ASR/ESP
  uint16_t speedCorr;       // displayed speed at real 100 km/h
  uint16_t cruiseCorr;      // displayed cruise speed at real 100 km/h
  uint16_t consCoeffX1000;  // 1.000 = 1000
  uint8_t boostMode;        // 0..4 sensor max (2.5..6.0), 5 CAN, 6 CAN+, 7 Ext.CAN, 8?
  float finalDrive;
  float gearRatios[6];
  uint8_t autoGearMode;     // 0 PRNDS, 1 PRN1234, 2 PRNDS+1234
  uint8_t gearAssistEnabled;
  uint16_t gearUpRpm, gearDownRpm, gearCritRpm;
  uint8_t naviEnabled, naviAuto;
  uint8_t coffeeTimeEnabled;
  uint16_t coffeeTimeMin;
  uint8_t coffeeDistEnabled;
  uint16_t coffeeDistKm;
  uint8_t menuTimeoutEnabled;
  uint16_t menuTimeoutSec;
  uint8_t msgTimeoutEnabled;
  uint16_t msgTimeoutSec;
  uint8_t blinkIcons;
  uint8_t seatbeltWarn;
  uint8_t mirrorControl;

  // --- System: BCM blocks ---
  uint8_t comingHomeSec, leavingHomeSec;
  uint8_t comfortTurns, daytimeLights, footwellBright;
  uint8_t wiperFront, wiperRear, comfortWindows, doorLocks;

  // --- System: service blocks ---
  uint8_t tpmsEnabled;
  uint8_t suspensionEnabled;
  uint8_t pdcEnabled;
  uint8_t canMonMask;
  uint8_t debugVisible;
  uint8_t obdEnabled;
  ObdParamCfg obd[OBD_PARAMS];
  ServiceItem services[MAX_SERVICES];
};

extern Settings g_cfg;

struct Theme {
  uint16_t bg, bg2, panel, panelHi, line;
  uint16_t text, dim, accent, accentHi, accentDark, icon;
  uint16_t ok, warn, danger, green, yellow, blue, white, black;
};

extern Theme g_theme;

inline uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

void settingsLoad();
void settingsSave();
void settingsDefaults();
void themeApply();

// Palette used by "Свои настройки" color picker.
static const uint8_t COLOR_PALETTE_COUNT = 12;
const char *paletteName(uint8_t idx);
uint16_t paletteColor(uint8_t idx);

// Profile helpers
bool profileRestore(uint8_t idx);
void profileSave(uint8_t idx);
void profileDelete(uint8_t idx);

// Unit conversion helpers (return the document's units labels where useful).
void unitsApplyPreset();  // copy preset fields into custom unit selectors
void unitsCurrent(uint8_t &dist, uint8_t &vol, uint8_t &temp, uint8_t &curCons,
                  uint8_t &avgCons, uint8_t &press, uint8_t &torque);
