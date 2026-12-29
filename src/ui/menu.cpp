// Generic menu engine, settings fields and pickers for Cayenne955_ColorMFA 1.0.0.

#include <Arduino.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "app.h"
#include "display.h"
#include "gfx.h"
#include "../vehicle/can.h"


// ---------------------------------------------------------------- labels
static const char *kLangNames[LANG_COUNT] = {
    "Русский", "Английский", "Немецкий", "Болгарский", "Украинский", "Испанский",
    "Польский", "Чешский", "Итальянский", "Словенский", "Французский",
    "Нидерландский", "Румынский", "Литовский", "Словацкий", "Португальский"};
static const char *kUnitsPresetNames[4] = {"ЕС (метрическая)", "Великобритания", "США",
                                           "Свои настройки"};
static const char *kDistNames[2] = {"км", "мили"};
static const char *kVolNames[3] = {"л", "гал (US)", "гал (UK)"};
static const char *kTempNames[2] = {"°C", "°F"};
static const char *kCurConsNames[3] = {"л/ч", "гал/ч (US)", "гал/ч (UK)"};
static const char *kAvgConsNames[4] = {"л/100 км", "MPG (US)", "MPG (UK)", "км/л"};
static const char *kPressNames[2] = {"bar", "psi"};
static const char *kTorqueNames[2] = {"Нм", "фунт-фут"};
static const char *kColorPresetNames[6] = {"Красный", "Зеленый", "Синий", "Оранжевый",
                                           "Белый", "Свои настройки"};
static const char *kBgNames[BG_STYLE_COUNT] = {
    "Стандарт", "Темный", "Без узора",
    "VW медь", "VW золото", "Ford медь", "Ford золото",
    "Карбон", "Металл", "Соты", "Радар", "Сетка", "Шахматы", "Туннель", "Лучи"};
static const char *kCarNames[3] = {"Вид сверху", "Вид сбоку", "Без авто"};
static const char *kPoweroffNames[4] = {"Отключено", "Данные БК1", "Данные БК2", "Картинка"};
static const char *kSplashNames[3] = {"ColorMFA", "Автомобиль", "Логотип"};
static const char *kHotkeyNames[HK_COUNT] = {"Отключено", "Навигация", "Яркость", "Профили",
                                             "Откл.экрана"};
static const char *kBoostNames[8] = {"Датчик 2.5 bar", "Датчик 3.0 bar", "Датчик 4.0 bar",
                                     "Датчик 5.0 bar", "Датчик 6.0 bar", "CAN", "CAN +",
                                     "Ext.CAN"};
static const char *kSpeedSrcNames[2] = {"Спидометр", "ABS / ESP"};
static const char *kAutoGearNames[3] = {"PRNDS", "PRN1234", "PRNDS + 1234"};
static const char *kHeaterNames[4] = {"Руль", "Водитель", "Пассажир", "Задн. стекло"};
static const uint8_t kIconSizeValues[8] = {16, 20, 24, 26, 28, 32, 36, 40};
static const char *kTextSizeNames[5] = {"12 px", "16 px", "20 px", "24 px", "32 px"};
static const char *kDigitScaleNames[5] = {"75 %", "100 %", "125 %", "150 %", "175 %"};
static const char *kWaitingNames[4] = {"Темп. ОЖ", "Темп. масла", "Давление наддува",
                                       "Напряжение"};
static const char *kCanmonNames[8] = {"Двигатель", "АКПП", "ABS", "Климат",
                                      "Центр.электр.", "Парктроник", "Аэрбэг", "Панель"};
static const char *kExtNames[10] = {"Boost", "Boost des.", "Wastegate", "EGT", "EGT model",
                                    "AFR", "AFR des.", "MAF", "Retard", "Ignition"};
static const char *kScenarioNames[SC_COUNT] = {"Город", "Стоянка", "Launch", "Разгон",
                                               "Момент"};
static const char *kDoorNames[6] = {"Дверь: водитель", "Дверь: пассажир", "Дверь: задн.лев.",
                                    "Дверь: задн.прав.", "Капот", "Багажник"};
static const char *kGearNames[6] = {"1 передача", "2 передача", "3 передача", "4 передача",
                                    "5 передача", "6 передача"};
static const char *kSuspLevelNames[5] = {"Низкий -2", "Низкий -1", "Нормальный",
                                         "Высокий +1", "Высокий +2"};

// ---------------------------------------------------------------- small helpers
static const char *_yn(bool v) { return v ? "Вкл" : "Откл"; }
static const char *hotkeyName(uint8_t v) { return v < HK_COUNT ? kHotkeyNames[v] : "?"; }

static void markChanged(bool theme = false, bool brightness = false) {
  g_ui.cfgDirty = true;
  g_ui.dirty = true;
  if (theme) themeApply();
  if (brightness) applyBrightness(brightnessPercent());
}

static const char *suspLevelName(uint8_t l) { return l < 5 ? kSuspLevelNames[l] : "?"; }
static const char *scenarioName(uint8_t s) { return s < SC_COUNT ? kScenarioNames[s] : "?"; }

static const char *currentObdName(uint8_t i) {
  static char b[48];
  const ObdParamCfg &o = g_cfg.obd[i % OBD_PARAMS];
  snprintf(b, sizeof(b), "%s / %s %03u:%u", Vehicle::ecuName(o.ecu),
           Vehicle::obdTextName(o.textIdx), (unsigned)o.group, (unsigned)o.field);
  return b;
}

// ---------------------------------------------------------------- MenuRow builders
static MenuRow &addBase(MenuView &mv, uint8_t kind, const char *label) {
  if (mv.count >= MAX_MENU_ROWS) return mv.rows[MAX_MENU_ROWS - 1];
  MenuRow &r = mv.rows[mv.count++];
  memset(&r, 0, sizeof(r));
  r.kind = kind;
  r.enabled = true;
  snprintf(r.label, sizeof(r.label), "%s", label ? label : "");
  return r;
}

static void addSub(MenuView &mv, const char *label, uint16_t screen, const char *value = ">") {
  MenuRow &r = addBase(mv, RK_SUBMENU, label);
  r.action = ACT_PUSH;
  r.arg = (int16_t)screen;
  snprintf(r.value, sizeof(r.value), "%s", value ? value : "");
}

static void addBack(MenuView &mv) {
  MenuRow &r = addBase(mv, RK_BACK, "Назад");
  r.action = ACT_BACK;
  snprintf(r.value, sizeof(r.value), ">");
}

static void addAction(MenuView &mv, const char *label, uint16_t action, int16_t arg = 0,
                      int16_t arg2 = 0, const char *value = "") {
  MenuRow &r = addBase(mv, RK_ACTION, label);
  r.action = action;
  r.arg = arg;
  r.arg2 = arg2;
  snprintf(r.value, sizeof(r.value), "%s", value ? value : "");
}

static void addInfo(MenuView &mv, const char *label, const char *value) {
  MenuRow &r = addBase(mv, RK_INFO, label);
  snprintf(r.value, sizeof(r.value), "%s", value ? value : "");
}

static void addRadio(MenuView &mv, const char *label, uint16_t fld, int16_t opt, int16_t arg = 0) {
  MenuRow &r = addBase(mv, RK_CHOICE, label);
  r.action = ACT_FIELD;
  r.field = fld;
  r.arg = arg;
  r.arg2 = opt;
  r.check = 2;
  r.checked = fieldChecked(fld, arg, opt);
}

static void addToggle(MenuView &mv, const char *label, uint16_t fld, int16_t arg = 0) {
  MenuRow &r = addBase(mv, RK_TOGGLE, label);
  r.action = ACT_FIELD;
  r.field = fld;
  r.arg = arg;
  r.check = 1;
  r.checked = fieldChecked(fld, arg, 0);
}

static void addValue(MenuView &mv, const char *label, uint16_t fld, int16_t arg = 0) {
  MenuRow &r = addBase(mv, RK_VALUE, label);
  r.action = ACT_FIELD;
  r.field = fld;
  r.arg = arg;
  fieldFormat(fld, arg, 0, r.value, sizeof(r.value));
}

// A value row that opens a picker.  ctx is passed to the picker; displayField/displayArg
// describe how to format the current value in the row.
static void addPicker(MenuView &mv, const char *label, uint16_t pickerKind, int16_t ctx,
                      uint16_t displayField, int16_t displayArg) {
  MenuRow &r = addBase(mv, RK_VALUE, label);
  r.action = ACT_PICKER;
  r.arg = (int16_t)pickerKind;
  r.arg2 = ctx;
  fieldFormat(displayField, displayArg, 0, r.value, sizeof(r.value));
}

// ================================================================ field formatting
void fieldFormat(uint16_t fld, int16_t arg, int16_t arg2, char *buf, size_t n) {
  (void)arg2;
  if (!buf || n == 0) return;
  buf[0] = 0;
  char unit[16];
  switch (fld) {
    // --- main screen / graphics toggles
    case FLD_TOPRADIO: snprintf(buf, n, "%s", _yn(g_cfg.topRadio)); break;
    case FLD_TOPICONS: snprintf(buf, n, "%s", _yn(g_cfg.topIcons)); break;
    case FLD_TOPHEATER: snprintf(buf, n, "%s", _yn(g_cfg.topHeater)); break;
    case FLD_TOP_ICON_SIZE: snprintf(buf, n, "%u px", (unsigned)g_cfg.topIconSize); break;
    case FLD_TOP_TEXT_SIZE:
      snprintf(buf, n, "%s", kTextSizeNames[g_cfg.topTextSize < 5 ? g_cfg.topTextSize : 2]);
      break;
    case FLD_TOP_TEXT_COLOR:
      snprintf(buf, n, "%s", paletteName(g_cfg.topTextColor));
      break;
    case FLD_TOP_ICON_COLOR:
      snprintf(buf, n, "%s", paletteName(g_cfg.topIconColor));
      break;
    case FLD_TOP_ICON1:
      snprintf(buf, n, "%s", g_cfg.topIcon1 ? iconKindName(g_cfg.topIcon1) : "Авто");
      break;
    case FLD_TOP_ICON2:
      snprintf(buf, n, "%s", g_cfg.topIcon2 ? iconKindName(g_cfg.topIcon2) : "Авто");
      break;
    case FLD_MID_TEXT_SIZE:
      snprintf(buf, n, "%s", kTextSizeNames[g_cfg.midTextSize < 5 ? g_cfg.midTextSize : 3]);
      break;
    case FLD_MID_DIGIT_SIZE:
      snprintf(buf, n, "%s", kDigitScaleNames[g_cfg.midDigitSize < 5 ? g_cfg.midDigitSize : 2]);
      break;
    case FLD_MID_BARS: snprintf(buf, n, "%s", _yn(g_cfg.midBars)); break;
    case FLD_MID_BAR_LEN: snprintf(buf, n, "%u px", (unsigned)g_cfg.midBarLen); break;
    case FLD_MID_BAR_WIDTH: snprintf(buf, n, "%u px", (unsigned)g_cfg.midBarWidth); break;
    case FLD_MID_BAR_COLOR: snprintf(buf, n, "%s", paletteName(g_cfg.midBarColor)); break;
    case FLD_MID_BIGSPEED: snprintf(buf, n, "%s", _yn(g_cfg.midBigSpeed)); break;
    case FLD_OK_DATA: snprintf(buf, n, "%s", _yn(g_cfg.okData)); break;
    case FLD_OK_CHANGEABLE: snprintf(buf, n, "%s", _yn(g_cfg.okChangeable)); break;
    case FLD_OK_ICONS: snprintf(buf, n, "%s", _yn(g_cfg.okIcons)); break;
    case FLD_BOTTOM_ICONS: snprintf(buf, n, "%s", _yn(g_cfg.bottomIcons)); break;
    case FLD_BOT_ICON_SIZE: snprintf(buf, n, "%u px", (unsigned)g_cfg.bottomIconSize); break;
    case FLD_BOT_TEXT_SIZE:
      snprintf(buf, n, "%s", kTextSizeNames[g_cfg.bottomTextSize < 5 ? g_cfg.bottomTextSize : 2]);
      break;
    case FLD_BOT_TEXT_COLOR:
      snprintf(buf, n, "%s", paletteName(g_cfg.bottomTextColor));
      break;
    case FLD_BOT_ICON_COLOR:
      snprintf(buf, n, "%s", paletteName(g_cfg.bottomIconColor));
      break;
    case FLD_BOT_ICON_TL:
      snprintf(buf, n, "%s", g_cfg.bottomIconTL ? iconKindName(g_cfg.bottomIconTL) : "Авто");
      break;
    case FLD_BOT_ICON_BL:
      snprintf(buf, n, "%s", g_cfg.bottomIconBL ? iconKindName(g_cfg.bottomIconBL) : "Авто");
      break;
    case FLD_BOT_ICON_TR:
      snprintf(buf, n, "%s", g_cfg.bottomIconTR ? iconKindName(g_cfg.bottomIconTR) : "Авто");
      break;
    case FLD_BOT_ICON_BR:
      snprintf(buf, n, "%s", g_cfg.bottomIconBR ? iconKindName(g_cfg.bottomIconBR) : "Авто");
      break;
    case FLD_SPLASH_EN: snprintf(buf, n, "%s", _yn(g_cfg.splashEnabled)); break;
    case FLD_BRIGHT_MODE: snprintf(buf, n, "%s", g_cfg.brightnessMode ? "Авто" : "Ручной"); break;
    case FLD_BRIGHT_MANUAL:
      if (g_cfg.brightnessMode) snprintf(buf, n, "Авто");
      else snprintf(buf, n, "%u%%", (unsigned)g_cfg.brightnessManual);
      break;
    case FLD_BRIGHT_INMIN: snprintf(buf, n, "%u", (unsigned)g_cfg.brightCalInMin); break;
    case FLD_BRIGHT_INMAX: snprintf(buf, n, "%u", (unsigned)g_cfg.brightCalInMax); break;
    case FLD_BRIGHT_OUTMIN: snprintf(buf, n, "%u%%", (unsigned)g_cfg.brightCalOutMin); break;
    case FLD_BRIGHT_OUTMAX: snprintf(buf, n, "%u%%", (unsigned)g_cfg.brightCalOutMax); break;

    // --- limiters / eco
    case FLD_SPEEDLIMIT_EN: snprintf(buf, n, "%s", _yn(g_cfg.speedLimitEnabled)); break;
    case FLD_SPEEDLIMIT_SND: snprintf(buf, n, "%s", _yn(g_cfg.speedLimitSound)); break;
    case FLD_SPEEDLIMIT_KMH: snprintf(buf, n, "%u км/ч", (unsigned)g_cfg.speedLimitKmh); break;
    case FLD_TIRE_EN: snprintf(buf, n, "%s", _yn(g_cfg.tireIndexEnabled)); break;
    case FLD_TIRE_SND: snprintf(buf, n, "%s", _yn(g_cfg.tireIndexSound)); break;
    case FLD_TIRE_KMH: snprintf(buf, n, "%u км/ч", (unsigned)g_cfg.tireIndexKmh); break;
    case FLD_ECO_EN: snprintf(buf, n, "%s", _yn(g_cfg.ecoEnabled)); break;
    case FLD_ECO_LIMIT: snprintf(buf, n, "%.1f л/100", g_cfg.ecoLimitX10 / 10.0f); break;

    // --- calibration
    case FLD_BATTERY_CORR:
      snprintf(buf, n, "%+.1f В", g_cfg.batteryCorrX10 / 10.0f);
      break;
    case FLD_SPEED_CORR: snprintf(buf, n, "%u%%", (unsigned)g_cfg.speedCorr); break;
    case FLD_CRUISE_CORR: snprintf(buf, n, "%u%%", (unsigned)g_cfg.cruiseCorr); break;
    case FLD_CONS_COEFF: snprintf(buf, n, "%.3f", g_cfg.consCoeffX1000 / 1000.0f); break;
    case FLD_BOOST_MODE:
      snprintf(buf, n, "%s", g_cfg.boostMode < 8 ? kBoostNames[g_cfg.boostMode] : "?");
      break;
    case FLD_SPEED_SOURCE:
      snprintf(buf, n, "%s", g_cfg.speedSource < 2 ? kSpeedSrcNames[g_cfg.speedSource] : "?");
      break;
    case FLD_AUTO_GEAR_MODE:
      snprintf(buf, n, "%s", g_cfg.autoGearMode < 3 ? kAutoGearNames[g_cfg.autoGearMode] : "?");
      break;
    case FLD_GEAR_UP: snprintf(buf, n, "%u об/мин", (unsigned)g_cfg.gearUpRpm); break;
    case FLD_GEAR_DOWN: snprintf(buf, n, "%u об/мин", (unsigned)g_cfg.gearDownRpm); break;
    case FLD_GEAR_CRIT: snprintf(buf, n, "%u об/мин", (unsigned)g_cfg.gearCritRpm); break;
    case FLD_GEAR_ASSIST_EN: snprintf(buf, n, "%s", _yn(g_cfg.gearAssistEnabled)); break;
    case FLD_GEARBOX_AUTO: snprintf(buf, n, "%s", g_veh.st.gearboxAuto ? "АКПП" : "МКПП"); break;
    case FLD_FINAL_DRIVE: snprintf(buf, n, "%.3f", g_cfg.finalDrive); break;
    case FLD_GEAR_RATIO:
      if (arg >= 0 && arg < 6) snprintf(buf, n, "%.3f", g_cfg.gearRatios[arg]);
      else snprintf(buf, n, "—");
      break;

    // --- navigation / coffee / misc
    case FLD_NAVI_EN: snprintf(buf, n, "%s", _yn(g_cfg.naviEnabled)); break;
    case FLD_NAVI_AUTO: snprintf(buf, n, "%s", _yn(g_cfg.naviAuto)); break;
    case FLD_COFFEE_T_EN: snprintf(buf, n, "%s", _yn(g_cfg.coffeeTimeEnabled)); break;
    case FLD_COFFEE_T_MIN: snprintf(buf, n, "%u мин", (unsigned)g_cfg.coffeeTimeMin); break;
    case FLD_COFFEE_D_EN: snprintf(buf, n, "%s", _yn(g_cfg.coffeeDistEnabled)); break;
    case FLD_COFFEE_D_KM: snprintf(buf, n, "%u км", (unsigned)g_cfg.coffeeDistKm); break;
    case FLD_MENU_TO_EN: snprintf(buf, n, "%s", _yn(g_cfg.menuTimeoutEnabled)); break;
    case FLD_MENU_TO_SEC: snprintf(buf, n, "%u с", (unsigned)g_cfg.menuTimeoutSec); break;
    case FLD_MSG_TO_EN: snprintf(buf, n, "%s", _yn(g_cfg.msgTimeoutEnabled)); break;
    case FLD_MSG_TO_SEC: snprintf(buf, n, "%u с", (unsigned)g_cfg.msgTimeoutSec); break;
    case FLD_BLINK: snprintf(buf, n, "%s", _yn(g_cfg.blinkIcons)); break;
    case FLD_SEATBELT: snprintf(buf, n, "%s", _yn(g_cfg.seatbeltWarn)); break;
    case FLD_MIRROR: snprintf(buf, n, "%s", _yn(g_cfg.mirrorControl)); break;
    case FLD_SS_EN: snprintf(buf, n, "%s", _yn(g_cfg.screensaverEnabled)); break;
    case FLD_SS_SEC: snprintf(buf, n, "%u с", (unsigned)g_cfg.screensaverSec); break;

    // --- comfort / light / service blocks
    case FLD_COMINGHOME: snprintf(buf, n, "%u с", (unsigned)g_cfg.comingHomeSec); break;
    case FLD_LEAVINGHOME: snprintf(buf, n, "%u с", (unsigned)g_cfg.leavingHomeSec); break;
    case FLD_COMFORT_TURNS: snprintf(buf, n, "%u", (unsigned)g_cfg.comfortTurns); break;
    case FLD_DAYTIME: snprintf(buf, n, "%s", _yn(g_cfg.daytimeLights)); break;
    case FLD_FOOTWELL: snprintf(buf, n, "%u%%", (unsigned)g_cfg.footwellBright); break;
    case FLD_WIPER_F: snprintf(buf, n, "%s", _yn(g_cfg.wiperFront)); break;
    case FLD_WIPER_R: snprintf(buf, n, "%s", _yn(g_cfg.wiperRear)); break;
    case FLD_COMFORT_WIN: snprintf(buf, n, "%s", _yn(g_cfg.comfortWindows)); break;
    case FLD_DOOR_LOCKS: snprintf(buf, n, "%s", _yn(g_cfg.doorLocks)); break;
    case FLD_TPMS_EN: snprintf(buf, n, "%s", _yn(g_cfg.tpmsEnabled)); break;
    case FLD_SUSP_EN: snprintf(buf, n, "%s", _yn(g_cfg.suspensionEnabled)); break;
    case FLD_PDC_EN: snprintf(buf, n, "%s", _yn(g_cfg.pdcEnabled)); break;

    // --- services (arg = index)
    case FLD_SVC_EN:
      if (arg >= 0 && arg < MAX_SERVICES) snprintf(buf, n, "%s", _yn(g_cfg.services[arg].enabled));
      break;
    case FLD_SVC_BYHOURS:
      if (arg >= 0 && arg < MAX_SERVICES)
        snprintf(buf, n, "%s", g_cfg.services[arg].byHours ? "Моточасы" : "Километры");
      break;
    case FLD_SVC_INTERVAL:
      if (arg >= 0 && arg < MAX_SERVICES)
        snprintf(buf, n, "%.0f %s", g_cfg.services[arg].interval,
                 g_cfg.services[arg].byHours ? "ч" : "км");
      break;
    case FLD_SVC_REMAIN:
      if (arg >= 0 && arg < MAX_SERVICES)
        snprintf(buf, n, "%.0f %s", g_cfg.services[arg].remaining,
                 g_cfg.services[arg].byHours ? "ч" : "км");
      break;
    case FLD_SVC_WARN:
      if (arg >= 0 && arg < MAX_SERVICES)
        snprintf(buf, n, "%.0f %s", g_cfg.services[arg].warn,
                 g_cfg.services[arg].byHours ? "ч" : "км");
      break;

    // --- OBD param config (arg = param index)
    case FLD_OBD_MASTER: snprintf(buf, n, "%s", _yn(g_cfg.obdEnabled)); break;
    case FLD_OBD_EN:
      if (arg >= 0 && arg < OBD_PARAMS) snprintf(buf, n, "%s", _yn(g_cfg.obd[arg].enabled));
      break;
    case FLD_OBD_P_EN:
      if (arg >= 0 && arg < OBD_PARAMS) snprintf(buf, n, "%s", _yn(g_cfg.obd[arg].enabled));
      break;
    case FLD_OBD_ECU:
      if (arg >= 0 && arg < OBD_PARAMS) snprintf(buf, n, "%s", Vehicle::ecuName(g_cfg.obd[arg].ecu));
      break;
    case FLD_OBD_GROUP:
      if (arg >= 0 && arg < OBD_PARAMS)
        snprintf(buf, n, "Группа %03u", (unsigned)g_cfg.obd[arg].group);
      break;
    case FLD_OBD_FIELD:
      if (arg >= 0 && arg < OBD_PARAMS)
        snprintf(buf, n, "Поле %u", (unsigned)g_cfg.obd[arg].field);
      break;
    case FLD_OBD_TEXT:
      if (arg >= 0 && arg < OBD_PARAMS)
        snprintf(buf, n, "%s", Vehicle::obdTextName(g_cfg.obd[arg].textIdx));
      break;
    case FLD_OBD_ICON:
      if (arg >= 0 && arg < OBD_PARAMS)
        snprintf(buf, n, "%s", Vehicle::obdIconName(g_cfg.obd[arg].iconIdx));
      break;

    // --- profiles (arg = profile index)
    case FLD_PROF_SAVEMAIN:
      if (arg >= 0 && arg < MAX_PROFILES) snprintf(buf, n, "%s", _yn(g_cfg.profiles[arg].saveMain));
      break;
    case FLD_PROF_SAVECOLORS:
      if (arg >= 0 && arg < MAX_PROFILES) snprintf(buf, n, "%s", _yn(g_cfg.profiles[arg].saveColors));
      break;
    case FLD_PROF_SAVEBRIGHT:
      if (arg >= 0 && arg < MAX_PROFILES) snprintf(buf, n, "%s", _yn(g_cfg.profiles[arg].saveBright));
      break;

    // --- system radio choices
    case FLD_LANGUAGE:
      snprintf(buf, n, "%s", g_cfg.language < LANG_COUNT ? kLangNames[g_cfg.language] : "?");
      break;
    case FLD_UNITS:
      snprintf(buf, n, "%s", g_cfg.unitsMode < 4 ? kUnitsPresetNames[g_cfg.unitsMode] : "?");
      break;
    case FLD_UNIT_DIST: snprintf(buf, n, "%s", kDistNames[g_cfg.uDist < 2 ? g_cfg.uDist : 0]); break;
    case FLD_UNIT_VOL: snprintf(buf, n, "%s", kVolNames[g_cfg.uVol < 3 ? g_cfg.uVol : 0]); break;
    case FLD_UNIT_TEMP: snprintf(buf, n, "%s", kTempNames[g_cfg.uTemp < 2 ? g_cfg.uTemp : 0]); break;
    case FLD_UNIT_CURCONS:
      snprintf(buf, n, "%s", kCurConsNames[g_cfg.uCurCons < 3 ? g_cfg.uCurCons : 0]);
      break;
    case FLD_UNIT_AVGCONS:
      snprintf(buf, n, "%s", kAvgConsNames[g_cfg.uAvgCons < 4 ? g_cfg.uAvgCons : 0]);
      break;
    case FLD_UNIT_PRESS: snprintf(buf, n, "%s", kPressNames[g_cfg.uPress < 2 ? g_cfg.uPress : 0]); break;
    case FLD_UNIT_TORQUE:
      snprintf(buf, n, "%s", kTorqueNames[g_cfg.uTorque < 2 ? g_cfg.uTorque : 0]);
      break;

    // --- graphics values
    case FLD_COLOR_PRESET:
      snprintf(buf, n, "%s", g_cfg.colorPreset < 6 ? kColorPresetNames[g_cfg.colorPreset] : "?");
      break;
    case FLD_CUSTOM_COLOR: {
      uint8_t idx = 0;
      switch (arg) {
        case 0: idx = g_cfg.customFont; break;
        case 1: idx = g_cfg.customIcon; break;
        case 2: idx = g_cfg.customAccent; break;
        default: idx = g_cfg.customBg; break;
      }
      snprintf(buf, n, "%s", paletteName(idx));
      break;
    }
    case FLD_BG_MAIN: snprintf(buf, n, "%s", kBgNames[g_cfg.bgMain < BG_STYLE_COUNT ? g_cfg.bgMain : 0]); break;
    case FLD_BG_MENU: snprintf(buf, n, "%s", kBgNames[g_cfg.bgMenu < BG_STYLE_COUNT ? g_cfg.bgMenu : 0]); break;
    case FLD_CAR_STYLE: snprintf(buf, n, "%s", kCarNames[g_cfg.carStyle < 3 ? g_cfg.carStyle : 0]); break;
    case FLD_POWEROFF_MODE:
      snprintf(buf, n, "%s", kPoweroffNames[g_cfg.poweroffMode < 4 ? g_cfg.poweroffMode : 0]);
      break;
    case FLD_SPLASH_STYLE:
      snprintf(buf, n, "%s", kSplashNames[g_cfg.splashStyle < 3 ? g_cfg.splashStyle : 0]);
      break;
    case FLD_HOTKEY:
      if (arg >= 0 && arg < BTN_COUNT) snprintf(buf, n, "%s", hotkeyName(g_cfg.hotkey[arg]));
      break;
    case FLD_TOPPARAM: {
      uint8_t p = arg == 1 ? g_cfg.topParam2 : g_cfg.topParam1;
      snprintf(buf, n, "%s", p ? paramName(p, false) : "—");
      break;
    }
    case FLD_OKPARAM: snprintf(buf, n, "%s", g_cfg.okParam ? paramName(g_cfg.okParam, false) : "—"); break;
    case FLD_BOTPARAM: {
      uint8_t p = P_NONE;
      switch (arg) {
        case 0: p = g_cfg.bottomTL; break;
        case 1: p = g_cfg.bottomBL; break;
        case 2: p = g_cfg.bottomTR; break;
        default: p = g_cfg.bottomBR; break;
      }
      snprintf(buf, n, "%s", p ? paramName(p, false) : "—");
      break;
    }
    case FLD_GRAPH_PARAM:
      if (arg >= 0 && arg < GRAPH_SLOTS)
        snprintf(buf, n, "%s", g_graph.param[arg] ? paramName(g_graph.param[arg], false) : "< Пусто >");
      break;
    case FLD_GRAPH_COLOR:
      if (arg >= 0 && arg < GRAPH_SLOTS) snprintf(buf, n, "%s", paletteName(g_graph.color[arg]));
      break;

    // --- multi-select items (arg = item index)
    case FLD_MID_ITEM: snprintf(buf, n, "%s", _yn(fieldChecked(fld, arg, 0))); break;
    case FLD_OK_ITEM: snprintf(buf, n, "%s", _yn(fieldChecked(fld, arg, 0))); break;
    case FLD_EXT_ITEM: snprintf(buf, n, "%s", _yn(fieldChecked(fld, arg, 0))); break;
    case FLD_HEATER: snprintf(buf, n, "%s", _yn(fieldChecked(fld, arg, 0))); break;
    case FLD_WAITING_ITEM: snprintf(buf, n, "%s", _yn(fieldChecked(fld, arg, 0))); break;
    case FLD_CANMON_ITEM: snprintf(buf, n, "%s", _yn(fieldChecked(fld, arg, 0))); break;
    case FLD_MID_EFFECT: snprintf(buf, n, "%s", _yn(g_cfg.midEffects)); break;
    case FLD_OK_EFFECT: snprintf(buf, n, "%s", _yn(g_cfg.okEffects)); break;
    case FLD_MID_REFLECT: snprintf(buf, n, "%s", _yn(g_cfg.midReflect)); break;
    case FLD_OK_REFLECT: snprintf(buf, n, "%s", _yn(g_cfg.okReflect)); break;

    default:
      (void)unit;
      buf[0] = 0;
      break;
  }
}

