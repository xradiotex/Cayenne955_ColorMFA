// UI skeleton for the ColorMFA test interface (touch control).
//
// Screens:
//   BOOT -> MAIN (4 areas, live data, on-screen ▲/▼/СБРОС)
//   MAIN -> MENU -> SUBMENU -> DETAIL / REF (reference image viewer)
//   REF viewer supports cycling through reference images (JPEG from LittleFS).
//
// CAN buttons are not wired yet (TBD CAN IDs). Touch stands in for ▲/▼/СБРОС.

#include <Arduino.h>
#include <stdio.h>
#include <string.h>

#include "display.h"
#include "font_data.h"
#include "refs.h"
#include "touch.h"
#include "ui.h"

// ---------------------------------------------------------------- palette
static constexpr uint16_t C565(uint8_t r, uint8_t g, uint8_t b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}
static const uint16_t COL_BG = C565(6, 8, 14);
static const uint16_t COL_PANEL = C565(16, 22, 34);
static const uint16_t COL_PANEL2 = C565(24, 32, 48);
static const uint16_t COL_LINE = C565(50, 70, 96);
static const uint16_t COL_TEXT = C565(240, 244, 250);
static const uint16_t COL_DIM = C565(140, 150, 165);
static const uint16_t COL_ACCENT = C565(70, 160, 255);
static const uint16_t COL_GREEN = C565(60, 220, 110);
static const uint16_t COL_RED = C565(255, 70, 70);
static const uint16_t COL_YELLOW = C565(255, 200, 60);
static const uint16_t COL_BTN = C565(34, 46, 66);
static const uint16_t COL_BTN_HOT = C565(46, 92, 150);

// ---------------------------------------------------------------- text
static const FontGlyph *findGlyph(const BitmapFont &f, uint32_t cp) {
  int lo = 0, hi = (int)f.count - 1;
  while (lo <= hi) {
    int mid = (lo + hi) >> 1;
    uint16_t c = f.glyphs[mid].cp;
    if (c == cp) return &f.glyphs[mid];
    if (c < cp)
      lo = mid + 1;
    else
      hi = mid - 1;
  }
  return nullptr;
}

static uint32_t nextCodepoint(const char *&s) {
  uint8_t c = (uint8_t)*s++;
  if (c < 0x80) return c;
  if ((c & 0xE0) == 0xC0) {
    uint32_t cp = (c & 0x1F) << 6;
    if (((uint8_t)*s & 0xC0) == 0x80) cp |= (*s++ & 0x3F);
    return cp;
  }
  if ((c & 0xF0) == 0xE0) {
    uint32_t cp = (c & 0x0F) << 12;
    if (((uint8_t)*s & 0xC0) == 0x80) cp |= (*s++ & 0x3F) << 6;
    if (((uint8_t)*s & 0xC0) == 0x80) cp |= (*s++ & 0x3F);
    return cp;
  }
  if ((c & 0xF8) == 0xF0) {
    uint32_t cp = (c & 0x07) << 18;
    for (int i = 0; i < 3; i++) {
      if (((uint8_t)*s & 0xC0) == 0x80) cp |= (*s++ & 0x3F) << (6 * (2 - i));
    }
    return cp;
  }
  return '?';
}

static int textW(const char *s, const BitmapFont &f) {
  int w = 0;
  while (*s) {
    uint32_t cp = nextCodepoint(s);
    const FontGlyph *g = findGlyph(f, cp);
    if (g) w += g->adv;
  }
  return w;
}

static void drawText(int x, int y, const char *s, const BitmapFont &f, uint16_t color) {
  while (*s) {
    uint32_t cp = nextCodepoint(s);
    const FontGlyph *g = findGlyph(f, cp);
    if (!g) continue;
    if (g->w && g->h) {
      gfx->drawBitmap(x + g->xoff, y + g->yoff, f.bitmap + g->off, g->w, g->h, color);
    }
    x += g->adv;
  }
}

static void drawTextC(int cx, int y, const char *s, const BitmapFont &f, uint16_t color) {
  drawText(cx - textW(s, f) / 2, y, s, f, color);
}

static void drawTextR(int rx, int y, const char *s, const BitmapFont &f, uint16_t color) {
  drawText(rx - textW(s, f), y, s, f, color);
}

static void drawBtn(int x, int y, int w, int h, const char *label, const BitmapFont &f,
                    uint16_t fill, uint16_t txt, uint16_t border) {
  gfx->fillRoundRect(x, y, w, h, 6, fill);
  gfx->drawRoundRect(x, y, w, h, 6, border);
  drawTextC(x + w / 2, y + (h - f.lineHeight) / 2, label, f, txt);
}

static bool inRect(uint16_t x, uint16_t y, int rx, int ry, int rw, int rh) {
  return x >= rx && x < rx + rw && y >= ry && y < ry + rh;
}

