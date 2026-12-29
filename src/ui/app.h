// Shared application state and screen/action enums for the ColorMFA replica UI.
#pragma once

#include <stdint.h>
#include <stddef.h>

#include "../app/settings.h"
#include "../vehicle/vehicle.h"
#include "gfx.h"

// ---------------------------------------------------------------- buttons
enum ButtonEvent : uint8_t { EV_CLICK = 0, EV_LONG, EV_REPEAT };

// ---------------------------------------------------------------- screens
enum ScreenId : uint16_t {
  SCR_SPLASH = 0,
  SCR_MAIN,
  // Generic menu screens
  SCR_MENU_MAIN,
  SCR_MEAS,
  SCR_SETTINGS,
  SCR_GRAPHICS,
  SCR_DIAG,
  SCR_SYSTEM,
  SCR_SERVICE,
  SCR_SERVICE_EDIT,
  // Measurements
  SCR_TRIP1,
  SCR_TRIP2,
  SCR_TRIP_SUM,
  SCR_EXT,
  SCR_OIL,
  SCR_POWER,
  SCR_ACCEL,
  SCR_GRAPHS,
  SCR_GRAPH_VIEW,
  SCR_MAINSCREEN,
  SCR_GAUGES,
  // Settings
  SCR_SPEEDLIMIT,
  SCR_TIREINDEX,
  SCR_ECO,
  SCR_CALIB,
  SCR_GEARBOX_MODE,
  SCR_GEARS,
  SCR_NAVI_SET,
  SCR_COFFEE,
  SCR_OTHER,
  SCR_UNITS,
  SCR_CAL_BATTERY,
  SCR_CAL_SPEED_SRC,
  SCR_CAL_SPEED,
  SCR_CAL_CRUISE,
  SCR_CAL_CONS,
  SCR_CAL_BOOST,
  SCR_CAL_MKPP,
  // Graphics
  SCR_PROFILES,
  SCR_PROFILE_EDIT,
  SCR_BG,
  SCR_COLORS,
  SCR_COLOR_CUSTOM,
  SCR_TOPLINE,
  SCR_TOP_HEATERS,
  SCR_MIDAREA,
  SCR_MID_ITEMS,
  SCR_MID_EFFECTS,
  SCR_OKAREA,
  SCR_OK_ITEMS,
  SCR_OK_EFFECTS,
  SCR_BOTTOMAREA,
  SCR_BOTTOM_ITEMS,
  SCR_HOTKEYS,
  SCR_HOTKEY_EDIT,
  SCR_SPLASH_CFG,
  SCR_POWEROFF,
  SCR_WAITING,
  SCR_BRIGHTNESS,
  SCR_BRIGHT_CAL,
  SCR_CARIMAGE,
  SCR_GRAPH_CFG,
  SCR_GRAPH_SLOT,
  // Diagnostics
  SCR_ECU_SELECT,
  SCR_ECU_INFO,
  SCR_GROUP,
  SCR_GROUP_GRAPH,
  SCR_FAULTS,
  SCR_FAULT_DETAIL,
  SCR_OBD_CFG,
  SCR_OBD_PARAM,
  // Messages
  SCR_MESSAGES,
  // System
  SCR_LIGHT,
  SCR_COMFORT,
  SCR_TPMS,
  SCR_SUSP_SET,
  SCR_CANMON,
  SCR_SCREENSAVE,
  SCR_MOTORINFO,
  SCR_FIRMWARE,
  SCR_DEBUG,
  // Generic picker screen (pushed on the nav stack)
  SCR_PICKER,
  SCR_COUNT
};

// ---------------------------------------------------------------- rows/actions
enum RowKind : uint8_t {
  RK_ACTION = 0,  // activate -> action
  RK_SUBMENU,     // activate -> push arg screen
  RK_BACK,        // activate -> pop
  RK_TOGGLE,      // checkbox/toggle (action ACT_FIELD)
  RK_VALUE,       // editable value (action ACT_FIELD)
  RK_CHOICE,      // radio row (action ACT_FIELD or ACT_PICKER)
  RK_INFO,        // static information row
  RK_HEADER       // section header (not selectable)
};