// ================================================================ field state
bool fieldChecked(uint16_t fld, int16_t arg, int16_t arg2) {
  switch (fld) {
    // multi-select bit masks
    case FLD_MID_ITEM:
      return arg >= 0 && arg < 32 && (g_cfg.midMask & (1UL << arg)) != 0;
    case FLD_OK_ITEM:
      return arg >= 0 && arg < 32 && (g_cfg.okMask & (1UL << arg)) != 0;
    case FLD_EXT_ITEM:
      return arg >= 0 && arg < 16 && ((g_ui.extMask[arg / 8] >> (arg % 8)) & 1) != 0;
    case FLD_HEATER:
      return arg >= 0 && arg < 8 && ((g_cfg.topHeater >> arg) & 1) != 0;
    case FLD_WAITING_ITEM:
      return arg >= 0 && arg < 8 && ((g_cfg.waitingMask >> arg) & 1) != 0;
    case FLD_CANMON_ITEM:
      return arg >= 0 && arg < 8 && ((g_cfg.canMonMask >> arg) & 1) != 0;

    // radio groups
    case FLD_LANGUAGE: return (int)g_cfg.language == arg2;
    case FLD_UNITS: return (int)g_cfg.unitsMode == arg2;
    case FLD_AUTO_GEAR_MODE: return (int)g_cfg.autoGearMode == arg2;
    case FLD_SPEED_SOURCE: return (int)g_cfg.speedSource == arg2;
    case FLD_BOOST_MODE: return (int)g_cfg.boostMode == arg2;
    case FLD_COLOR_PRESET: return (int)g_cfg.colorPreset == arg2;
    case FLD_POWEROFF_MODE: return (int)g_cfg.poweroffMode == arg2;
    case FLD_BRIGHT_MODE: return (int)g_cfg.brightnessMode == arg2;

    // unit pickers expressed as radio rows
    case FLD_UNIT_DIST: { uint8_t d, v, t, cc, ac, p, tq; unitsCurrent(d, v, t, cc, ac, p, tq); return d == arg2; }
    case FLD_UNIT_VOL: { uint8_t d, v, t, cc, ac, p, tq; unitsCurrent(d, v, t, cc, ac, p, tq); return v == arg2; }
    case FLD_UNIT_TEMP: { uint8_t d, v, t, cc, ac, p, tq; unitsCurrent(d, v, t, cc, ac, p, tq); return t == arg2; }
    case FLD_UNIT_CURCONS: { uint8_t d, v, t, cc, ac, p, tq; unitsCurrent(d, v, t, cc, ac, p, tq); return cc == arg2; }
    case FLD_UNIT_AVGCONS: { uint8_t d, v, t, cc, ac, p, tq; unitsCurrent(d, v, t, cc, ac, p, tq); return ac == arg2; }
    case FLD_UNIT_PRESS: { uint8_t d, v, t, cc, ac, p, tq; unitsCurrent(d, v, t, cc, ac, p, tq); return p == arg2; }
    case FLD_UNIT_TORQUE: { uint8_t d, v, t, cc, ac, p, tq; unitsCurrent(d, v, t, cc, ac, p, tq); return tq == arg2; }

    default: break;
  }
  // plain toggles
  switch (fld) {
    case FLD_TOPRADIO: return g_cfg.topRadio != 0;
    case FLD_TOPICONS: return g_cfg.topIcons != 0;
    case FLD_TOPHEATER: return g_cfg.topHeater != 0;
    case FLD_MID_BIGSPEED: return g_cfg.midBigSpeed != 0;
    case FLD_MID_BARS: return g_cfg.midBars != 0;
    case FLD_MID_EFFECT: return g_cfg.midEffects != 0;
    case FLD_MID_REFLECT: return g_cfg.midReflect != 0;
    case FLD_OK_DATA: return g_cfg.okData != 0;
    case FLD_OK_CHANGEABLE: return g_cfg.okChangeable != 0;
    case FLD_OK_ICONS: return g_cfg.okIcons != 0;
    case FLD_OK_EFFECT: return g_cfg.okEffects != 0;
    case FLD_OK_REFLECT: return g_cfg.okReflect != 0;
    case FLD_BOTTOM_ICONS: return g_cfg.bottomIcons != 0;
    case FLD_SPLASH_EN: return g_cfg.splashEnabled != 0;
    case FLD_SPEEDLIMIT_EN: return g_cfg.speedLimitEnabled != 0;
    case FLD_SPEEDLIMIT_SND: return g_cfg.speedLimitSound != 0;
    case FLD_TIRE_EN: return g_cfg.tireIndexEnabled != 0;
    case FLD_TIRE_SND: return g_cfg.tireIndexSound != 0;
    case FLD_ECO_EN: return g_cfg.ecoEnabled != 0;
    case FLD_GEAR_ASSIST_EN: return g_cfg.gearAssistEnabled != 0;
    case FLD_GEARBOX_AUTO: return g_veh.st.gearboxAuto;
    case FLD_NAVI_EN: return g_cfg.naviEnabled != 0;
    case FLD_NAVI_AUTO: return g_cfg.naviAuto != 0;
    case FLD_COFFEE_T_EN: return g_cfg.coffeeTimeEnabled != 0;
    case FLD_COFFEE_D_EN: return g_cfg.coffeeDistEnabled != 0;
    case FLD_MENU_TO_EN: return g_cfg.menuTimeoutEnabled != 0;
    case FLD_MSG_TO_EN: return g_cfg.msgTimeoutEnabled != 0;
    case FLD_BLINK: return g_cfg.blinkIcons != 0;
    case FLD_SEATBELT: return g_cfg.seatbeltWarn != 0;
    case FLD_MIRROR: return g_cfg.mirrorControl != 0;
    case FLD_SS_EN: return g_cfg.screensaverEnabled != 0;
    case FLD_DAYTIME: return g_cfg.daytimeLights != 0;
    case FLD_WIPER_F: return g_cfg.wiperFront != 0;
    case FLD_WIPER_R: return g_cfg.wiperRear != 0;
    case FLD_COMFORT_WIN: return g_cfg.comfortWindows != 0;
    case FLD_DOOR_LOCKS: return g_cfg.doorLocks != 0;
    case FLD_TPMS_EN: return g_cfg.tpmsEnabled != 0;
    case FLD_SUSP_EN: return g_cfg.suspensionEnabled != 0;
    case FLD_PDC_EN: return g_cfg.pdcEnabled != 0;
    case FLD_OBD_MASTER: return g_cfg.obdEnabled != 0;
    case FLD_OBD_EN:
    case FLD_OBD_P_EN:
      return arg >= 0 && arg < OBD_PARAMS && g_cfg.obd[arg].enabled != 0;
    case FLD_SVC_EN: return arg >= 0 && arg < MAX_SERVICES && g_cfg.services[arg].enabled != 0;
    case FLD_SVC_BYHOURS: return arg >= 0 && arg < MAX_SERVICES && g_cfg.services[arg].byHours != 0;
    case FLD_PROF_SAVEMAIN: return arg >= 0 && arg < MAX_PROFILES && g_cfg.profiles[arg].saveMain != 0;
    case FLD_PROF_SAVECOLORS: return arg >= 0 && arg < MAX_PROFILES && g_cfg.profiles[arg].saveColors != 0;
    case FLD_PROF_SAVEBRIGHT: return arg >= 0 && arg < MAX_PROFILES && g_cfg.profiles[arg].saveBright != 0;
    default: break;
  }
  return false;
}