static int drawWrapped(int x, int y, int maxW, const char *text, const BitmapFont &f,
                       uint16_t color, int lineGap) {
  int yy = y;
  char line[160];
  line[0] = 0;
  int len = 0;
  const char *p = text;
  while (*p) {
    if (*p == '\n') {
      if (len) {
        drawText(x, yy, line, f, color);
        yy += f.lineHeight + lineGap;
        len = 0;
        line[0] = 0;
      }
      p++;
      continue;
    }
    if (*p == ' ') {
      p++;
      continue;
    }
    const char *ws = p;
    while (*p && *p != ' ' && *p != '\n') p++;
    int wlen = (int)(p - ws);
    if (wlen > 70) wlen = 70;
    char word[80];
    memcpy(word, ws, wlen);
    word[wlen] = 0;
    char cand[160];
    if (len) {
      snprintf(cand, sizeof(cand), "%s %s", line, word);
    } else {
      snprintf(cand, sizeof(cand), "%s", word);
    }
    if (len && textW(cand, f) > maxW) {
      drawText(x, yy, line, f, color);
      yy += f.lineHeight + lineGap;
      snprintf(line, sizeof(line), "%s", word);
      len = (int)strlen(line);
    } else {
      snprintf(line, sizeof(line), "%s", cand);
      len = (int)strlen(line);
    }
  }
  if (len) {
    drawText(x, yy, line, f, color);
    yy += f.lineHeight + lineGap;
  }
  return yy;
}

// ---------------------------------------------------------------- screens
enum Screen : uint8_t {
  SCR_BOOT,
  SCR_MAIN,
  SCR_MENU,
  SCR_SUBMENU,
  SCR_DETAIL,
  SCR_REF,
  SCR_BRIGHT,
};

static Screen s_screen = SCR_BOOT;
static bool s_dirty = true;
static uint32_t s_bootMs = 0;

// main screen state
static int s_topIdx = 0;
static int s_midIdx = 0;
static int s_okIdx = 0;
static int s_botLIdx = 0;
static int s_botRIdx = 0;
static bool s_okFocus = false;
static uint32_t s_okFocusMs = 0;

// menu state
static int s_menuScroll = 0;
static int s_section = 0;
static int s_subScroll = 0;

// detail state
static const char *s_detailTitle = "";
static const char *s_detailDesc = "";

// reference viewer state
#define MAX_REF_LIST 96
static int s_refIdx[MAX_REF_LIST];
static int s_refCount = 0;
static int s_refPos = 0;
static int s_refBack = SCR_MENU;
static const char *s_refTitle = "";

// brightness state
static int s_brightness = 80;
static int s_specialBack = SCR_SUBMENU;

// ---------------------------------------------------------------- main screen data
static const char *TOP_L[] = {"FM 101.5", "BT AUDIO", "USB"};
static const char *TOP_R[] = {"22.0°C", "4G", "--"};
static const int TOP_N = 3;

static const char *MID_LABEL[] = {"СРЕДНИЙ РАСХОД", "НАПРЯЖЕНИЕ БОРТСЕТИ", "ТЕМП. ОЖ",
                                  "СКОРОСТЬ", "НАДДУВ"};
static const char *MID_VAL[] = {"9.8", "14.2", "92", "110", "1.2"};
static const char *MID_UNIT[] = {"л/100км", "В", "°C", "км/ч", "бар"};
static const int MID_N = 5;

static const char *OK_TEXT[] = {"OK", "TPMS 2.1", "МАСЛО!"};
static const int OK_N = 3;

static const char *BOTL_VAL[] = {"5.2", "12.6", "0.8"};
static const char *BOTL_UNIT[] = {"км", "В", "ч"};
static const int BOTL_N = 3;

static const char *BOTR_VAL[] = {"12.6", "82", "245"};
static const char *BOTR_UNIT[] = {"В", "°C", "кПа"};
static const int BOTR_N = 3;

// ---------------------------------------------------------------- menu data
enum Target : uint8_t {
  TG_DETAIL,
  TG_REF,
  TG_GALLERY,
  TG_DOORS,
  TG_PDC,
  TG_SUSP,
  TG_LAUNCH,
  TG_NAVI,
  TG_PROFILES,
  TG_BRIGHT,
  TG_MSG,
  TG_MENU_MSG,
  TG_SERVICE,
  TG_MAIN,
};

struct MenuItem {
  const char *label;
  Target target;
  const char *arg;
  const char *desc;
};

struct MenuSection {
  const char *title;
  const MenuItem *items;
  uint8_t count;
};

static const MenuItem ITEMS_MEAS[] = {
    {"Данные БК1", TG_DETAIL, nullptr, "Пробег, средний расход топлива и время в пути за поездку БК1."},
    {"Данные БК2", TG_DETAIL, nullptr, "Вторая независимая поездка БК2."},
    {"Общие данные", TG_DETAIL, nullptr, "Общий пробег, моточасы, средние значения."},
    {"Дополн. данные", TG_DETAIL, nullptr, "Дополнительные параметры: температура масла, АКБ и т.п."},
    {"Уровень масла", TG_DETAIL, nullptr, "Отображение уровня масла (при поддержке автомобилем)."},
    {"Мощность", TG_DETAIL, nullptr, "Крутящий момент и мощность."},
    {"Разгон", TG_DETAIL, nullptr, "Замеры разгона 0-100 км/ч и на участке."},
    {"Графики", TG_DETAIL, nullptr, "Графики параметров в реальном времени."},
    {"Приборы", TG_DETAIL, nullptr, "Экран приборов (стрелочные индикаторы)."},
};

static const MenuItem ITEMS_SET[] = {
    {"Огр. скорости", TG_DETAIL, nullptr, "Порог предупреждения о превышении скорости."},
    {"ЭКО режим", TG_DETAIL, nullptr, "Подсказки для экономичного вождения."},
    {"Калибровка", TG_DETAIL, nullptr, "Калибровка МКПП (передаточные числа) и датчиков."},
    {"Режим АКПП", TG_DETAIL, nullptr, "Выбор режима отображения АКПП (P-R-N-D и т.п.)."},
    {"Перекл. передач", TG_DETAIL, nullptr, "Подсказки переключения передач."},
    {"Навигация", TG_NAVI, nullptr, ""},
    {"Кофе-брэйк", TG_DETAIL, nullptr, "Напоминание о перерыве в движении."},
    {"Разное", TG_DETAIL, nullptr, "Таймаут сообщений, мигание иконок и др."},
};

