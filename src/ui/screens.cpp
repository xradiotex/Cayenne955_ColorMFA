// Measurement and diagnostics screens for Cayenne955_ColorMFA 1.0.0.

#include <Arduino.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "app.h"
#include "display.h"
#include "gfx.h"
#include "../assets/assets.h"

// ---------------------------------------------------------------- units
struct UnitSel {
  uint8_t dist, vol, temp, curCons, avgCons, press, torque;
};
static UnitSel getUnits() {
  UnitSel u;
  unitsCurrent(u.dist, u.vol, u.temp, u.curCons, u.avgCons, u.press, u.torque);
  return u;
}
static const char *distUnit(const UnitSel &u) { return u.dist == UD_MI ? "миль" : "км"; }
static const char *distUnitShort(const UnitSel &u) { return u.dist == UD_MI ? "mi" : "км"; }
static const char *speedUnit(const UnitSel &u) { return u.dist == UD_MI ? "миль/ч" : "км/ч"; }
static const char *tempUnit(const UnitSel &u) { return u.temp == UT_F ? "°F" : "°C"; }
static float tempOut(float c, const UnitSel &u) { return u.temp == UT_F ? c * 9.0f / 5.0f + 32.0f : c; }
static float distOut(float km, const UnitSel &u) { return u.dist == UD_MI ? km * 0.621371f : km; }
static float speedOut(float kmh, const UnitSel &u) { return u.dist == UD_MI ? kmh * 0.621371f : kmh; }
static float volOut(float l, const UnitSel &u) {
  if (u.vol == UV_USGAL) return l * 0.264172f;
  if (u.vol == UV_UKGAL) return l * 0.219969f;
  return l;
}
static const char *volUnit(const UnitSel &u) {
  return u.vol == UV_USGAL ? "gal" : u.vol == UV_UKGAL ? "gal UK" : "л";
}
static const char *pressUnit(const UnitSel &u) { return u.press == UP_PSI ? "psi" : "bar"; }
static float pressOut(float bar, const UnitSel &u) { return u.press == UP_PSI ? bar * 14.5038f : bar; }
static const char *torqueUnit(const UnitSel &u) { return u.torque == UTQ_FTLB ? "ft-lb" : "Nm"; }
static float torqueOut(float nm, const UnitSel &u) { return u.torque == UTQ_FTLB ? nm * 0.737562f : nm; }

// ---------------------------------------------------------------- parameter names
const char *paramName(uint8_t p, bool longName) {
  static char obdBuf[48];
  switch (p) {
    case P_CUR_CONSUMP: return longName ? "Текущий расход" : "Тек. расход";
    case P_AVG_CONSUMP: return longName ? "Средний расход" : "Средн. расход";
    case P_CUR_SPEED: return longName ? "Скорость" : "Тек. скорость";
    case P_AVG_SPEED: return longName ? "Средняя скорость" : "Сред. скорость";
    case P_TRIP_TIME: return "Время в пути";
    case P_DISTANCE: return longName ? "Пройденное расстояние" : "Пройд. путь";
    case P_FUEL_REMAIN: return longName ? "Остаток топлива" : "Остаток топл.";
    case P_RANGE: return "Запас хода";
    case P_BOOST: return longName ? "Давление наддува" : "Давл. наддува";
    case P_COOLANT: return longName ? "Температура двигателя" : "Темп. ОЖ";
    case P_INTAKE: return longName ? "Температура на впуске" : "Темп. на впуске";
    case P_OIL_TEMP: return longName ? "Температура масла" : "Темп. масла";
    case P_AMBIENT: return longName ? "Температура на улице" : "Темп. на улице";
    case P_OIL_LEVEL: return longName ? "Уровень масла" : "Уров. масла";
    case P_BATTERY: return longName ? "Напряжение борт.сети" : "Напряжение";
    case P_TORQUE: return longName ? "Крутящий момент" : "Момент";
    case P_STEERING: return longName ? "Угол поворота руля" : "Угол руля";
    case P_RPM: return longName ? "Обороты двигателя" : "Обороты";
    case P_THROTTLE: return longName ? "Положение дросселя" : "Дроссель";
    default: break;
  }
  if (p >= P_OBD_BASE && p < P_OBD_BASE + P_OBD_COUNT) {
    uint8_t i = p - P_OBD_BASE;
    snprintf(obdBuf, sizeof(obdBuf), "%s %u", Vehicle::obdTextName(g_cfg.obd[i].textIdx), (unsigned)(i + 1));
    return obdBuf;
  }
  return "—";
}

const char *paramUnit(uint8_t p) {
  static char ubuf[16];
  UnitSel u = getUnits();
  switch (p) {
    case P_CUR_SPEED:
    case P_AVG_SPEED: return speedUnit(u);
    case P_DISTANCE:
    case P_RANGE: return distUnitShort(u);
    case P_FUEL_REMAIN: return volUnit(u);
    case P_BOOST: return "bar";
    case P_COOLANT:
    case P_INTAKE:
    case P_OIL_TEMP:
    case P_AMBIENT: return tempUnit(u);
    case P_OIL_LEVEL: return "мм";
    case P_BATTERY: return "В";
    case P_TORQUE: return torqueUnit(u);
    case P_STEERING: return "°";
    case P_RPM: return "rpm";
    case P_THROTTLE: return "%";
    default: break;
  }
  if (p >= P_OBD_BASE && p < P_OBD_BASE + P_OBD_COUNT) {
    GroupField f;
    if (g_veh.getGroupField(g_cfg.obd[p - P_OBD_BASE].ecu, g_cfg.obd[p - P_OBD_BASE].group,
                            g_cfg.obd[p - P_OBD_BASE].field, f)) {
      snprintf(ubuf, sizeof(ubuf), "%s", f.unit);
      return ubuf;
    }
  }
  return "";
}

// Warm up the fake battery: raw battery is ~13.4 V while charging, the screenshot
// style shows ~11.9-14.2 V depending on load.
static float batteryShown() {
  return g_veh.st.battery + g_cfg.batteryCorrX10 / 10.0f;
}

void paramFormatValue(uint8_t p, char *val, size_t vn, char *unit, size_t un) {
  if (unit && un) unit[0] = 0;
  if (!val || vn == 0) return;
  val[0] = 0;
  UnitSel u = getUnits();
  const VehicleState &s = g_veh.st;
  char ub[20] = "";
  switch (p) {
    case P_CUR_CONSUMP: {
      if (s.speed < 3) {
        float flow = s.fuelFlowLph;
        if (u.curCons == UCC_USGH) { snprintf(val, vn, "%.2f", flow * 0.264172f); snprintf(ub, sizeof(ub), "gal/h"); }
        else if (u.curCons == UCC_UKGH) { snprintf(val, vn, "%.2f", flow * 0.219969f); snprintf(ub, sizeof(ub), "gal/h"); }
        else { snprintf(val, vn, "%.1f", flow); snprintf(ub, sizeof(ub), "л/ч"); }
      } else {
        float c = s.consL100;
        if (u.curCons == UCC_USGH) { snprintf(val, vn, "%.1f", c > 0.1f ? 235.215f / c : 0); snprintf(ub, sizeof(ub), "MPG"); }
        else if (u.curCons == UCC_UKGH) { snprintf(val, vn, "%.1f", c > 0.1f ? 282.481f / c : 0); snprintf(ub, sizeof(ub), "MPG"); }
        else { snprintf(val, vn, "%.1f", c); snprintf(ub, sizeof(ub), "л/100"); }
      }
      break;
    }
    case P_AVG_CONSUMP: {
      float c = g_veh.trip1.avgCons();
      switch (u.avgCons) {
        case UAC_MPG_US: snprintf(val, vn, "%.1f", c > 0.1f ? 235.215f / c : 0); snprintf(ub, sizeof(ub), "MPG"); break;
        case UAC_MPG_UK: snprintf(val, vn, "%.1f", c > 0.1f ? 282.481f / c : 0); snprintf(ub, sizeof(ub), "MPG"); break;
        case UAC_KML: snprintf(val, vn, "%.1f", c > 0.1f ? 100.0f / c : 0); snprintf(ub, sizeof(ub), "км/л"); break;
        default: snprintf(val, vn, "%.1f", c); snprintf(ub, sizeof(ub), "л/100"); break;
      }
      break;
    }
    case P_CUR_SPEED:
      snprintf(val, vn, "%.0f", speedOut(s.speed * g_cfg.speedCorr / 100.0f, u));
      snprintf(ub, sizeof(ub), "%s", speedUnit(u));
      break;
    case P_AVG_SPEED:
      snprintf(val, vn, "%.0f", speedOut(g_veh.trip1.avgSpeed(), u));
      snprintf(ub, sizeof(ub), "%s", speedUnit(u));
      break;
    case P_TRIP_TIME:
      fmtTime(g_veh.trip1.timeTotalS, val, vn);
      break;
    case P_DISTANCE: {
      float d = distOut((float)g_veh.trip1.distanceKm, u);
      if (d < 10) snprintf(val, vn, "%.1f", d); else snprintf(val, vn, "%.0f", d);
      snprintf(ub, sizeof(ub), "%s", distUnitShort(u));
      break;
    }
    case P_FUEL_REMAIN:
      snprintf(val, vn, "%.1f", volOut(s.fuelL, u));
      snprintf(ub, sizeof(ub), "%s", volUnit(u));
      break;
    case P_RANGE:
      snprintf(val, vn, "%.0f", distOut(s.rangeKm, u));
      snprintf(ub, sizeof(ub), "%s", distUnitShort(u));
      break;
    case P_BOOST:
      snprintf(val, vn, "%.2f", s.boost);
      snprintf(ub, sizeof(ub), "bar");
      break;
    case P_COOLANT:
      snprintf(val, vn, "%.0f", tempOut(s.coolant, u));
      snprintf(ub, sizeof(ub), "%s", tempUnit(u));
      break;
    case P_INTAKE:
      snprintf(val, vn, "%.0f", tempOut(s.intake, u));
      snprintf(ub, sizeof(ub), "%s", tempUnit(u));
      break;
    case P_OIL_TEMP:
      snprintf(val, vn, "%.1f", tempOut(s.oilTemp, u));
      snprintf(ub, sizeof(ub), "%s", tempUnit(u));
      break;
    case P_AMBIENT: {
      float t = tempOut(s.ambient, u);
      snprintf(val, vn, "%+.1f", t);
      snprintf(ub, sizeof(ub), "%s", tempUnit(u));
      break;
    }
    case P_OIL_LEVEL:
      snprintf(val, vn, "%.1f", s.oilLevelMm);
      snprintf(ub, sizeof(ub), "мм");
      break;
    case P_BATTERY:
      snprintf(val, vn, "%.1f", batteryShown());
      snprintf(ub, sizeof(ub), "В");
      break;
    case P_TORQUE:
      snprintf(val, vn, "%.0f", torqueOut(s.torque, u));
      snprintf(ub, sizeof(ub), "%s", torqueUnit(u));
      break;
    case P_STEERING:
      snprintf(val, vn, "%+.0f", s.steering);
      snprintf(ub, sizeof(ub), "°");
      break;
    case P_RPM:
      snprintf(val, vn, "%.0f", s.rpm);
      snprintf(ub, sizeof(ub), "rpm");
      break;
    case P_THROTTLE:
      snprintf(val, vn, "%.0f", s.throttle);
      snprintf(ub, sizeof(ub), "%%");
      break;
    default:
      if (p >= P_OBD_BASE && p < P_OBD_BASE + P_OBD_COUNT) {
        uint8_t i = p - P_OBD_BASE;
        GroupField f;
        if (g_veh.getGroupField(g_cfg.obd[i].ecu, g_cfg.obd[i].group, g_cfg.obd[i].field, f) && f.numeric) {
          if (fabsf(f.value) >= 100) snprintf(val, vn, "%.0f", f.value);
          else snprintf(val, vn, "%.1f", f.value);
          snprintf(ub, sizeof(ub), "%s", f.unit);
        } else {
          snprintf(val, vn, "—");
        }
      } else {
        snprintf(val, vn, "—");
      }
      break;
  }
  if (unit && un) snprintf(unit, un, "%s", ub);
}