void fieldSet(uint16_t fld, int16_t arg, int16_t arg2) {
  switch (fld) {
    // multi-select bit toggles
    case FLD_MID_ITEM:
      if (arg >= 0 && arg < 32) g_cfg.midMask ^= (1UL << arg);
      markChanged();
      return;
    case FLD_OK_ITEM:
      if (arg >= 0 && arg < 32) g_cfg.okMask ^= (1UL << arg);
      markChanged();
      return;
    case FLD_EXT_ITEM:
      if (arg >= 0 && arg < 16) g_ui.extMask[arg / 8] ^= (uint8_t)(1 << (arg % 8));
      g_ui.dirty = true;
      return;
    case FLD_HEATER:
      if (arg >= 0 && arg < 8) g_cfg.topHeater ^= (uint8_t)(1 << arg);
      markChanged();
      return;
    case FLD_WAITING_ITEM:
      if (arg >= 0 && arg < 8) g_cfg.waitingMask ^= (uint8_t)(1 << arg);
      markChanged();
      return;
    case FLD_CANMON_ITEM:
      if (arg >= 0 && arg < 8) g_cfg.canMonMask ^= (uint8_t)(1 << arg);
      markChanged();
      return;

    // radio groups (arg2 = option)
    case FLD_LANGUAGE:
      if (arg2 >= 0 && arg2 < LANG_COUNT) g_cfg.language = (uint8_t)arg2;
      markChanged();
      return;
    case FLD_UNITS:
      if (arg2 >= 0 && arg2 < 4) {
        g_cfg.unitsMode = (uint8_t)arg2;
        if (arg2 != UNITS_CUSTOM) unitsApplyPreset();
      }
      markChanged();
      return;
    case FLD_UNIT_DIST: g_cfg.uDist = (uint8_t)constrain(arg2, 0, 1); g_cfg.unitsMode = UNITS_CUSTOM; break;
    case FLD_UNIT_VOL: g_cfg.uVol = (uint8_t)constrain(arg2, 0, 2); g_cfg.unitsMode = UNITS_CUSTOM; break;
    case FLD_UNIT_TEMP: g_cfg.uTemp = (uint8_t)constrain(arg2, 0, 1); g_cfg.unitsMode = UNITS_CUSTOM; break;
    case FLD_UNIT_CURCONS: g_cfg.uCurCons = (uint8_t)constrain(arg2, 0, 2); g_cfg.unitsMode = UNITS_CUSTOM; break;
    case FLD_UNIT_AVGCONS: g_cfg.uAvgCons = (uint8_t)constrain(arg2, 0, 3); g_cfg.unitsMode = UNITS_CUSTOM; break;
    case FLD_UNIT_PRESS: g_cfg.uPress = (uint8_t)constrain(arg2, 0, 1); g_cfg.unitsMode = UNITS_CUSTOM; break;
    case FLD_UNIT_TORQUE: g_cfg.uTorque = (uint8_t)constrain(arg2, 0, 1); g_cfg.unitsMode = UNITS_CUSTOM; break;
    case FLD_AUTO_GEAR_MODE:
      if (arg2 >= 0 && arg2 < 3) g_cfg.autoGearMode = (uint8_t)arg2;
      markChanged();
      return;
    case FLD_SPEED_SOURCE:
      if (arg2 >= 0 && arg2 < 2) g_cfg.speedSource = (uint8_t)arg2;
      markChanged();
      return;
    case FLD_BOOST_MODE:
      if (arg2 >= 0 && arg2 < 8) g_cfg.boostMode = (uint8_t)arg2;
      markChanged();
      return;
    case FLD_COLOR_PRESET:
      if (arg2 >= 0 && arg2 < 6) g_cfg.colorPreset = (uint8_t)arg2;
      markChanged(true);
      return;
    case FLD_POWEROFF_MODE:
      if (arg2 >= 0 && arg2 < 4) g_cfg.poweroffMode = (uint8_t)arg2;
      markChanged();
      return;
    case FLD_BRIGHT_MODE:
      if (arg2 >= 0 && arg2 < 2) g_cfg.brightnessMode = (uint8_t)arg2;
      markChanged(false, true);
      return;

    // plain toggles
    case FLD_TOPRADIO: g_cfg.topRadio = !g_cfg.topRadio; break;
    case FLD_TOPICONS: g_cfg.topIcons = !g_cfg.topIcons; break;
    case FLD_TOPHEATER: g_cfg.topHeater = g_cfg.topHeater ? 0 : 1; break;
    case FLD_MID_BIGSPEED: g_cfg.midBigSpeed = !g_cfg.midBigSpeed; break;
    case FLD_MID_BARS: g_cfg.midBars = !g_cfg.midBars; break;
    case FLD_MID_EFFECT: g_cfg.midEffects = !g_cfg.midEffects; break;
    case FLD_MID_REFLECT: g_cfg.midReflect = !g_cfg.midReflect; break;
    case FLD_OK_DATA: g_cfg.okData = !g_cfg.okData; break;
    case FLD_OK_CHANGEABLE: g_cfg.okChangeable = !g_cfg.okChangeable; break;
    case FLD_OK_ICONS: g_cfg.okIcons = !g_cfg.okIcons; break;
    case FLD_OK_EFFECT: g_cfg.okEffects = !g_cfg.okEffects; break;
    case FLD_OK_REFLECT: g_cfg.okReflect = !g_cfg.okReflect; break;
    case FLD_BOTTOM_ICONS: g_cfg.bottomIcons = !g_cfg.bottomIcons; break;
    case FLD_SPLASH_EN: g_cfg.splashEnabled = !g_cfg.splashEnabled; break;
    case FLD_SPEEDLIMIT_EN: g_cfg.speedLimitEnabled = !g_cfg.speedLimitEnabled; break;
    case FLD_SPEEDLIMIT_SND: g_cfg.speedLimitSound = !g_cfg.speedLimitSound; break;
    case FLD_TIRE_EN: g_cfg.tireIndexEnabled = !g_cfg.tireIndexEnabled; break;
    case FLD_TIRE_SND: g_cfg.tireIndexSound = !g_cfg.tireIndexSound; break;
    case FLD_ECO_EN: g_cfg.ecoEnabled = !g_cfg.ecoEnabled; break;
    case FLD_GEAR_ASSIST_EN: g_cfg.gearAssistEnabled = !g_cfg.gearAssistEnabled; break;
    case FLD_GEARBOX_AUTO: g_veh.setAutoGearbox(!g_veh.st.gearboxAuto); break;
    case FLD_NAVI_EN: g_cfg.naviEnabled = !g_cfg.naviEnabled; break;
    case FLD_NAVI_AUTO: g_cfg.naviAuto = !g_cfg.naviAuto; break;
    case FLD_COFFEE_T_EN: g_cfg.coffeeTimeEnabled = !g_cfg.coffeeTimeEnabled; break;
    case FLD_COFFEE_D_EN: g_cfg.coffeeDistEnabled = !g_cfg.coffeeDistEnabled; break;
    case FLD_MENU_TO_EN: g_cfg.menuTimeoutEnabled = !g_cfg.menuTimeoutEnabled; break;
    case FLD_MSG_TO_EN: g_cfg.msgTimeoutEnabled = !g_cfg.msgTimeoutEnabled; break;
    case FLD_BLINK: g_cfg.blinkIcons = !g_cfg.blinkIcons; break;
    case FLD_SEATBELT: g_cfg.seatbeltWarn = !g_cfg.seatbeltWarn; break;
    case FLD_MIRROR: g_cfg.mirrorControl = !g_cfg.mirrorControl; break;
    case FLD_SS_EN: g_cfg.screensaverEnabled = !g_cfg.screensaverEnabled; break;
    case FLD_DAYTIME: g_cfg.daytimeLights = !g_cfg.daytimeLights; break;
    case FLD_WIPER_F: g_cfg.wiperFront = !g_cfg.wiperFront; break;
    case FLD_WIPER_R: g_cfg.wiperRear = !g_cfg.wiperRear; break;
    case FLD_COMFORT_WIN: g_cfg.comfortWindows = !g_cfg.comfortWindows; break;
    case FLD_DOOR_LOCKS: g_cfg.doorLocks = !g_cfg.doorLocks; break;
    case FLD_TPMS_EN: g_cfg.tpmsEnabled = !g_cfg.tpmsEnabled; g_veh.setTpms(g_cfg.tpmsEnabled); break;
    case FLD_SUSP_EN: g_cfg.suspensionEnabled = !g_cfg.suspensionEnabled; break;
    case FLD_PDC_EN: g_cfg.pdcEnabled = !g_cfg.pdcEnabled; break;
    case FLD_OBD_MASTER: g_cfg.obdEnabled = !g_cfg.obdEnabled; break;
    case FLD_OBD_EN:
    case FLD_OBD_P_EN:
      if (arg >= 0 && arg < OBD_PARAMS) g_cfg.obd[arg].enabled = !g_cfg.obd[arg].enabled;
      break;
    case FLD_SVC_EN:
      if (arg >= 0 && arg < MAX_SERVICES) g_cfg.services[arg].enabled = !g_cfg.services[arg].enabled;
      break;
    case FLD_SVC_BYHOURS:
      if (arg >= 0 && arg < MAX_SERVICES) g_cfg.services[arg].byHours = !g_cfg.services[arg].byHours;
      break;
    case FLD_PROF_SAVEMAIN:
      if (arg >= 0 && arg < MAX_PROFILES) g_cfg.profiles[arg].saveMain = !g_cfg.profiles[arg].saveMain;
      break;
    case FLD_PROF_SAVECOLORS:
      if (arg >= 0 && arg < MAX_PROFILES) g_cfg.profiles[arg].saveColors = !g_cfg.profiles[arg].saveColors;
      break;
    case FLD_PROF_SAVEBRIGHT:
      if (arg >= 0 && arg < MAX_PROFILES) g_cfg.profiles[arg].saveBright = !g_cfg.profiles[arg].saveBright;
      break;

    default:
      fieldAdjust(fld, arg, +1);
      return;
  }
  markChanged();
}

static int adjInt(int v, int lo, int hi, int step, int dir) {
  v += step * dir;
  if (v < lo) v = lo;
  if (v > hi) v = hi;
  return v;
}
static float adjFloat(float v, float lo, float hi, float step, int dir) {
  v += step * dir;
  if (v < lo) v = lo;
  if (v > hi) v = hi;
  return v;
}

void fieldAdjust(uint16_t fld, int16_t arg, int8_t dir) {
  int d = dir >= 0 ? 1 : -1;
  bool theme = false, bright = false, units = false;
  switch (fld) {
    case FLD_BRIGHT_MANUAL: g_cfg.brightnessManual = adjInt(g_cfg.brightnessManual, 0, 100, 5, d); bright = true; break;
    case FLD_BRIGHT_INMIN: g_cfg.brightCalInMin = adjInt(g_cfg.brightCalInMin, 0, 100, 5, d); bright = true; break;
    case FLD_BRIGHT_INMAX: g_cfg.brightCalInMax = adjInt(g_cfg.brightCalInMax, 0, 100, 5, d); bright = true; break;
    case FLD_BRIGHT_OUTMIN: g_cfg.brightCalOutMin = adjInt(g_cfg.brightCalOutMin, 0, 100, 5, d); bright = true; break;
    case FLD_BRIGHT_OUTMAX: g_cfg.brightCalOutMax = adjInt(g_cfg.brightCalOutMax, 0, 100, 5, d); bright = true; break;
    case FLD_SPEEDLIMIT_KMH: g_cfg.speedLimitKmh = adjInt(g_cfg.speedLimitKmh, 30, 300, 5, d); break;
    case FLD_TIRE_KMH: g_cfg.tireIndexKmh = adjInt(g_cfg.tireIndexKmh, 30, 350, 5, d); break;
    case FLD_ECO_LIMIT: g_cfg.ecoLimitX10 = adjInt(g_cfg.ecoLimitX10, 5, 300, 5, d); break;
    case FLD_BATTERY_CORR: g_cfg.batteryCorrX10 = adjInt(g_cfg.batteryCorrX10, -30, 30, 1, d); break;
    case FLD_SPEED_CORR: g_cfg.speedCorr = adjInt(g_cfg.speedCorr, 80, 120, 1, d); break;
    case FLD_CRUISE_CORR: g_cfg.cruiseCorr = adjInt(g_cfg.cruiseCorr, 80, 120, 1, d); break;
    case FLD_CONS_COEFF: g_cfg.consCoeffX1000 = adjInt(g_cfg.consCoeffX1000, 500, 1500, 10, d); break;
    case FLD_MID_BAR_LEN: g_cfg.midBarLen = adjInt(g_cfg.midBarLen, 40, 240, 10, d); break;
    case FLD_MID_BAR_WIDTH: g_cfg.midBarWidth = adjInt(g_cfg.midBarWidth, 3, 24, 1, d); break;
    case FLD_MID_BAR_COLOR:
      g_cfg.midBarColor = (uint8_t)((g_cfg.midBarColor + (d > 0 ? 1 : COLOR_PALETTE_COUNT - 1)) % COLOR_PALETTE_COUNT);
      break;
    case FLD_GEAR_UP: g_cfg.gearUpRpm = adjInt(g_cfg.gearUpRpm, 1500, 7000, 100, d); break;
    case FLD_GEAR_DOWN: g_cfg.gearDownRpm = adjInt(g_cfg.gearDownRpm, 800, 5000, 100, d); break;
    case FLD_GEAR_CRIT: g_cfg.gearCritRpm = adjInt(g_cfg.gearCritRpm, 2000, 8000, 100, d); break;
    case FLD_FINAL_DRIVE: g_cfg.finalDrive = adjFloat(g_cfg.finalDrive, 2.0f, 6.0f, 0.01f, d); break;
    case FLD_GEAR_RATIO:
      if (arg >= 0 && arg < 6)
        g_cfg.gearRatios[arg] = adjFloat(g_cfg.gearRatios[arg], 0.4f, 6.0f, 0.01f, d);
      break;
    case FLD_COFFEE_T_MIN: g_cfg.coffeeTimeMin = adjInt(g_cfg.coffeeTimeMin, 15, 600, 15, d); break;
    case FLD_COFFEE_D_KM: g_cfg.coffeeDistKm = adjInt(g_cfg.coffeeDistKm, 50, 2000, 50, d); break;
    case FLD_MENU_TO_SEC: g_cfg.menuTimeoutSec = adjInt(g_cfg.menuTimeoutSec, 1, 60, 1, d); break;
    case FLD_MSG_TO_SEC: g_cfg.msgTimeoutSec = adjInt(g_cfg.msgTimeoutSec, 1, 30, 1, d); break;
    case FLD_SS_SEC: g_cfg.screensaverSec = adjInt(g_cfg.screensaverSec, 5, 600, 5, d); break;
    case FLD_COMINGHOME: g_cfg.comingHomeSec = adjInt(g_cfg.comingHomeSec, 0, 60, 1, d); break;
    case FLD_LEAVINGHOME: g_cfg.leavingHomeSec = adjInt(g_cfg.leavingHomeSec, 0, 60, 1, d); break;
    case FLD_COMFORT_TURNS: g_cfg.comfortTurns = adjInt(g_cfg.comfortTurns, 0, 3, 1, d); break;
    case FLD_FOOTWELL: g_cfg.footwellBright = adjInt(g_cfg.footwellBright, 0, 100, 10, d); break;

    // services
    case FLD_SVC_INTERVAL:
    case FLD_SVC_REMAIN:
    case FLD_SVC_WARN:
      if (arg >= 0 && arg < MAX_SERVICES) {
        ServiceItem &s = g_cfg.services[arg];
        int step = s.byHours ? 10 : 100;
        if (fld == FLD_SVC_INTERVAL) {
          s.interval = adjFloat(s.interval, step, 200000, step, d);
          if (s.remaining > s.interval) s.remaining = s.interval;
          if (s.warn > s.interval) s.warn = s.interval;
        } else if (fld == FLD_SVC_REMAIN) {
          s.remaining = adjFloat(s.remaining, 0, s.interval, step, d);
        } else {
          int wstep = s.byHours ? 5 : 100;
          s.warn = adjFloat(s.warn, wstep, s.interval / 2 > wstep ? s.interval / 2 : wstep, wstep, d);
        }
      }
      break;

    // cyclic settings
    case FLD_CUSTOM_COLOR: {
      uint8_t *ptr = &g_cfg.customAccent;
      if (arg == 0) ptr = &g_cfg.customFont;
      else if (arg == 1) ptr = &g_cfg.customIcon;
      else if (arg == 2) ptr = &g_cfg.customAccent;
      else if (arg == 3) ptr = &g_cfg.customBg;
      *ptr = (uint8_t)((*ptr + (d > 0 ? 1 : COLOR_PALETTE_COUNT - 1)) % COLOR_PALETTE_COUNT);
      g_cfg.colorPreset = 5;
      theme = true;
      break;
    }
    case FLD_BG_MAIN: g_cfg.bgMain = (uint8_t)((g_cfg.bgMain + (d > 0 ? 1 : BG_STYLE_COUNT - 1)) % BG_STYLE_COUNT); theme = true; break;
    case FLD_BG_MENU: g_cfg.bgMenu = (uint8_t)((g_cfg.bgMenu + (d > 0 ? 1 : BG_STYLE_COUNT - 1)) % BG_STYLE_COUNT); theme = true; break;
    case FLD_CAR_STYLE: g_cfg.carStyle = (uint8_t)((g_cfg.carStyle + (d > 0 ? 1 : 2)) % 3); break;
    case FLD_POWEROFF_MODE:
      g_cfg.poweroffMode = (uint8_t)((g_cfg.poweroffMode + (d > 0 ? 1 : 3)) % 4);
      break;
    case FLD_SPLASH_STYLE:
      g_cfg.splashStyle = (uint8_t)((g_cfg.splashStyle + (d > 0 ? 1 : 2)) % 3);
      break;
    case FLD_COLOR_PRESET:
      g_cfg.colorPreset = (uint8_t)((g_cfg.colorPreset + (d > 0 ? 1 : 5)) % 6);
      theme = true;
      break;
    case FLD_BRIGHT_MODE: g_cfg.brightnessMode = !g_cfg.brightnessMode; bright = true; break;
    case FLD_SPEED_SOURCE: g_cfg.speedSource = (uint8_t)((g_cfg.speedSource + (d > 0 ? 1 : 1)) % 2); break;
    case FLD_BOOST_MODE: g_cfg.boostMode = (uint8_t)((g_cfg.boostMode + (d > 0 ? 1 : 7)) % 8); break;
    case FLD_AUTO_GEAR_MODE:
      g_cfg.autoGearMode = (uint8_t)((g_cfg.autoGearMode + (d > 0 ? 1 : 2)) % 3);
      break;

    // units: any manual change switches to custom
    case FLD_UNIT_DIST: g_cfg.uDist = (uint8_t)((g_cfg.uDist + (d > 0 ? 1 : 1)) % 2); units = true; break;
    case FLD_UNIT_VOL: g_cfg.uVol = (uint8_t)((g_cfg.uVol + (d > 0 ? 1 : 2)) % 3); units = true; break;
    case FLD_UNIT_TEMP: g_cfg.uTemp = (uint8_t)((g_cfg.uTemp + (d > 0 ? 1 : 1)) % 2); units = true; break;
    case FLD_UNIT_CURCONS: g_cfg.uCurCons = (uint8_t)((g_cfg.uCurCons + (d > 0 ? 1 : 2)) % 3); units = true; break;
    case FLD_UNIT_AVGCONS: g_cfg.uAvgCons = (uint8_t)((g_cfg.uAvgCons + (d > 0 ? 1 : 3)) % 4); units = true; break;
    case FLD_UNIT_PRESS: g_cfg.uPress = (uint8_t)((g_cfg.uPress + (d > 0 ? 1 : 1)) % 2); units = true; break;
    case FLD_UNIT_TORQUE: g_cfg.uTorque = (uint8_t)((g_cfg.uTorque + (d > 0 ? 1 : 1)) % 2); units = true; break;

    default:
      return;
  }
  if (units) g_cfg.unitsMode = UNITS_CUSTOM;
  markChanged(theme, bright);
}

// ================================================================ menu tree
static void beginMenu(MenuView &mv, const char *title) {
  uint8_t cur = mv.cursor;
  uint8_t scr = mv.scroll;
  memset(&mv, 0, sizeof(mv));
  mv.cursor = cur;
  mv.scroll = scr;
  mv.list = true;
  snprintf(mv.title, sizeof(mv.title), "%s", title ? title : "");
}

static void finishMenu(MenuView &mv) {
  if (mv.count == 0) {
    mv.cursor = 0;
    mv.scroll = 0;
    return;
  }
  if (mv.cursor >= mv.count) mv.cursor = mv.count - 1;
  if (mv.cursor < mv.scroll) mv.scroll = mv.cursor;
  if (mv.cursor >= mv.scroll + VIS_ROWS) mv.scroll = mv.cursor - VIS_ROWS + 1;
  if (mv.scroll + VIS_ROWS > mv.count) mv.scroll = mv.count > VIS_ROWS ? mv.count - VIS_ROWS : 0;
}