static const MenuItem ITEMS_DESIGN[] = {
    {"Профили", TG_PROFILES, nullptr, ""},
    {"Подложка", TG_DETAIL, nullptr, "Выбор фоновой подложки основного экрана."},
    {"Цвета", TG_DETAIL, nullptr, "Настройка цветов элементов интерфейса."},
    {"Верхняя строка", TG_REF, "top", ""},
    {"Средняя область", TG_REF, "middle", ""},
    {"Область ОК", TG_REF, "ok", ""},
    {"Нижняя область", TG_REF, "bottom", ""},
    {"Гор. клавиши", TG_DETAIL, nullptr, "Назначение горячих клавиш: навигация, яркость, профили."},
    {"Заставка", TG_DETAIL, nullptr, "Экран заставки при простое."},
    {"Отключение", TG_DETAIL, nullptr, "Экран выключения."},
    {"Ожидание", TG_DETAIL, nullptr, "Экран ожидания."},
    {"Яркость", TG_BRIGHT, nullptr, ""},
    {"Машина", TG_DETAIL, nullptr, "Изображение автомобиля для экрана дверей."},
};

static const MenuItem ITEMS_OBD[] = {
    {"Выбор ECU", TG_DETAIL, nullptr, "Выбор диагностируемого блока управления."},
    {"Блоки измерений", TG_DETAIL, nullptr, "Измеряемые величины выбранного ECU."},
    {"Читать ошибки", TG_DETAIL, nullptr, "Чтение и расшифровка кодов неисправностей."},
    {"Стереть ошибки", TG_DETAIL, nullptr, "Сброс кодов неисправностей."},
    {"Данные OBD", TG_DETAIL, nullptr, "Поток данных OBD-II."},
};

static const MenuItem ITEMS_MSG[] = {
    {"Список сообщений", TG_MENU_MSG, nullptr, ""},
};

static const MenuItem ITEMS_SYS[] = {
    {"Язык", TG_DETAIL, nullptr, "Язык интерфейса (RU/EN)."},
    {"Единицы", TG_DETAIL, nullptr, "Единицы измерения."},
    {"Свет и обзор", TG_DETAIL, nullptr, "Настройки света и обзора."},
    {"Комфорт", TG_DETAIL, nullptr, "Комфортные функции."},
    {"TPMS", TG_DETAIL, nullptr, "Система контроля давления в шинах."},
    {"Пневмоподв.", TG_SUSP, nullptr, ""},
    {"КАН-монитор", TG_DETAIL, nullptr, "Монитор CAN-шины (отладка)."},
    {"Скринсэйв", TG_DETAIL, nullptr, "Настройки скринсэйвера."},
    {"МоторИнфо", TG_DETAIL, nullptr, "Информация о моторе."},
    {"Прошивка", TG_DETAIL, nullptr, "Обновление прошивки."},
    {"Debug", TG_DETAIL, nullptr, "Отладочный вывод."},
};

static const MenuItem ITEMS_SRV[] = {
    {"Сервисные интервалы", TG_SERVICE, nullptr, ""},
};

static const MenuItem ITEMS_DEMO[] = {
    {"Основной экран (живой)", TG_MAIN, nullptr, ""},
    {"Двери", TG_DOORS, nullptr, ""},
    {"Парктроники", TG_PDC, nullptr, ""},
    {"Пневмоподвеска", TG_SUSP, nullptr, ""},
    {"Launch Control", TG_LAUNCH, nullptr, ""},
    {"Навигация", TG_NAVI, nullptr, ""},
    {"Сообщение о неисправности", TG_MSG, nullptr, ""},
    {"Яркость", TG_BRIGHT, nullptr, ""},
    {"Профили", TG_PROFILES, nullptr, ""},
};

static const MenuItem ITEMS_REF[] = {
    {"Все картинки (76)", TG_GALLERY, nullptr, ""},
    {"Основной экран", TG_REF, "mainscreen", ""},
    {"Верхняя строка", TG_REF, "top", ""},
    {"Средняя область", TG_REF, "middle", ""},
    {"Область ОК", TG_REF, "ok", ""},
    {"Нижняя область", TG_REF, "bottom", ""},
    {"Круиз-контроль", TG_REF, "cruise", ""},
    {"Сообщения", TG_REF, "msg", ""},
    {"Двери", TG_REF, "doors", ""},
    {"Парктроники", TG_REF, "pdc", ""},
    {"Пневмоподвеска", TG_REF, "susp", ""},
    {"Launch Control", TG_REF, "launch", ""},
    {"Навигация", TG_REF, "navi", ""},
    {"Меню", TG_REF, "menu", ""},
    {"Сервис", TG_REF, "service", ""},
    {"Яркость", TG_REF, "bright", ""},
    {"Профили", TG_REF, "profiles", ""},
};