float paramNumeric(uint8_t p) {
  const VehicleState &s = g_veh.st;
  const TripData &t = g_veh.trip1;
  switch (p) {
    case P_CUR_CONSUMP: return s.consL100;
    case P_AVG_CONSUMP: return t.avgCons();
    case P_CUR_SPEED: return s.speed;
    case P_AVG_SPEED: return t.avgSpeed();
    case P_TRIP_TIME: return t.timeTotalF;
    case P_DISTANCE: return (float)t.distanceKm;
    case P_FUEL_REMAIN: return s.fuelL;
    case P_RANGE: return s.rangeKm;
    case P_BOOST: return s.boost;
    case P_COOLANT: return s.coolant;
    case P_INTAKE: return s.intake;
    case P_OIL_TEMP: return s.oilTemp;
    case P_AMBIENT: return s.ambient;
    case P_OIL_LEVEL: return s.oilLevelMm;
    case P_BATTERY: return batteryShown();
    case P_TORQUE: return s.torque;
    case P_STEERING: return s.steering;
    case P_RPM: return s.rpm;
    case P_THROTTLE: return s.throttle;
    default: break;
  }
  if (p >= P_OBD_BASE && p < P_OBD_BASE + P_OBD_COUNT) {
    float v = 0;
    char u[12];
    if (g_veh.getObdValue(g_cfg.obd[p - P_OBD_BASE], v, u, sizeof(u))) return v;
  }
  return 0;
}

bool paramEnabledInMask(uint32_t mask, uint8_t p) {
  if (p == 0 || p >= P_COUNT) return false;
  if (p >= P_OBD_BASE) return g_cfg.obd[p - P_OBD_BASE].enabled && g_cfg.obdEnabled;
  return (mask & (1UL << p)) != 0;
}

uint8_t paramListFromMask(uint32_t mask, uint8_t *out, uint8_t maxOut) {
  uint8_t n = 0;
  for (uint8_t p = 1; p < P_COUNT && n < maxOut; p++) {
    if (paramEnabledInMask(mask, p)) out[n++] = p;
  }
  if (n == 0) {
    if (maxOut > 0) out[n++] = P_CUR_SPEED;
    return n;
  }
  return n;
}

uint8_t paramColor(uint8_t p) {
  static const uint8_t cols[P_COUNT] = {
      0, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 0, 1, 2, 3, 4, 5, 6,
      7, 8, 9, 10, 11, 0, 1, 2, 3, 4};
  return cols[p % P_COUNT];
}

void glyphParamValue(uint8_t param, char *val, size_t vn, char *unit, size_t un, bool *big) {
  paramFormatValue(param, val, vn, unit, un);
  if (big) *big = (param != P_TRIP_TIME || true);
}

// ---------------------------------------------------------------- graph buffers
GraphCfg g_graph;
GroupGraph g_gg;
AccelState g_accel;
PowerState g_power;

static void *allocBuf(size_t n) {
  void *p = ps_malloc(n);
  if (!p) p = malloc(n);
  return p;
}

void graphInit() {
  memset(&g_graph, 0, sizeof(g_graph));
  static const uint8_t defParam[GRAPH_SLOTS] = {P_RPM, P_BOOST, P_TORQUE, P_CUR_SPEED, P_INTAKE};
  static const uint8_t defColor[GRAPH_SLOTS] = {0, 3, 2, 5, 4};
  for (int i = 0; i < GRAPH_SLOTS; i++) {
    if (!g_graph.buf[i]) g_graph.buf[i] = (int16_t *)allocBuf(GRAPH_SAMPLES * sizeof(int16_t));
    g_graph.param[i] = defParam[i];
    g_graph.color[i] = defColor[i];
  }
  memset(&g_gg, 0, sizeof(g_gg));
  for (int i = 0; i < GROUP_SLOTS; i++) {
    if (!g_gg.buf[i]) g_gg.buf[i] = (int16_t *)allocBuf(GROUP_SAMPLES * sizeof(int16_t));
  }
  memset(&g_accel, 0, sizeof(g_accel));
  g_accel.series[0] = g_accel.speedBuf;
  g_accel.series[1] = g_accel.boostBuf;
  g_accel.series[2] = g_accel.rpmBuf;
  memset(&g_power, 0, sizeof(g_power));
  g_power.series[0] = g_power.torqueBuf;
  g_power.series[1] = g_power.powerBuf;
  g_power.series[2] = g_power.boostBuf;
  g_power.series[3] = g_power.rpmBuf;
  graphReset(true);
}

static void clearBuf(int16_t *b, uint16_t n) {
  if (!b) return;
  for (uint16_t i = 0; i < n; i++) b[i] = -1;
}

void graphReset(bool clearCfg) {
  if (clearCfg) {
    static const uint8_t defParam[GRAPH_SLOTS] = {P_RPM, P_BOOST, P_TORQUE, P_CUR_SPEED, P_INTAKE};
    static const uint8_t defColor[GRAPH_SLOTS] = {0, 3, 2, 5, 4};
    for (int i = 0; i < GRAPH_SLOTS; i++) {
      g_graph.param[i] = defParam[i];
      g_graph.color[i] = defColor[i];
    }
  }
  for (int i = 0; i < GRAPH_SLOTS; i++) clearBuf(g_graph.buf[i], GRAPH_SAMPLES);
  g_graph.count = 0;
  g_graph.cursor = 0;
  g_graph.selected = 0;
  g_graph.running = false;
}

static void paramRange(uint8_t p, float &lo, float &hi) {
  lo = 0; hi = 100;
  switch (p) {
    case P_CUR_CONSUMP:
    case P_AVG_CONSUMP: lo = 0; hi = 30; break;
    case P_CUR_SPEED: lo = 0; hi = 220; break;
    case P_AVG_SPEED: lo = 0; hi = 150; break;
    case P_TRIP_TIME: lo = 0; hi = 3600; break;
    case P_DISTANCE: lo = 0; hi = 100; break;
    case P_FUEL_REMAIN: lo = 0; hi = 100; break;
    case P_RANGE: lo = 0; hi = 1000; break;
    case P_BOOST: lo = -1.0f; hi = 2.5f; break;
    case P_COOLANT:
    case P_OIL_TEMP:
    case P_INTAKE: lo = 0; hi = 150; break;
    case P_AMBIENT: lo = -30; hi = 50; break;
    case P_OIL_LEVEL: lo = 0; hi = 70; break;
    case P_BATTERY: lo = 10; hi = 16; break;
    case P_TORQUE: lo = -50; hi = 500; break;
    case P_STEERING: lo = -180; hi = 180; break;
    case P_RPM: lo = 0; hi = 8000; break;
    case P_THROTTLE: lo = 0; hi = 100; break;
    default:
      if (p >= P_OBD_BASE) {
        GroupField f;
        uint8_t i = p - P_OBD_BASE;
        g_veh.getGroupField(g_cfg.obd[i].ecu, g_cfg.obd[i].group, g_cfg.obd[i].field, f);
        if (strstr(f.unit, "об/мин")) { lo = 0; hi = 8000; }
        else if (strstr(f.unit, "°C")) { lo = 0; hi = 150; }
        else if (strstr(f.unit, "%")) { lo = 0; hi = 100; }
        else if (strstr(f.unit, "bar") || strstr(f.unit, "mbar")) { lo = -1; hi = 3; }
        else if (strstr(f.unit, "В")) { lo = 10; hi = 16; }
        else if (strstr(f.unit, "км/ч")) { lo = 0; hi = 220; }
        else if (strstr(f.unit, "Nm")) { lo = 0; hi = 500; }
        else { lo = 0; hi = 200; }
      }
      break;
  }
  if (hi <= lo) hi = lo + 1.0f;
}