bool isMenuScreen(uint16_t scr) {
  switch (scr) {
    case SCR_MENU_MAIN:
    case SCR_MEAS:
    case SCR_SETTINGS:
    case SCR_GRAPHICS:
    case SCR_MAINSCREEN:
    case SCR_DIAG:
    case SCR_SYSTEM:
    case SCR_SERVICE:
    case SCR_SERVICE_EDIT:
    case SCR_SPEEDLIMIT:
    case SCR_TIREINDEX:
    case SCR_ECO:
    case SCR_CALIB:
    case SCR_GEARBOX_MODE:
    case SCR_GEARS:
    case SCR_NAVI_SET:
    case SCR_COFFEE:
    case SCR_OTHER:
    case SCR_UNITS:
    case SCR_CAL_BATTERY:
    case SCR_CAL_SPEED_SRC:
    case SCR_CAL_SPEED:
    case SCR_CAL_CRUISE:
    case SCR_CAL_CONS:
    case SCR_CAL_BOOST:
    case SCR_CAL_MKPP:
    case SCR_PROFILES:
    case SCR_PROFILE_EDIT:
    case SCR_BG:
    case SCR_COLORS:
    case SCR_COLOR_CUSTOM:
    case SCR_TOPLINE:
    case SCR_TOP_HEATERS:
    case SCR_MIDAREA:
    case SCR_MID_ITEMS:
    case SCR_MID_EFFECTS:
    case SCR_OKAREA:
    case SCR_OK_ITEMS:
    case SCR_OK_EFFECTS:
    case SCR_BOTTOMAREA:
    case SCR_BOTTOM_ITEMS:
    case SCR_HOTKEYS:
    case SCR_HOTKEY_EDIT:
    case SCR_SPLASH_CFG:
    case SCR_POWEROFF:
    case SCR_WAITING:
    case SCR_BRIGHTNESS:
    case SCR_BRIGHT_CAL:
    case SCR_CARIMAGE:
    case SCR_GRAPHS:
    case SCR_GRAPH_CFG:
    case SCR_GRAPH_SLOT:
    case SCR_ECU_SELECT:
    case SCR_ECU_INFO:
    case SCR_FAULTS:
    case SCR_OBD_CFG:
    case SCR_OBD_PARAM:
    case SCR_LIGHT:
    case SCR_COMFORT:
    case SCR_TPMS:
    case SCR_SUSP_SET:
    case SCR_CANMON:
    case SCR_SCREENSAVE:
    case SCR_MOTORINFO:
    case SCR_FIRMWARE:
    case SCR_DEBUG:
      return true;
    default:
      return false;
  }
}

bool isCustomListScreen(uint16_t scr) {
  switch (scr) {
    case SCR_TRIP1:
    case SCR_TRIP2:
    case SCR_TRIP_SUM:
    case SCR_EXT:
    case SCR_OIL:
    case SCR_POWER:
    case SCR_ACCEL:
    case SCR_GRAPH_VIEW:
    case SCR_GAUGES:
    case SCR_GROUP:
    case SCR_GROUP_GRAPH:
    case SCR_FAULT_DETAIL:
    case SCR_MESSAGES:
      return true;
    default:
      return false;
  }
}

static void buildServiceEdit(MenuView &mv) {
  if (g_ui.selectedService >= 0 && g_ui.selectedService < MAX_SERVICES) {
    int16_t i = g_ui.selectedService;
    beginMenu(mv, g_cfg.services[i].name);
    addToggle(mv, "Включено", FLD_SVC_EN, i);
    addToggle(mv, "В моточасах", FLD_SVC_BYHOURS, i);
    addValue(mv, "Интервал", FLD_SVC_INTERVAL, i);
    addValue(mv, "Остаток", FLD_SVC_REMAIN, i);
    addValue(mv, "Предупреждение", FLD_SVC_WARN, i);
    addAction(mv, "Сбросить остаток", ACT_SERVICE_RESET, i);
    addBack(mv);
    return;
  }
  beginMenu(mv, "Настроить сервис");
  for (uint8_t i = 0; i < MAX_SERVICES; i++) {
    MenuRow &r = addBase(mv, RK_SUBMENU, g_cfg.services[i].name);
    r.action = ACT_SVC_EDIT;
    r.arg = i;
    r.enabled = g_cfg.services[i].enabled != 0;
    snprintf(r.value, sizeof(r.value), "%s", g_cfg.services[i].enabled ? ">" : "выкл");
  }
  addBack(mv);
}

static void buildFaults(MenuView &mv) {
  char t[48];
  snprintf(t, sizeof(t), "Ошибки: %s", Vehicle::ecuName(g_ui.ecuSelected));
  beginMenu(mv, t);
  uint8_t n = g_veh.faultCount();
  bool any = false;
  for (uint8_t i = 0; i < n; i++) {
    const Fault *f = g_veh.faultAt(i);
    if (!f || f->ecu != g_ui.ecuSelected) continue;
    MenuRow &r = addBase(mv, RK_ACTION, f->code);
    r.action = ACT_FAULT_DETAIL;
    r.arg = i;
    snprintf(r.hint, sizeof(r.hint), "%s", f->desc);
    any = true;
  }
  if (!any) addInfo(mv, "Неисправностей нет", "");
  addBack(mv);
}