enum ActionId : uint16_t {
  ACT_NONE = 0,
  ACT_PUSH,   // arg = ScreenId
  ACT_BACK,
  ACT_FIELD,  // arg = FieldId
  ACT_PICKER, // arg = PickerKind
  ACT_TRIP_RESET1,
  ACT_TRIP_RESET2,
  ACT_ACCEL_START,
  ACT_POWER_START,
  ACT_GRAPH_SHOW,
  ACT_READ_FAULTS,
  ACT_CLEAR_FAULTS,
  ACT_ECU_GROUP,
  ACT_FAULT_DETAIL,
  ACT_PROFILE_RESTORE,
  ACT_PROFILE_SAVE,
  ACT_PROFILE_DELETE,
  ACT_PROFILE_NAME,
  ACT_SERVICE_RESET,
  ACT_SERVICE_RESET_YES,
  ACT_TPMS_SAVE,
  ACT_TPMS_WHEEL,
  ACT_FIRMWARE_FLASH,
  ACT_SCREEN_OFF,
  ACT_SCREENSAVER,
  ACT_DBG_SCENARIO,
  ACT_DBG_IGNITION,
  ACT_DBG_DOORS,
  ACT_DBG_DOOR_IDX,
  ACT_DBG_PDC,
  ACT_DBG_SUSP,
  ACT_DBG_NAVI,
  ACT_DBG_CRUISE,
  ACT_DBG_MSG,
  ACT_DBG_FAULT,
  ACT_DBG_TRIP1,
  ACT_DBG_TRIP2,
  ACT_DBG_SAVEDATA,
  ACT_DBG_CLOSEALL,
  ACT_EXT_ITEMS,
  ACT_SVC_EDIT,
  ACT_CLEAR_MESSAGES,
  ACT_ABOUT,
  ACT_ECU_PICK,
  ACT_RESET_LIGHT,
  ACT_CLEAR_FAULTS_PROMPT,
  ACT_CLEAR_FAULTS_DO,
  ACT_PROFILE_DELETE_YES,
  ACT_PROFILE_EDIT,
  ACT_OBD_PARAM,
  ACT_GRAPH_CLEAR,
  ACT_OPEN_OVERLAY,
  ACT_CAN_LEARN_UP,
  ACT_CAN_LEARN_DOWN,
  ACT_CAN_LEARN_RESET,
  ACT_CAN_CLEAR,
  ACT_CAN_BITRATE,
  ACT_CAN_MONITOR,
  ACT_CAN_LISTEN
};