static const MenuSection SECTIONS[] = {
    {"Измерения", ITEMS_MEAS, (uint8_t)(sizeof(ITEMS_MEAS) / sizeof(ITEMS_MEAS[0]))},
    {"Параметры", ITEMS_SET, (uint8_t)(sizeof(ITEMS_SET) / sizeof(ITEMS_SET[0]))},
    {"Графика", ITEMS_DESIGN, (uint8_t)(sizeof(ITEMS_DESIGN) / sizeof(ITEMS_DESIGN[0]))},
    {"Диагностика", ITEMS_OBD, (uint8_t)(sizeof(ITEMS_OBD) / sizeof(ITEMS_OBD[0]))},
    {"Сообщения", ITEMS_MSG, (uint8_t)(sizeof(ITEMS_MSG) / sizeof(ITEMS_MSG[0]))},
    {"Служебные", ITEMS_SYS, (uint8_t)(sizeof(ITEMS_SYS) / sizeof(ITEMS_SYS[0]))},
    {"Сервис", ITEMS_SRV, (uint8_t)(sizeof(ITEMS_SRV) / sizeof(ITEMS_SRV[0]))},
    {"Демо", ITEMS_DEMO, (uint8_t)(sizeof(ITEMS_DEMO) / sizeof(ITEMS_DEMO[0]))},
    {"Референсы", ITEMS_REF, (uint8_t)(sizeof(ITEMS_REF) / sizeof(ITEMS_REF[0]))},
};
static const int SECTION_COUNT = (int)(sizeof(SECTIONS) / sizeof(SECTIONS[0]));

// ---------------------------------------------------------------- ref groups
static const char *const STEMS_TOP[] = {"top_1", "top_2"};
static const char *const STEMS_MIDDLE[] = {
    "1",  "2",  "3",  "4",  "5",  "6",  "7",  "8",  "9",  "10", "11",
    "12", "13", "14", "15", "16", "17", "18", "19", "20", "21", "22"};
static const char *const STEMS_OK[] = {"ok_area", "msg_1", "msg_2", "msg_3_", "sys_msg_ok_"};
static const char *const STEMS_BOTTOM[] = {"bottom_", "lowrange_"};
static const char *const STEMS_DOORS[] = {"doors_"};
static const char *const STEMS_PDC[] = {"pdc_1", "pdc_2"};
static const char *const STEMS_SUSP[] = {"suspension2"};
static const char *const STEMS_LAUNCH[] = {"launch_1_", "launch_2_", "launch_3_"};
static const char *const STEMS_NAVI[] = {
    "navi_",
    "navi_mono_1", "navi_mono_2", "navi_mono_3", "navi_mono_4", "navi_mono_5",
    "navi_color_1", "navi_color_2", "navi_color_3", "navi_color_4", "navi_color_5",
    "navi_bap_1_1", "navi_bap_1_2", "navi_bap_1_3", "navi_bap_1_4", "navi_bap_1_5",
    "navi_bap_2_1", "navi_bap_2_2", "navi_bap_2_3", "navi_bap_2_4", "navi_bap_2_5",
    "navi_bap_3_1", "navi_bap_3_2", "navi_bap_3_3", "navi_bap_3_4", "navi_bap_3_5"};
static const char *const STEMS_MSG[] = {"sys_msg_", "sys_msg_ok_"};
static const char *const STEMS_MENU_MSG[] = {"menu_ok_message", "sys_msg_", "sys_msg_ok_"};
static const char *const STEMS_SERVICE[] = {"menu_service_1", "menu_service_2", "menu_service_3",
                                            "menu_service_4", "menu_service_5"};
static const char *const STEMS_BRIGHT[] = {"backlight"};
static const char *const STEMS_PROFILES[] = {"profile_select"};
static const char *const STEMS_CRUISE[] = {"cruise_"};
static const char *const STEMS_MENU[] = {"menu"};
static const char *const STEMS_MAINSCREEN[] = {"mainscreen"};

// ---------------------------------------------------------------- forward decls
static void goMain();
static void goMenu();
static void openSubmenu(int section);
static void openItem(const MenuItem &it);
static void openStems(const char *const *stems, int n, const char *title, int back);
static void openRefGroup(const char *key, int back);
static void openGallery(int back);
static void render();
static void onTap(uint16_t x, uint16_t y);
static void onLong(uint16_t x, uint16_t y);

// ---------------------------------------------------------------- navigation helpers
static void goMain() {
  s_screen = SCR_MAIN;
  s_dirty = true;
}

static void goMenu() {
  s_screen = SCR_MENU;
  s_dirty = true;
}

static void openStems(const char *const *stems, int n, const char *title, int back) {
  s_refCount = 0;
  for (int i = 0; i < n && s_refCount < MAX_REF_LIST; i++) {
    int idx = refFind(stems[i]);
    if (idx >= 0) s_refIdx[s_refCount++] = idx;
  }
  s_refPos = 0;
  s_refTitle = title;
  s_refBack = back;
  if (s_refCount == 0) {
    s_screen = (Screen)back;
    s_dirty = true;
  } else {
    s_screen = SCR_REF;
    s_dirty = true;
  }
}

static void openGallery(int back) {
  s_refCount = 0;
  for (int i = 0; i < refCount() && s_refCount < MAX_REF_LIST; i++) {
    s_refIdx[s_refCount++] = i;
  }
  s_refPos = 0;
  s_refTitle = "Все референсы";
  s_refBack = back;
  s_screen = SCR_REF;
  s_dirty = true;
}