void menuBuild(uint16_t scr) {
  MenuView &mv = g_ui.mv;
  switch (scr) {
    case SCR_MENU_MAIN: {
      beginMenu(mv, "Меню");
      addSub(mv, "Измерения", SCR_MEAS);
      addSub(mv, "Параметры", SCR_SETTINGS);
      addSub(mv, "Графика", SCR_GRAPHICS);
      addSub(mv, "Диагностика", SCR_DIAG);
      char b[12];
      snprintf(b, sizeof(b), "%u", (unsigned)g_ui.msgCount);
      addSub(mv, "Сообщения", SCR_MESSAGES, g_ui.msgCount ? b : ">");
      addSub(mv, "Служебные", SCR_SYSTEM);
      addSub(mv, "Сервис", SCR_SERVICE);
      {
        MenuRow &r = addBase(mv, RK_BACK, "Выход");
        r.action = ACT_BACK;
        snprintf(r.value, sizeof(r.value), ">");
      }
      break;
    }
    case SCR_MEAS:
      beginMenu(mv, "Измерения");
      addSub(mv, "Данные БК1", SCR_TRIP1);
      addSub(mv, "Данные БК2", SCR_TRIP2);
      addSub(mv, "Общие данные", SCR_TRIP_SUM);
      addSub(mv, "Дополн. данные", SCR_EXT);
      addSub(mv, "Уровень масла", SCR_OIL);
      addSub(mv, "Мощность", SCR_POWER);
      addSub(mv, "Разгон", SCR_ACCEL);
      addSub(mv, "Графики", SCR_GRAPHS);
      addSub(mv, "Приборы", SCR_GAUGES);
      addBack(mv);
      break;
    case SCR_SETTINGS:
      beginMenu(mv, "Параметры");
      addSub(mv, "Огр.скорости", SCR_SPEEDLIMIT);
      addSub(mv, "ЭКО режим", SCR_ECO);
      addSub(mv, "Пункты БК", SCR_MID_ITEMS);
      addSub(mv, "Калибровка", SCR_CALIB);
      addSub(mv, "Режим АКПП", SCR_GEARBOX_MODE);
      addSub(mv, "Перекл. передач", SCR_GEARS);
      addSub(mv, "Навигация", SCR_NAVI_SET);
      addSub(mv, "Индекс шин", SCR_TIREINDEX);
      addSub(mv, "Кофе брэйк", SCR_COFFEE);
      addSub(mv, "Разное", SCR_OTHER);
      addBack(mv);
      break;
    case SCR_GRAPHICS:
      beginMenu(mv, "Графика");
      addSub(mv, "Профили", SCR_PROFILES);
      addSub(mv, "Подложка", SCR_BG);
      addSub(mv, "Основной экран", SCR_MAINSCREEN);
      addSub(mv, "Эффекты БК", SCR_MID_EFFECTS);
      addSub(mv, "Заставка", SCR_SPLASH_CFG);
      addSub(mv, "Яркость", SCR_BRIGHTNESS);
      addSub(mv, "Машина", SCR_CARIMAGE);
      addSub(mv, "Цвета", SCR_COLORS);
      addSub(mv, "Гор.клавиши", SCR_HOTKEYS);
      addSub(mv, "Отключение", SCR_POWEROFF);
      addSub(mv, "Ожидание", SCR_WAITING);
      addSub(mv, "Приборы", SCR_GAUGES);
      addSub(mv, "Пневмоподв.", SCR_SUSP_SET);
      addBack(mv);
      break;
    case SCR_MAINSCREEN:
      beginMenu(mv, "Основной экран");
      addSub(mv, "Верхняя линия", SCR_TOPLINE);
      addSub(mv, "Средняя область", SCR_MIDAREA);
      addSub(mv, "Область 'OK'", SCR_OKAREA);
      addSub(mv, "Нижняя область", SCR_BOTTOMAREA);
      addBack(mv);
      break;
    case SCR_DIAG: {
      beginMenu(mv, "Диагностика");
      addSub(mv, "Выбор блока", SCR_ECU_SELECT, Vehicle::ecuName(g_ui.ecuSelected));
      char b[24];
      snprintf(b, sizeof(b), "%03u >", (unsigned)g_ui.groupNum);
      addSub(mv, "Блоки измер.", SCR_GROUP, b);
      snprintf(b, sizeof(b), "%u", (unsigned)g_veh.countFaultsForEcu(g_ui.ecuSelected));
      addAction(mv, "Читать ошибки", ACT_READ_FAULTS, 0, 0, b);
      addAction(mv, "Стереть ошибки", ACT_CLEAR_FAULTS_PROMPT);
      addSub(mv, "Данные OBD", SCR_OBD_CFG, ">");
      addSub(mv, "Информация об ЭБУ", SCR_ECU_INFO, ">");
      addBack(mv);
      break;
    }
    case SCR_SYSTEM:
      beginMenu(mv, "Служебные");
      addPicker(mv, "Язык", PK_LANG, 0, FLD_LANGUAGE, 0);
      addSub(mv, "Единицы", SCR_UNITS);
      addSub(mv, "Свет и обзор", SCR_LIGHT);
      addSub(mv, "Комфорт", SCR_COMFORT);
      addSub(mv, "TPMS", SCR_TPMS);
      addSub(mv, "Пневмоподв.", SCR_SUSP_SET);
      addSub(mv, "CAN-монитор", SCR_CANMON);
      addSub(mv, "Скринсэйв", SCR_SCREENSAVE);
      addSub(mv, "МоторИнфо", SCR_MOTORINFO);
      addSub(mv, "Прошивка", SCR_FIRMWARE);
      if (g_cfg.debugVisible) addSub(mv, "Debug", SCR_DEBUG);
      addBack(mv);
      break;
    case SCR_SERVICE: {
      beginMenu(mv, "Сервис");
      static const uint8_t kSvcIcons[MAX_SERVICES] = {
          IC_SERVICE, IC_OIL, IC_GEAR, IC_BRAKE, IC_BELT, IC_FILTER, IC_WARN, IC_CLOCK};
      char b[24];
      for (uint8_t i = 0; i < MAX_SERVICES; i++) {
        const ServiceItem &s = g_cfg.services[i];
        if (!s.enabled && i >= 6) continue;
        snprintf(b, sizeof(b), "%.0f %s", s.remaining, s.byHours ? "ч" : "км");
        MenuRow &r = addBase(mv, RK_ACTION, s.name);
        r.action = ACT_SERVICE_RESET;
        r.arg = i;
        r.icon = i < MAX_SERVICES ? kSvcIcons[i] : IC_SERVICE;
        r.enabled = s.enabled;
        snprintf(r.sub, sizeof(r.sub), "%s", b);
        if (s.enabled && s.remaining <= s.warn) r.value[0] = 0;
      }
      addAction(mv, "Настроить", ACT_PUSH, SCR_SERVICE_EDIT, 0, ">");
      addBack(mv);
      break;
    }
    case SCR_SERVICE_EDIT:
      buildServiceEdit(mv);
      break;

    // ---------------------------------------------------------- settings
    case SCR_SPEEDLIMIT:
      beginMenu(mv, "Ограничение скорости");
      addToggle(mv, "Включить", FLD_SPEEDLIMIT_EN);
      addToggle(mv, "Звук. сигнал", FLD_SPEEDLIMIT_SND);
      addValue(mv, "Порог скорости", FLD_SPEEDLIMIT_KMH);
      addInfo(mv, "Текущая скорость", "");
      addBack(mv);
      break;
    case SCR_TIREINDEX:
      beginMenu(mv, "Индекс шин");
      addToggle(mv, "Включить", FLD_TIRE_EN);
      addToggle(mv, "Звук. сигнал", FLD_TIRE_SND);
      addValue(mv, "Порог скорости", FLD_TIRE_KMH);
      addBack(mv);
      break;
    case SCR_ECO:
      beginMenu(mv, "ЭКО режим");
      addToggle(mv, "Включить", FLD_ECO_EN);
      addValue(mv, "Порог расхода", FLD_ECO_LIMIT);
      addInfo(mv, "Индикация", "Зеленый лист");
      addBack(mv);
      break;
    case SCR_CALIB:
      beginMenu(mv, "Калибровка");
      addValue(mv, "Борт. сеть", FLD_BATTERY_CORR);
      addPicker(mv, "Источник скорости", PK_SPEED_SRC, 0, FLD_SPEED_SOURCE, 0);
      addValue(mv, "Коррекция скорости", FLD_SPEED_CORR);
      addValue(mv, "Коррекция круиза", FLD_CRUISE_CORR);
      addValue(mv, "Коэффициент расхода", FLD_CONS_COEFF);
      addPicker(mv, "Режим наддува", PK_BOOST_MODE, 0, FLD_BOOST_MODE, 0);
      addSub(mv, "МКПП", SCR_CAL_MKPP);
      addBack(mv);
      break;
    case SCR_CAL_BATTERY:
      beginMenu(mv, "Борт. сеть");
      addValue(mv, "Коррекция напряжения", FLD_BATTERY_CORR);
      addBack(mv);
      break;
    case SCR_CAL_SPEED_SRC:
      beginMenu(mv, "Источник скорости");
      addRadio(mv, "Спидометр", FLD_SPEED_SOURCE, 0);
      addRadio(mv, "ABS / ESP", FLD_SPEED_SOURCE, 1);
      addBack(mv);
      break;
    case SCR_CAL_SPEED:
      beginMenu(mv, "Коррекция скорости");
      addValue(mv, "Показания при 100 км/ч", FLD_SPEED_CORR);
      addBack(mv);
      break;
    case SCR_CAL_CRUISE:
      beginMenu(mv, "Коррекция круиза");
      addValue(mv, "Показания при 100 км/ч", FLD_CRUISE_CORR);
      addBack(mv);
      break;
    case SCR_CAL_CONS:
      beginMenu(mv, "Коэффициент расхода");
      addValue(mv, "Коэффициент", FLD_CONS_COEFF);
      addBack(mv);
      break;
    case SCR_CAL_BOOST:
      beginMenu(mv, "Режим наддува");
      addPicker(mv, "Источник наддува", PK_BOOST_MODE, 0, FLD_BOOST_MODE, 0);
      addBack(mv);
      break;
    case SCR_CAL_MKPP:
      beginMenu(mv, "МКПП");
      addValue(mv, "Главная пара", FLD_FINAL_DRIVE);
      for (uint8_t i = 0; i < 6; i++) addValue(mv, kGearNames[i], FLD_GEAR_RATIO, i);
      addBack(mv);
      break;
    case SCR_GEARBOX_MODE:
      beginMenu(mv, "Режим АКПП");
      addToggle(mv, "Коробка АКПП", FLD_GEARBOX_AUTO);
      addRadio(mv, "PRNDS", FLD_AUTO_GEAR_MODE, 0);
      addRadio(mv, "PRN1234", FLD_AUTO_GEAR_MODE, 1);
      addRadio(mv, "PRNDS + 1234", FLD_AUTO_GEAR_MODE, 2);
      addBack(mv);
      break;
    case SCR_GEARS:
      beginMenu(mv, "Перекл. передач");
      addToggle(mv, "Подсказки передач", FLD_GEAR_ASSIST_EN);
      addValue(mv, "Переключить вверх", FLD_GEAR_UP);
      addValue(mv, "Переключить вниз", FLD_GEAR_DOWN);
      addValue(mv, "Критический порог", FLD_GEAR_CRIT);
      addInfo(mv, "Индикация", "Стрелки на главном");
      addBack(mv);
      break;
    case SCR_NAVI_SET:
      beginMenu(mv, "Навигация");
      addToggle(mv, "Навигация вкл.", FLD_NAVI_EN);
      addToggle(mv, "Автовывод", FLD_NAVI_AUTO);
      addInfo(mv, "Данные NAVI", g_veh.st.naviActive ? "Есть" : "Нет данных");
      addInfo(mv, "Гор. клавиша", "Удержание кнопки");
      addBack(mv);
      break;
    case SCR_COFFEE:
      beginMenu(mv, "Кофе-брэйк");
      addToggle(mv, "Напоминание по времени", FLD_COFFEE_T_EN);
      addValue(mv, "Интервал, мин", FLD_COFFEE_T_MIN);
      addToggle(mv, "Напоминание по пути", FLD_COFFEE_D_EN);
      addValue(mv, "Интервал, км", FLD_COFFEE_D_KM);
      addBack(mv);
      break;
    case SCR_OTHER:
      beginMenu(mv, "Разное");
      addToggle(mv, "Таймаут меню", FLD_MENU_TO_EN);
      addValue(mv, "Время таймаута меню", FLD_MENU_TO_SEC);
      addToggle(mv, "Таймаут сообщений", FLD_MSG_TO_EN);
      addValue(mv, "Время таймаута сообщ.", FLD_MSG_TO_SEC);
      addToggle(mv, "Мигание иконок", FLD_BLINK);
      addToggle(mv, "Предупреждение о ремне", FLD_SEATBELT);
      addToggle(mv, "Управление зеркалами", FLD_MIRROR);
      addBack(mv);
      break;
    case SCR_UNITS:
      beginMenu(mv, "Единицы");
      for (uint8_t i = 0; i < 4; i++) addRadio(mv, kUnitsPresetNames[i], FLD_UNITS, i);
      addValue(mv, "Расстояние", FLD_UNIT_DIST);
      addValue(mv, "Объем", FLD_UNIT_VOL);
      addValue(mv, "Температура", FLD_UNIT_TEMP);
      addValue(mv, "Тек. расход", FLD_UNIT_CURCONS);
      addValue(mv, "Сред. расход", FLD_UNIT_AVGCONS);
      addValue(mv, "Давление", FLD_UNIT_PRESS);
      addValue(mv, "Момент", FLD_UNIT_TORQUE);
      addBack(mv);
      break;

    // ---------------------------------------------------------- graphics
    case SCR_PROFILES:
      beginMenu(mv, "Профили");
      for (uint8_t i = 0; i < MAX_PROFILES; i++) {
        MenuRow &r = addBase(mv, RK_SUBMENU, g_cfg.profiles[i].name);
        r.action = ACT_PROFILE_EDIT;
        r.arg = i;
        r.check = 2;
        r.checked = g_cfg.profiles[i].used != 0;
        snprintf(r.value, sizeof(r.value), "%s", g_cfg.profiles[i].used ? ">" : "пусто");
        r.enabled = g_cfg.profiles[i].used != 0;
      }
      addInfo(mv, "СБРОС - открыть профиль", "");
      addBack(mv);
      break;
    case SCR_PROFILE_EDIT: {
      int16_t idx = g_ui.selectedProfile;
      if (idx < 0 || idx >= MAX_PROFILES) idx = 0;
      Profile &p = g_cfg.profiles[idx];
      beginMenu(mv, p.name);
      addAction(mv, "Имя профиля", ACT_PROFILE_NAME, idx, 0, p.name);
      addToggle(mv, "Сохранять графику", FLD_PROF_SAVEMAIN, idx);
      addToggle(mv, "Сохранять цвета", FLD_PROF_SAVECOLORS, idx);
      addToggle(mv, "Сохранять яркость", FLD_PROF_SAVEBRIGHT, idx);
      addAction(mv, "Восстановить профиль", ACT_PROFILE_RESTORE, idx, 0, p.used ? ">" : "пусто");
      addAction(mv, "Сохранить текущие настройки", ACT_PROFILE_SAVE, idx);
      addAction(mv, "Удалить профиль", ACT_PROFILE_DELETE, idx);
      addBack(mv);
      break;
    }
    case SCR_BG:
      beginMenu(mv, "Подложка");
      addValue(mv, "Основной экран", FLD_BG_MAIN);
      addValue(mv, "Меню", FLD_BG_MENU);
      addBack(mv);
      break;
    case SCR_COLORS:
      beginMenu(mv, "Цвета");
      for (uint8_t i = 0; i < 6; i++) addRadio(mv, kColorPresetNames[i], FLD_COLOR_PRESET, i);
      addSub(mv, "Свои настройки", SCR_COLOR_CUSTOM);
      addBack(mv);
      break;
    case SCR_COLOR_CUSTOM:
      beginMenu(mv, "Свои цвета");
      addValue(mv, "Текст", FLD_CUSTOM_COLOR, 0);
      addValue(mv, "Иконки", FLD_CUSTOM_COLOR, 1);
      addValue(mv, "Акцент", FLD_CUSTOM_COLOR, 2);
      addValue(mv, "Фон", FLD_CUSTOM_COLOR, 3);
      addBack(mv);
      break;
    case SCR_TOPLINE:
      beginMenu(mv, "Верхняя строка");
      addToggle(mv, "Данные магнитолы", FLD_TOPRADIO);
      addPicker(mv, "Параметр 1", PK_TOPPARAM, 0, FLD_TOPPARAM, 0);
      addPicker(mv, "Значок 1", PK_ICON_SELECT, 0, FLD_TOP_ICON1, 0);
      addPicker(mv, "Параметр 2", PK_TOPPARAM, 1, FLD_TOPPARAM, 1);
      addPicker(mv, "Значок 2", PK_ICON_SELECT, 1, FLD_TOP_ICON2, 0);
      addToggle(mv, "Иконки параметров", FLD_TOPICONS);
      addPicker(mv, "Размер иконок", PK_ICON_SIZE, 0, FLD_TOP_ICON_SIZE, 0);
      addPicker(mv, "Цвет иконок", PK_AREA_COLOR, 1, FLD_TOP_ICON_COLOR, 0);
      addPicker(mv, "Размер текста", PK_TEXT_SIZE, 0, FLD_TOP_TEXT_SIZE, 0);
      addPicker(mv, "Цвет текста", PK_AREA_COLOR, 0, FLD_TOP_TEXT_COLOR, 0);
      addSub(mv, "Подогревы", SCR_TOP_HEATERS);
      addBack(mv);
      break;
    case SCR_TOP_HEATERS:
      beginMenu(mv, "Подогревы");
      for (uint8_t i = 0; i < 4; i++) addToggle(mv, kHeaterNames[i], FLD_HEATER, i);
      addBack(mv);
      break;
    case SCR_MIDAREA:
      beginMenu(mv, "Средняя область");
      addSub(mv, "Пункты БК", SCR_MID_ITEMS);
      addSub(mv, "Эффекты", SCR_MID_EFFECTS);
      addPicker(mv, "Размер текста", PK_TEXT_SIZE, 2, FLD_MID_TEXT_SIZE, 0);
      addPicker(mv, "Размер цифр", PK_DIGIT_SIZE, 0, FLD_MID_DIGIT_SIZE, 0);
      addToggle(mv, "Прогресс-бары", FLD_MID_BARS);
      addValue(mv, "Длина баров", FLD_MID_BAR_LEN);
      addValue(mv, "Ширина баров", FLD_MID_BAR_WIDTH);
      addPicker(mv, "Цвет баров", PK_AREA_COLOR, 4, FLD_MID_BAR_COLOR, 0);
      addToggle(mv, "Большая скорость", FLD_MID_BIGSPEED);
      addToggle(mv, "Отражение", FLD_MID_REFLECT);
      addBack(mv);
      break;
    case SCR_MID_ITEMS:
      beginMenu(mv, "Пункты БК");
      for (uint8_t p = P_CUR_CONSUMP; p <= P_THROTTLE; p++)
        addToggle(mv, paramName(p, false), FLD_MID_ITEM, p);
      addBack(mv);
      break;
    case SCR_MID_EFFECTS:
      beginMenu(mv, "Эффекты");
      addToggle(mv, "Плавное появление", FLD_MID_EFFECT);
      addToggle(mv, "Отражение", FLD_MID_REFLECT);
      addBack(mv);
      break;
    case SCR_OKAREA:
      beginMenu(mv, "Область ОК");
      addSub(mv, "Пункты БК", SCR_OK_ITEMS);
      addSub(mv, "Эффекты", SCR_OK_EFFECTS);
      addToggle(mv, "Доп. данные", FLD_OK_DATA);
      addToggle(mv, "Изменяемые", FLD_OK_CHANGEABLE);
      addToggle(mv, "Иконки", FLD_OK_ICONS);
      addPicker(mv, "Параметр", PK_OKPARAM, 0, FLD_OKPARAM, 0);
      addToggle(mv, "Отражение", FLD_OK_REFLECT);
      addBack(mv);
      break;
    case SCR_OK_ITEMS:
      beginMenu(mv, "Пункты БК (ОК)");
      for (uint8_t p = P_CUR_CONSUMP; p <= P_THROTTLE; p++)
        addToggle(mv, paramName(p, false), FLD_OK_ITEM, p);
      addBack(mv);
      break;
    case SCR_OK_EFFECTS:
      beginMenu(mv, "Эффекты ОК");
      addToggle(mv, "Плавное появление", FLD_OK_EFFECT);
      addToggle(mv, "Отражение", FLD_OK_REFLECT);
      addBack(mv);
      break;
    case SCR_BOTTOMAREA:
    case SCR_BOTTOM_ITEMS:
      beginMenu(mv, "Нижняя область");
      addPicker(mv, "Слева сверху", PK_BOTPARAM, 0, FLD_BOTPARAM, 0);
      addPicker(mv, "Значок слева сверху", PK_ICON_SELECT, 2, FLD_BOT_ICON_TL, 0);
      addPicker(mv, "Слева снизу", PK_BOTPARAM, 1, FLD_BOTPARAM, 1);
      addPicker(mv, "Значок слева снизу", PK_ICON_SELECT, 3, FLD_BOT_ICON_BL, 0);
      addPicker(mv, "Справа сверху", PK_BOTPARAM, 2, FLD_BOTPARAM, 2);
      addPicker(mv, "Значок справа сверху", PK_ICON_SELECT, 4, FLD_BOT_ICON_TR, 0);
      addPicker(mv, "Справа снизу", PK_BOTPARAM, 3, FLD_BOTPARAM, 3);
      addPicker(mv, "Значок справа снизу", PK_ICON_SELECT, 5, FLD_BOT_ICON_BR, 0);
      addToggle(mv, "Иконки", FLD_BOTTOM_ICONS);
      addPicker(mv, "Размер иконок", PK_ICON_SIZE, 1, FLD_BOT_ICON_SIZE, 0);
      addPicker(mv, "Цвет иконок", PK_AREA_COLOR, 3, FLD_BOT_ICON_COLOR, 0);
      addPicker(mv, "Шрифт", PK_TEXT_SIZE, 1, FLD_BOT_TEXT_SIZE, 0);
      addPicker(mv, "Цвет текста", PK_AREA_COLOR, 2, FLD_BOT_TEXT_COLOR, 0);
      addPicker(mv, "Вид машины", PK_CAR, 0, FLD_CAR_STYLE, 0);
      addBack(mv);
      break;
    case SCR_HOTKEYS:
    case SCR_HOTKEY_EDIT:
      beginMenu(mv, "Гор. клавиши");
      addPicker(mv, "Вверх", PK_HOTKEY, BTN_UP, FLD_HOTKEY, BTN_UP);
      addPicker(mv, "Вниз", PK_HOTKEY, BTN_DOWN, FLD_HOTKEY, BTN_DOWN);
      addPicker(mv, "Сброс", PK_HOTKEY, BTN_RESET, FLD_HOTKEY, BTN_RESET);
      addInfo(mv, "Действие", "по удержанию");
      addBack(mv);
      break;
    case SCR_SPLASH_CFG:
      beginMenu(mv, "Заставка");
      addToggle(mv, "Показывать при старте", FLD_SPLASH_EN);
      addValue(mv, "Вид заставки", FLD_SPLASH_STYLE);
      addBack(mv);
      break;
    case SCR_POWEROFF:
      beginMenu(mv, "Отключение");
      for (uint8_t i = 0; i < 4; i++) addRadio(mv, kPoweroffNames[i], FLD_POWEROFF_MODE, i);
      addBack(mv);
      break;
    case SCR_WAITING:
      beginMenu(mv, "Ожидание");
      for (uint8_t i = 0; i < 4; i++) addToggle(mv, kWaitingNames[i], FLD_WAITING_ITEM, i);
      addAction(mv, "Показать экран", ACT_OPEN_OVERLAY, OV_WAITING);
      addBack(mv);
      break;
    case SCR_BRIGHTNESS:
      beginMenu(mv, "Яркость");
      addRadio(mv, "Ручной режим", FLD_BRIGHT_MODE, 0);
      addRadio(mv, "Автоматический", FLD_BRIGHT_MODE, 1);
      addValue(mv, "Яркость", FLD_BRIGHT_MANUAL);
      addSub(mv, "Калибровка", SCR_BRIGHT_CAL);
      addBack(mv);
      break;
    case SCR_BRIGHT_CAL:
      beginMenu(mv, "Калибровка яркости");
      addValue(mv, "Вход. минимум", FLD_BRIGHT_INMIN);
      addValue(mv, "Вход. максимум", FLD_BRIGHT_INMAX);
      addValue(mv, "Выход. минимум", FLD_BRIGHT_OUTMIN);
      addValue(mv, "Выход. максимум", FLD_BRIGHT_OUTMAX);
      addBack(mv);
      break;
    case SCR_CARIMAGE:
      beginMenu(mv, "Машина");
      addValue(mv, "Вид изображения", FLD_CAR_STYLE);
      addInfo(mv, "Модель", "Porsche Cayenne 955");
      addBack(mv);
      break;
    case SCR_GRAPHS:
      beginMenu(mv, "Графики");
      for (uint8_t s = 0; s < GRAPH_SLOTS; s++) {
        char lbl[24];
        snprintf(lbl, sizeof(lbl), "Канал %u", (unsigned)(s + 1));
        addPicker(mv, lbl, PK_GRAPH_PARAM, s, FLD_GRAPH_PARAM, s);
      }
      addAction(mv, "Показать графики", ACT_PUSH, SCR_GRAPH_VIEW, 0, ">");
      addAction(mv, "Очистить буфер", ACT_GRAPH_CLEAR);
      addBack(mv);
      break;
    case SCR_GRAPH_CFG:
    case SCR_GRAPH_SLOT: {
      int16_t s = g_ui.selectedGraphSlot;
      if (s < 0 || s >= GRAPH_SLOTS) s = 0;
      beginMenu(mv, "Настройка канала");
      addPicker(mv, "Параметр", PK_GRAPH_PARAM, s, FLD_GRAPH_PARAM, s);
      addPicker(mv, "Цвет", PK_GRAPH_COLOR, s, FLD_GRAPH_COLOR, s);
      addBack(mv);
      break;
    }

    // ---------------------------------------------------------- diagnostics
    case SCR_ECU_SELECT:
      beginMenu(mv, "Выбор ECU");
      for (uint8_t i = 0; i < Vehicle::ecuCount(); i++) {
        MenuRow &r = addBase(mv, RK_CHOICE, Vehicle::ecuName(i));
        r.action = ACT_ECU_PICK;
        r.arg = i;
        r.check = 2;
        r.checked = g_ui.ecuSelected == i;
        char b[8];
        snprintf(b, sizeof(b), "%u", (unsigned)g_veh.countFaultsForEcu(i));
        snprintf(r.value, sizeof(r.value), "%s", b);
      }
      addSub(mv, "Информация об ЭБУ", SCR_ECU_INFO);
      addBack(mv);
      break;
    case SCR_ECU_INFO: {
      beginMenu(mv, "Информация об ЭБУ");
      const EcuInfo &e = Vehicle::ecuInfo(g_ui.ecuSelected);
      addInfo(mv, "ЭБУ", e.name);
      addInfo(mv, "Номер детали", e.part);
      addInfo(mv, "ПО", e.sw);
      addInfo(mv, "Аппаратная часть", e.hw);
      addInfo(mv, "Кодировка", e.coding);
      addInfo(mv, "Импортер (WSC)", e.wsc);
      addInfo(mv, "Протокол", e.protocol);
      addBack(mv);
      break;
    }
    case SCR_FAULTS:
      buildFaults(mv);
      break;
    case SCR_OBD_CFG:
      beginMenu(mv, "Данные OBD");
      addToggle(mv, "OBD включено", FLD_OBD_MASTER);
      for (uint8_t i = 0; i < OBD_PARAMS; i++) {
        char lbl[24];
        snprintf(lbl, sizeof(lbl), "Параметр %u", (unsigned)(i + 1));
        MenuRow &r = addBase(mv, RK_SUBMENU, lbl);
        r.action = ACT_OBD_PARAM;
        r.arg = i;
        r.check = 1;
        r.checked = g_cfg.obd[i].enabled != 0;
        snprintf(r.value, sizeof(r.value), "%.35s", currentObdName(i));
      }
      addBack(mv);
      break;
    case SCR_OBD_PARAM: {
      uint8_t i = g_ui.obdParam % OBD_PARAMS;
      char t[40];
      snprintf(t, sizeof(t), "Параметр OBD %u", (unsigned)(i + 1));
      beginMenu(mv, t);
      addToggle(mv, "Включен", FLD_OBD_EN, i);
      addPicker(mv, "ЭБУ", PK_OBD_ECU, i, FLD_OBD_ECU, i);
      addPicker(mv, "Группа", PK_OBD_GROUP, i, FLD_OBD_GROUP, i);
      addPicker(mv, "Поле", PK_OBD_FIELD, i, FLD_OBD_FIELD, i);
      addPicker(mv, "Название", PK_OBD_TEXT, i, FLD_OBD_TEXT, i);
      addPicker(mv, "Иконка", PK_OBD_ICON, i, FLD_OBD_ICON, i);
      float v = 0;
      char u[12] = "";
      char val[48] = "Нет данных";
      if (g_veh.getObdValue(g_cfg.obd[i], v, u, sizeof(u))) {
        if (fabsf(v) >= 100) snprintf(val, sizeof(val), "%.0f %s", v, u);
        else snprintf(val, sizeof(val), "%.1f %s", v, u);
      }
      addInfo(mv, "Текущее значение", val);
      addBack(mv);
      break;
    }

    // ---------------------------------------------------------- comfort/light
    case SCR_LIGHT:
      beginMenu(mv, "Свет и обзор");
      addValue(mv, "Подсветка после закрытия", FLD_COMINGHOME);
      addValue(mv, "Подсветка при открытии", FLD_LEAVINGHOME);
      addToggle(mv, "Дневной свет", FLD_DAYTIME);
      addValue(mv, "Подсветка ног, %", FLD_FOOTWELL);
      addToggle(mv, "Щетки передние", FLD_WIPER_F);
      addToggle(mv, "Щетки задние", FLD_WIPER_R);
      addBack(mv);
      break;
    case SCR_COMFORT:
      beginMenu(mv, "Комфорт");
      addValue(mv, "Указатели поворота", FLD_COMFORT_TURNS);
      addToggle(mv, "Комфортное закрытие окон", FLD_COMFORT_WIN);
      addToggle(mv, "Автоблокировка дверей", FLD_DOOR_LOCKS);
      addToggle(mv, "Управление зеркалами", FLD_MIRROR);
      addToggle(mv, "Предупреждение о ремне", FLD_SEATBELT);
      addBack(mv);
      break;
    case SCR_TPMS: {
      beginMenu(mv, "TPMS");
      addToggle(mv, "Система TPMS", FLD_TPMS_EN);
      uint8_t dist, vol, temp, cc, ac, pr, tq;
      unitsCurrent(dist, vol, temp, cc, ac, pr, tq);
      const char *pu = pr == UP_PSI ? "psi" : "bar";
      for (int w = 0; w < 4; w++) {
        char lbl[40], val[32];
        snprintf(lbl, sizeof(lbl), "%s", w == 0 ? "Переднее левое" : w == 1 ? "Переднее правое"
                                           : w == 2 ? "Заднее левое" : "Заднее правое");
        float p = pr == UP_PSI ? g_veh.st.tirePressure[w] * 14.5038f : g_veh.st.tirePressure[w];
        float t = temp == UT_F ? g_veh.st.tireTemp[w] * 9.0f / 5.0f + 32.0f : g_veh.st.tireTemp[w];
        snprintf(val, sizeof(val), "%.1f %s  %.0f°", p, pu, t);
        addInfo(mv, lbl, val);
      }
      addBack(mv);
      break;
    }
    case SCR_SUSP_SET:
      beginMenu(mv, "Пневмоподвеска");
      addToggle(mv, "Показывать экран", FLD_SUSP_EN);
      addInfo(mv, "Текущий уровень", suspLevelName(g_veh.st.suspensionLevel));
      addInfo(mv, "Компрессор", g_veh.st.suspensionCompressor ? "Работает" : "Выключен");
      addAction(mv, "Изменить уровень", ACT_DBG_SUSP, 0, 0, ">");
      addBack(mv);
      break;
    case SCR_CANMON: {
      beginMenu(mv, "CAN-монитор");
      const CanConfig &cc = canConfig();
      char b[48];
      addInfo(mv, "Драйвер TWAI", canReady() ? "OK" : "нет");
      addInfo(mv, "Скорость шины",
              cc.bitrate == 1 ? "100 kbit/s" : (cc.bitrate == 2 ? "250 kbit/s" : "500 kbit/s"));
      snprintf(b, sizeof(b), "%lu / %lu", (unsigned long)canDriveFramesSeen(),
               (unsigned long)canFramesSeen());
      addInfo(mv, "Кадры авто / все", b);
      addInfo(mv, "Данные авто", canDataLive() ? "получены" : "нет (имитация)");
      if (cc.btnId) {
        snprintf(b, sizeof(b), "0x%03lX байт %u маска %02X",
                 (unsigned long)cc.btnId, (unsigned)cc.btnByte, cc.btnMask);
      } else {
        snprintf(b, sizeof(b), "не обучены");
      }
      addInfo(mv, "Кнопки руля", b);
      addAction(mv, "Сменить скорость шины", ACT_CAN_BITRATE, 0, 0, ">");
      addAction(mv, cc.listenOnly ? "Режим: только приём" : "Режим: обычный",
                ACT_CAN_LISTEN, 0, 0, ">");
      addAction(mv, cc.monitor ? "Монитор: вкл" : "Монитор: выкл",
                ACT_CAN_MONITOR, 0, 0, ">");
      addAction(mv, "Обучение: ВВЕРХ", ACT_CAN_LEARN_UP, 0, 0, ">");
      addAction(mv, "Обучение: ВНИЗ", ACT_CAN_LEARN_DOWN, 0, 0, ">");
      addAction(mv, "Обучение: СБРОС", ACT_CAN_LEARN_RESET, 0, 0, ">");
      addAction(mv, "Сбросить кнопки", ACT_CAN_CLEAR, 0, 0, ">");
      for (uint8_t i = 0; i < 8; i++) addToggle(mv, kCanmonNames[i], FLD_CANMON_ITEM, i);
      addBack(mv);
      break;
    }
    case SCR_SCREENSAVE:
      beginMenu(mv, "Скринсэйв");
      addToggle(mv, "Включить", FLD_SS_EN);
      addValue(mv, "Таймер, сек", FLD_SS_SEC);
      addBack(mv);
      break;
    case SCR_MOTORINFO: {
      beginMenu(mv, "МоторИнфо");
      const EcuInfo &e = Vehicle::ecuInfo(0);
      char b[40];
      addInfo(mv, "ЭБУ", e.name);
      addInfo(mv, "Номер детали", e.part);
      addInfo(mv, "ПО", e.sw);
      addInfo(mv, "Кодировка", e.coding);
      snprintf(b, sizeof(b), "%.0f об/мин", g_veh.st.rpm); addInfo(mv, "Обороты", b);
      snprintf(b, sizeof(b), "%.0f °C", g_veh.st.coolant); addInfo(mv, "Темп. ОЖ", b);
      snprintf(b, sizeof(b), "%.2f bar", g_veh.st.boost); addInfo(mv, "Наддув", b);
      snprintf(b, sizeof(b), "%.0f Нм", g_veh.st.torque); addInfo(mv, "Момент", b);
      addBack(mv);
      break;
    }
    case SCR_FIRMWARE:
      beginMenu(mv, "Прошивка");
      addInfo(mv, "Версия", FW_VERSION);
      addInfo(mv, "Плата", "JC3248W535C_I_Y");
      addInfo(mv, "Дисплей", "AXS15231B 320x480");
      addInfo(mv, "CAN", "500 кбит/с (TBD)");
      addAction(mv, "Обновить прошивку", ACT_FIRMWARE_FLASH);
      addAction(mv, "О программе", ACT_ABOUT);
      addBack(mv);
      break;
    case SCR_DEBUG: {
      beginMenu(mv, "Debug (тест)");
      addAction(mv, "Сценарий", ACT_DBG_SCENARIO, 0, 0, scenarioName(g_veh.scenario()));
      addAction(mv, "Зажигание", ACT_DBG_IGNITION, 0, 0, g_veh.st.ignition ? "Вкл" : "Выкл");
      for (uint8_t i = 0; i < 6; i++) {
        bool open = false;
        switch (i) {
          case 0: open = g_veh.st.doors.fl; break;
          case 1: open = g_veh.st.doors.fr; break;
          case 2: open = g_veh.st.doors.rl; break;
          case 3: open = g_veh.st.doors.rr; break;
          case 4: open = g_veh.st.doors.hood; break;
          default: open = g_veh.st.doors.trunk; break;
        }
        addAction(mv, kDoorNames[i], ACT_DBG_DOOR_IDX, i, 0, open ? "Открыта" : "Закрыта");
      }
      addAction(mv, "Открыть/закрыть все двери", ACT_DBG_DOORS, 0, 0,
                g_veh.st.doors.anyDoor() ? "Закрыть" : "Открыть");
      addAction(mv, "Парктроник", ACT_DBG_PDC, 0, 0, g_veh.st.pdcActive ? "Вкл" : "Выкл");
      addAction(mv, "Пневмоподвеска", ACT_DBG_SUSP, 0, 0, suspLevelName(g_veh.st.suspensionLevel));
      addAction(mv, "Навигация", ACT_DBG_NAVI, 0, 0, g_veh.st.naviActive ? "Вкл" : "Выкл");
      addAction(mv, "Круиз-контроль", ACT_DBG_CRUISE, 0, 0, g_veh.st.cruiseActive ? "Вкл" : "Выкл");
      addAction(mv, "Тестовое сообщение", ACT_DBG_MSG);
      addAction(mv, "Тестовая неисправность", ACT_DBG_FAULT);
      addAction(mv, "Сбросить БК1", ACT_DBG_TRIP1);
      addAction(mv, "Сбросить БК2", ACT_DBG_TRIP2);
      addAction(mv, "Сохранить данные", ACT_DBG_SAVEDATA);
      addAction(mv, "Закрыть все статусы", ACT_DBG_CLOSEALL);
      addAction(mv, "Экран ожидания", ACT_OPEN_OVERLAY, OV_WAITING);
      addAction(mv, "Экран выключен", ACT_OPEN_OVERLAY, OV_SCREENOFF);
      addBack(mv);
      break;
    }
    default:
      beginMenu(mv, "Меню");
      addBack(mv);
      break;
  }
  finishMenu(mv);
}