static int16_t normToSeries(uint8_t p, float v) {
  float lo, hi;
  paramRange(p, lo, hi);
  float n = (v - lo) / (hi - lo) * 1000.0f;
  if (n < 0) n = 0;
  if (n > 1000) n = 1000;
  return (int16_t)n;
}

float paramNormalized(uint8_t p) {
  if (p == P_NONE) return 0;
  float lo, hi;
  paramRange(p, lo, hi);
  float n = (paramNumeric(p) - lo) / (hi - lo);
  if (n < 0) n = 0;
  if (n > 1) n = 1;
  return n;
}

void graphSample() {
  if (!g_graph.running) return;
  bool any = false;
  for (int i = 0; i < GRAPH_SLOTS; i++) {
    if (g_graph.param[i] == 0 || !g_graph.buf[i]) continue;
    any = true;
    int16_t v = normToSeries(g_graph.param[i], paramNumeric(g_graph.param[i]));
    if (g_graph.count < GRAPH_SAMPLES) {
      g_graph.buf[i][g_graph.count] = v;
    } else {
      memmove(g_graph.buf[i], g_graph.buf[i] + 1, (GRAPH_SAMPLES - 1) * sizeof(int16_t));
      g_graph.buf[i][GRAPH_SAMPLES - 1] = v;
    }
  }
  if (!any) return;
  if (g_graph.count < GRAPH_SAMPLES) g_graph.count++;
  g_graph.cursor = g_graph.count > 0 ? g_graph.count - 1 : 0;
}

static void groupGraphStart() {
  g_gg.fieldCount = 0;
  g_gg.ecu = g_ui.ecuSelected;
  g_gg.group = g_ui.groupNum;
  for (uint8_t f = 1; f <= 4; f++) {
    bool on = false;
    // checked fields are stored in g_ui.extMask bits (per-group temporary)
    (void)on;
  }
}

// ---------------------------------------------------------------- gauges state
struct GaugeDef {
  const char *title;
  const char *unit;
  float minV, maxV;
  uint8_t dec;
};
static const GaugeDef kGauges[] = {
    {"Boost", "bar", -1.0f, 2.5f, 2},
    {"RPM", "rpm", 0, 7000, 0},
    {"Speed", "km/h", 0, 260, 0},
    {"Coolant", "°C", 40, 120, 0},
    {"Oil Temp", "°C", 40, 150, 0},
    {"Voltage", "V", 10, 16, 1},
    {"Torque", "Nm", 0, 500, 0},
    {"G-Force", "g", -1, 1, 2},
    {"Accelerator", "%", 0, 100, 0},
};
static const uint8_t kGaugeCount = sizeof(kGauges) / sizeof(kGauges[0]);
static float s_gaugeMax[16];
static float s_gaugeRecent[16][24];
static uint8_t s_gaugeRecentIdx[16];
static float s_gaugeRecentMax[16];
static bool s_gaugeInit = false;

static float gaugeValue(uint8_t g) {
  const VehicleState &s = g_veh.st;
  switch (g) {
    case 0: return s.boost;
    case 1: return s.rpm;
    case 2: return speedOut(s.speed, getUnits());
    case 3: return tempOut(s.coolant, getUnits());
    case 4: return tempOut(s.oilTemp, getUnits());
    case 5: return batteryShown();
    case 6: return s.torque;
    case 7: return s.lateralG;
    case 8: return s.throttle;
  }
  return 0;
}

static void gaugeUpdate(uint32_t nowMs) {
  if (!s_gaugeInit) {
    for (int i = 0; i < 16; i++) {
      s_gaugeMax[i] = kGauges[i < kGaugeCount ? i : 0].minV;
      s_gaugeRecentMax[i] = s_gaugeMax[i];
      for (int j = 0; j < 24; j++) s_gaugeRecent[i][j] = s_gaugeMax[i];
      s_gaugeRecentIdx[i] = 0;
    }
    s_gaugeInit = true;
  }
  static uint32_t lastMs = 0;
  if (lastMs && nowMs - lastMs < 125) return;
  lastMs = nowMs;
  for (uint8_t g = 0; g < kGaugeCount; g++) {
    float v = gaugeValue(g);
    if (v > s_gaugeMax[g]) s_gaugeMax[g] = v;
    if (v < kGauges[g].minV) v = kGauges[g].minV;
    s_gaugeRecent[g][s_gaugeRecentIdx[g]] = v;
    s_gaugeRecentIdx[g] = (s_gaugeRecentIdx[g] + 1) % 24;
    float mx = kGauges[g].minV;
    for (int j = 0; j < 24; j++) if (s_gaugeRecent[g][j] > mx) mx = s_gaugeRecent[g][j];
    s_gaugeRecentMax[g] = mx;
  }
}
static void gaugeResetMarkers() {
  for (uint8_t g = 0; g < kGaugeCount; g++) {
    float v = gaugeValue(g);
    s_gaugeMax[g] = v;
    s_gaugeRecentMax[g] = v;
    for (int j = 0; j < 24; j++) s_gaugeRecent[g][j] = v;
  }
}

// ---------------------------------------------------------------- helpers
static uint8_t &curC() { return g_ui.nav[g_ui.depth ? g_ui.depth - 1 : 0].cursor; }
static uint8_t &curPage() { return g_ui.nav[g_ui.depth ? g_ui.depth - 1 : 0].page; }
static uint8_t &curAux() { return g_ui.nav[g_ui.depth ? g_ui.depth - 1 : 0].aux; }

static void drawPageDots(int active, int total) {
  int x = UI_W - 12 - total * 12;
  for (int i = 0; i < total; i++) {
    if (i == active) gfx->fillCircle(x + i * 12 + 4, DOCK_Y - 10, 4, g_theme.accentHi);
    else gfx->drawCircle(x + i * 12 + 4, DOCK_Y - 10, 4, g_theme.dim);
  }
}

// ---------------------------------------------------------------- trip screens
static void drawKV(int y, const char *label, const char *value, bool indent = false) {
  int x = indent ? 26 : 10;
  drawEllipsis(x, y, 180, label, F24B, g_theme.text);
  textR(UI_W - 10, y + 3, value, F20, g_theme.text);
}

static void fmtDistVal(float km, char *buf, size_t n) {
  UnitSel u = getUnits();
  float d = distOut(km, u);
  if (d < 10) snprintf(buf, n, "%.1f %s", d, distUnitShort(u));
  else snprintf(buf, n, "%.0f %s", d, distUnitShort(u));
}
static void fmtConsVal(float l100, char *buf, size_t n) {
  UnitSel u = getUnits();
  switch (u.avgCons) {
    case UAC_MPG_US: snprintf(buf, n, "%.1f MPG", l100 > 0.1f ? 235.215f / l100 : 0); break;
    case UAC_MPG_UK: snprintf(buf, n, "%.1f MPG", l100 > 0.1f ? 282.481f / l100 : 0); break;
    case UAC_KML: snprintf(buf, n, "%.1f км/л", l100 > 0.1f ? 100.0f / l100 : 0); break;
    default: snprintf(buf, n, "%.1f л/100", l100); break;
  }
}

static const char *histLabelsCons[] = {"0", "2", "4", "6", "8", "10", "12", "14", "16", "18"};
static const char *histLabelsPedal[] = {"0", "12", "25", "38", "50", "62", "75", "88"};
static const char *histLabelsRpm[] = {"0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15"};
static const char *histLabelsTorque[] = {"0", "40", "80", "120", "160", "200", "240", "280", "320", "360"};