static void openRefGroup(const char *key, int back) {
  if (!strcmp(key, "top")) {
    openStems(STEMS_TOP, 2, "Верхняя строка", back);
  } else if (!strcmp(key, "middle")) {
    openStems(STEMS_MIDDLE, 22, "Средняя область", back);
  } else if (!strcmp(key, "ok")) {
    openStems(STEMS_OK, 5, "Область ОК", back);
  } else if (!strcmp(key, "bottom")) {
    openStems(STEMS_BOTTOM, 2, "Нижняя область", back);
  } else if (!strcmp(key, "doors")) {
    openStems(STEMS_DOORS, 1, "Отображение дверей", back);
  } else if (!strcmp(key, "pdc")) {
    openStems(STEMS_PDC, 2, "Парктроники", back);
  } else if (!strcmp(key, "susp")) {
    openStems(STEMS_SUSP, 1, "Пневмоподвеска", back);
  } else if (!strcmp(key, "launch")) {
    openStems(STEMS_LAUNCH, 3, "Launch Control", back);
  } else if (!strcmp(key, "navi")) {
    openStems(STEMS_NAVI, (int)(sizeof(STEMS_NAVI) / sizeof(STEMS_NAVI[0])), "Навигация", back);
  } else if (!strcmp(key, "msg")) {
    openStems(STEMS_MSG, 2, "Сообщения", back);
  } else if (!strcmp(key, "menu_msg")) {
    openStems(STEMS_MENU_MSG, 3, "Меню - Сообщения", back);
  } else if (!strcmp(key, "service")) {
    openStems(STEMS_SERVICE, 5, "Сервис", back);
  } else if (!strcmp(key, "bright")) {
    openStems(STEMS_BRIGHT, 1, "Яркость", back);
  } else if (!strcmp(key, "profiles")) {
    openStems(STEMS_PROFILES, 1, "Профили", back);
  } else if (!strcmp(key, "cruise")) {
    openStems(STEMS_CRUISE, 1, "Круиз-контроль", back);
  } else if (!strcmp(key, "menu")) {
    openStems(STEMS_MENU, 1, "Меню", back);
  } else if (!strcmp(key, "mainscreen")) {
    openStems(STEMS_MAINSCREEN, 1, "Основной экран", back);
  }
}

static void applyBrightness() {
  int v = s_brightness;
  if (v < 5) v = 5;
  if (v > 100) v = 100;
  int pwm = 25 + (v - 5) * 230 / 95;
  analogWrite(LCD_BL, pwm);
}

static void openItem(const MenuItem &it) {
  s_specialBack = SCR_SUBMENU;
  switch (it.target) {
    case TG_DETAIL:
      s_detailTitle = it.label;
      s_detailDesc = it.desc ? it.desc : "";
      s_screen = SCR_DETAIL;
      break;
    case TG_REF:
      openRefGroup(it.arg, SCR_SUBMENU);
      break;
    case TG_GALLERY:
      openGallery(SCR_SUBMENU);
      break;
    case TG_DOORS:
      openRefGroup("doors", SCR_SUBMENU);
      break;
    case TG_PDC:
      openRefGroup("pdc", SCR_SUBMENU);
      break;
    case TG_SUSP:
      openRefGroup("susp", SCR_SUBMENU);
      break;
    case TG_LAUNCH:
      openRefGroup("launch", SCR_SUBMENU);
      break;
    case TG_NAVI:
      openRefGroup("navi", SCR_SUBMENU);
      break;
    case TG_PROFILES:
      openRefGroup("profiles", SCR_SUBMENU);
      break;
    case TG_BRIGHT:
      s_screen = SCR_BRIGHT;
      break;
    case TG_MSG:
      openRefGroup("msg", SCR_SUBMENU);
      break;
    case TG_MENU_MSG:
      openRefGroup("menu_msg", SCR_SUBMENU);
      break;
    case TG_SERVICE:
      openRefGroup("service", SCR_SUBMENU);
      break;
    case TG_MAIN:
      s_screen = SCR_MAIN;
      break;
  }
  s_dirty = true;
}

static void openSubmenu(int section) {
  if (section < 0 || section >= SECTION_COUNT) return;
  s_section = section;
  s_subScroll = 0;
  s_screen = SCR_SUBMENU;
  s_dirty = true;
}

// ---------------------------------------------------------------- render: main screen
static void renderMain() {
  gfx->fillScreen(COL_BG);

  // ---- top area
  gfx->fillRect(0, 0, LCD_W, 44, COL_PANEL);
  drawText(10, 12, TOP_L[s_topIdx], font16, COL_TEXT);
  drawTextR(310, 12, TOP_R[s_topIdx], font16, COL_ACCENT);
  gfx->drawFastHLine(0, 44, LCD_W, COL_LINE);

  // ---- middle area
  drawText(10, 54, "СРЕДНЯЯ ОБЛАСТЬ", font12, COL_DIM);
  drawTextR(310, 54, "NAVI", font12, COL_GREEN);
  drawTextC(160, 100, MID_VAL[s_midIdx], font32, COL_TEXT);
  drawTextC(160, 142, MID_UNIT[s_midIdx], font24, COL_ACCENT);
  drawTextC(160, 182, MID_LABEL[s_midIdx], font16, COL_DIM);
  gfx->drawFastHLine(30, 222, 260, COL_LINE);
  drawTextC(160, 240, "КРУИЗ 110 км/ч", font16, COL_GREEN);
  drawTextC(160, 268, "меню: СБРОС", font12, COL_DIM);
  gfx->drawFastHLine(0, 300, LCD_W, COL_LINE);

  // ---- OK area
  gfx->fillRect(0, 301, LCD_W, 44, COL_PANEL);
  if (s_okFocus) drawText(8, 315, "→", font16, COL_YELLOW);
  uint16_t okCol = (s_okIdx == 0) ? COL_GREEN : COL_RED;
  if (s_okIdx == 0)
    drawTextC(160, 315, "OK", font16, okCol);
  else
    drawTextC(160, 315, OK_TEXT[s_okIdx], font16, okCol);
  gfx->drawFastHLine(0, 345, LCD_W, COL_LINE);

  // ---- bottom area
  gfx->fillRect(0, 346, LCD_W, 78, COL_BG);
  drawTextC(160, 354, "D", font32, COL_TEXT);
  drawText(12, 354, BOTL_VAL[s_botLIdx], font24, COL_TEXT);
  drawText(12, 386, BOTL_UNIT[s_botLIdx], font12, COL_DIM);
  drawTextR(308, 354, BOTR_VAL[s_botRIdx], font24, COL_TEXT);
  drawTextR(308, 386, BOTR_UNIT[s_botRIdx], font12, COL_DIM);
  gfx->drawFastHLine(0, 422, LCD_W, COL_LINE);

  // ---- touch stand-in for ▲ / ▼ / СБРОС
  drawBtn(4, 430, 100, 44, "▲", font24, COL_BTN, COL_TEXT, COL_LINE);
  drawBtn(110, 430, 100, 44, "▼", font24, COL_BTN, COL_TEXT, COL_LINE);
  drawBtn(216, 430, 100, 44, "СБРОС", font16, COL_BTN_HOT, COL_TEXT, COL_ACCENT);
}