// ================================================================ actions
static uint8_t firstGroup(uint8_t ecu) {
  uint8_t g[16];
  uint8_t n = Vehicle::groupList(ecu, g, 16);
  return n ? g[0] : 1;
}

static void goBack() {
  if (g_ui.screen == SCR_SERVICE_EDIT && g_ui.selectedService >= 0) {
    g_ui.selectedService = -1;
    g_ui.mv.cursor = 0;
    g_ui.mv.scroll = 0;
    menuBuild(SCR_SERVICE_EDIT);
    g_ui.dirty = true;
    return;
  }
  navPop();
}

void executeAction(uint16_t action, int16_t arg, int16_t arg2) {
  (void)arg2;
  switch (action) {
    case ACT_PUSH:
      if (arg == SCR_SERVICE_EDIT) g_ui.selectedService = -1;
      if (arg == SCR_PROFILE_EDIT) g_ui.selectedProfile = (int16_t)arg2;
      navPush((uint16_t)arg);
      break;
    case ACT_BACK:
      goBack();
      break;
    case ACT_PICKER:
      openPicker(arg, arg2);
      break;
    case ACT_TRIP_RESET1:
    case ACT_DBG_TRIP1:
      g_veh.resetTrip(0);
      g_veh.saveTrips();
      pushMessage(IC_INFO, "Данные БК1 сброшены", 0, 3, false);
      g_ui.dirty = true;
      break;
    case ACT_TRIP_RESET2:
    case ACT_DBG_TRIP2:
      g_veh.resetTrip(1);
      g_veh.saveTrips();
      pushMessage(IC_INFO, "Данные БК2 сброшены", 0, 3, false);
      g_ui.dirty = true;
      break;
    case ACT_READ_FAULTS: {
      uint8_t n = g_veh.countFaultsForEcu(g_ui.ecuSelected);
      char b[96];
      if (n == 0) {
        snprintf(b, sizeof(b), "%s: неисправностей не найдено", Vehicle::ecuName(g_ui.ecuSelected));
        pushMessage(IC_INFO, b, 0, 3, true);
      } else {
        snprintf(b, sizeof(b), "%s: найдено неисправностей: %u", Vehicle::ecuName(g_ui.ecuSelected),
                 (unsigned)n);
        pushMessage(IC_WARN, b, 1, 4, false);
        navPush(SCR_FAULTS);
      }
      g_ui.dirty = true;
      break;
    }
    case ACT_CLEAR_FAULTS_PROMPT: {
      char b[140];
      snprintf(b, sizeof(b), "Стереть все ошибки в блоке «%s»?", Vehicle::ecuName(g_ui.ecuSelected));
      openDialog("Стереть ошибки", b, ACT_CLEAR_FAULTS_DO, 0);
      break;
    }
    case ACT_CLEAR_FAULTS_DO:
      g_veh.clearFaultsForEcu(g_ui.ecuSelected);
      pushMessage(IC_INFO, "Ошибки стерты", 0, 3, false);
      g_ui.dirty = true;
      break;
    case ACT_ECU_PICK:
      if (arg >= 0 && arg < Vehicle::ecuCount()) {
        g_ui.ecuSelected = (uint8_t)arg;
        g_ui.groupNum = firstGroup(g_ui.ecuSelected);
        g_gg.fieldCount = 0;
      }
      navPop();
      break;
    case ACT_FAULT_DETAIL:
      g_ui.selectedFault = arg;
      navPush(SCR_FAULT_DETAIL);
      break;
    case ACT_PROFILE_EDIT:
      g_ui.selectedProfile = arg;
      navPush(SCR_PROFILE_EDIT);
      break;
    case ACT_PROFILE_RESTORE:
      if (profileRestore((uint8_t)arg)) {
        themeApply();
        applyBrightness(brightnessPercent());
        char b[64];
        snprintf(b, sizeof(b), "Профиль «%s» восстановлен", g_cfg.profiles[arg].name);
        pushMessage(IC_INFO, b, 0, 3, false);
      } else {
        pushMessage(IC_INFO, "Профиль не сохранен", 0, 2, false);
      }
      g_ui.dirty = true;
      break;
    case ACT_PROFILE_SAVE:
      profileSave((uint8_t)arg);
      pushMessage(IC_INFO, "Профиль сохранен", 0, 2, false);
      g_ui.dirty = true;
      break;
    case ACT_PROFILE_DELETE: {
      char b[120];
      snprintf(b, sizeof(b), "Удалить профиль «%s»?", g_cfg.profiles[arg].name);
      openDialog("Удалить профиль", b, ACT_PROFILE_DELETE_YES, arg);
      break;
    }
    case ACT_PROFILE_DELETE_YES:
      profileDelete((uint8_t)arg);
      pushMessage(IC_INFO, "Профиль удален", 0, 2, false);
      g_ui.dirty = true;
      break;
    case ACT_PROFILE_NAME:
      g_ui.editNameMode = true;
      g_ui.editNameProfile = arg;
      g_ui.editNamePos = 0;
      g_ui.editNameCharIdx = 0;
      g_ui.dirty = true;
      break;
    case ACT_SERVICE_RESET: {
      char b[100];
      snprintf(b, sizeof(b), "Сбросить\n\"%s\"?", g_cfg.services[arg].name);
      openDialog("Сброс сервиса", b, ACT_SERVICE_RESET_YES, arg);
      break;
    }
    case ACT_SERVICE_RESET_YES:
      if (arg >= 0 && arg < MAX_SERVICES) {
        g_cfg.services[arg].remaining = g_cfg.services[arg].interval;
        markChanged();
      }
      break;
    case ACT_SVC_EDIT:
      g_ui.selectedService = arg;
      g_ui.mv.cursor = 0;
      g_ui.mv.scroll = 0;
      menuBuild(SCR_SERVICE_EDIT);
      g_ui.dirty = true;
      break;
    case ACT_OBD_PARAM:
      g_ui.obdParam = (uint8_t)constrain(arg, 0, OBD_PARAMS - 1);
      navPush(SCR_OBD_PARAM);
      break;
    case ACT_GRAPH_CLEAR:
      graphReset(false);
      pushMessage(IC_INFO, "Буфер графиков очищен", 0, 2, false);
      g_ui.dirty = true;
      break;
    case ACT_OPEN_OVERLAY:
      openOverlay((OverlayId)arg);
      break;
    case ACT_CAN_LEARN_UP:
      canStartLearn(1);
      pushMessage(IC_INFO, "Обучение кнопки ВВЕРХ: нажмите переключатель", 0, 4, false);
      break;
    case ACT_CAN_LEARN_DOWN:
      canStartLearn(2);
      pushMessage(IC_INFO, "Обучение кнопки ВНИЗ: нажмите переключатель", 0, 4, false);
      break;
    case ACT_CAN_LEARN_RESET:
      canStartLearn(3);
      pushMessage(IC_INFO, "Обучение кнопки СБРОС: нажмите переключатель", 0, 4, false);
      break;
    case ACT_CAN_CLEAR:
      canClearButtons();
      pushMessage(IC_INFO, "Привязка кнопок руля сброшена", 0, 3, false);
      menuBuild(g_ui.screen);
      break;
    case ACT_CAN_BITRATE:
      canCycleBitrate();
      menuBuild(g_ui.screen);
      break;
    case ACT_CAN_LISTEN:
      canToggleListenOnly();
      menuBuild(g_ui.screen);
      break;
    case ACT_CAN_MONITOR:
      canToggleMonitor();
      menuBuild(g_ui.screen);
      break;
    case ACT_CLEAR_MESSAGES:
      g_ui.msgCount = 0;
      g_ui.msgViewIdx = 0;
      g_ui.dirty = true;
      break;
    case ACT_FIRMWARE_FLASH:
      openDialog("Обновление прошивки",
                 "Обновление прошивки будет доступно в версии 2.0.0.\n"
                 "Сейчас используется тестовая сборка " FW_VERSION ".",
                 0, 0);
      break;
    case ACT_ABOUT:
      openDialog("О программе",
                 "Cayenne955_ColorMFA " FW_VERSION "\n"
                 "Тестовая прошивка с имитацией данных CAN.\n"
                 "Тач-док внизу: ВВЕРХ / СБРОС / ВНИЗ.",
                 0, 0);
      break;

    // ---------------------------------------------------------- debug actions
    case ACT_DBG_SCENARIO: {
      Scenario s = g_veh.scenario();
      s = (Scenario)((s + 1) % SC_COUNT);
      g_veh.setScenario(s);
      g_ui.dirty = true;
      break;
    }
    case ACT_DBG_IGNITION:
      g_veh.toggleIgnition();
      g_ui.dirty = true;
      break;
    case ACT_DBG_DOORS: {
      bool any = g_veh.st.doors.anyDoor();
      for (uint8_t i = 0; i < 4; i++) g_veh.setDoor(i, !any);
      g_ui.dirty = true;
      break;
    }
    case ACT_DBG_DOOR_IDX:
      if (arg >= 0 && arg < 6) g_veh.toggleDoor((uint8_t)arg);
      g_ui.dirty = true;
      break;
    case ACT_DBG_PDC:
      g_veh.setPdc(!g_veh.st.pdcActive);
      g_ui.dirty = true;
      break;
    case ACT_DBG_SUSP:
      g_veh.suspensionCycle();
      g_ui.dirty = true;
      break;
    case ACT_DBG_NAVI:
      g_veh.setNavi(!g_veh.st.naviActive);
      g_ui.dirty = true;
      break;
    case ACT_DBG_CRUISE:
      if (g_veh.st.cruiseActive) g_veh.setCruise(false, false, 0);
      else g_veh.setCruise(true, true, 60);
      g_ui.dirty = true;
      break;
    case ACT_DBG_MSG:
      pushMessage(IC_WARN, "Проверьте давление в шинах", 1, 5, true);
      g_ui.dirty = true;
      break;
    case ACT_DBG_FAULT:
      pushMessage(IC_OIL, "Низкое давление масла! Остановите двигатель", 2, 0, true);
      g_ui.dirty = true;
      break;
    case ACT_DBG_SAVEDATA:
      settingsSave();
      g_veh.saveTrips();
      g_ui.cfgDirty = false;
      pushMessage(IC_INFO, "Данные сохранены", 0, 2, false);
      break;
    case ACT_DBG_CLOSEALL:
      g_veh.closeAllDoors();
      g_veh.setPdc(false);
      g_veh.setCruise(false, false, 0);
      if (g_ui.overlay == OV_DOORS || g_ui.overlay == OV_PDC || g_ui.overlay == OV_SUSPENSION)
        closeOverlay();
      g_ui.dirty = true;
      break;
    default:
      break;
  }
}

// ================================================================ menu input
static int nextSelectable(int from, int dir) {
  MenuView &mv = g_ui.mv;
  if (mv.count == 0) return 0;
  int i = from;
  for (int k = 0; k < mv.count; k++) {
    i = (i + dir + mv.count) % mv.count;
    if (mv.rows[i].kind != RK_HEADER) return i;
  }
  return from;
}

static bool rowEditable(const MenuRow &r) {
  if (r.kind == RK_VALUE && r.action == ACT_FIELD) return true;
  return false;
}

static void activateRow() {
  MenuView &mv = g_ui.mv;
  if (mv.cursor >= mv.count) return;
  MenuRow row = mv.rows[mv.cursor];
  if (row.kind == RK_HEADER || row.kind == RK_INFO) return;
  switch (row.kind) {
    case RK_TOGGLE:
      fieldSet(row.field, row.arg, 0);
      g_ui.editRow = 0xff;
      menuBuild(g_ui.screen);
      break;
    case RK_CHOICE:
      fieldSet(row.field, row.arg, row.arg2);
      g_ui.editRow = 0xff;
      menuBuild(g_ui.screen);
      break;
    case RK_VALUE:
      if (row.action == ACT_PICKER) {
        executeAction(ACT_PICKER, row.arg, row.arg2);
      } else if (rowEditable(row)) {
        if (g_ui.editRow == mv.cursor) g_ui.editRow = 0xff;
        else g_ui.editRow = mv.cursor;
        g_ui.dirty = true;
      } else {
        executeAction(row.action, row.arg, row.arg2);
      }
      break;
    default: {
      uint16_t before = g_ui.screen;
      executeAction(row.action, row.arg, row.arg2);
      if (g_ui.screen == before && isMenuScreen(g_ui.screen)) menuBuild(g_ui.screen);
      break;
    }
  }
  g_ui.dirty = true;
}

static bool serviceEditHandle(uint8_t btn, uint8_t ev);

bool menuHandle(uint8_t btn, uint8_t ev) {
  if (g_ui.screen == SCR_SERVICE_EDIT && g_ui.selectedService >= 0) {
    return serviceEditHandle(btn, ev);
  }
  MenuView &mv = g_ui.mv;
  if (mv.count == 0) {
    if (btn == BTN_RESET && ev == EV_CLICK) goBack();
    return true;
  }
  if (mv.cursor >= mv.count) mv.cursor = 0;

  // Editing a value in place.
  if (g_ui.editRow == mv.cursor && rowEditable(mv.rows[mv.cursor])) {
    MenuRow &r = mv.rows[mv.cursor];
    if (btn == BTN_UP || btn == BTN_DOWN) {
      if (ev == EV_CLICK || ev == EV_REPEAT) {
        fieldAdjust(r.field, r.arg, btn == BTN_UP ? -1 : +1);
        menuBuild(g_ui.screen);
        g_ui.dirty = true;
      }
      return true;
    }
    if (btn == BTN_RESET) {
      if (ev == EV_CLICK || ev == EV_LONG) {
        g_ui.editRow = 0xff;
        g_ui.dirty = true;
      }
      return true;
    }
    return true;
  }
  g_ui.editRow = 0xff;

  if (btn == BTN_UP || btn == BTN_DOWN) {
    if (ev == EV_CLICK || ev == EV_REPEAT) {
      int dir = btn == BTN_UP ? -1 : 1;
      int n = nextSelectable(mv.cursor, dir);
      if (n != mv.cursor) {
        mv.cursor = (uint8_t)n;
        if (mv.cursor < mv.scroll) mv.scroll = mv.cursor;
        if (mv.cursor >= mv.scroll + VIS_ROWS) mv.scroll = mv.cursor - VIS_ROWS + 1;
        g_ui.dirty = true;
      }
    }
    return true;
  }
  if (btn == BTN_RESET) {
    if (ev == EV_LONG) {
      goBack();
      return true;
    }
    if (ev == EV_CLICK) {
      activateRow();
      return true;
    }
  }
  return true;
}

void menuSelectIndex(int idx, bool activate) {
  MenuView &mv = g_ui.mv;
  if (idx < 0 || idx >= mv.count) return;
  if (mv.rows[idx].kind == RK_HEADER) return;
  mv.cursor = (uint8_t)idx;
  if (mv.cursor < mv.scroll) mv.scroll = mv.cursor;
  if (mv.cursor >= mv.scroll + VIS_ROWS) mv.scroll = mv.cursor - VIS_ROWS + 1;
  g_ui.dirty = true;
  if (activate) {
    // Direct row tap activates immediately; for editable values enter edit mode.
    activateRow();
  }
}

// ---------------------------------------------------------------- original service UI
static void drawRedBackBar(bool active) {
  uint16_t fill = active ? C(142, 26, 28) : C(118, 18, 20);
  gfx->fillRect(0, 418, UI_W, 44, fill);
  hline(0, 418, UI_W, C(184, 48, 48));
  hline(0, 419, UI_W, C(154, 32, 34));
  hline(0, 461, UI_W, C(70, 8, 10));
  textC(160, 424, "Назад", F20, g_theme.white);
}