static void renderTrip(uint8_t which) {
  TripData &t = which == 0 ? g_veh.trip1 : g_veh.trip2;
  char title[32];
  snprintf(title, sizeof(title), "Данные БК %u", (unsigned)(which + 1));
  drawBackground(g_cfg.bgMenu);
  drawHeader(title, true);
  uint8_t page = curPage();
  char b[48], b2[24];
  UnitSel u = getUnits();
  if (page == 0) {
    int y = 78;
    snprintf(b, sizeof(b), "%.0f %s", speedOut(t.avgSpeed(), u), speedUnit(u));
    drawKV(y, "Сред.скор.:", b); y += 32;
    fmtConsVal(t.avgCons(), b, sizeof(b));
    drawKV(y, "Сред.расх.:", b); y += 32;
    fmtDistVal((float)t.distanceKm, b, sizeof(b));
    drawKV(y, "Пробег:", b); y += 32;
    fmtTime(t.timeTotalS, b, sizeof(b));
    drawKV(y, "Время:", b); y += 32;
    fmtTime(t.timeMovingS, b, sizeof(b));
    drawKV(y, "в движении:", b, true); y += 30;
    fmtTime(t.timeIdleS, b, sizeof(b));
    drawKV(y, "на месте:", b, true); y += 32;
    snprintf(b, sizeof(b), "%.1f %s", volOut((float)t.fuelL, u), volUnit(u));
    drawKV(y, "Расх.топл.:", b); y += 32;
    snprintf(b, sizeof(b), "%.1f %s", volOut((float)t.fuelMovingL, u), volUnit(u));
    drawKV(y, "в движении:", b, true); y += 30;
    snprintf(b, sizeof(b), "%.1f %s", volOut((float)t.fuelIdleL, u), volUnit(u));
    drawKV(y, "на месте:", b, true); y += 32;
    fmtTimeHMS(t.engineSec, b2, sizeof(b2));
    drawKV(y, "Моточасы:", b2);
  } else if (page == 1) {
    textC(UI_W / 2, 72, "Максимумы", F20, g_theme.accentHi);
    int y = 102;
    snprintf(b, sizeof(b), "%.0f %s", speedOut(t.maxSpeed, u), speedUnit(u));
    drawKV(y, "Скорость", b); y += 32;
    snprintf(b, sizeof(b), "%.0f об/мин", t.maxRpm);
    drawKV(y, "Обороты", b); y += 32;
    snprintf(b, sizeof(b), "%.0f %s", tempOut(t.maxCoolant, u), tempUnit(u));
    drawKV(y, "Темп. ОЖ двиг.", b); y += 32;
    snprintf(b, sizeof(b), "%.0f %s", tempOut(t.maxCoolantDash, u), tempUnit(u));
    drawKV(y, "Темп. ОЖ приб.", b); y += 32;
    snprintf(b, sizeof(b), "%.0f %s", tempOut(t.maxIntake, u), tempUnit(u));
    drawKV(y, "Темп. на впуске", b); y += 32;
    snprintf(b, sizeof(b), "%.1f %s", tempOut(t.maxOil, u), tempUnit(u));
    drawKV(y, "Темп. масла", b); y += 32;
    snprintf(b, sizeof(b), "%.2f bar", t.maxBoost);
    drawKV(y, "Наддув", b); y += 32;
    snprintf(b, sizeof(b), "%.0f %s", torqueOut(t.maxTorque, u), torqueUnit(u));
    drawKV(y, "Момент", b);
  } else if (page == 2) {
    textC(UI_W / 2, 72, "Средний расход", F20, g_theme.accentHi);
    if (which == 1) {
      // last 5 trips + current average
      uint16_t hist[6] = {0};
      uint16_t mx = 1;
      float vals[6];
      for (int i = 0; i < 5; i++) vals[i] = g_veh.lastTripsCons[i];
      vals[5] = t.avgCons();
      for (int i = 0; i < 6; i++) { hist[i] = (uint16_t)(vals[i] * 10); if (hist[i] > mx) mx = hist[i]; }
      const uint16_t *h = hist;
      char lbl[6][8];
      const char *lblPtr[6];
      for (int i = 0; i < 6; i++) { snprintf(lbl[i], 8, "%.0f", vals[i]); lblPtr[i] = lbl[i]; }
      drawBars(20, 104, UI_W - 40, 240, h, 6, lblPtr, g_theme.text);
      textC(UI_W / 2, 352, "Последние 5 поездок и текущая", F12, g_theme.dim);
    } else {
      drawBars(20, 104, UI_W - 40, 240, t.consHist, 10, histLabelsCons, g_theme.text);
      textC(UI_W / 2, 352, "л / 100 км", F12, g_theme.dim);
    }
  } else if (page == 3) {
    textC(UI_W / 2, 72, "Педаль газа", F20, g_theme.accentHi);
    drawBars(20, 104, UI_W - 40, 240, t.pedalHist, 8, histLabelsPedal, g_theme.text);
    textC(UI_W / 2, 352, "Открытие дросселя, %", F12, g_theme.dim);
  } else if (page == 4) {
    textC(UI_W / 2, 72, "Обороты двигателя", F20, g_theme.accentHi);
    drawBars(12, 104, UI_W - 24, 240, t.rpmHist, 16, histLabelsRpm, g_theme.text);
    textC(UI_W / 2, 352, "x 500 об/мин", F12, g_theme.dim);
  } else {
    textC(UI_W / 2, 72, "Крутящий момент", F20, g_theme.accentHi);
    drawBars(20, 104, UI_W - 40, 240, t.torqueHist, 10, histLabelsTorque, g_theme.text);
    textC(UI_W / 2, 352, "x 40 Нм", F12, g_theme.dim);
  }
  drawPageDots(page, 6);
  drawDock("СБРОС", page > 0, page < 5);
}

// ---------------------------------------------------------------- summary
static void renderSummary() {
  drawBackground(g_cfg.bgMenu);
  drawHeader("Общие данные", true);
  const VehicleState &s = g_veh.st;
  char val[32], unit[16];
  static const uint8_t list[] = {P_CUR_SPEED, P_RPM, P_BATTERY, P_BOOST, P_COOLANT, P_INTAKE,
                                 P_OIL_TEMP, P_TORQUE, P_THROTTLE, P_AMBIENT};
  int y = 82;
  for (uint8_t k : list) {
    paramFormatValue(k, val, sizeof(val), unit, sizeof(unit));
    char right[48];
    if (unit[0]) snprintf(right, sizeof(right), "%s %s", val, unit);
    else snprintf(right, sizeof(right), "%s", val);
    drawKV(y, paramName(k, false), right);
    y += 32;
  }
  (void)s;
  drawDock("НАЗАД");
}

// ---------------------------------------------------------------- ext info
static const char *kExtNames[10] = {"Boost", "Boost des.", "Wastegate", "EGT", "EGT model",
                                    "AFR", "AFR des.", "MAF", "Retard", "Ignition"};

static bool extEnabled(uint8_t i) {
  return (g_ui.extMask[i / 8] >> (i % 8)) & 1;
}
static void renderExt() {
  drawBackground(g_cfg.bgMenu);
  drawHeader("Дополн.данные", true);
  const ExtEngine &e = g_veh.st.ext;
  float vals[10] = {g_veh.st.boost, e.boostDes, e.wastegate, e.egt, e.egtModel,
                    e.afr, e.afrDes, e.maf, e.retard, e.ignition};
  const char *units[10] = {"bar", "bar", "%", "°C", "°C", "", "", "g/s", "°", "°"};
  int y = 76;
  for (uint8_t i = 0; i < 10; i++) {
    if (!extEnabled(i)) continue;
    char right[40];
    if (vals[i] == (int)vals[i] && i != 0 && i != 1) snprintf(right, sizeof(right), "%.0f %s", vals[i], units[i]);
    else if (i == 8 || i == 9) snprintf(right, sizeof(right), "%.1f %s", vals[i], units[i]);
    else snprintf(right, sizeof(right), "%.2f %s", vals[i], units[i]);
    if (y > 400) break;
    drawKV(y, kExtNames[i], right);
    y += 33;
  }
  drawHint("СБРОС - выбрать, удержание - назад");
  drawDock("СБРОС");
}

// ---------------------------------------------------------------- oil level
static void renderOil() {
  drawBackground(g_cfg.bgMenu);
  drawHeader("Уровень масла", true);
  const VehicleState &s = g_veh.st;
  // left instantaneous sensor scale
  int lx = 84, top = 112, bot = 356, bw = 26;
  textC(lx, 84, "Датчик", F20, g_theme.text);
  gfx->fillRect(lx - bw / 2, top, bw, bot - top, C(26, 26, 30));
  gfx->drawRect(lx - bw / 2, top, bw, bot - top, C(120, 120, 126));
  float frac = s.oilLevelMm / 70.0f;
  if (frac < 0) frac = 0;
  if (frac > 1) frac = 1;
  int lvlY = bot - (int)(frac * (bot - top));
  gfx->fillRect(lx - bw / 2 + 2, lvlY, bw - 4, bot - lvlY - 2, g_theme.accent);
  // min yellow line at 15 mm
  int minY = bot - (int)(15.0f / 70.0f * (bot - top));
  gfx->fillRect(lx - bw / 2 - 8, minY, bw + 16, 3, g_theme.yellow);
  text(lx - bw / 2 - 10, minY - 8, "MIN", F12, g_theme.yellow);
  char b[32];
  snprintf(b, sizeof(b), "%.1f мм", s.oilLevelMm);
  textC(lx, bot + 10, b, F20, g_theme.text);

  // right calculated MIN..MAX scale
  int rx = 232;
  textC(rx, 84, "Расчётный", F20, g_theme.text);
  gfx->fillRect(rx - bw / 2, top, bw, bot - top, C(26, 26, 30));
  gfx->drawRect(rx - bw / 2, top, bw, bot - top, C(120, 120, 126));
  text(rx + bw / 2 + 8, top - 6, "MAX", F12, g_theme.dim);
  text(rx + bw / 2 + 8, bot - 12, "MIN", F12, g_theme.dim);
  if (g_veh.oilCalcValid) {
    float cf = (s.oilLevelMm - 28.0f) / 24.0f;
    if (cf < 0) cf = 0;
    if (cf > 1) cf = 1;
    int cy = bot - (int)(cf * (bot - top));
    gfx->fillRect(rx - bw / 2 + 2, cy, bw - 4, bot - cy - 2, g_theme.ok);
    gfx->fillRect(rx - bw / 2 - 8, cy - 1, bw + 16, 3, g_theme.white);
    snprintf(b, sizeof(b), "%.0f%%", cf * 100);
    textC(rx, bot + 10, b, F20, g_theme.text);
  } else {
    textC(rx, (top + bot) / 2 - 26, "---", F24B, g_theme.dim);
    drawWrapped(rx - 70, bot + 8, 140, "Проедьте около 50 км", F16, g_theme.yellow, 2, 2);
  }
  drawHint("Сброс при открытии капота");
  drawDock("НАЗАД");
}

// ---------------------------------------------------------------- power
static void powerReset() {
  g_power.phase = 0;
  g_power.recording = false;
  g_power.count = 0;
  for (int i = 0; i < 400; i++) {
    g_power.torqueBuf[i] = g_power.powerBuf[i] = g_power.boostBuf[i] = g_power.rpmBuf[i] = -1;
  }
}