static void mainUp() {
  if (s_okFocus) {
    s_okIdx = (s_okIdx + 1) % OK_N;
  } else {
    s_midIdx = (s_midIdx + 1) % MID_N;
  }
  s_dirty = true;
}

static void mainDown() {
  if (s_okFocus) {
    s_okIdx = (s_okIdx + OK_N - 1) % OK_N;
  } else {
    s_midIdx = (s_midIdx + MID_N - 1) % MID_N;
  }
  s_dirty = true;
}

// Touch stand-in for the steering-wheel "СБРОС" button: opens the ColorMFA menu.
// (In production this is a CAN button; IDs are TBD.)
static void mainReset() { goMenu(); }

static void mainTap(uint16_t x, uint16_t y) {
  if (inRect(x, y, 4, 430, 100, 44)) {
    mainUp();
  } else if (inRect(x, y, 110, 430, 100, 44)) {
    mainDown();
  } else if (inRect(x, y, 216, 430, 100, 44)) {
    mainReset();
  } else if (y < 44) {
    s_topIdx = (s_topIdx + 1) % TOP_N;
    s_dirty = true;
  } else if (y < 300) {
    s_midIdx = (s_midIdx + 1) % MID_N;
    s_dirty = true;
  } else if (y < 345) {
    s_okFocus = !s_okFocus;
    s_okFocusMs = millis();
    s_dirty = true;
  } else if (y < 422) {
    if (x < 160) {
      s_botLIdx = (s_botLIdx + 1) % BOTL_N;
    } else {
      s_botRIdx = (s_botRIdx + 1) % BOTR_N;
    }
    s_dirty = true;
  }
}

// ---------------------------------------------------------------- render: list screens
#define LIST_Y 50
#define ROW_H 44
#define VIS_ROWS 8

static void renderHeader(const char *title) {
  gfx->fillRect(0, 0, LCD_W, 44, COL_PANEL);
  drawText(12, 10, title, font24, COL_TEXT);
  gfx->drawFastHLine(0, 44, LCD_W, COL_LINE);
}

static void renderList(const char *title, const char *const *labels, int count, int scroll) {
  gfx->fillScreen(COL_BG);
  renderHeader(title);

  for (int i = 0; i < VIS_ROWS; i++) {
    int idx = scroll + i;
    if (idx >= count) break;
    int y = LIST_Y + i * ROW_H;
    gfx->fillRoundRect(6, y, 250, 40, 6, COL_PANEL2);
    gfx->drawRoundRect(6, y, 250, 40, 6, COL_LINE);
    const char *lbl = labels[idx];
    if (textW(lbl, font16) <= 214) {
      drawText(16, y + (40 - font16.lineHeight) / 2, lbl, font16, COL_TEXT);
    } else {
      drawText(16, y + (40 - font12.lineHeight) / 2, lbl, font12, COL_TEXT);
    }
    drawTextR(248, y + 12, ">", font16, COL_ACCENT);
  }

  if (scroll > 0) {
    drawBtn(262, 50, 52, 120, "▲", font24, COL_BTN, COL_TEXT, COL_LINE);
  }
  if (scroll + VIS_ROWS < count) {
    drawBtn(262, 270, 52, 120, "▼", font24, COL_BTN, COL_TEXT, COL_LINE);
  }
  char pos[24];
  snprintf(pos, sizeof(pos), "%d/%d", count ? (scroll + 1) : 0, count);
  drawTextC(288, 210, pos, font12, COL_DIM);

  drawBtn(6, 424, 308, 44, "НАЗАД", font16, COL_BTN, COL_TEXT, COL_LINE);
}

static void listTap(uint16_t x, uint16_t y, int count, int &scroll, int &outIndex) {
  outIndex = -1;
  if (inRect(x, y, 6, 424, 308, 44)) {
    if (s_screen == SCR_SUBMENU) {
      goMenu();
    } else {
      goMain();
    }
    return;
  }
  if (x >= 262 && x < 314) {
    if (y >= 50 && y < 170) {
      if (scroll > 0) scroll--;
      s_dirty = true;
      return;
    }
    if (y >= 270 && y < 390) {
      int maxScroll = count - VIS_ROWS;
      if (maxScroll < 0) maxScroll = 0;
      if (scroll < maxScroll) scroll++;
      s_dirty = true;
      return;
    }
  }
  if (y >= LIST_Y && y < LIST_Y + VIS_ROWS * ROW_H) {
    int row = (y - LIST_Y) / ROW_H;
    int idx = scroll + row;
    if (idx < count) outIndex = idx;
  }
}