// ---------------------------------------------------------------- fields
enum FieldId : uint16_t {
  FLD_NONE = 0,
  // main screen / graphics
  FLD_TOPRADIO, FLD_TOPICONS, FLD_TOPHEATER,
  FLD_TOP_ICON_SIZE, FLD_TOP_TEXT_SIZE, FLD_TOP_TEXT_COLOR, FLD_TOP_ICON_COLOR,
  FLD_TOP_ICON1, FLD_TOP_ICON2,
  FLD_MID_BIGSPEED, FLD_MID_TEXT_SIZE, FLD_MID_DIGIT_SIZE,
  FLD_MID_BARS, FLD_MID_BAR_LEN, FLD_MID_BAR_WIDTH, FLD_MID_BAR_COLOR,
  FLD_OK_DATA, FLD_OK_CHANGEABLE, FLD_OK_ICONS, FLD_BOTTOM_ICONS,
  FLD_BOT_ICON_SIZE, FLD_BOT_TEXT_SIZE, FLD_BOT_TEXT_COLOR, FLD_BOT_ICON_COLOR,
  FLD_BOT_ICON_TL, FLD_BOT_ICON_BL, FLD_BOT_ICON_TR, FLD_BOT_ICON_BR,
  FLD_SPLASH_EN, FLD_BRIGHT_MODE, FLD_BRIGHT_MANUAL,
  FLD_BRIGHT_INMIN, FLD_BRIGHT_INMAX, FLD_BRIGHT_OUTMIN, FLD_BRIGHT_OUTMAX,
  // settings
  FLD_SPEEDLIMIT_EN, FLD_SPEEDLIMIT_SND, FLD_SPEEDLIMIT_KMH,
  FLD_TIRE_EN, FLD_TIRE_SND, FLD_TIRE_KMH,
  FLD_ECO_EN, FLD_ECO_LIMIT,
  FLD_BATTERY_CORR, FLD_SPEED_CORR, FLD_CRUISE_CORR, FLD_CONS_COEFF,
  FLD_GEAR_UP, FLD_GEAR_DOWN, FLD_GEAR_CRIT,
  FLD_NAVI_EN, FLD_NAVI_AUTO,
  FLD_COFFEE_T_EN, FLD_COFFEE_T_MIN, FLD_COFFEE_D_EN, FLD_COFFEE_D_KM,
  FLD_MENU_TO_EN, FLD_MENU_TO_SEC, FLD_MSG_TO_EN, FLD_MSG_TO_SEC,
  FLD_BLINK, FLD_SEATBELT, FLD_MIRROR,
  FLD_FINAL_DRIVE, FLD_GEAR_RATIO,  // arg 0..5
  // comfort / light
  FLD_COMINGHOME, FLD_LEAVINGHOME, FLD_COMFORT_TURNS, FLD_DAYTIME, FLD_FOOTWELL,
  FLD_WIPER_F, FLD_WIPER_R, FLD_COMFORT_WIN, FLD_DOOR_LOCKS,
  FLD_TPMS_EN, FLD_SUSP_EN, FLD_PDC_EN,
  // service (arg = service index)
  FLD_SVC_EN, FLD_SVC_BYHOURS, FLD_SVC_INTERVAL, FLD_SVC_REMAIN, FLD_SVC_WARN,
  // OBD (arg = param index)
  FLD_OBD_EN, FLD_OBD_P_EN, FLD_OBD_ECU, FLD_OBD_GROUP, FLD_OBD_FIELD, FLD_OBD_TEXT, FLD_OBD_ICON,
  // profiles (arg = profile index)
  FLD_PROF_SAVEMAIN, FLD_PROF_SAVECOLORS, FLD_PROF_SAVEBRIGHT,
  // choice / radio settings (arg2 = value when clicking a choice row)
  FLD_LANGUAGE, FLD_UNITS, FLD_UNIT_DIST, FLD_UNIT_VOL, FLD_UNIT_TEMP,
  FLD_UNIT_CURCONS, FLD_UNIT_AVGCONS, FLD_UNIT_PRESS, FLD_UNIT_TORQUE,
  FLD_AUTO_GEAR_MODE, FLD_SPEED_SOURCE, FLD_BOOST_MODE,
  FLD_COLOR_PRESET, FLD_BG_MAIN, FLD_BG_MENU, FLD_CAR_STYLE, FLD_POWEROFF_MODE,
  FLD_SPLASH_STYLE, FLD_HOTKEY,
  FLD_TOPPARAM, FLD_OKPARAM, FLD_BOTPARAM, FLD_CUSTOM_COLOR, FLD_GRAPH_PARAM, FLD_GRAPH_COLOR,
  // multi-select checkbox lists (arg2 = item)
  FLD_MID_ITEM, FLD_OK_ITEM, FLD_EXT_ITEM, FLD_HEATER, FLD_WAITING_ITEM, FLD_CANMON_ITEM,
  // effects
  FLD_MID_EFFECT, FLD_OK_EFFECT, FLD_MID_REFLECT, FLD_OK_REFLECT,
  // extra toggles / screensaver
  FLD_GEAR_ASSIST_EN, FLD_SS_EN, FLD_SS_SEC,
  FLD_GEARBOX_AUTO,
  // OBD main switches and numeric/selection rows (arg2 = obd param index)
  FLD_OBD_MASTER,
  // internal helpers
  FLD_PROFILE_ID, FLD_CANMON
};

// ---------------------------------------------------------------- pickers
enum PickerKind : uint16_t {
  PK_NONE = 0,
  PK_LANG, PK_UNITS, PK_UNIT_DIST, PK_UNIT_VOL, PK_UNIT_TEMP, PK_UNIT_CURCONS,
  PK_UNIT_AVGCONS, PK_UNIT_PRESS, PK_UNIT_TORQUE,
  PK_TOPPARAM, PK_OKPARAM, PK_BOTPARAM,
  PK_MID_ITEMS, PK_OK_ITEMS, PK_EXT_ITEMS,
  PK_HEATERS, PK_WAITING, PK_CANMON, PK_MID_EFFECT, PK_OK_EFFECT,
  PK_BOOST_MODE, PK_SPEED_SRC, PK_AUTO_GEAR,
  PK_COLOR, PK_CUSTOM_COLOR, PK_BG_MAIN, PK_BG_MENU, PK_CAR, PK_POWEROFF, PK_SPLASH,
  PK_HOTKEY,
  PK_ECU_SELECT, PK_GROUP, PK_GROUP_FIELDS,
  PK_GRAPH_PARAM, PK_GRAPH_COLOR,
  PK_OBD_ECU, PK_OBD_GROUP, PK_OBD_FIELD, PK_OBD_TEXT, PK_OBD_ICON,
  PK_ICON_SIZE, PK_TEXT_SIZE, PK_AREA_COLOR,
  PK_ICON_SELECT, PK_DIGIT_SIZE,
  PK_COUNT
};