static void renderPower() {
  drawBackground(g_cfg.bgMenu);
  drawHeader("Мощность", true);
  const VehicleState &s = g_veh.st;
  if (g_power.phase == 0) {
    drawWrapped(14, 82, UI_W - 28,
                "Для замера двигайтесь на 3-й передаче с оборотами около 1500, "
                "выжмите педаль газа в пол и удерживайте до ~5000-7000 об/мин. "
                "Как только педаль будет отпущена, замер завершится.",
                F16, g_theme.text, 3, 7);
    drawWrapped(14, 270, UI_W - 28,
                "В тестовом режиме замер запускается автоматически (сценарий "
                "«Мощность»).", F16, g_theme.dim, 2, 3);
    for (int i = 0; i < 2; i++) {
      bool sel = curC() == i;
      int y = 356 + i * 36;
      if (sel) {
        vgradient(0, y, UI_W, 34, g_theme.accentHi, g_theme.accentDark);
      }
      textC(UI_W / 2, y + 3, i == 0 ? "Начать" : "Назад", F24B, sel ? g_theme.white : g_theme.text);
    }
  } else if (g_power.phase == 1) {
    textC(UI_W / 2, 86, g_power.recording ? "Идёт замер..." : "Ожидание условий...", F20, g_power.recording ? g_theme.accentHi : g_theme.yellow);
    char b[32];
    snprintf(b, sizeof(b), "%.0f", s.rpm); textC(100, 130, b, F32, g_theme.text); textC(100, 170, "об/мин", F16, g_theme.dim);
    snprintf(b, sizeof(b), "%.0f%%", s.throttle); textC(230, 130, b, F32, g_theme.text); textC(230, 170, "дроссель", F16, g_theme.dim);
    snprintf(b, sizeof(b), "%.2f", s.boost); textC(100, 220, b, F32, g_theme.text); textC(100, 260, "bar", F16, g_theme.dim);
    snprintf(b, sizeof(b), "%.0f", s.torque); textC(230, 220, b, F32, g_theme.text); textC(230, 260, "Nm", F16, g_theme.dim);
    drawWrapped(20, 310, UI_W - 40,
                "3-я передача, 1500 об/мин, педаль в пол. Отпустите педаль для завершения.",
                F16, g_theme.dim, 2, 3);
    drawDock("ОТМЕНА");
  } else {
    static const uint16_t cols[4] = {C(60, 150, 255), C(240, 80, 60), C(255, 200, 60), C(180, 180, 190)};
    const int16_t *ser[4] = {g_power.torqueBuf, g_power.powerBuf, g_power.boostBuf, g_power.rpmBuf};
    uint16_t cnt = g_power.count < 2 ? 2 : g_power.count;
    drawGraph(8, 78, UI_W - 16, 230, ser, cols, 4, cnt, 0, false);
    char b[48];
    snprintf(b, sizeof(b), "Момент %0.f Nm   Мощность %.0f кВт", s.torque, s.ext.powerKw);
    textC(UI_W / 2, 318, b, F16, cols[0]);
    snprintf(b, sizeof(b), "Наддув %.2f bar   Обороты %.0f", s.boost, s.rpm);
    textC(UI_W / 2, 340, b, F16, cols[1]);
    textC(UI_W / 2, 372, "СБРОС - новый замер", F16, g_theme.yellow);
    drawDock("СБРОС");
  }
}

// ---------------------------------------------------------------- acceleration
static void accelReset() {
  g_accel.phase = 0;
  g_accel.timer = 0;
  g_accel.result = 0;
  g_accel.started = false;
  g_accel.count = 0;
  g_accel.lastMs = 0;
  for (int i = 0; i < 300; i++) g_accel.speedBuf[i] = g_accel.boostBuf[i] = g_accel.rpmBuf[i] = -1;
}

static void renderAccel() {
  drawBackground(g_cfg.bgMenu);
  drawHeader("Разгон", true);
  const VehicleState &s = g_veh.st;
  char b[64];
  if (g_accel.phase == 0) {
    const char *labels[4] = {"Старт:", "Стоп:", "Начать", "Назад"};
    for (int i = 0; i < 4; i++) {
      int y = 92 + i * 44;
      bool sel = curC() == i;
      bool editing = sel && g_ui.editRow == i;
      if (sel) vgradient(0, y, UI_W, 40, g_theme.accentHi, g_theme.accentDark);
      if (i < 2) {
        text(16, y + 6, labels[i], F24B, sel ? g_theme.white : g_theme.text);
        snprintf(b, sizeof(b), "%u км/ч", (unsigned)(i == 0 ? g_accel.startKmh : g_accel.stopKmh));
        if (editing) {
          int w = textW(b, F20) + 10;
          gfx->fillRect(UI_W - 12 - w, y + 5, w, 30, g_theme.yellow);
          textR(UI_W - 17, y + 9, b, F20, C(0, 0, 0));
        } else {
          textR(UI_W - 14, y + 9, b, F20, g_theme.text);
        }
      } else {
        textC(UI_W / 2, y + 6, labels[i], F24B, sel ? g_theme.white : g_theme.text);
      }
    }
    drawWrapped(16, 300, UI_W - 32, "Выберите диапазон скорости и нажмите «Начать». В тестовом режиме автомобиль разгоняется автоматически.", F16, g_theme.dim, 2, 3);
    drawHint(g_ui.editRow != 0xff ? "ВВЕРХ/ВНИЗ - изменить, СБРОС - принять" : "СБРОС - выбор / вход в редактирование");
    drawDock("СБРОС");
  } else if (g_accel.phase == 1) {
    textC(UI_W / 2, 80, "0 - 100 км/ч", F24B, g_theme.accentHi);
    if (!g_accel.started) {
      drawWrapped(24, 140, UI_W - 48, "Стартуйте как будете готовы.", F24B, g_theme.text, 4, 2);
      snprintf(b, sizeof(b), "Текущая скорость: %.0f км/ч", s.speed);
      textC(UI_W / 2, 220, b, F20, g_theme.dim);
    } else {
      snprintf(b, sizeof(b), "%.2f", g_accel.timer);
      textC(UI_W / 2, 160, b, F48, g_theme.text);
      textC(UI_W / 2, 226, "сек", F20, g_theme.dim);
      snprintf(b, sizeof(b), "%.0f км/ч", s.speed);
      textC(UI_W / 2, 270, b, F32, g_theme.text);
    }
    drawDock("ОТМЕНА");
  } else if (g_accel.phase == 2) {
    snprintf(b, sizeof(b), "Результат: %.2f", g_accel.result);
    textC(UI_W / 2, 100, b, F32, g_theme.text);
    snprintf(b, sizeof(b), "0 - %u км/ч", (unsigned)g_accel.stopKmh);
    textC(UI_W / 2, 148, b, F20, g_theme.dim);
    const char *labels[2] = {"График", "Назад"};
    for (int i = 0; i < 2; i++) {
      int y = 330 + i * 40;
      bool sel = curC() == i;
      if (sel) vgradient(0, y, UI_W, 36, g_theme.accentHi, g_theme.accentDark);
      textC(UI_W / 2, y + 5, labels[i], F24B, sel ? g_theme.white : g_theme.text);
    }
    drawDock("СБРОС");
  } else {
    static const uint16_t cols[3] = {C(240, 240, 240), C(255, 200, 60), C(240, 80, 60)};
    const int16_t *ser[3] = {g_accel.speedBuf, g_accel.boostBuf, g_accel.rpmBuf};
    uint16_t cnt = g_accel.count < 2 ? 2 : g_accel.count;
    drawGraph(8, 78, UI_W - 16, 250, ser, cols, 3, cnt, 0, false);
    snprintf(b, sizeof(b), "Результат: %.2f с", g_accel.result);
    textC(UI_W / 2, 336, b, F20, g_theme.text);
    textC(90, 370, "Скорость", F12, cols[0]);
    textC(160, 370, "Наддув", F12, cols[1]);
    textC(230, 370, "Обороты", F12, cols[2]);
    drawDock("НАЗАД");
  }
}

// ---------------------------------------------------------------- graphs view
static void renderGraphLegend(int y) {
  for (int i = 0; i < GRAPH_SLOTS; i++) {
    int x = i * (UI_W / GRAPH_SLOTS);
    bool sel = g_graph.selected == i;
    if (sel) gfx->drawRect(x + 1, y - 2, UI_W / GRAPH_SLOTS - 2, 72, g_theme.accent);
    uint16_t col = paletteColor(g_graph.color[i]);
    if (g_graph.param[i] == 0) {
      textC(x + UI_W / GRAPH_SLOTS / 2, y, "< Пусто >", F12, g_theme.dim);
      continue;
    }
    drawEllipsisC(x + UI_W / GRAPH_SLOTS / 2, y, UI_W / GRAPH_SLOTS - 6, paramName(g_graph.param[i], false), F12, col);
    char val[20];
    float raw = paramNumeric(g_graph.param[i]);
    char unit[16] = "";
    uint8_t p = g_graph.param[i];
    if (p == P_RPM) { snprintf(val, sizeof(val), "%.0f", raw); snprintf(unit, sizeof(unit), "rpm"); }
    else if (p == P_CUR_SPEED) { snprintf(val, sizeof(val), "%.0f", raw); snprintf(unit, sizeof(unit), "km/h"); }
    else if (p == P_BOOST) { snprintf(val, sizeof(val), "%.2f", raw); snprintf(unit, sizeof(unit), "bar"); }
    else if (p == P_TORQUE) { snprintf(val, sizeof(val), "%.0f", raw); snprintf(unit, sizeof(unit), "Nm"); }
    else if (p == P_OIL_TEMP || p == P_COOLANT || p == P_INTAKE || p == P_AMBIENT) { snprintf(val, sizeof(val), "%.0f", raw); snprintf(unit, sizeof(unit), "°C"); }
    else { paramFormatValue(p, val, sizeof(val), unit, sizeof(unit)); }
    textC(x + UI_W / GRAPH_SLOTS / 2, y + 18, val, F16, col);
    textC(x + UI_W / GRAPH_SLOTS / 2, y + 40, unit, F12, g_theme.dim);
  }
}