static void menuRenderService() {
  MenuView &mv = g_ui.mv;
  drawBackground(g_cfg.bgMenu);
  drawHeader(mv.title, false);
  int nSvc = mv.count >= 2 ? mv.count - 2 : mv.count;
  const int SVC_VIS = 6;
  int first = 0;
  if (nSvc > SVC_VIS) {
    int c = mv.cursor < nSvc ? mv.cursor : nSvc - 1;
    first = c - SVC_VIS / 2;
    if (first < 0) first = 0;
    if (first > nSvc - SVC_VIS) first = nSvc - SVC_VIS;
  }
  for (int k = 0; k < SVC_VIS && first + k < nSvc; k++) {
    int i = first + k;
    MenuRow &r = mv.rows[i];
    int y = 64 + k * 56;
    bool sel = (i == mv.cursor);
    if (sel) {
      gfx->fillRect(0, y, UI_W, 56, C(128, 22, 24));
      hline(0, y, UI_W, C(166, 38, 38));
      hline(0, y + 55, UI_W, C(72, 8, 10));
    }
    uint16_t txt = r.enabled ? (sel ? g_theme.white : g_theme.text) : g_theme.dim;
    drawIcon(r.icon, 34, y + 28, 36,
             r.enabled ? g_theme.icon : blend565(g_theme.bg, g_theme.icon, 40));
    drawEllipsis(66, y + 2, 238, r.label, F20, txt);
    if (r.sub[0]) {
      drawEllipsis(84, y + 30, 220, r.sub, F20, sel ? g_theme.white : g_theme.dim);
    }
  }
  if (nSvc > SVC_VIS) drawScrollbar(64, 336, nSvc, SVC_VIS, first);
  if (mv.count >= 2) {
    bool selSet = mv.cursor == nSvc;
    textC(160, 383, mv.rows[nSvc].label, F20, selSet ? g_theme.yellow : g_theme.text);
  }
  bool selBack = mv.count >= 1 && mv.cursor == mv.count - 1;
  drawRedBackBar(selBack);
}

static void menuRenderServiceEdit() {
  MenuView &mv = g_ui.mv;
  int16_t idx = g_ui.selectedService;
  if (idx < 0 || idx >= MAX_SERVICES) return;
  const ServiceItem &s = g_cfg.services[idx];
  drawBackground(g_cfg.bgMenu);
  drawHeader(s.name, false);
  uint8_t focus = mv.cursor > 4 ? 0 : mv.cursor;
  bool editing = g_ui.editRow != 0xff;
  auto fldCol = [&](uint8_t f) -> uint16_t {
    if (focus == f) return editing ? g_theme.yellow : g_theme.accentHi;
    return g_theme.text;
  };
  int bx = 22, by = 84;
  gfx->drawRoundRect(bx, by, 20, 20, 3, focus == 0 ? fldCol(0) : g_theme.dim);
  if (s.enabled) drawCheck(bx + 2, by + 2, 16, focus == 0 ? fldCol(0) : g_theme.accent);
  text(48, 80, "Включить", F20, fldCol(0));

  char b[32];
  const char *u = s.byHours ? "ч" : "км";
  text(44, 132, "Интервал:", F20, fldCol(1));
  snprintf(b, sizeof(b), "%.0f %s", s.interval, u);
  textR(246, 170, b, F20, fldCol(1));

  text(44, 214, "След. сервис:", F20, fldCol(2));
  snprintf(b, sizeof(b), "%.0f %s", s.remaining, u);
  textR(246, 248, b, F20, fldCol(2));

  text(44, 292, "Предупр. за:", F20, fldCol(3));
  snprintf(b, sizeof(b), "%.0f %s", s.warn, u);
  textR(246, 328, b, F20, fldCol(3));

  textC(160, 382, "Моточасы", F20, fldCol(4));
  if (editing && focus >= 1 && focus <= 3) {
    int vy = focus == 1 ? 170 : (focus == 2 ? 248 : 328);
    drawArrow(92, vy + 18, 12, 0, g_theme.yellow);
    drawArrow(92, vy + 34, 12, 1, g_theme.yellow);
  }
  drawRedBackBar(false);
}

static bool serviceEditHandle(uint8_t btn, uint8_t ev) {
  MenuView &mv = g_ui.mv;
  int16_t idx = g_ui.selectedService;
  if (idx < 0 || idx >= MAX_SERVICES) return false;
  if (mv.cursor > 4) mv.cursor = 0;
  ServiceItem &s = g_cfg.services[idx];
  bool editing = g_ui.editRow != 0xff;
  if (editing) {
    if (btn == BTN_UP || btn == BTN_DOWN) {
      if (ev == EV_CLICK || ev == EV_REPEAT) {
        uint16_t fld = mv.cursor == 1 ? FLD_SVC_INTERVAL
                       : (mv.cursor == 2 ? FLD_SVC_REMAIN : FLD_SVC_WARN);
        fieldAdjust(fld, idx, btn == BTN_UP ? -1 : +1);
        markChanged();
      }
      return true;
    }
    if (btn == BTN_RESET && (ev == EV_CLICK || ev == EV_LONG)) {
      g_ui.editRow = 0xff;
      g_ui.dirty = true;
      return true;
    }
    return true;
  }
  if (btn == BTN_UP || btn == BTN_DOWN) {
    if (ev == EV_CLICK || ev == EV_REPEAT) {
      int dir = btn == BTN_UP ? -1 : +1;
      mv.cursor = (uint8_t)((mv.cursor + dir + 5) % 5);
      g_ui.dirty = true;
    }
    return true;
  }
  if (btn == BTN_RESET) {
    if (ev == EV_LONG) {
      g_ui.editRow = 0xff;
      g_ui.selectedService = -1;
      mv.cursor = 0;
      mv.scroll = 0;
      menuBuild(SCR_SERVICE_EDIT);
      g_ui.dirty = true;
      return true;
    }
    if (ev == EV_CLICK) {
      if (mv.cursor == 0) {
        s.enabled = !s.enabled;
        markChanged();
      } else if (mv.cursor >= 1 && mv.cursor <= 3) {
        g_ui.editRow = mv.cursor;
        g_ui.dirty = true;
      } else if (mv.cursor == 4) {
        s.byHours = !s.byHours;
        markChanged();
      }
    }
    return true;
  }
  return true;
}

void menuRender() {
  if (g_ui.screen == SCR_SERVICE) { menuRenderService(); return; }
  if (g_ui.screen == SCR_SERVICE_EDIT && g_ui.selectedService >= 0) {
    menuRenderServiceEdit();
    return;
  }
  MenuView &mv = g_ui.mv;
  drawBackground(g_cfg.bgMenu);
  drawHeader(mv.title, g_ui.depth > 1);
  int end = mv.scroll + VIS_ROWS;
  if (end > mv.count) end = mv.count;
  for (int i = mv.scroll; i < end; i++) {
    MenuRow &r = mv.rows[i];
    int y = LIST_Y + (i - mv.scroll) * ROW_H;
    bool sel = (i == mv.cursor);
    bool editing = sel && i == g_ui.editRow && rowEditable(r);
    drawRow(y, ROW_H, r.label, r.value, sel, r.check, r.checked, r.enabled, editing, r.icon, r.sub);
  }
  drawScrollbar(LIST_Y, VIS_ROWS * ROW_H, mv.count, VIS_ROWS, mv.scroll);

  // Hint for the selected row.
  const char *hint = "";
  if (mv.cursor < mv.count) {
    const MenuRow &r = mv.rows[mv.cursor];
    bool editing = g_ui.editRow == mv.cursor && rowEditable(r);
    if (editing) hint = "ВВЕРХ/ВНИЗ - изменить, СБРОС - ОК";
    else if (r.kind == RK_VALUE && r.action == ACT_FIELD) hint = "СБРОС - изменить, удержание - назад";
    else if (r.kind == RK_VALUE && r.action == ACT_PICKER) hint = "СБРОС - выбрать";
    else if (r.kind == RK_CHOICE) hint = "СБРОС - выбрать вариант";
    else if (r.kind == RK_TOGGLE) hint = "СБРОС - переключить";
    else if (r.kind == RK_SUBMENU) hint = "СБРОС - открыть";
    else if (r.kind == RK_BACK) hint = "СБРОС - назад";
    else if (r.hint[0]) hint = r.hint;
    else if (r.kind == RK_INFO) hint = "Информация";
    else hint = "СБРОС - выполнить";
  }
  drawHint(hint);
  drawDock("СБРОС", true, true);
}

// ================================================================ pickers
static void pickerTitle(const PickerCtx &p, char *out, size_t n) {
  switch (p.kind) {
    case PK_LANG: snprintf(out, n, "Язык"); break;
    case PK_UNITS: snprintf(out, n, "Единицы"); break;
    case PK_UNIT_DIST: snprintf(out, n, "Единица расстояния"); break;
    case PK_UNIT_VOL: snprintf(out, n, "Единица объема"); break;
    case PK_UNIT_TEMP: snprintf(out, n, "Единица температуры"); break;
    case PK_UNIT_CURCONS: snprintf(out, n, "Текущий расход"); break;
    case PK_UNIT_AVGCONS: snprintf(out, n, "Средний расход"); break;
    case PK_UNIT_PRESS: snprintf(out, n, "Единица давления"); break;
    case PK_UNIT_TORQUE: snprintf(out, n, "Единица момента"); break;
    case PK_TOPPARAM: snprintf(out, n, "Параметр %s", p.arg == 1 ? "2" : "1"); break;
    case PK_OKPARAM: snprintf(out, n, "Параметр области ОК"); break;
    case PK_BOTPARAM: snprintf(out, n, "Параметр нижней области"); break;
    case PK_MID_ITEMS: snprintf(out, n, "Пункты БК"); break;
    case PK_OK_ITEMS: snprintf(out, n, "Пункты БК (ОК)"); break;
    case PK_EXT_ITEMS: snprintf(out, n, "Дополн. данные"); break;
    case PK_HEATERS: snprintf(out, n, "Подогревы"); break;
    case PK_WAITING: snprintf(out, n, "Экран ожидания"); break;
    case PK_CANMON: snprintf(out, n, "CAN-монитор"); break;
    case PK_BOOST_MODE: snprintf(out, n, "Режим наддува"); break;
    case PK_SPEED_SRC: snprintf(out, n, "Источник скорости"); break;
    case PK_AUTO_GEAR: snprintf(out, n, "Режим АКПП"); break;
    case PK_COLOR: snprintf(out, n, "Цвет"); break;
    case PK_CUSTOM_COLOR: {
      const char *t = "Цвет текста";
      if (p.arg == 1) t = "Цвет иконок";
      else if (p.arg == 2) t = "Цвет акцента";
      else if (p.arg == 3) t = "Цвет фона";
      snprintf(out, n, "%s", t);
      break;
    }
    case PK_BG_MAIN: snprintf(out, n, "Подложка осн. экрана"); break;
    case PK_BG_MENU: snprintf(out, n, "Подложка меню"); break;
    case PK_CAR: snprintf(out, n, "Изображение машины"); break;
    case PK_POWEROFF: snprintf(out, n, "Экран отключения"); break;
    case PK_SPLASH: snprintf(out, n, "Вид заставки"); break;
    case PK_HOTKEY: {
      const char *t = p.arg == BTN_UP ? "Вверх" : p.arg == BTN_DOWN ? "Вниз" : "Сброс";
      snprintf(out, n, "Гор. клавиша: %s", t);
      break;
    }
    case PK_ECU_SELECT: snprintf(out, n, "Выбор ECU"); break;
    case PK_GROUP: snprintf(out, n, "Группа измерений"); break;
    case PK_GRAPH_PARAM: snprintf(out, n, "Параметр графика"); break;
    case PK_GRAPH_COLOR: snprintf(out, n, "Цвет графика"); break;
    case PK_OBD_ECU: snprintf(out, n, "ЭБУ параметра OBD"); break;
    case PK_OBD_GROUP: snprintf(out, n, "Группа параметра OBD"); break;
    case PK_OBD_FIELD: snprintf(out, n, "Поле параметра OBD"); break;
    case PK_OBD_TEXT: snprintf(out, n, "Название параметра"); break;
    case PK_OBD_ICON: snprintf(out, n, "Иконка параметра"); break;
    case PK_ICON_SIZE:
      snprintf(out, n, p.arg == 0 ? "Размер иконок (верх)" : "Размер иконок (низ)");
      break;
    case PK_TEXT_SIZE:
      snprintf(out, n, p.arg == 0 ? "Размер текста (верх)" :
                    (p.arg == 1 ? "Шрифт (низ)" : "Размер текста (центр)"));
      break;
    case PK_DIGIT_SIZE: snprintf(out, n, "Размер цифр (центр)"); break;
    case PK_ICON_SELECT:
      snprintf(out, n, p.arg == 0 ? "Значок: верх слева" :
                    p.arg == 1 ? "Значок: верх справа" :
                    p.arg == 2 ? "Значок: низ слева сверху" :
                    p.arg == 3 ? "Значок: низ слева снизу" :
                    p.arg == 4 ? "Значок: низ справа сверху" : "Значок: низ справа снизу");
      break;
    case PK_AREA_COLOR: {
      const char *t = "Цвет текста (верх)";
      if (p.arg == 1) t = "Цвет иконок (верх)";
      else if (p.arg == 2) t = "Цвет текста (низ)";
      else if (p.arg == 3) t = "Цвет иконок (низ)";
      else if (p.arg == 4) t = "Цвет прогресс-баров";
      snprintf(out, n, "%s", t);
      break;
    }
    default: snprintf(out, n, "Выбор"); break;
  }
}

static void pickerAdd(MenuView &mv, const char *label, bool checked, bool checkedStyle) {
  MenuRow &r = addBase(mv, RK_CHOICE, label);
  r.check = checkedStyle ? 2 : 1;
  r.checked = checked;
}