struct MenuRow {
  char label[52];
  char value[36];
  char sub[36];
  char hint[72];
  uint8_t kind;
  uint16_t action;
  uint16_t field;
  int16_t arg;
  int16_t arg2;
  uint8_t check;  // 0 none, 1 checkbox, 2 radio
  bool checked;
  bool enabled;
  uint8_t icon;
};

#define MAX_MENU_ROWS 40

struct MenuView {
  char title[56];
  MenuRow rows[MAX_MENU_ROWS];
  uint8_t count;
  uint8_t cursor;
  uint8_t scroll;
  bool list;  // false for custom screens
};

// ---------------------------------------------------------------- picker
struct PickerCtx {
  uint16_t kind;
  int16_t arg;
  uint8_t cursor;
  uint8_t scroll;
  uint8_t count;
  bool multi;
};

// ---------------------------------------------------------------- nav stack
#define MAX_NAV_DEPTH 10
struct NavEntry {
  uint16_t screen;
  uint8_t cursor;
  uint8_t page;
  uint8_t aux;
};

// ---------------------------------------------------------------- overlays
enum OverlayId : uint8_t {
  OV_NONE = 0,
  OV_BRIGHTNESS,
  OV_PROFILES,
  OV_MSG_POPUP,
  OV_SCREENOFF,
  OV_SCREENSAVER,
  OV_POWEROFF,
  OV_WAITING,
  OV_DOORS,
  OV_PDC,
  OV_SUSPENSION,
  OV_NAVI,
  OV_LAUNCH
};

// ---------------------------------------------------------------- messages
#define MAX_MESSAGES 10
struct Message {
  uint8_t icon;
  uint8_t prio;      // 0 info, 1 warning, 2 critical
  bool active;
  bool acked;
  bool popup;
  char text[96];
  uint32_t expireMs;  // 0 = no timeout
};

struct DialogState {
  bool active;
  char title[40];
  char text[160];
  uint16_t actionYes;
  int16_t arg;
  uint8_t choice;  // 0 = Да, 1 = Нет
};

// ---------------------------------------------------------------- graph buffers
#define GRAPH_SLOTS 5
#define GRAPH_SAMPLES 1200
#define GROUP_SLOTS 4
#define GROUP_SAMPLES 600

struct GraphCfg {
  uint8_t param[GRAPH_SLOTS];   // ParamId, 0 = empty
  uint8_t color[GRAPH_SLOTS];   // palette index
  int16_t *buf[GRAPH_SLOTS];
  bool running;
  uint16_t count;     // valid samples
  uint16_t cursor;
  uint32_t lastSampleMs;
  uint8_t selected;
};

struct GroupGraph {
  uint8_t ecu, group;
  uint8_t fieldIdx[GROUP_SLOTS];
  uint8_t fieldCount;
  int16_t *buf[GROUP_SLOTS];
  float scaleMin[GROUP_SLOTS], scaleMax[GROUP_SLOTS];
  bool running;
  uint16_t count;
  uint16_t cursor;
  uint32_t lastSampleMs;
};

// ---------------------------------------------------------------- accel / power
struct AccelState {
  uint8_t phase;  // 0 setup, 1 ready, 2 running, 3 result, 4 graph
  uint8_t startKmh, stopKmh;
  float timer;
  float result;
  uint32_t lastMs;
  uint16_t count;
  int16_t speedBuf[300];
  int16_t boostBuf[300];
  int16_t rpmBuf[300];
  int16_t *series[3];
  bool started;
};

struct PowerState {
  uint8_t phase;  // 0 instructions, 1 measuring, 2 graph
  bool recording;
  uint16_t count;
  uint32_t lastMs;
  int16_t torqueBuf[400];
  int16_t powerBuf[400];
  int16_t boostBuf[400];
  int16_t rpmBuf[400];
  int16_t *series[4];
};

// ---------------------------------------------------------------- UI state
struct UiState {
  uint16_t screen;
  NavEntry nav[MAX_NAV_DEPTH];
  uint8_t depth;

  MenuView mv;
  PickerCtx picker;
  DialogState dialog;
  OverlayId overlay;

  // main screen
  uint8_t mainParamIdx;   // index in the enabled middle-parameter list
  uint8_t okParamIdx;     // index in the enabled OK-parameter list
  bool okFocus;
  uint32_t okFocusMs;
  uint8_t mainEffect;
  uint32_t animMs;