static void renderGraphView() {
  drawBackground(g_cfg.bgMenu);
  drawHeader("Графики", true);
  const int16_t *ser[GRAPH_SLOTS];
  uint16_t cols[GRAPH_SLOTS];
  for (int i = 0; i < GRAPH_SLOTS; i++) {
    ser[i] = g_graph.buf[i];
    cols[i] = paletteColor(g_graph.color[i]);
  }
  uint16_t cnt = g_graph.count < 2 ? 2 : g_graph.count;
  drawGraph(6, 76, UI_W - 12, 230, ser, cols, GRAPH_SLOTS, cnt, g_graph.cursor, !g_graph.running);
  renderGraphLegend(316);
  drawHint(g_graph.running ? "СБРОС - стоп, удержание - назад" : "СБРОС - продолжить, удержание - назад");
  drawDock(g_graph.running ? "ОСТАНОВИТЬ" : "ПРОДОЛЖИТЬ");
}

static void renderGauges() {
  drawBackground(g_cfg.bgMenu);
  drawHeader(g_origStrings[ORIG_STR_GAUGES], true);
  uint8_t g = g_ui.gaugeType % kGaugeCount;
  if (g == 7) {
    const VehicleState &s = g_veh.st;
    drawGForce(UI_W / 2, 210, 112, s.lateralG, s.longG, 1.0f, 1.0f);
    char b[80];
    snprintf(b, sizeof(b), "Попереч.: %+.2f g   Продольн.: %+.2f g", s.lateralG, s.longG);
    textC(UI_W / 2, 372, b, F16, g_theme.text);
  } else {
    const GaugeDef &gd = kGauges[g];
    float v = gaugeValue(g);
    drawGauge(UI_W / 2, 226, 128, gd.minV, gd.maxV, v, gd.title, gd.unit, gd.dec,
              s_gaugeInit, s_gaugeMax[g], s_gaugeInit, s_gaugeRecentMax[g], g_theme.accent);
  }
  drawArrow(22, 250, 18, 2, g_theme.accent);
  drawArrow(UI_W - 22, 250, 18, 3, g_theme.accent);
  char b[40];
  snprintf(b, sizeof(b), "%u / %u", (unsigned)(g + 1), (unsigned)kGaugeCount);
  textC(UI_W / 2, 384, b, F16, g_theme.dim);
  drawHint("Удержание СБРОС - сброс маркеров");
  drawDock("СБРОС", true, true);
}

// ---------------------------------------------------------------- group screen
static void groupRefreshFields() {
  // nothing cached; read live
}

static void renderGroup() {
  drawBackground(g_cfg.bgMenu);
  char title[40], b[64];
  snprintf(title, sizeof(title), "%s", Vehicle::ecuName(g_ui.ecuSelected));
  drawHeader(title, true);
  textC(UI_W / 2, 76, "Группа:", F20, g_theme.text);
  const uint8_t *grp = nullptr;
  uint8_t groups[16];
  uint8_t nGroups = Vehicle::groupList(g_ui.ecuSelected, groups, 16);
  (void)grp;
  snprintf(b, sizeof(b), "%03u", (unsigned)g_ui.groupNum);
  bool gsel = curC() == 0;
  int gy = 98;
  if (gsel) vgradient(0, gy - 2, UI_W, 32, g_theme.accentHi, g_theme.accentDark);
  textC(UI_W / 2, gy, b, F24B, gsel ? g_theme.white : g_theme.text);
  if (g_ui.groupEdit) {
    drawHint("ВВЕРХ/ВНИЗ - группа, СБРОС - принять");
  } else if (gsel) {
    drawHint("СБРОС - изменить группу");
  }
  // fields
  int y = 142;
  for (uint8_t f = 1; f <= 4; f++) {
    GroupField gf;
    bool ok = g_veh.getGroupField(g_ui.ecuSelected, g_ui.groupNum, f, gf);
    bool sel = curC() == f;
    if (sel) vgradient(0, y - 2, UI_W, 34, g_theme.accentHi, g_theme.accentDark);
    // checkbox for numeric fields
    bool checked = false;
    for (uint8_t k = 0; k < g_gg.fieldCount; k++) if (g_gg.fieldIdx[k] == f) checked = true;
    if (ok && gf.numeric) {
      int cx = 14, cy = y + 10;
      if (checked) {
        gfx->fillRoundRect(cx, cy, 18, 18, 3, sel ? g_theme.white : g_theme.accent);
        drawCheck(cx + 2, cy + 1, 14, sel ? g_theme.accentDark : g_theme.white);
      } else {
        gfx->drawRoundRect(cx, cy, 18, 18, 3, sel ? g_theme.white : g_theme.dim);
      }
    }
    snprintf(b, sizeof(b), "%s", ok ? gf.label : "—");
    drawEllipsis(44, y + 4, 130, b, F20, sel ? g_theme.white : g_theme.text);
    if (ok) {
      if (gf.numeric) {
        if (fabsf(gf.value) >= 100) snprintf(b, sizeof(b), "%.0f %s", gf.value, gf.unit);
        else snprintf(b, sizeof(b), "%.1f %s", gf.value, gf.unit);
      } else snprintf(b, sizeof(b), "%s", gf.text);
    } else snprintf(b, sizeof(b), "Нет данных");
    textR(UI_W - 12, y + 6, b, F20, sel ? g_theme.white : g_theme.text);
    y += 40;
  }
  // actions
  const char *acts[2] = {"График", "Назад"};
  for (int i = 0; i < 2; i++) {
    int ay = 330 + i * 36;
    bool sel = curC() == (uint8_t)(5 + i);
    if (sel) vgradient(0, ay, UI_W, 34, g_theme.accentHi, g_theme.accentDark);
    textC(UI_W / 2, ay + 3, acts[i], F24B, sel ? g_theme.white : g_theme.text);
  }
  drawDock("СБРОС");
}

static void renderGroupGraph() {
  drawBackground(g_cfg.bgMenu);
  char title[48];
  snprintf(title, sizeof(title), "%03u группа: график", (unsigned)g_gg.group);
  drawHeader(title, true);
  const int16_t *ser[GROUP_SLOTS] = {nullptr, nullptr, nullptr, nullptr};
  uint16_t cols[GROUP_SLOTS];
  static const uint8_t colors[4] = {0, 3, 2, 5};
  for (uint8_t i = 0; i < g_gg.fieldCount; i++) {
    ser[i] = g_gg.buf[i];
    cols[i] = paletteColor(colors[i]);
  }
  uint16_t cnt = g_gg.count < 2 ? 2 : g_gg.count;
  drawGraph(6, 76, UI_W - 12, 230, ser, cols, g_gg.fieldCount > 0 ? g_gg.fieldCount : 1, cnt, 0, false);
  // legend
  int y = 318;
  char b[48];
  for (uint8_t i = 0; i < g_gg.fieldCount && i < 4; i++) {
    int x = (i % 2) * (UI_W / 2) + 8;
    int yy = y + (i / 2) * 24;
    GroupField gf;
    g_veh.getGroupField(g_gg.ecu, g_gg.group, g_gg.fieldIdx[i], gf);
    snprintf(b, sizeof(b), "%03u:%u", (unsigned)g_gg.group, (unsigned)g_gg.fieldIdx[i]);
    text(x, yy, b, F16, cols[i]);
    snprintf(b, sizeof(b), "%.1f %s", gf.value, gf.unit);
    text(x + 64, yy, b, F16, cols[i]);
  }
  if (g_gg.fieldCount == 0) textC(UI_W / 2, 330, "Нет выбранных полей", F16, g_theme.dim);
  drawHint("СБРОС - пауза, удержание - назад");
  drawDock(g_gg.running ? "ОСТАНОВИТЬ" : "ПРОДОЛЖИТЬ");
}

// ---------------------------------------------------------------- faults detail
static void renderFaultDetail() {
  drawBackground(g_cfg.bgMenu);
  drawHeader(Vehicle::ecuName(g_ui.ecuSelected), true);
  const Fault *f = g_ui.selectedFault >= 0 ? g_veh.faultAt((uint8_t)g_ui.selectedFault) : nullptr;
  textC(UI_W / 2, 80, "Ошибки", F24B, g_theme.accentHi);
  if (!f) {
    textC(UI_W / 2, 140, "Нет данных", F20, g_theme.dim);
  } else {
    textC(UI_W / 2, 116, f->code, F24B, g_theme.text);
    drawWrapped(18, 162, UI_W - 36, f->desc, F20, g_theme.text, 5, 8);
  }
  drawHint("СБРОС - назад");
  drawDock("НАЗАД");
}

// ---------------------------------------------------------------- messages screen
static void drawBottomBackBar() {
  // Original ColorMFA sub-screens have a red "Назад" bar at the bottom.
  gfx->fillRect(0, 414, UI_W, 44, C(118, 20, 22));
  hline(0, 414, UI_W, C(180, 46, 46));
  hline(0, 415, UI_W, C(150, 30, 32));
  hline(0, 457, UI_W, C(70, 8, 10));
  textC(160, 421, "Назад", F20, g_theme.white);
}

static void renderMessages() {
  drawBackground(g_cfg.bgMenu);
  drawHeader("Сообщения", false);
  if (g_ui.msgCount == 0) {
    textC(UI_W / 2, 74, "OK", F48, g_theme.warn);
    textC(UI_W / 2, 244, "Нет сообщений", F20, g_theme.text);
    textR(UI_W - 12, 378, "0/0", F20, g_theme.dim);
  } else {
    if (g_ui.msgViewIdx >= g_ui.msgCount) g_ui.msgViewIdx = g_ui.msgCount - 1;
    const Message &m = g_ui.messages[g_ui.msgViewIdx];
    uint16_t col = m.prio >= 2 ? g_theme.danger : (m.prio == 1 ? g_theme.warn : g_theme.text);
    drawIcon(m.icon, UI_W / 2, 146, 72, col);
    drawWrapped(22, 216, UI_W - 44, m.text, F24B, col, 6, 5);
    char cnt[24];
    snprintf(cnt, sizeof(cnt), "%u/%u", (unsigned)(g_ui.msgViewIdx + 1), (unsigned)g_ui.msgCount);
    textR(UI_W - 12, 378, cnt, F20, g_theme.dim);
  }
  drawBottomBackBar();
}