void pickerBuild() {
  PickerCtx &p = g_ui.picker;
  MenuView &mv = g_ui.mv;
  uint8_t keepCursor = mv.cursor;
  uint8_t keepScroll = mv.scroll;
  memset(&mv, 0, sizeof(mv));
  mv.cursor = keepCursor;
  mv.scroll = keepScroll;
  mv.list = true;
  pickerTitle(p, mv.title, sizeof(mv.title));
  p.multi = false;
  bool radio = true;
  uint8_t dist, vol, temp, cc, ac, pr, tq;
  unitsCurrent(dist, vol, temp, cc, ac, pr, tq);

  switch (p.kind) {
    case PK_LANG:
      for (uint8_t i = 0; i < LANG_COUNT; i++)
        pickerAdd(mv, kLangNames[i], g_cfg.language == i, radio);
      break;
    case PK_UNITS:
      for (uint8_t i = 0; i < 4; i++)
        pickerAdd(mv, kUnitsPresetNames[i], g_cfg.unitsMode == i, radio);
      break;
    case PK_UNIT_DIST:
      for (uint8_t i = 0; i < 2; i++) pickerAdd(mv, kDistNames[i], dist == i, radio);
      break;
    case PK_UNIT_VOL:
      for (uint8_t i = 0; i < 3; i++) pickerAdd(mv, kVolNames[i], vol == i, radio);
      break;
    case PK_UNIT_TEMP:
      for (uint8_t i = 0; i < 2; i++) pickerAdd(mv, kTempNames[i], temp == i, radio);
      break;
    case PK_UNIT_CURCONS:
      for (uint8_t i = 0; i < 3; i++) pickerAdd(mv, kCurConsNames[i], cc == i, radio);
      break;
    case PK_UNIT_AVGCONS:
      for (uint8_t i = 0; i < 4; i++) pickerAdd(mv, kAvgConsNames[i], ac == i, radio);
      break;
    case PK_UNIT_PRESS:
      for (uint8_t i = 0; i < 2; i++) pickerAdd(mv, kPressNames[i], pr == i, radio);
      break;
    case PK_UNIT_TORQUE:
      for (uint8_t i = 0; i < 2; i++) pickerAdd(mv, kTorqueNames[i], tq == i, radio);
      break;
    case PK_TOPPARAM: {
      uint8_t cur = p.arg == 1 ? g_cfg.topParam2 : g_cfg.topParam1;
      for (uint8_t i = 1; i < P_COUNT; i++) pickerAdd(mv, paramName(i, false), cur == i, radio);
      break;
    }
    case PK_OKPARAM:
      for (uint8_t i = 1; i < P_COUNT; i++)
        pickerAdd(mv, paramName(i, false), g_cfg.okParam == i, radio);
      break;
    case PK_BOTPARAM: {
      uint8_t cur = p.arg == 0 ? g_cfg.bottomTL : p.arg == 1 ? g_cfg.bottomBL
                    : p.arg == 2 ? g_cfg.bottomTR : g_cfg.bottomBR;
      for (uint8_t i = 1; i < P_COUNT; i++) pickerAdd(mv, paramName(i, false), cur == i, radio);
      break;
    }
    case PK_MID_ITEMS:
      p.multi = true; radio = false;
      for (uint8_t i = 1; i <= P_THROTTLE; i++)
        pickerAdd(mv, paramName(i, false), fieldChecked(FLD_MID_ITEM, i, 0), radio);
      break;
    case PK_OK_ITEMS:
      p.multi = true; radio = false;
      for (uint8_t i = 1; i <= P_THROTTLE; i++)
        pickerAdd(mv, paramName(i, false), fieldChecked(FLD_OK_ITEM, i, 0), radio);
      break;
    case PK_EXT_ITEMS:
      p.multi = true; radio = false;
      for (uint8_t i = 0; i < 10; i++)
        pickerAdd(mv, kExtNames[i], fieldChecked(FLD_EXT_ITEM, i, 0), radio);
      break;
    case PK_HEATERS:
      p.multi = true; radio = false;
      for (uint8_t i = 0; i < 4; i++)
        pickerAdd(mv, kHeaterNames[i], fieldChecked(FLD_HEATER, i, 0), radio);
      break;
    case PK_WAITING:
      p.multi = true; radio = false;
      for (uint8_t i = 0; i < 4; i++)
        pickerAdd(mv, kWaitingNames[i], fieldChecked(FLD_WAITING_ITEM, i, 0), radio);
      break;
    case PK_CANMON:
      p.multi = true; radio = false;
      for (uint8_t i = 0; i < 8; i++)
        pickerAdd(mv, kCanmonNames[i], fieldChecked(FLD_CANMON_ITEM, i, 0), radio);
      break;
    case PK_BOOST_MODE:
      for (uint8_t i = 0; i < 8; i++)
        pickerAdd(mv, kBoostNames[i], g_cfg.boostMode == i, radio);
      break;
    case PK_SPEED_SRC:
      for (uint8_t i = 0; i < 2; i++)
        pickerAdd(mv, kSpeedSrcNames[i], g_cfg.speedSource == i, radio);
      break;
    case PK_AUTO_GEAR:
      for (uint8_t i = 0; i < 3; i++)
        pickerAdd(mv, kAutoGearNames[i], g_cfg.autoGearMode == i, radio);
      break;
    case PK_COLOR:
      for (uint8_t i = 0; i < COLOR_PALETTE_COUNT; i++)
        pickerAdd(mv, paletteName(i), g_cfg.customAccent == i, radio);
      break;
    case PK_CUSTOM_COLOR: {
      uint8_t cur = g_cfg.customAccent;
      if (p.arg == 0) cur = g_cfg.customFont;
      else if (p.arg == 1) cur = g_cfg.customIcon;
      else if (p.arg == 2) cur = g_cfg.customAccent;
      else if (p.arg == 3) cur = g_cfg.customBg;
      for (uint8_t i = 0; i < COLOR_PALETTE_COUNT; i++)
        pickerAdd(mv, paletteName(i), cur == i, radio);
      break;
    }
    case PK_BG_MAIN:
      for (uint8_t i = 0; i < BG_STYLE_COUNT; i++) pickerAdd(mv, kBgNames[i], g_cfg.bgMain == i, radio);
      break;
    case PK_BG_MENU:
      for (uint8_t i = 0; i < BG_STYLE_COUNT; i++) pickerAdd(mv, kBgNames[i], g_cfg.bgMenu == i, radio);
      break;
    case PK_CAR:
      for (uint8_t i = 0; i < 3; i++) pickerAdd(mv, kCarNames[i], g_cfg.carStyle == i, radio);
      break;
    case PK_POWEROFF:
      for (uint8_t i = 0; i < 4; i++)
        pickerAdd(mv, kPoweroffNames[i], g_cfg.poweroffMode == i, radio);
      break;
    case PK_SPLASH:
      for (uint8_t i = 0; i < 3; i++) pickerAdd(mv, kSplashNames[i], g_cfg.splashStyle == i, radio);
      break;
    case PK_HOTKEY: {
      uint8_t b = (uint8_t)constrain(p.arg, 0, BTN_COUNT - 1);
      for (uint8_t i = 0; i < HK_COUNT; i++)
        pickerAdd(mv, kHotkeyNames[i], g_cfg.hotkey[b] == i, radio);
      break;
    }
    case PK_ECU_SELECT:
      for (uint8_t i = 0; i < Vehicle::ecuCount(); i++)
        pickerAdd(mv, Vehicle::ecuName(i), g_ui.ecuSelected == i, radio);
      break;
    case PK_GROUP: {
      uint8_t groups[16];
      uint8_t n = Vehicle::groupList(g_ui.ecuSelected, groups, 16);
      for (uint8_t i = 0; i < n; i++) {
        char b[24];
        snprintf(b, sizeof(b), "Группа %03u", (unsigned)groups[i]);
        pickerAdd(mv, b, g_ui.groupNum == groups[i], radio);
      }
      break;
    }
    case PK_GRAPH_PARAM: {
      uint8_t slot = (uint8_t)constrain(p.arg, 0, GRAPH_SLOTS - 1);
      pickerAdd(mv, "< Пусто >", g_graph.param[slot] == 0, radio);
      for (uint8_t i = 1; i < P_COUNT; i++)
        pickerAdd(mv, paramName(i, false), g_graph.param[slot] == i, radio);
      break;
    }
    case PK_GRAPH_COLOR: {
      uint8_t slot = (uint8_t)constrain(p.arg, 0, GRAPH_SLOTS - 1);
      for (uint8_t i = 0; i < COLOR_PALETTE_COUNT; i++)
        pickerAdd(mv, paletteName(i), g_graph.color[slot] == i, radio);
      break;
    }
    case PK_OBD_ECU: {
      uint8_t idx = (uint8_t)constrain(p.arg, 0, OBD_PARAMS - 1);
      for (uint8_t i = 0; i < Vehicle::ecuCount(); i++)
        pickerAdd(mv, Vehicle::ecuName(i), g_cfg.obd[idx].ecu == i, radio);
      break;
    }
    case PK_OBD_GROUP: {
      uint8_t idx = (uint8_t)constrain(p.arg, 0, OBD_PARAMS - 1);
      uint8_t groups[16];
      uint8_t n = Vehicle::groupList(g_cfg.obd[idx].ecu, groups, 16);
      for (uint8_t i = 0; i < n; i++) {
        char b[24];
        snprintf(b, sizeof(b), "Группа %03u", (unsigned)groups[i]);
        pickerAdd(mv, b, g_cfg.obd[idx].group == groups[i], radio);
      }
      break;
    }
    case PK_OBD_FIELD:
      for (uint8_t i = 0; i < 4; i++) {
        char b[16];
        snprintf(b, sizeof(b), "Поле %u", (unsigned)(i + 1));
        uint8_t idx = (uint8_t)constrain(p.arg, 0, OBD_PARAMS - 1);
        pickerAdd(mv, b, g_cfg.obd[idx].field == i + 1, radio);
      }
      break;
    case PK_OBD_TEXT: {
      uint8_t idx = (uint8_t)constrain(p.arg, 0, OBD_PARAMS - 1);
      for (uint8_t i = 0; i < Vehicle::obdTextCount(); i++)
        pickerAdd(mv, Vehicle::obdTextName(i), g_cfg.obd[idx].textIdx == i, radio);
      break;
    }
    case PK_OBD_ICON: {
      uint8_t idx = (uint8_t)constrain(p.arg, 0, OBD_PARAMS - 1);
      for (uint8_t i = 0; i < Vehicle::obdIconCount(); i++)
        pickerAdd(mv, Vehicle::obdIconName(i), g_cfg.obd[idx].iconIdx == i, radio);
      break;
    }
    case PK_ICON_SIZE: {
      uint8_t cur = p.arg == 0 ? g_cfg.topIconSize : g_cfg.bottomIconSize;
      for (uint8_t i = 0; i < 8; i++) {
        char b[16];
        snprintf(b, sizeof(b), "%u px", (unsigned)kIconSizeValues[i]);
        pickerAdd(mv, b, cur == kIconSizeValues[i], radio);
      }
      break;
    }
    case PK_TEXT_SIZE: {
      uint8_t cur = p.arg == 0 ? g_cfg.topTextSize
                  : p.arg == 1 ? g_cfg.bottomTextSize : g_cfg.midTextSize;
      for (uint8_t i = 0; i < 5; i++)
        pickerAdd(mv, kTextSizeNames[i], cur == i, radio);
      break;
    }
    case PK_DIGIT_SIZE: {
      uint8_t cur = g_cfg.midDigitSize < 5 ? g_cfg.midDigitSize : 2;
      for (uint8_t i = 0; i < 5; i++)
        pickerAdd(mv, kDigitScaleNames[i], cur == i, radio);
      break;
    }
    case PK_ICON_SELECT: {
      uint8_t cur = 0;
      switch (p.arg) {
        case 0: cur = g_cfg.topIcon1; break;
        case 1: cur = g_cfg.topIcon2; break;
        case 2: cur = g_cfg.bottomIconTL; break;
        case 3: cur = g_cfg.bottomIconBL; break;
        case 4: cur = g_cfg.bottomIconTR; break;
        default: cur = g_cfg.bottomIconBR; break;
      }
      pickerAdd(mv, "Авто (по параметру)", cur == 0, radio);
      for (uint8_t i = 1; i < IC_COUNT; i++)
        pickerAdd(mv, iconKindName(i), cur == i, radio);
      break;
    }
    case PK_AREA_COLOR: {
      uint8_t cur = g_cfg.topTextColor;
      if (p.arg == 1) cur = g_cfg.topIconColor;
      else if (p.arg == 2) cur = g_cfg.bottomTextColor;
      else if (p.arg == 3) cur = g_cfg.bottomIconColor;
      else if (p.arg == 4) cur = g_cfg.midBarColor;
      for (uint8_t i = 0; i < COLOR_PALETTE_COUNT; i++)
        pickerAdd(mv, paletteName(i), cur == i, radio);
      break;
    }
    default:
      break;
  }
  finishMenu(mv);
  p.cursor = mv.cursor;
  p.scroll = mv.scroll;
  p.count = mv.count;
}

static void pickerApply(int idx) {
  PickerCtx &p = g_ui.picker;
  bool persistent = true;
  bool theme = false;
  switch (p.kind) {
    case PK_LANG: if (idx < LANG_COUNT) g_cfg.language = idx; break;
    case PK_UNITS:
      if (idx < 4) {
        g_cfg.unitsMode = idx;
        if (idx != UNITS_CUSTOM) unitsApplyPreset();
      }
      break;
    case PK_UNIT_DIST: if (idx < 2) g_cfg.uDist = idx; g_cfg.unitsMode = UNITS_CUSTOM; break;
    case PK_UNIT_VOL: if (idx < 3) g_cfg.uVol = idx; g_cfg.unitsMode = UNITS_CUSTOM; break;
    case PK_UNIT_TEMP: if (idx < 2) g_cfg.uTemp = idx; g_cfg.unitsMode = UNITS_CUSTOM; break;
    case PK_UNIT_CURCONS: if (idx < 3) g_cfg.uCurCons = idx; g_cfg.unitsMode = UNITS_CUSTOM; break;
    case PK_UNIT_AVGCONS: if (idx < 4) g_cfg.uAvgCons = idx; g_cfg.unitsMode = UNITS_CUSTOM; break;
    case PK_UNIT_PRESS: if (idx < 2) g_cfg.uPress = idx; g_cfg.unitsMode = UNITS_CUSTOM; break;
    case PK_UNIT_TORQUE: if (idx < 2) g_cfg.uTorque = idx; g_cfg.unitsMode = UNITS_CUSTOM; break;
    case PK_TOPPARAM:
      if (idx < P_COUNT) {
        if (p.arg == 1) g_cfg.topParam2 = idx + 1; else g_cfg.topParam1 = idx + 1;
      }
      break;
    case PK_OKPARAM: if (idx < P_COUNT) g_cfg.okParam = idx + 1; break;
    case PK_BOTPARAM:
      if (idx < P_COUNT) {
        switch (p.arg) {
          case 0: g_cfg.bottomTL = idx + 1; break;
          case 1: g_cfg.bottomBL = idx + 1; break;
          case 2: g_cfg.bottomTR = idx + 1; break;
          default: g_cfg.bottomBR = idx + 1; break;
        }
      }
      break;
    case PK_MID_ITEMS: if (idx + 1 < 32) g_cfg.midMask ^= (1UL << (idx + 1)); break;
    case PK_OK_ITEMS: if (idx + 1 < 32) g_cfg.okMask ^= (1UL << (idx + 1)); break;
    case PK_EXT_ITEMS:
      if (idx < 16) g_ui.extMask[idx / 8] ^= (uint8_t)(1 << (idx % 8));
      persistent = false;
      break;
    case PK_HEATERS: if (idx < 8) g_cfg.topHeater ^= (uint8_t)(1 << idx); break;
    case PK_WAITING: if (idx < 8) g_cfg.waitingMask ^= (uint8_t)(1 << idx); break;
    case PK_CANMON: if (idx < 8) g_cfg.canMonMask ^= (uint8_t)(1 << idx); break;
    case PK_BOOST_MODE: if (idx < 8) g_cfg.boostMode = idx; break;
    case PK_SPEED_SRC: if (idx < 2) g_cfg.speedSource = idx; break;
    case PK_AUTO_GEAR: if (idx < 3) g_cfg.autoGearMode = idx; break;
    case PK_COLOR:
      if (idx < COLOR_PALETTE_COUNT) { g_cfg.customAccent = idx; g_cfg.colorPreset = 5; theme = true; }
      break;
    case PK_CUSTOM_COLOR:
      if (idx < COLOR_PALETTE_COUNT) {
        if (p.arg == 0) g_cfg.customFont = idx;
        else if (p.arg == 1) g_cfg.customIcon = idx;
        else if (p.arg == 2) g_cfg.customAccent = idx;
        else if (p.arg == 3) g_cfg.customBg = idx;
        g_cfg.colorPreset = 5;
        theme = true;
      }
      break;
    case PK_BG_MAIN: if (idx < BG_STYLE_COUNT) { g_cfg.bgMain = idx; theme = true; } break;
    case PK_BG_MENU: if (idx < BG_STYLE_COUNT) { g_cfg.bgMenu = idx; theme = true; } break;
    case PK_CAR: if (idx < 3) g_cfg.carStyle = idx; break;
    case PK_POWEROFF: if (idx < 4) g_cfg.poweroffMode = idx; break;
    case PK_SPLASH: if (idx < 3) g_cfg.splashStyle = idx; break;
    case PK_HOTKEY:
      if (idx < HK_COUNT) g_cfg.hotkey[constrain(p.arg, 0, BTN_COUNT - 1)] = idx;
      break;
    case PK_ECU_SELECT:
      if (idx < Vehicle::ecuCount()) {
        g_ui.ecuSelected = idx;
        g_ui.groupNum = firstGroup((uint8_t)idx);
        g_gg.fieldCount = 0;
      }
      persistent = false;
      break;
    case PK_GROUP: {
      uint8_t groups[16];
      uint8_t n = Vehicle::groupList(g_ui.ecuSelected, groups, 16);
      if (idx < n) g_ui.groupNum = groups[idx];
      g_gg.fieldCount = 0;
      persistent = false;
      break;
    }
    case PK_GRAPH_PARAM: {
      uint8_t slot = (uint8_t)constrain(p.arg, 0, GRAPH_SLOTS - 1);
      uint8_t param = (idx == 0) ? 0 : (uint8_t)constrain(idx, 0, P_COUNT - 1);
      g_graph.param[slot] = param;
      g_graph.color[slot] = param ? paramColor(param) : 0;
      if (g_graph.buf[slot]) {
        for (uint16_t k = 0; k < GRAPH_SAMPLES; k++) g_graph.buf[slot][k] = -1;
      }
      g_graph.count = 0;
      persistent = false;
      break;
    }
    case PK_GRAPH_COLOR:
      if (idx < COLOR_PALETTE_COUNT) {
        uint8_t slot = (uint8_t)constrain(p.arg, 0, GRAPH_SLOTS - 1);
        g_graph.color[slot] = idx;
      }
      persistent = false;
      break;
    case PK_OBD_ECU: {
      uint8_t i = (uint8_t)constrain(p.arg, 0, OBD_PARAMS - 1);
      if (idx < Vehicle::ecuCount()) {
        g_cfg.obd[i].ecu = idx;
        g_cfg.obd[i].group = firstGroup((uint8_t)idx);
        g_cfg.obd[i].field = 1;
      }
      break;
    }
    case PK_OBD_GROUP: {
      uint8_t i = (uint8_t)constrain(p.arg, 0, OBD_PARAMS - 1);
      uint8_t groups[16];
      uint8_t n = Vehicle::groupList(g_cfg.obd[i].ecu, groups, 16);
      if (idx < n) { g_cfg.obd[i].group = groups[idx]; g_cfg.obd[i].field = 1; }
      break;
    }
    case PK_OBD_FIELD:
      if (idx < 4) g_cfg.obd[constrain(p.arg, 0, OBD_PARAMS - 1)].field = idx + 1;
      break;
    case PK_OBD_TEXT:
      if (idx < Vehicle::obdTextCount())
        g_cfg.obd[constrain(p.arg, 0, OBD_PARAMS - 1)].textIdx = idx;
      break;
    case PK_OBD_ICON:
      if (idx < Vehicle::obdIconCount())
        g_cfg.obd[constrain(p.arg, 0, OBD_PARAMS - 1)].iconIdx = idx;
      break;
    case PK_ICON_SIZE:
      if (idx < 8) {
        uint8_t v = kIconSizeValues[idx];
        if (p.arg == 0) g_cfg.topIconSize = v; else g_cfg.bottomIconSize = v;
      }
      break;
    case PK_TEXT_SIZE:
      if (idx < 5) {
        if (p.arg == 0) g_cfg.topTextSize = idx;
        else if (p.arg == 1) g_cfg.bottomTextSize = idx;
        else g_cfg.midTextSize = idx;
      }
      break;
    case PK_DIGIT_SIZE:
      if (idx < 5) g_cfg.midDigitSize = idx;
      break;
    case PK_ICON_SELECT:
      if (idx < IC_COUNT) {
        switch (p.arg) {
          case 0: g_cfg.topIcon1 = idx; break;
          case 1: g_cfg.topIcon2 = idx; break;
          case 2: g_cfg.bottomIconTL = idx; break;
          case 3: g_cfg.bottomIconBL = idx; break;
          case 4: g_cfg.bottomIconTR = idx; break;
          default: g_cfg.bottomIconBR = idx; break;
        }
      }
      break;
    case PK_AREA_COLOR:
      if (idx < COLOR_PALETTE_COUNT) {
        if (p.arg == 0) g_cfg.topTextColor = idx;
        else if (p.arg == 1) g_cfg.topIconColor = idx;
        else if (p.arg == 2) g_cfg.bottomTextColor = idx;
        else if (p.arg == 3) g_cfg.bottomIconColor = idx;
        else if (p.arg == 4) g_cfg.midBarColor = idx;
      }
      break;
    default:
      persistent = false;
      break;
  }
  if (theme) themeApply();
  if (persistent) g_ui.cfgDirty = true;
  g_ui.dirty = true;

  if (p.multi) {
    p.cursor = g_ui.mv.cursor;
    p.scroll = g_ui.mv.scroll;
    pickerBuild();
  } else {
    closePicker();
  }
}

void pickerHandle(uint8_t btn, uint8_t ev) {
  PickerCtx &p = g_ui.picker;
  MenuView &mv = g_ui.mv;
  if (mv.count == 0) {
    if (btn == BTN_RESET) closePicker();
    return;
  }
  if (btn == BTN_UP || btn == BTN_DOWN) {
    if (ev == EV_CLICK || ev == EV_REPEAT) {
      int dir = btn == BTN_UP ? -1 : 1;
      int n = nextSelectable(mv.cursor, dir);
      if (n != mv.cursor) {
        mv.cursor = (uint8_t)n;
        if (mv.cursor < mv.scroll) mv.scroll = mv.cursor;
        if (mv.cursor >= mv.scroll + VIS_ROWS) mv.scroll = mv.cursor - VIS_ROWS + 1;
        p.cursor = mv.cursor;
        p.scroll = mv.scroll;
        g_ui.dirty = true;
      }
    }
    return;
  }
  if (btn == BTN_RESET) {
    if (ev == EV_LONG) {
      closePicker();
      return;
    }
    if (ev == EV_CLICK) {
      pickerApply(mv.cursor);
      return;
    }
  }
}

void pickerSelectIndex(int idx, bool activate) {
  PickerCtx &p = g_ui.picker;
  MenuView &mv = g_ui.mv;
  if (idx < 0 || idx >= mv.count) return;
  mv.cursor = (uint8_t)idx;
  if (mv.cursor < mv.scroll) mv.scroll = mv.cursor;
  if (mv.cursor >= mv.scroll + VIS_ROWS) mv.scroll = mv.cursor - VIS_ROWS + 1;
  p.cursor = mv.cursor;
  p.scroll = mv.scroll;
  g_ui.dirty = true;
  if (activate) pickerApply(mv.cursor);
}

void pickerRender() {
  PickerCtx &p = g_ui.picker;
  MenuView &mv = g_ui.mv;
  drawBackground(g_cfg.bgMenu);
  drawHeader(mv.title, true);
  int end = mv.scroll + VIS_ROWS;
  if (end > mv.count) end = mv.count;
  for (int i = mv.scroll; i < end; i++) {
    MenuRow &r = mv.rows[i];
    int y = LIST_Y + (i - mv.scroll) * ROW_H;
    bool sel = (i == mv.cursor);
    drawRow(y, ROW_H, r.label, r.value, sel, r.check, r.checked, true, false, r.icon);
  }
  drawScrollbar(LIST_Y, VIS_ROWS * ROW_H, mv.count, VIS_ROWS, mv.scroll);
  drawHint(p.multi ? "СБРОС - отметить, удержание - назад"
                  : "СБРОС - выбрать, удержание - назад");
  drawDock(p.multi ? "ОТМЕТИТЬ" : "ВЫБОР", true, true);
}

// ================================================================ entry
void menuEnter(uint16_t scr, int16_t ctx) {
  if (ctx > 0) {
    g_ui.mv.cursor = 0;
    g_ui.mv.scroll = 0;
    g_ui.picker.cursor = 0;
    g_ui.picker.scroll = 0;
    g_ui.editRow = 0xff;
  }
  if (scr == SCR_PICKER) {
    pickerBuild();
  } else if (isMenuScreen(scr)) {
    menuBuild(scr);
  }
}