static void menuTap(uint16_t x, uint16_t y) {
  int idx = -1;
  listTap(x, y, SECTION_COUNT, s_menuScroll, idx);
  if (idx >= 0) openSubmenu(idx);
}

static void submenuTap(uint16_t x, uint16_t y) {
  const MenuSection &sec = SECTIONS[s_section];
  int idx = -1;
  listTap(x, y, sec.count, s_subScroll, idx);
  if (idx >= 0) openItem(sec.items[idx]);
}

// ---------------------------------------------------------------- render: detail
static void renderDetail() {
  gfx->fillScreen(COL_BG);
  renderHeader(s_detailTitle);
  drawWrapped(12, 64, 296, s_detailDesc, font16, COL_TEXT, 6);
  drawTextC(160, 390, "Раздел меню ColorMFA", font12, COL_DIM);
  drawBtn(6, 424, 308, 44, "НАЗАД", font16, COL_BTN, COL_TEXT, COL_LINE);
}

// ---------------------------------------------------------------- render: reference viewer
static void renderRef() {
  gfx->fillScreen(COL_BG);
  bool ok = false;
  if (s_refPos >= 0 && s_refPos < s_refCount) ok = refDraw(s_refIdx[s_refPos]);
  if (!ok) {
    gfx->fillScreen(COL_BG);
    drawTextC(160, 140, "Референс недоступен", font16, COL_TEXT);
    drawTextC(160, 175, "Загрузите файловую систему:", font12, COL_DIM);
    drawTextC(160, 197, "pio run -t uploadfs", font16, COL_ACCENT);
    drawTextC(160, 230, "(LittleFS, /ref/*.jpg)", font12, COL_DIM);
  }

  // top bar
  gfx->fillRect(0, 0, LCD_W, 36, COL_PANEL);
  gfx->drawFastHLine(0, 36, LCD_W, COL_LINE);
  const char *title = (s_refPos >= 0 && s_refPos < s_refCount) ? refTitle(s_refIdx[s_refPos]) : "";
  if (textW(title, font16) <= 230) {
    drawText(8, 9, title, font16, COL_TEXT);
  } else {
    drawText(8, 11, title, font12, COL_TEXT);
  }
  char cnt[24];
  snprintf(cnt, sizeof(cnt), "%d/%d", s_refCount ? (s_refPos + 1) : 0, s_refCount);
  drawTextR(312, 12, cnt, font12, COL_ACCENT);

  // bottom bar
  gfx->fillRect(0, 436, LCD_W, 44, COL_PANEL);
  gfx->drawFastHLine(0, 436, LCD_W, COL_LINE);
  drawBtn(4, 442, 96, 32, "НАЗАД", font12, COL_BTN, COL_TEXT, COL_LINE);
  drawBtn(104, 442, 64, 32, "←", font16, COL_BTN, COL_TEXT, COL_LINE);
  drawBtn(172, 442, 64, 32, "→", font16, COL_BTN, COL_TEXT, COL_LINE);
  if (s_refCount > 1 && textW(s_refTitle, font12) <= 78) {
    drawTextC(278, 451, s_refTitle, font12, COL_DIM);
  }
}

static void refTap(uint16_t x, uint16_t y) {
  if (inRect(x, y, 4, 442, 96, 32)) {
    s_screen = (Screen)s_refBack;
    s_dirty = true;
    return;
  }
  if (inRect(x, y, 104, 442, 64, 32) || (y < 436 && x < 80)) {
    if (s_refPos > 0) s_refPos--;
    s_dirty = true;
    return;
  }
  if (inRect(x, y, 172, 442, 64, 32) || (y < 436 && x > 240)) {
    if (s_refPos + 1 < s_refCount) s_refPos++;
    s_dirty = true;
    return;
  }
}

// ---------------------------------------------------------------- render: brightness
static void renderBright() {
  gfx->fillScreen(COL_BG);
  renderHeader("Яркость");

  char val[16];
  snprintf(val, sizeof(val), "%d%%", s_brightness);
  drawTextC(160, 110, val, font32, COL_TEXT);

  int barX = 24, barY = 190, barW = 272, barH = 18;
  gfx->fillRoundRect(barX, barY, barW, barH, 6, COL_PANEL2);
  int fillW = (barW - 4) * s_brightness / 100;
  if (fillW > 0) gfx->fillRoundRect(barX + 2, barY + 2, fillW, barH - 4, 4, COL_ACCENT);
  gfx->drawRoundRect(barX, barY, barW, barH, 6, COL_LINE);

  drawTextC(160, 240, "ручной режим (тест)", font12, COL_DIM);
  drawTextC(160, 280, "← меньше      больше →", font12, COL_DIM);

  drawBtn(24, 330, 120, 52, "-", font32, COL_BTN, COL_TEXT, COL_LINE);
  drawBtn(176, 330, 120, 52, "+", font32, COL_BTN, COL_TEXT, COL_LINE);
  drawBtn(6, 424, 308, 44, "НАЗАД", font16, COL_BTN, COL_TEXT, COL_LINE);
}