// ---------------------------------------------------------------- update
void screensEnter(uint16_t scr) {
  switch (scr) {
    case SCR_ACCEL:
      accelReset();
      g_ui.editRow = 0xff;
      break;
    case SCR_POWER:
      powerReset();
      break;
    case SCR_GROUP: {
      if (g_ui.groupNum == 0) {
        uint8_t groups[16];
        uint8_t n = Vehicle::groupList(g_ui.ecuSelected, groups, 16);
        if (n > 0) g_ui.groupNum = groups[0];
      }
      break;
    }
    case SCR_GRAPHS:
      if (g_graph.count == 0 || !g_graph.running) {
        // keep configuration, reset buffer when opening Show explicitly
      }
      break;
    case SCR_GRAPH_VIEW:
      graphReset(false);
      g_graph.running = true;
      g_graph.count = 0;
      g_graph.lastSampleMs = millis();
      for (int i = 0; i < GRAPH_SLOTS; i++) clearBuf(g_graph.buf[i], GRAPH_SAMPLES);
      break;
    case SCR_GROUP_GRAPH:
      g_gg.count = 0;
      g_gg.running = true;
      g_gg.lastSampleMs = millis();
      for (int i = 0; i < GROUP_SLOTS; i++) clearBuf(g_gg.buf[i], GROUP_SAMPLES);
      // scales
      for (uint8_t i = 0; i < g_gg.fieldCount; i++) {
        GroupField gf;
        g_veh.getGroupField(g_gg.ecu, g_gg.group, g_gg.fieldIdx[i], gf);
        float lo = 0, hi = 100;
        if (strstr(gf.unit, "об/мин")) { lo = 0; hi = 8000; }
        else if (strstr(gf.unit, "°C")) { lo = 0; hi = 150; }
        else if (strstr(gf.unit, "%")) { lo = 0; hi = 100; }
        else if (strstr(gf.unit, "mbar")) { lo = -1000; hi = 2500; }
        else if (strstr(gf.unit, "bar")) { lo = 0; hi = 3; }
        else if (strstr(gf.unit, "В")) { lo = 10; hi = 16; }
        else if (strstr(gf.unit, "км/ч")) { lo = 0; hi = 260; }
        else if (strstr(gf.unit, "Nm")) { lo = 0; hi = 500; }
        else if (strstr(gf.unit, "g")) { lo = -1; hi = 1; }
        else { lo = 0; hi = 200; }
        g_gg.scaleMin[i] = lo;
        g_gg.scaleMax[i] = hi;
      }
      break;
    case SCR_GAUGES:
      gaugeUpdate(millis());
      break;
    case SCR_FAULTS:
      break;
    default:
      break;
  }
}

void screensUpdate(uint32_t nowMs) {
  const VehicleState &s = g_veh.st;
  if (g_ui.screen == SCR_GAUGES) gaugeUpdate(nowMs);

  if (g_ui.screen == SCR_CANMON) {
    static uint32_t lastCanMenuMs = 0;
    if (nowMs - lastCanMenuMs >= 500) {
      lastCanMenuMs = nowMs;
      menuBuild(SCR_CANMON);
      uiDirty();
    }
  }

  if (g_ui.screen == SCR_ACCEL) {
    if (g_accel.phase == 1) {
      if (!g_accel.started) {
        if (s.speed > g_accel.startKmh || (g_accel.startKmh == 0 && s.speed > 0.5f)) {
          g_accel.started = true;
          g_accel.timer = 0;
          g_accel.count = 0;
          g_accel.lastMs = nowMs;
        }
      } else {
        float dt = (nowMs - g_accel.lastMs) / 1000.0f;
        if (dt > 0.2f) dt = 0.2f;
        g_accel.lastMs = nowMs;
        g_accel.timer += dt;
        static uint32_t samp = 0;
        if (nowMs - samp > 60 && g_accel.count < 300) {
          samp = nowMs;
          g_accel.speedBuf[g_accel.count] = (int16_t)constrain((int)(s.speed * 4), 0, 1000);
          g_accel.boostBuf[g_accel.count] = (int16_t)constrain((int)((s.boost + 1) * 280), 0, 1000);
          g_accel.rpmBuf[g_accel.count] = (int16_t)constrain((int)(s.rpm / 7.0f), 0, 1000);
          g_accel.count++;
        }
        if (s.speed >= g_accel.stopKmh || g_accel.timer >= 29.99f) {
          g_accel.phase = 2;
          g_accel.result = g_accel.timer;
          curC() = 0;
          g_veh.setScenario(SC_CITY);
          uiDirty();
        }
      }
    }
  } else if (g_ui.screen == SCR_POWER) {
    if (g_power.phase == 1) {
      if (!g_power.recording) {
        if (g_veh.st.actualGear == 3 && s.rpm > 1500 && s.throttle > 90) {
          g_power.recording = true;
          g_power.count = 0;
          g_power.lastMs = nowMs;
        }
      } else {
        static uint32_t samp2 = 0;
        if (nowMs - samp2 > 60 && g_power.count < 400) {
          samp2 = nowMs;
          g_power.torqueBuf[g_power.count] = (int16_t)constrain((int)(s.torque * 2), 0, 1000);
          g_power.powerBuf[g_power.count] = (int16_t)constrain((int)(s.ext.powerKw * 2.5f), 0, 1000);
          g_power.boostBuf[g_power.count] = (int16_t)constrain((int)((s.boost + 1) * 280), 0, 1000);
          g_power.rpmBuf[g_power.count] = (int16_t)constrain((int)(s.rpm / 7), 0, 1000);
          g_power.count++;
        }
        if (s.throttle < 50 || s.rpm >= 6500) {
          g_power.phase = 2;
          g_power.recording = false;
          g_veh.setScenario(SC_CITY);
          uiDirty();
        }
      }
    }
  } else if (g_ui.screen == SCR_GRAPH_VIEW) {
    if (g_graph.running && nowMs - g_graph.lastSampleMs >= 500) {
      g_graph.lastSampleMs = nowMs;
      graphSample();
      uiDirty();
    }
  } else if (g_ui.screen == SCR_GROUP_GRAPH) {
    if (g_gg.running && nowMs - g_gg.lastSampleMs >= 500) {
      g_gg.lastSampleMs = nowMs;
      bool any = false;
      for (uint8_t i = 0; i < g_gg.fieldCount; i++) {
        GroupField gf;
        if (!g_veh.getGroupField(g_gg.ecu, g_gg.group, g_gg.fieldIdx[i], gf) || !gf.numeric) continue;
        any = true;
        float lo = g_gg.scaleMin[i], hi = g_gg.scaleMax[i];
        float n = (gf.value - lo) / (hi - lo) * 1000.0f;
        if (n < 0) n = 0;
        if (n > 1000) n = 1000;
        int16_t v = (int16_t)n;
        if (g_gg.count < GROUP_SAMPLES) g_gg.buf[i][g_gg.count] = v;
        else {
          memmove(g_gg.buf[i], g_gg.buf[i] + 1, (GROUP_SAMPLES - 1) * sizeof(int16_t));
          g_gg.buf[i][GROUP_SAMPLES - 1] = v;
        }
      }
      if (any) {
        if (g_gg.count < GROUP_SAMPLES) g_gg.count++;
        g_gg.cursor = g_gg.count ? g_gg.count - 1 : 0;
      }
      uiDirty();
    }
  }
}

// ---------------------------------------------------------------- rendering
void screensRender() {
  switch (g_ui.screen) {
    case SCR_TRIP1: renderTrip(0); break;
    case SCR_TRIP2: renderTrip(1); break;
    case SCR_TRIP_SUM: renderSummary(); break;
    case SCR_EXT: renderExt(); break;
    case SCR_OIL: renderOil(); break;
    case SCR_POWER: renderPower(); break;
    case SCR_ACCEL: renderAccel(); break;
    case SCR_GRAPH_VIEW: renderGraphView(); break;
    case SCR_GAUGES: renderGauges(); break;
    case SCR_GROUP: renderGroup(); break;
    case SCR_GROUP_GRAPH: renderGroupGraph(); break;
    case SCR_FAULT_DETAIL: renderFaultDetail(); break;
    case SCR_MESSAGES: renderMessages(); break;
    default: break;
  }
}

// ---------------------------------------------------------------- input
static void backOrHome() {
  if (g_ui.depth > 1) navPop();
  else uiSetScreen(SCR_MAIN);
}