  // sub-screen state
  uint8_t subPage;        // trip pages etc.
  uint8_t editRow;        // row currently edited (-1 none)
  uint8_t editNamePos;
  bool editNameMode;
  int16_t editNameProfile;
  uint8_t editNameCharIdx;
  int16_t selectedFault;
  int16_t selectedGraphSlot;
  int16_t selectedService;
  int16_t selectedProfile;
  int16_t hotkeyIdx;
  uint8_t ecuSelected;
  uint8_t groupNum;
  uint8_t groupCursor;
  bool groupEdit;
  uint8_t obdParam;
  uint8_t gaugeType;
  uint8_t extScroll;
  uint8_t extMask[2];

  // overlay state
  uint8_t brightSlider;
  uint32_t brightHideMs;
  uint8_t profileCursor;
  uint8_t msgPopupIdx;
  uint32_t doorsShownMs;
  uint32_t suspensionShownMs;
  uint8_t poweroffPage;
  bool screenOffWoke;
  uint32_t lastActivityMs;
  uint8_t waitAnim;

  // messages
  Message messages[MAX_MESSAGES];
  uint8_t msgCount;
  uint8_t msgViewIdx;
  uint32_t lastMsgCheckMs;
  uint8_t popupCooldown;

  // launch
  bool launchSeen;
  uint32_t launchStartMs;
  float launchMaxBoost;
  uint32_t launchLowSinceMs;
  uint32_t doorsOpenSinceMs;
  uint32_t suspCloseMs;

  // brightness
  uint8_t brightCurrent;

  // misc
  bool dirty;
  bool cfgDirty;
  uint32_t lastRenderMs;
  uint32_t lastAutoSaveMs;
  bool pickerOpenFromMain;
};

extern UiState g_ui;
extern GraphCfg g_graph;
extern GroupGraph g_gg;
extern AccelState g_accel;
extern PowerState g_power;

// ---------------------------------------------------------------- ui.cpp API
void uiDirty();
void uiPostButton(uint8_t btn, uint8_t ev);
void uiSetScreen(uint16_t scr);
void navPush(uint16_t scr);
void navPop();
void navReplace(uint16_t scr);
void openPicker(uint16_t kind, int16_t arg);
void closePicker();
void openDialog(const char *title, const char *text, uint16_t actionYes, int16_t arg = 0);
void pushMessage(uint8_t icon, const char *text, uint8_t prio, uint16_t timeoutSec, bool popup);
void applyBrightness(uint8_t percent);
uint8_t brightnessPercent();
void openOverlay(OverlayId ov);
void closeOverlay();
void requestRender();
void wakeScreen();

// ---------------------------------------------------------------- menu.cpp API
void menuBuild(uint16_t scr);
bool menuHandle(uint8_t btn, uint8_t ev);
void menuRender();
void pickerBuild();
void pickerHandle(uint8_t btn, uint8_t ev);
void pickerRender();
void fieldFormat(uint16_t fld, int16_t arg, int16_t arg2, char *buf, size_t n);
bool fieldChecked(uint16_t fld, int16_t arg, int16_t arg2);
void fieldSet(uint16_t fld, int16_t arg, int16_t arg2);
void fieldAdjust(uint16_t fld, int16_t arg, int8_t dir);
bool isMenuScreen(uint16_t scr);
bool isCustomListScreen(uint16_t scr);
void menuSelectIndex(int idx, bool activate);
void pickerSelectIndex(int idx, bool activate);
void executeAction(uint16_t action, int16_t arg, int16_t arg2);
void menuEnter(uint16_t scr, int16_t ctx);

// ---------------------------------------------------------------- screens.cpp API
bool screensHandle(uint8_t btn, uint8_t ev);
void screensRender();
void screensEnter(uint16_t scr);
void screensUpdate(uint32_t nowMs);
void graphInit();
void graphReset(bool clearCfg);
void graphSample();
void glyphParamValue(uint8_t param, char *val, size_t vn, char *unit, size_t un, bool *big);
const char *paramName(uint8_t param, bool longName = false);
const char *paramUnit(uint8_t param);
bool paramEnabledInMask(uint32_t mask, uint8_t param);
uint8_t paramListFromMask(uint32_t mask, uint8_t *out, uint8_t maxOut);
void paramFormatValue(uint8_t param, char *val, size_t vn, char *unit, size_t un);
float paramNumeric(uint8_t param);
float paramNormalized(uint8_t param);
uint8_t paramColor(uint8_t param);