static void brightTap(uint16_t x, uint16_t y) {
  if (inRect(x, y, 6, 424, 308, 44)) {
    s_screen = (Screen)s_specialBack;
    s_dirty = true;
    return;
  }
  if (inRect(x, y, 24, 330, 120, 52)) {
    s_brightness -= 5;
    if (s_brightness < 5) s_brightness = 5;
    applyBrightness();
    s_dirty = true;
    return;
  }
  if (inRect(x, y, 176, 330, 120, 52)) {
    s_brightness += 5;
    if (s_brightness > 100) s_brightness = 100;
    applyBrightness();
    s_dirty = true;
    return;
  }
  if (y >= 190 && y < 208) {
    s_brightness = (x - 24) * 100 / 272;
    if (s_brightness < 5) s_brightness = 5;
    if (s_brightness > 100) s_brightness = 100;
    applyBrightness();
    s_dirty = true;
  }
}

// ---------------------------------------------------------------- render: boot
static void renderBoot() {
  gfx->fillScreen(COL_BG);
  gfx->fillRect(0, 0, LCD_W, 6, COL_ACCENT);
  drawTextC(160, 78, "CAYENNE 955", font32, COL_TEXT);
  drawTextC(160, 120, "ColorMFA", font32, COL_ACCENT);
  drawTextC(160, 166, "тестовый скелет", font24, COL_DIM);
  gfx->drawFastHLine(40, 208, 240, COL_LINE);
  drawTextC(160, 224, "JC3248W535C_I_Y  ESP32-S3", font16, COL_TEXT);
  drawTextC(160, 252, "LCD AXS15231B QSPI 320x480", font12, COL_DIM);
  drawTextC(160, 270, "Touch AXS15231B I2C 0x3B (тест)", font12, COL_DIM);
  drawTextC(160, 288, "CAN WVCMCU-230  TX17 RX18  500k", font12, COL_DIM);
  drawTextC(160, 306, "Flash 16MB  PSRAM 8MB  TE38", font12, COL_DIM);
  drawTextC(160, 360, "Коснитесь экрана", font16, COL_YELLOW);
  drawTextC(160, 448, "референсы: docs/reference/interface", font12, COL_DIM);
}

// ---------------------------------------------------------------- render dispatch
static void render() {
  switch (s_screen) {
    case SCR_BOOT:
      renderBoot();
      break;
    case SCR_MAIN:
      renderMain();
      break;
    case SCR_MENU: {
      const char *labels[24];
      int n = SECTION_COUNT;
      if (n > 24) n = 24;
      for (int i = 0; i < n; i++) labels[i] = SECTIONS[i].title;
      renderList("МЕНЮ", labels, n, s_menuScroll);
      break;
    }
    case SCR_SUBMENU: {
      const MenuSection &sec = SECTIONS[s_section];
      const char *labels[32];
      int n = sec.count;
      if (n > 32) n = 32;
      for (int i = 0; i < n; i++) labels[i] = sec.items[i].label;
      renderList(sec.title, labels, n, s_subScroll);
      break;
    }
    case SCR_DETAIL:
      renderDetail();
      break;
    case SCR_REF:
      renderRef();
      break;
    case SCR_BRIGHT:
      renderBright();
      break;
  }
  gfx->flush();
}

// ---------------------------------------------------------------- input
static void onTap(uint16_t x, uint16_t y) {
  switch (s_screen) {
    case SCR_BOOT:
      goMain();
      break;
    case SCR_MAIN:
      mainTap(x, y);
      break;
    case SCR_MENU:
      menuTap(x, y);
      break;
    case SCR_SUBMENU:
      submenuTap(x, y);
      break;
    case SCR_DETAIL:
      if (y >= 420) {
        s_screen = SCR_SUBMENU;
        s_dirty = true;
      }
      break;
    case SCR_REF:
      refTap(x, y);
      break;
    case SCR_BRIGHT:
      brightTap(x, y);
      break;
  }
}

static void onLong(uint16_t x, uint16_t y) {
  if (s_screen == SCR_MAIN && y >= 44 && y < 300) {
    openRefGroup("navi", SCR_MAIN);
  }
}

void uiInit() {
  displayInit();
  touchInit();
  refsInit();
  applyBrightness();
  s_screen = SCR_BOOT;
  s_bootMs = millis();
  s_dirty = true;
  Serial.println("[UI] skeleton ready");
}

void uiLoop() {
  static bool wasTouched = false;
  static uint32_t pressMs = 0;
  static uint16_t sx = 0, sy = 0;
  static bool longFired = false;

  uint16_t tx = 0, ty = 0;
  bool now = touchRead(tx, ty);
  uint32_t ms = millis();

  if (now) {
    if (!wasTouched) {
      wasTouched = true;
      pressMs = ms;
      sx = tx;
      sy = ty;
      longFired = false;
    }
  } else if (wasTouched) {
    wasTouched = false;
    uint32_t dur = ms - pressMs;
    if (!longFired && dur < 750) {
      Serial.printf("[TOUCH] tap %u,%u (%lums)\n", sx, sy, (unsigned long)dur);
      onTap(sx, sy);
    }
  }

  if (wasTouched && !longFired && (ms - pressMs) > 850) {
    longFired = true;
    Serial.printf("[TOUCH] long %u,%u\n", sx, sy);
    onLong(sx, sy);
  }

  if (s_screen == SCR_BOOT && ms - s_bootMs > 1500) {
    goMain();
  }
  if (s_screen == SCR_MAIN && s_okFocus && ms - s_okFocusMs > 5000) {
    s_okFocus = false;
    s_dirty = true;
  }

  if (s_dirty) {
    s_dirty = false;
    render();
  }
  delay(10);
}