bool screensHandle(uint8_t btn, uint8_t ev) {
  uint16_t scr = g_ui.screen;
  uint8_t &c = curC();
  uint8_t &page = curPage();

  if (scr == SCR_TRIP1 || scr == SCR_TRIP2) {
    if (btn == BTN_RESET && ev == EV_LONG) {
      g_veh.resetTrip(scr == SCR_TRIP1 ? 0 : 1);
      g_veh.saveTrips();
      pushMessage(IC_INFO, scr == SCR_TRIP1 ? "Данные БК1 сброшены" : "Данные БК2 сброшены", 0, 3, false);
      uiDirty();
      return true;
    }
    if (ev == EV_CLICK || ev == EV_REPEAT) {
      if (btn == BTN_UP) { if (page > 0) page--; else page = 5; uiDirty(); return true; }
      if (btn == BTN_DOWN) { if (page < 5) page++; else page = 0; uiDirty(); return true; }
      if (btn == BTN_RESET) { backOrHome(); return true; }
    }
    return true;
  }

  if (scr == SCR_TRIP_SUM || scr == SCR_OIL || scr == SCR_FAULT_DETAIL) {
    if (btn == BTN_RESET && (ev == EV_CLICK || ev == EV_LONG)) { backOrHome(); return true; }
    return true;
  }

  if (scr == SCR_EXT) {
    if (btn == BTN_RESET && ev == EV_LONG) { backOrHome(); return true; }
    if (btn == BTN_RESET && ev == EV_CLICK) { openPicker(PK_EXT_ITEMS, 0); return true; }
    return true;
  }

  if (scr == SCR_MESSAGES) {
    if (ev == EV_CLICK || ev == EV_REPEAT) {
      if (btn == BTN_UP && g_ui.msgCount > 0) {
        g_ui.msgViewIdx = (g_ui.msgViewIdx + g_ui.msgCount - 1) % g_ui.msgCount;
        uiDirty();
      } else if (btn == BTN_DOWN && g_ui.msgCount > 0) {
        g_ui.msgViewIdx = (g_ui.msgViewIdx + 1) % g_ui.msgCount;
        uiDirty();
      } else if (btn == BTN_RESET) {
        if (g_ui.msgCount > 0) {
          // remove current message
          for (uint8_t i = g_ui.msgViewIdx; i + 1 < g_ui.msgCount; i++) g_ui.messages[i] = g_ui.messages[i + 1];
          g_ui.msgCount--;
          if (g_ui.msgViewIdx >= g_ui.msgCount) g_ui.msgViewIdx = g_ui.msgCount ? g_ui.msgCount - 1 : 0;
          uiDirty();
        } else {
          backOrHome();
        }
      }
    }
    return true;
  }

  if (scr == SCR_POWER) {
    if (ev == EV_CLICK || ev == EV_REPEAT || ev == EV_LONG) {
      if (g_power.phase == 0) {
        if (ev == EV_REPEAT) return true;
        if (btn == BTN_UP) { c = c ? c - 1 : 1; uiDirty(); return true; }
        if (btn == BTN_DOWN) { c = c ? 0 : 1; uiDirty(); return true; }
        if (btn == BTN_RESET) {
          if (c == 0) {
            powerReset();
            g_power.phase = 1;
            g_power.recording = false;
            g_veh.setScenario(SC_TORQUE);
            uiDirty();
          } else backOrHome();
          return true;
        }
      } else if (g_power.phase == 1) {
        if (btn == BTN_RESET) {
          g_veh.setScenario(SC_CITY);
          powerReset();
          uiDirty();
        }
        return true;
      } else {
        if (btn == BTN_RESET && ev != EV_REPEAT) {
          g_veh.setScenario(SC_CITY);
          powerReset();
          uiDirty();
        }
        return true;
      }
    }
    return true;
  }

  if (scr == SCR_ACCEL) {
    if (g_accel.phase == 0) {
      if (ev == EV_REPEAT) return true;
      if (btn == BTN_UP || btn == BTN_DOWN) {
        int dir = btn == BTN_UP ? -1 : 1;
        if (g_ui.editRow < 2) {
          if (g_ui.editRow == 0) {
            int v = (int)g_accel.startKmh + dir * 10;
            if (v < 0) v = 0;
            if (v > 200) v = 200;
            g_accel.startKmh = (uint8_t)v;
            if (g_accel.stopKmh < g_accel.startKmh + 20) g_accel.stopKmh = (uint8_t)constrain(g_accel.startKmh + 20, 20, 300);
          } else if (g_ui.editRow == 1) {
            int v = (int)g_accel.stopKmh + dir * 10;
            if (v < (int)g_accel.startKmh + 20) v = g_accel.startKmh + 20;
            if (v > 300) v = 300;
            g_accel.stopKmh = (uint8_t)v;
          }
        } else {
          c = (c + 4 + dir) % 4;
        }
        uiDirty();
        return true;
      }
      if (btn == BTN_RESET) {
        if (g_ui.editRow < 2) {
          g_ui.editRow = g_ui.editRow == 0xff ? c : 0xff;
          uiDirty();
        } else if (ev == EV_CLICK) {
          if (c == 0) {
            g_veh.setScenario(SC_ACCEL);
            g_veh.st.speed = 0;
            accelReset();
            g_accel.phase = 1;
            g_accel.started = false;
            g_accel.timer = 0;
            g_accel.lastMs = millis();
            g_accel.count = 0;
            for (int i = 0; i < 300; i++) g_accel.speedBuf[i] = g_accel.boostBuf[i] = g_accel.rpmBuf[i] = -1;
            uiDirty();
          } else backOrHome();
        }
        return true;
      }
      return true;
    }
    if (g_accel.phase == 1) {
      if (btn == BTN_RESET) {
        g_veh.setScenario(SC_CITY);
        accelReset();
        uiDirty();
      }
      return true;
    }
    if (g_accel.phase == 2) {
      if (ev == EV_REPEAT) return true;
      if (btn == BTN_UP || btn == BTN_DOWN) { c = c ? 0 : 1; uiDirty(); return true; }
      if (btn == BTN_RESET) {
        if (c == 0) { g_accel.phase = 3; uiDirty(); }
        else { g_accel.phase = 0; accelReset(); uiDirty(); }
      }
      return true;
    }
    if (g_accel.phase == 3) {
      if (btn == BTN_RESET) { g_accel.phase = 2; c = 0; uiDirty(); }
      return true;
    }
    return true;
  }

  if (scr == SCR_GRAPH_VIEW) {
    if (btn == BTN_RESET && ev == EV_LONG) { backOrHome(); return true; }
    if (btn == BTN_RESET && ev == EV_CLICK) {
      g_graph.running = !g_graph.running;
      g_graph.lastSampleMs = millis();
      uiDirty();
      return true;
    }
    if (btn == BTN_UP && (ev == EV_CLICK || ev == EV_REPEAT)) {
      g_graph.selected = (g_graph.selected + GRAPH_SLOTS - 1) % GRAPH_SLOTS;
      uiDirty();
      return true;
    }
    if (btn == BTN_DOWN && (ev == EV_CLICK || ev == EV_REPEAT)) {
      g_graph.selected = (g_graph.selected + 1) % GRAPH_SLOTS;
      uiDirty();
      return true;
    }
    return true;
  }

  if (scr == SCR_GROUP_GRAPH) {
    if (btn == BTN_RESET && ev == EV_LONG) { backOrHome(); return true; }
    if (btn == BTN_RESET && ev == EV_CLICK) {
      g_gg.running = !g_gg.running;
      g_gg.lastSampleMs = millis();
      uiDirty();
      return true;
    }
    return true;
  }

  if (scr == SCR_GAUGES) {
    if (btn == BTN_RESET && ev == EV_LONG) {
      gaugeResetMarkers();
      uiDirty();
      return true;
    }
    if (ev == EV_CLICK || ev == EV_REPEAT) {
      if (btn == BTN_UP) { g_ui.gaugeType = (g_ui.gaugeType + kGaugeCount - 1) % kGaugeCount; uiDirty(); return true; }
      if (btn == BTN_DOWN) { g_ui.gaugeType = (g_ui.gaugeType + 1) % kGaugeCount; uiDirty(); return true; }
      if (btn == BTN_RESET) { curC() = 0; backOrHome(); return true; }
    }
    return true;
  }

  if (scr == SCR_GROUP) {
    if (ev == EV_REPEAT) return true;
    uint8_t groups[16];
    uint8_t n = Vehicle::groupList(g_ui.ecuSelected, groups, 16);
    if (g_ui.groupEdit) {
      if (btn == BTN_UP || btn == BTN_DOWN) {
        int idx = 0;
        for (uint8_t i = 0; i < n; i++) if (groups[i] == g_ui.groupNum) idx = i;
        idx = (idx + (btn == BTN_DOWN ? 1 : (int)n - 1)) % n;
        g_ui.groupNum = groups[idx];
        g_gg.fieldCount = 0;
        uiDirty();
      } else if (btn == BTN_RESET && ev == EV_CLICK) {
        g_ui.groupEdit = false;
        uiDirty();
      }
      return true;
    }
    if (btn == BTN_UP || btn == BTN_DOWN) {
      int dir = btn == BTN_UP ? -1 : 1;
      c = (uint8_t)((c + 7 + dir) % 7);
      uiDirty();
      return true;
    }
    if (btn == BTN_RESET && ev == EV_CLICK) {
      if (c == 0) { g_ui.groupEdit = true; uiDirty(); }
      else if (c >= 1 && c <= 4) {
        GroupField gf;
        if (g_veh.getGroupField(g_ui.ecuSelected, g_ui.groupNum, c, gf) && gf.numeric) {
          bool found = false;
          for (uint8_t k = 0; k < g_gg.fieldCount; k++) {
            if (g_gg.fieldIdx[k] == c) {
              for (uint8_t j = k; j + 1 < g_gg.fieldCount; j++) g_gg.fieldIdx[j] = g_gg.fieldIdx[j + 1];
              g_gg.fieldCount--;
              found = true;
              break;
            }
          }
          if (!found && g_gg.fieldCount < GROUP_SLOTS) g_gg.fieldIdx[g_gg.fieldCount++] = c;
          uiDirty();
        }
      } else if (c == 5) {
        if (g_gg.fieldCount == 0) {
          pushMessage(IC_INFO, "Отметьте поля для графика", 1, 3, false);
          uiDirty();
        } else {
          g_gg.ecu = g_ui.ecuSelected;
          g_gg.group = g_ui.groupNum;
          navPush(SCR_GROUP_GRAPH);
        }
      } else {
        backOrHome();
      }
      return true;
    }
    return true;
  }
  return false;
}
