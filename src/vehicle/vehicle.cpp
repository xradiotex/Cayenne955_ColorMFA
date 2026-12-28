// Mock vehicle / CAN data source for Cayenne955_ColorMFA 1.0.0.
//
// Everything here emulates the data that will later arrive over the CAN bus.
// The public API (g_veh.st, g_veh.update()) is intentionally independent of the
// mock implementation so a real CAN parser can fill the same fields later.

#include "vehicle.h"
#include "can.h"

#include <Arduino.h>
#include <Preferences.h>
#include <math.h>
#include <string.h>

Vehicle g_veh;

// ---------------------------------------------------------------- utilities
static inline float clampf(float v, float lo, float hi) {
  return v < lo ? lo : (v > hi ? hi : v);
}
static inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }

static float approach(float cur, float target, float rate, float dt) {
  float step = rate * dt;
  if (cur < target) return cur + step > target ? target : cur + step;
  if (cur > target) return cur - step < target ? target : cur - step;
  return cur;
}

static float noisef(float t, float seed) {
  return sinf(t * 1.7f + seed) * 0.5f + sinf(t * 3.1f + seed * 2.3f) * 0.3f +
         sinf(t * 7.3f + seed * 0.7f) * 0.2f;
}

// ---------------------------------------------------------------- ECU tables
struct EcuEntry {
  const char *name;
  EcuInfo info;
};

static const EcuEntry kEcus[] = {
    {"01 Двигатель",
     {"01 Двигатель", "06F997058R", "MED9.5.10 G00 4948", "0261S02123", "0000075", "00127", "KWP2000_CAN"}},
    {"02 АКПП",
     {"02 АКПП", "09D927750AB", "09D927750AB 8E14", "09D927750AB", "0000321", "00127", "KWP2000_CAN"}},
    {"03 ABS",
     {"03 ABS", "7L0907379R", "7L0907379R 1.0", "7L0907379R", "0002048", "00127", "KWP2000_CAN"}},
    {"08 Климат",
     {"08 Климат", "7L0820043AB", "7L0820043AB 0304", "7L0820043AB", "0000002", "00127", "KWP2000_CAN"}},
    {"09 Центр.электр.",
     {"09 Центр.электр.", "7L0937049AM", "7L0937049AM 4F1C", "7L0937049AM", "0000018", "00127", "KWP2000_CAN"}},
    {"10 Асист.парковки",
     {"10 Асист.парковки", "7L0919283C", "7L0919283C 0200", "7L0919283C", "0000001", "00127", "KWP2000_CAN"}},
    {"15 Аэрбэг",
     {"15 Аэрбэг", "7L0959655H", "7L0959655H 0420", "7L0959655H", "0000000", "00127", "KWP2000_CAN"}},
    {"16 Руль",
     {"16 Руль", "7L0953549AD", "7L0953549AD 0010", "7L0953549AD", "0000004", "00127", "KWP2000_CAN"}},
    {"17 Панель приб.",
     {"17 Панель приб.", "7L0920880Q", "7L0920880Q 0103", "7L0920880Q", "0000011", "00127", "KWP2000_CAN"}},
};
static const uint8_t kEcuCount = sizeof(kEcus) / sizeof(kEcus[0]);

uint8_t Vehicle::ecuCount() { return kEcuCount; }
const char *Vehicle::ecuName(uint8_t ecu) {
  return ecu < kEcuCount ? kEcus[ecu].name : "?";
}
const EcuInfo &Vehicle::ecuInfo(uint8_t ecu) {
  static const EcuInfo dummy = {"?", "?", "?", "?", "?", "?", "?"};
  return ecu < kEcuCount ? kEcus[ecu].info : dummy;
}

static const uint8_t kGroupsEngine[] = {1, 2, 3, 10, 11, 19, 20};
static const uint8_t kGroupsGear[] = {1, 2, 3, 4, 5};
static const uint8_t kGroupsAbs[] = {1, 2, 3};
static const uint8_t kGroupsClimate[] = {1, 2, 3};
static const uint8_t kGroupsCentral[] = {1, 2, 3};
static const uint8_t kGroupsPdc[] = {1, 2};
static const uint8_t kGroupsAirbag[] = {1, 2};
static const uint8_t kGroupsSteer[] = {1, 2};
static const uint8_t kGroupsDash[] = {1, 2, 3};

uint8_t Vehicle::groupList(uint8_t ecu, uint8_t *out, uint8_t maxOut) {
  const uint8_t *list = kGroupsEngine;
  uint8_t n = sizeof(kGroupsEngine);
  switch (ecu) {
    case 1: list = kGroupsGear; n = sizeof(kGroupsGear); break;
    case 2: list = kGroupsAbs; n = sizeof(kGroupsAbs); break;
    case 3: list = kGroupsClimate; n = sizeof(kGroupsClimate); break;
    case 4: list = kGroupsCentral; n = sizeof(kGroupsCentral); break;
    case 5: list = kGroupsPdc; n = sizeof(kGroupsPdc); break;
    case 6: list = kGroupsAirbag; n = sizeof(kGroupsAirbag); break;
    case 7: list = kGroupsSteer; n = sizeof(kGroupsSteer); break;
    case 8: list = kGroupsDash; n = sizeof(kGroupsDash); break;
    default: list = kGroupsEngine; n = sizeof(kGroupsEngine); break;
  }
  uint8_t cnt = n < maxOut ? n : maxOut;
  for (uint8_t i = 0; i < cnt; i++) out[i] = list[i];
  return cnt;
}

static void setField(GroupField &f, const char *label, const char *unit, float v,
                     bool numeric = true) {
  snprintf(f.label, sizeof(f.label), "%s", label);
  snprintf(f.unit, sizeof(f.unit), "%s", unit ? unit : "");
  f.value = v;
  f.numeric = numeric;
  f.text[0] = 0;
}
static void setTextField(GroupField &f, const char *label, const char *text) {
  snprintf(f.label, sizeof(f.label), "%s", label);
  f.unit[0] = 0;
  f.value = 0;
  f.numeric = false;
  snprintf(f.text, sizeof(f.text), "%s", text ? text : "");
}

bool Vehicle::getGroupField(uint8_t ecu, uint8_t group, uint8_t field,
                            GroupField &out) const {
  memset(&out, 0, sizeof(out));
  if (field < 1 || field > 4) return false;
  const VehicleState &s = st;

  if (ecu == 0) {
    switch (group) {
      case 1:
        if (field == 1) setField(out, "Об/мин", "об/мин", s.rpm);
        else if (field == 2) setField(out, "Темп. ОЖ", "°C", s.coolant);
        else if (field == 3) setField(out, "Лямбда", "%", 96.0f + noisef(simT_, 1) * 2);
        else setField(out, "Дроссель", "%", s.throttle);
        return true;
      case 2:
        if (field == 1) setField(out, "Нагрузка", "%", clampf(s.throttle * 0.9f + 8, 0, 100));
        else if (field == 2) setField(out, "Расх. воздуха", "g/s", 2.5f + s.throttle * 0.9f);
        else if (field == 3) setField(out, "Темп. впуска", "°C", s.intake);
        else setField(out, "Дроссель", "%", s.throttle);
        return true;
      case 3:
        if (field == 1) setField(out, "Наддув", "mbar", s.boost * 1000.0f);
        else if (field == 2) setField(out, "УОЗ", "°", 8 + s.rpm / 500.0f);
        else if (field == 3) setField(out, "Впрыск", "ms", 1.5f + s.throttle * 0.08f);
        else setTextField(out, "Статус", "OK");
        return true;
      case 10:
        if (field == 1) setField(out, "Топливо", "%", s.fuelL / s.fuelCapacity * 100);
        else if (field == 2) setField(out, "Давл. топл.", "bar", 4.0f + noisef(simT_, 2) * 0.1f);
        else if (field == 3) setField(out, "Угол", "°", 0);
        else setTextField(out, "Статус", "Готов");
        return true;
      case 11:
        if (field == 1) setField(out, "Скорость", "км/ч", s.speed);
        else if (field == 2) setField(out, "Обороты", "об/мин", s.rpm);
        else if (field == 3) {
          char g[8];
          snprintf(g, sizeof(g), "%u", (unsigned)s.actualGear);
          setTextField(out, "Передача", g);
        } else setField(out, "Момент", "Nm", s.torque);
        return true;
      case 19:
        if (field == 1) setField(out, "Темп. масла", "°C", s.oilTemp);
        else if (field == 2) setField(out, "Топливо", "л", s.fuelL);
        else if (field == 3) setField(out, "Напряжение", "В", s.battery);
        else setField(out, "Темп. улицы", "°C", s.ambient);
        return true;
      default:
        setField(out, "Поле", "", noisef(simT_ + field, group));
        return true;
    }
  }
  if (ecu == 1) {
    switch (field) {
      case 1: setField(out, "Вход. обороты", "об/мин", s.rpm); break;
      case 2: setField(out, "Выход. обороты", "об/мин", s.speed * 27.5f * 0.702f); break;
      case 3: setField(out, "Темп. масла", "°C", 60 + s.oilTemp * 0.35f); break;
      default: {
        char g[12];
        snprintf(g, sizeof(g), "%u / %u", (unsigned)s.autoLever, (unsigned)s.actualGear);
        setTextField(out, "Режим", g);
      }
    }
    return true;
  }
  if (ecu == 2) {
    if (group == 1) {
      if (field == 1) setField(out, "Перед. левое", "км/ч", s.speed * 1.01f);
      else if (field == 2) setField(out, "Перед. правое", "км/ч", s.speed * 0.99f);
      else if (field == 3) setField(out, "Заднее левое", "км/ч", s.speed);
      else setField(out, "Заднее правое", "км/ч", s.speed * 1.005f);
    } else if (group == 2) {
      if (field == 1) setField(out, "Давление", "bar", 1.0f + noisef(simT_, 3) * 0.05f);
      else if (field == 2) setField(out, "ASR", "%", 0);
      else if (field == 3) setField(out, "Угол руля", "°", s.steering);
      else setTextField(out, "Статус", "OK");
    } else {
      if (field == 1) setField(out, "Попереч. G", "g", s.lateralG);
      else if (field == 2) setField(out, "Продольн. G", "g", s.longG);
      else if (field == 3) setField(out, "Курс", "°", 0);
      else setTextField(out, "ESP", "Готов");
    }
    return true;
  }
  if (ecu == 3) {
    if (group == 1) {
      if (field == 1) setField(out, "Темп. салона", "°C", 22.0f);
      else if (field == 2) setField(out, "Темп. улицы", "°C", s.ambient);
      else if (field == 3) setField(out, "Вентилятор", "%", (float)s.blowerPct);
      else setTextField(out, "Компрессор", s.acOn ? "Вкл" : "Выкл");
    } else if (group == 2) {
      if (field == 1) setField(out, "Заданная t", "°C", 22.0f);
      else if (field == 2) setField(out, "Задняя t", "°C", 22.0f);
      else if (field == 3) setTextField(out, "Обогрев стекла", s.heatedFrontWindow ? "Вкл" : "Выкл");
      else setTextField(out, "Обогрев задн.", s.heatedRearWindow ? "Вкл" : "Выкл");
    } else {
      if (field == 1) setTextField(out, "Догреватель", s.auxHeaterRequest ? "Запрос" : "Выкл");
      else setField(out, "Поле", "", noisef(simT_ + field, 4));
    }
    return true;
  }
  if (ecu == 4) {
    if (field == 1) setField(out, "Напряжение", "В", s.battery);
    else if (field == 2) setField(out, "Замок", "", 0);
    else if (field == 3) setTextField(out, "Двери", s.doors.any() ? "Открыты" : "Закрыты");
    else setTextField(out, "Статус", "OK");
    return true;
  }
  if (ecu == 5) {
    if (group == 1) {
      if (field <= 4) setField(out, field <= 2 ? "Перед" : "Зад", "cm",
                               (float)(field <= 2 ? s.pdcFront[field - 1] : s.pdcRear[field - 3]));
      return true;
    }
    setField(out, "Поле", "", 0);
    return true;
  }
  if (ecu == 6) {
    if (field == 1) setTextField(out, "Водитель", "OK");
    else if (field == 2) setTextField(out, "Пассажир", "OK");
    else if (field == 3) setTextField(out, "Боковые", "OK");
    else setTextField(out, "Шторы", "OK");
    return true;
  }
  if (ecu == 7) {
    if (field == 1) setField(out, "Угол", "°", s.steering);
    else if (field == 2) setField(out, "Усилитель", "%", s.steeringAssistPct);
    else if (field == 3) setField(out, "Скорость", "км/ч", s.speed);
    else setField(out, "Темп. ЭУР", "°C", s.steeringAssistTemp);
    return true;
  }
  // dashboard
  if (field == 1) setField(out, "Скорость", "км/ч", s.speed);
  else if (field == 2) setField(out, "Обороты", "об/мин", s.rpm);
  else if (field == 3) setField(out, "Топливо", "л", s.fuelL);
  else setField(out, "Темп. ОЖ", "°C", s.coolant);
  return true;
}

// ---------------------------------------------------------------- OBD names
static const char *kObdTexts[] = {
    "MAF", "Boost", "Oil temp", "Torque", "AFR", "EGT", "Fuel", "Speed",
    "RPM", "Coolant", "Intake", "Throttle", "Oil press", "Gearbox",
    "Battery", "Ambient", "Lambda", "Load", "Steering", "Tire press"};
static const char *kObdIcons[] = {"Воздух", "Наддув", "Масло", "Момент", "AFR",
                                  "EGT", "Топливо", "Скорость", "Обороты", "ОЖ"};

const char *Vehicle::obdTextName(uint8_t idx) {
  return idx < sizeof(kObdTexts) / sizeof(kObdTexts[0]) ? kObdTexts[idx] : "?";
}
uint8_t Vehicle::obdTextCount() { return sizeof(kObdTexts) / sizeof(kObdTexts[0]); }
const char *Vehicle::obdIconName(uint8_t idx) {
  return idx < sizeof(kObdIcons) / sizeof(kObdIcons[0]) ? kObdIcons[idx] : "?";
}
uint8_t Vehicle::obdIconCount() { return sizeof(kObdIcons) / sizeof(kObdIcons[0]); }

bool Vehicle::getObdValue(const ObdParamCfg &cfg, float &value, char *unit,
                          size_t unitN) const {
  GroupField f;
  if (!getGroupField(cfg.ecu, cfg.group, cfg.field, f)) return false;
  if (!f.numeric) return false;
  value = f.value;
  if (unit && unitN) snprintf(unit, unitN, "%s", f.unit);
  return true;
}

// ---------------------------------------------------------------- trips
void Vehicle::resetTripData(TripData &t) {
  memset(&t, 0, sizeof(t));
  t.maxCoolant = -40;
  t.maxCoolantDash = -40;
  t.maxIntake = -40;
  t.maxOil = -40;
  t.maxSpeed = 0;
  t.maxRpm = 0;
  t.maxBoost = -2;
  t.maxTorque = 0;
}

static void histAdd(uint16_t *hist, uint8_t n, float value, float lo, float step) {
  int idx = (int)((value - lo) / step);
  if (idx < 0) idx = 0;
  if (idx >= n) idx = n - 1;
  if (hist[idx] < 60000) hist[idx]++;
}

void Vehicle::resetTrip(uint8_t which) {
  if (which == 0) {
    if (trip1.distanceKm > 0.3) {
      for (int i = 4; i > 0; i--) lastTripsCons[i] = lastTripsCons[i - 1];
      lastTripsCons[0] = trip1.avgCons();
      if (lastTripsCount < 5) lastTripsCount++;
    }
    resetTripData(trip1);
  } else if (which == 1) {
    resetTripData(trip2);
    memset(lastTripsCons, 0, sizeof(lastTripsCons));
    lastTripsCount = 0;
  }
  lastDistKm_ = 0;
  lastHours_ = 0;
}

void Vehicle::updateTrip(TripData &t, float dt, bool moving, float fuelFlow,
                         bool countMax) {
  if (!st.ignition) return;
  t.timeTotalF += dt;
  t.engineF += dt;
  if (moving) {
    t.timeMovingF += dt;
    t.distanceKm += st.speed * dt / 3600.0;
    t.fuelL += fuelFlow * dt / 3600.0;
    t.fuelMovingL += fuelFlow * dt / 3600.0;
  } else {
    t.timeIdleF += dt;
    t.fuelL += fuelFlow * dt / 3600.0;
    t.fuelIdleL += fuelFlow * dt / 3600.0;
  }
  t.timeTotalS = (uint32_t)t.timeTotalF;
  t.timeMovingS = (uint32_t)t.timeMovingF;
  t.timeIdleS = (uint32_t)t.timeIdleF;
  t.engineSec = (uint32_t)t.engineF;
  if (countMax) {
    if (st.speed > t.maxSpeed) t.maxSpeed = st.speed;
    if (st.rpm > t.maxRpm) t.maxRpm = st.rpm;
    if (st.coolant > t.maxCoolant) t.maxCoolant = st.coolant;
    if (st.coolant > t.maxCoolantDash) t.maxCoolantDash = st.coolant;
    if (st.intake > t.maxIntake) t.maxIntake = st.intake;
    if (st.oilTemp > t.maxOil) t.maxOil = st.oilTemp;
    if (st.boost > t.maxBoost) t.maxBoost = st.boost;
    if (st.torque > t.maxTorque) t.maxTorque = st.torque;
  }
}

// ---------------------------------------------------------------- faults
void Vehicle::addDefaultFaults() {
  faultCount_ = 0;
  struct F {
    uint8_t ecu;
    const char *code;
    const char *desc;
  };
  static const F kF[] = {
      {0, "00152-02-00",
       "Датчик -2- температуры воздуха на впуске - G299: слишком высокий уровень сигнала"},
      {0, "00290-02-00",
       "Датчик давления наддува - G31: недостоверный сигнал"},
      {0, "00546-02-00",
       "Датчик детонации 1 - G61: слишком высокий уровень сигнала"},
      {0, "08482-02-00", "Ряд 1, зонд 1: слишком бедная смесь на холостом ходу"},
      {2, "00275-02-00", "Датчик скорости вращения переднего левого колеса"},
      {3, "01271-01-00", "Электродвигатель заслонки, зона 1"},
      {6, "00532-01-00", "Напряжение питания: слишком низкое"},
  };
  for (uint8_t i = 0; i < sizeof(kF) / sizeof(kF[0]) && i < 16; i++) {
    faults_[i].ecu = kF[i].ecu;
    snprintf(faults_[i].code, sizeof(faults_[i].code), "%s", kF[i].code);
    snprintf(faults_[i].desc, sizeof(faults_[i].desc), "%s", kF[i].desc);
    faultCount_++;
  }
}

uint8_t Vehicle::countFaultsForEcu(uint8_t ecu) const {
  uint8_t n = 0;
  for (uint8_t i = 0; i < faultCount_; i++)
    if (faults_[i].ecu == ecu) n++;
  return n;
}

void Vehicle::clearFaultsForEcu(uint8_t ecu) {
  uint8_t w = 0;
  for (uint8_t i = 0; i < faultCount_; i++) {
    if (faults_[i].ecu != ecu) {
      if (w != i) faults_[w] = faults_[i];
      w++;
    }
  }
  faultCount_ = w;
}

// ---------------------------------------------------------------- begin
void Vehicle::begin() {
  memset(&st, 0, sizeof(st));
  memset(&trip1, 0, sizeof(trip1));
  memset(&trip2, 0, sizeof(trip2));
  resetTripData(trip1);
  resetTripData(trip2);
  memset(lastTripsCons, 0, sizeof(lastTripsCons));
  lastTripsCount = 0;
  odometerKm = 128450.0f;
  oilCalcValid = true;
  oilCalcOdo = odometerKm;

  st.ignition = true;
  st.engineOn = true;
  st.ambient = 12.5f;
  st.coolant = 21.0f;
  st.oilTemp = 20.0f;
  st.intake = 18.0f;
  st.battery = 13.8f;
  st.fuelCapacity = 100.0f;
  st.fuelL = 61.5f;
  st.oilLevelMm = 42.0f;
  st.gearboxAuto = true;
  st.autoLever = 3;  // D
  st.actualGear = 1;
  st.lowRange = false;
  st.pdcActive = false;
  st.suspensionLevel = 2;
  st.naviActive = false;
  snprintf(st.naviStreet, sizeof(st.naviStreet), "Karl-Liebknecht-Str.");
  st.naviDistM = 400;
  st.naviRemainM = 2700;
  st.naviEtaMin = 8;
  st.naviTurn = 1;
  st.radioOn = true;
  snprintf(st.radioLeft, sizeof(st.radioLeft), "FM");
  snprintf(st.radioRight, sizeof(st.radioRight), "NRJ104.2");
  st.tpmsEnabled = true;
  st.tirePressure[0] = 2.5f; st.tirePressure[1] = 2.5f;
  st.tirePressure[2] = 2.4f; st.tirePressure[3] = 2.4f;
  st.tireTemp[0] = st.tireTemp[1] = st.tireTemp[2] = st.tireTemp[3] = 22.0f;
  st.clockSec = 11 * 3600 + 42 * 60;
  addDefaultFaults();
  lastMs_ = millis();
  simT_ = 0;
  scenT_ = 0;
  speedPrev_ = 0;
  naviDistF_ = 400;

  // Restore trip counters from NVS.
  Preferences p;
  if (p.begin("cmftrip", true)) {
    if (p.getBytesLength("t") == sizeof(TripData) * 2) {
      TripData t[2];
      size_t got = p.getBytes("t", t, sizeof(t));
      float odo = p.getFloat("odo", 0);
      uint32_t magic = p.getUInt("magic", 0);
      if (got == sizeof(t) && magic == 0x54524950UL && odo > 0) {
        trip1 = t[0];
        trip2 = t[1];
        odometerKm = odo;
      }
    }
    p.end();
  }
}

void Vehicle::saveTrips() {
  Preferences p;
  if (p.begin("cmftrip", false)) {
    TripData t[2] = {trip1, trip2};
    p.putBytes("t", t, sizeof(t));
    p.putFloat("odo", odometerKm);
    p.putUInt("magic", 0x54524950UL);
    p.end();
  }
}

// ---------------------------------------------------------------- scenario
static uint8_t gearForSpeed(float speed) {
  if (speed < 1) return 0;
  if (speed < 22) return 1;
  if (speed < 40) return 2;
  if (speed < 58) return 3;
  if (speed < 80) return 4;
  if (speed < 105) return 5;
  return 6;
}

void Vehicle::setEngineLoad(float rpm, float throttle, float boostTarget, float speed) {
  st.rpm = rpm;
  st.throttle = throttle;
  float target = boostTarget;
  st.boost = lerpf(st.boost, target, 0.18f);
  float curve = clampf(1.0f - fabsf(rpm - 3200.0f) / 5200.0f, 0.25f, 1.0f);
  st.torque = throttle / 100.0f * 430.0f * curve + 12.0f;
  st.speed = speed;
  if (speed > 1) {
    st.longG = (speed - speedPrev_) / 3.6f;
  } else {
    st.longG *= 0.9f;
  }
  speedPrev_ = speed;
}

void Vehicle::runCity(float dt) {
  float t = fmodf(simT_, 140.0f);
  float target;
  if (t < 6) target = 0;
  else if (t < 16) target = 50 * (t - 6) / 10;
  else if (t < 36) target = 50;
  else if (t < 48) target = 50 + 40 * (t - 36) / 12;
  else if (t < 66) target = 90;
  else if (t < 78) target = 90 * (1 - (t - 66) / 12);
  else if (t < 88) target = 0;
  else if (t < 100) target = 60 * (t - 88) / 12;
  else if (t < 118) target = 60;
  else target = 60 * (1 - (t - 118) / 12);
  if (st.cruiseActive && st.cruiseEngaged && t > 10) target = st.cruiseSetSpeed;

  float prev = st.speed;
  float accel = target > st.speed ? 9.0f : 15.0f;
  st.speed = approach(st.speed, target, accel, dt);
  float a = (st.speed - prev) / dt;  // km/h per s

  uint8_t g = gearForSpeed(st.speed);
  if (st.gearboxAuto) {
    if (g == 0 && st.speed < 0.6f) st.actualGear = 0;
    else if (st.actualGear == 0) st.actualGear = 1;
    else if (g > st.actualGear && st.speed > (st.actualGear == 1 ? 24 : st.actualGear == 2 ? 42 : st.actualGear == 3 ? 60 : st.actualGear == 4 ? 82 : 106))
      st.actualGear = g;
    else if (g < st.actualGear && st.speed < (st.actualGear == 2 ? 18 : st.actualGear == 3 ? 34 : st.actualGear == 4 ? 52 : st.actualGear == 5 ? 72 : 96))
      st.actualGear = g;
  } else {
    st.actualGear = gearForSpeed(st.speed);
  }
  float ratio = st.actualGear ? g_cfg.gearRatios[st.actualGear - 1] : 3.778f;
  float rpm = st.speed > 1 ? st.speed * 27.5f * ratio : 760.0f;
  if (st.speed < 1) rpm = 760 + fabsf(a) * 2;
  rpm += noisef(simT_ * 3, 2) * 12;
  rpm = clampf(rpm, 680, 7200);

  float thr = 0;
  if (a > 0.2f) thr = clampf(a * 8.0f + 12.0f, 0, 100);
  else if (st.speed > 2) thr = clampf(18.0f + st.speed * 0.18f + noisef(simT_, 5) * 2, 0, 40);
  if (target < st.speed - 1) thr = 0;
  if (st.cruiseActive && st.cruiseEngaged) thr = clampf(18 + (st.cruiseSetSpeed - st.speed) * 2, 0, 60);
  float boostT = thr > 20 ? -0.35f + (thr - 20) / 80.0f * 1.45f : -0.5f;
  setEngineLoad(rpm, thr, boostT, st.speed);

  st.brake = thr < 1 && st.speed > 1;
  st.cruiseEngaged = st.cruiseActive && fabsf(st.speed - st.cruiseSetSpeed) < 3;
}

void Vehicle::runLaunch(float dt) {
  scenT_ += dt;
  if (scenT_ < 2.0f) {
    st.speed = 0;
    setEngineLoad(2200 + scenT_ * 300, 100, 1.15f, 0);
  } else {
    float s = st.speed + 26.0f * dt;
    if (s > 120) s = 120;
    st.speed = s;
    uint8_t g = gearForSpeed(s);
    if (g < 1) g = 1;
    st.actualGear = g;
    float rpm = s * 27.5f * g_cfg.gearRatios[g - 1];
    setEngineLoad(clampf(rpm, 1800, 6900), 100, 1.1f, s);
  }
  st.brake = false;
}

void Vehicle::runAccel(float dt) {
  scenT_ += dt;
  float s = st.speed + 12.0f * dt;
  if (s > 180) s = 0;
  st.speed = s;
  uint8_t g = gearForSpeed(s);
  if (g < 1) g = 1;
  st.actualGear = g;
  float rpm = s * 27.5f * g_cfg.gearRatios[g - 1];
  setEngineLoad(clampf(rpm, 1200, 6800), 100, 1.0f, s);
}

void Vehicle::runTorque(float dt) {
  scenT_ += dt;
  float rpm = 1500 + scenT_ * 900;
  if (rpm > 6900) rpm = 6900;
  st.actualGear = 3;
  st.speed = rpm / (27.5f * g_cfg.gearRatios[2]);
  float thr = 100;
  float boost = clampf((rpm - 1600) / 2500.0f * 1.1f, 0.1f, 1.2f);
  setEngineLoad(rpm, thr, boost, st.speed);
  st.torque = 430.0f * clampf(1.0f - fabsf(rpm - 3300) / 4200.0f, 0.35f, 1.0f);
}

void Vehicle::finishScript() { sc_ = SC_CITY; scenT_ = 0; }

void Vehicle::setScenario(Scenario s) {
  sc_ = s;
  scenT_ = 0;
  st.speed = 0;
  speedPrev_ = 0;
  st.boost = -0.5f;
  if (s == SC_STANDSTILL) {
    st.rpm = 780;
    st.actualGear = 0;
    st.throttle = 0;
  }
}

void Vehicle::setIgnition(bool on) {
  if (on == st.ignition) return;
  st.ignition = on;
  if (!on) {
    st.engineOn = false;
    st.cruiseActive = st.cruiseEngaged = false;
    offStartMs_ = millis();
  } else {
    st.engineOn = true;
    st.rpm = 900;
    offStartMs_ = 0;
  }
}

void Vehicle::setDoor(uint8_t idx, bool open) {
  switch (idx) {
    case 0: st.doors.fl = open; break;
    case 1: st.doors.fr = open; break;
    case 2: st.doors.rl = open; break;
    case 3: st.doors.rr = open; break;
    case 4:
      if (open && !st.doors.hood) {
        oilCalcValid = false;
        oilCalcOdo = odometerKm;
      }
      st.doors.hood = open;
      break;
    case 5: st.doors.trunk = open; break;
  }
}
void Vehicle::toggleDoor(uint8_t idx) {
  bool cur = false;
  switch (idx) {
    case 0: cur = st.doors.fl; break;
    case 1: cur = st.doors.fr; break;
    case 2: cur = st.doors.rl; break;
    case 3: cur = st.doors.rr; break;
    case 4: cur = st.doors.hood; break;
    case 5: cur = st.doors.trunk; break;
  }
  setDoor(idx, !cur);
}
void Vehicle::closeAllDoors() {
  st.doors = DoorState();
}
void Vehicle::setPdc(bool on) { st.pdcActive = on; }
void Vehicle::suspensionCycle() {
  st.suspensionLevel = (st.suspensionLevel + 1) % 5;
  st.suspensionChanging = true;
  suspT_ = 0;
  suspGoingUp_ = true;
}
void Vehicle::setNavi(bool on) {
  st.naviActive = on;
  if (on) {
    st.naviDistM = 400;
    st.naviRemainM = 2700;
    st.naviEtaMin = 8;
    st.naviTurn = 1;
    snprintf(st.naviStreet, sizeof(st.naviStreet), "Karl-Liebknecht-Str.");
  }
}
void Vehicle::setCruise(bool on, bool engaged, uint8_t speedKmh) {
  st.cruiseActive = on;
  st.cruiseEngaged = engaged;
  st.cruiseSetSpeed = speedKmh;
}
void Vehicle::setAutoGearbox(bool autoGb) { st.gearboxAuto = autoGb; }
void Vehicle::toggleLowRange() {
  st.lowRange = !st.lowRange;
  st.lowRangeFault = st.lowRange && (simT_ > 30);
}
void Vehicle::setTpms(bool on) { st.tpmsEnabled = on; }

// ---------------------------------------------------------------- update
// Real CAN data path: can.cpp fills raw engine/ABS/Kombi fields in st, this
// routine derives consumption, range, trips, histograms and extended values.
void Vehicle::updateCan(float dt, uint32_t nowMs) {
  static bool prevIgn = false;
  static float prevSpeed = 0.0f;
  static float histT = 0.0f;

  st.uptimeMs = nowMs;
  if (nowMs - clockMs_ >= 1000) {
    clockMs_ = nowMs;
    st.clockSec++;
  }
  st.engineOn = st.rpm > 300.0f;
  if (st.rpm > 300.0f) st.ignition = true;

  if (st.ignition && !prevIgn) offStartMs_ = 0;
  if (!st.ignition && prevIgn) offStartMs_ = nowMs;
  prevIgn = st.ignition;

  if (st.ignition) {
    if (st.battery <= 0.0f) st.battery = 13.8f;
    float load = st.throttle / 100.0f;
    if (st.fuelFlowLph <= 0.01f) {
      st.fuelFlowLph = 0.65f + load * (st.rpm / 1000.0f) * 2.4f +
                       fmaxf(st.boost, 0.0f) * 1.8f;
      if (st.fuelFlowLph > 42.0f) st.fuelFlowLph = 42.0f;
    }
    st.consL100 = st.speed > 3.0f ? st.fuelFlowLph / st.speed * 100.0f : 0.0f;
    st.fuelL -= st.fuelFlowLph * dt / 3600.0f;
    if (st.fuelL < 0.0f) st.fuelL = 0.0f;
    st.rangeKm = st.consL100 > 1.0f ? st.fuelL / st.consL100 * 100.0f : 0.0f;
    if (st.rangeKm > 2000.0f) st.rangeKm = 2000.0f;

    float dist = st.speed * dt / 3600.0f;
    odometerKm += dist;
    bool moving = st.speed > 2.0f;
    updateTrip(trip1, dt, moving, st.fuelFlowLph, true);
    updateTrip(trip2, dt, moving, st.fuelFlowLph, true);
    lastDistKm_ = dist;

    histT += dt;
    if (histT >= 1.0f) {
      histT -= 1.0f;
      histAdd(trip1.consHist, 10, st.consL100, 0, 2.0f);
      histAdd(trip1.pedalHist, 8, st.throttle, 0, 12.5f);
      histAdd(trip1.rpmHist, 16, st.rpm, 0, 500.0f);
      histAdd(trip1.torqueHist, 10, st.torque, 0, 40.0f);
      histAdd(trip2.consHist, 10, st.consL100, 0, 2.0f);
      histAdd(trip2.pedalHist, 8, st.throttle, 0, 12.5f);
      histAdd(trip2.rpmHist, 16, st.rpm, 0, 500.0f);
      histAdd(trip2.torqueHist, 10, st.torque, 0, 40.0f);
    }

    // Longitudinal acceleration from vehicle speed; lateral acceleration
    // estimated from steering angle and speed (Bremse_2 carries no G value).
    if (dt > 0.001f) {
      float g = (st.speed - prevSpeed) / 3.6f / dt;
      if (g < -2.0f) g = -2.0f;
      if (g > 2.0f) g = 2.0f;
      st.longG = st.longG * 0.8f + g * 0.2f;
      float lat = clampf(st.steering * st.speed * 0.00025f, -1.2f, 1.2f);
      st.lateralG = st.lateralG * 0.9f + lat * 0.1f;
    }
    prevSpeed = st.speed;

    for (uint8_t i = 0; i < 4; i++)
      st.tireTemp[i] = st.ambient + 8.0f + st.speed * 0.05f;

    st.ext.boostDes = st.boost + 0.08f;
    st.ext.wastegate = clampf(30.0f + st.throttle * 0.6f, 0, 100);
    st.ext.egt = 280.0f + st.throttle * 4.5f + st.rpm * 0.06f;
    st.ext.egtModel = st.ext.egt - 12.0f;
    st.ext.afr = st.throttle > 60.0f ? 12.3f : 14.6f;
    st.ext.afrDes = st.throttle > 60.0f ? 12.0f : 14.7f;
    st.ext.maf = 2.5f + st.throttle * 0.9f;
    st.ext.retard = clampf(st.boost * 3.0f, 0, 12);
    st.ext.ignition = 8.0f + st.rpm / 500.0f;
    st.ext.powerKw = st.torque * st.rpm / 9549.0f;
  } else {
    st.rpm = 0.0f;
    st.engineOn = false;
    st.throttle = 0.0f;
    st.boost = 0.0f;
    st.consL100 = 0.0f;
    st.fuelFlowLph = 0.0f;
    st.rangeKm = 0.0f;
    st.battery = 12.2f;
    prevSpeed = 0.0f;
    if (offStartMs_ && nowMs - offStartMs_ > 3600000UL) {
      resetTrip(0);
      offStartMs_ = 0;
    }
  }
}

void Vehicle::update(uint32_t nowMs) {
  if (lastMs_ == 0) lastMs_ = nowMs;
  float dt = (nowMs - lastMs_) / 1000.0f;
  lastMs_ = nowMs;
  if (dt <= 0) return;
  if (dt > 0.25f) dt = 0.25f;
  simT_ += dt;
  st.uptimeMs = nowMs;
  if (canDataLive()) {
    updateCan(dt, nowMs);
    return;
  }
  if (nowMs - clockMs_ >= 1000) {
    clockMs_ = nowMs;
    st.clockSec++;
  }

  if (st.ignition) {
    switch (sc_) {
      case SC_CITY: runCity(dt); break;
      case SC_STANDSTILL: {
        st.speed = approach(st.speed, 0, 20, dt);
        st.actualGear = st.speed < 1 ? 0 : st.actualGear;
        setEngineLoad(770 + noisef(simT_ * 2, 1) * 15, 0, -0.5f, st.speed);
        break;
      }
      case SC_LAUNCH: runLaunch(dt); break;
      case SC_ACCEL: runAccel(dt); break;
      case SC_TORQUE: runTorque(dt); break;
      default: runCity(dt); break;
    }

    float load = st.throttle / 100.0f;
    float coolTarget = 88.0f + load * 8.0f;
    st.coolant = approach(st.coolant, coolTarget, 0.35f + load * 0.6f, dt);
    st.oilTemp = approach(st.oilTemp, 92.0f + load * 18.0f, 0.22f, dt);
    st.intake = approach(st.intake, st.ambient + 4.0f + st.boost * 14.0f + (st.speed < 5 ? 8.0f : 0.0f), 0.8f, dt);
    st.battery = 13.85f - load * 0.45f + noisef(simT_, 8) * 0.05f;
    st.steering = sinf(simT_ * 0.35f) * 35.0f * clampf(st.speed / 40.0f, 0, 1);
    st.lateralG = st.speed * st.speed / 12000.0f * sinf(simT_ * 0.35f);
    st.engineOn = true;

    // Fuel flow and consumption.
    fuelFlow_ = 0.65f + load * (st.rpm / 1000.0f) * 2.4f + fmaxf(st.boost, 0) * 1.8f;
    if (fuelFlow_ > 42) fuelFlow_ = 42;
    st.fuelFlowLph = fuelFlow_;
    st.consL100 = st.speed > 3 ? fuelFlow_ / st.speed * 100.0f : 0;
    st.fuelL -= fuelFlow_ * dt / 3600.0f;
    if (st.fuelL < 0) st.fuelL = 0;
    st.rangeKm = st.consL100 > 1 ? st.fuelL / st.consL100 * 100.0f : 0;
    if (st.rangeKm > 2000) st.rangeKm = 2000;

    // Odometer / trips.
    float dist = st.speed * dt / 3600.0f;
    odometerKm += dist;
    bool moving = st.speed > 2.0f;
    updateTrip(trip1, dt, moving, fuelFlow_, true);
    updateTrip(trip2, dt, moving, fuelFlow_, true);
    lastDistKm_ = dist;

    // Histograms: one sample per second.
    static float histT = 0;
    histT += dt;
    if (histT >= 1.0f) {
      histT -= 1.0f;
      histAdd(trip1.consHist, 10, st.consL100, 0, 2.0f);
      histAdd(trip1.pedalHist, 8, st.throttle, 0, 12.5f);
      histAdd(trip1.rpmHist, 16, st.rpm, 0, 500.0f);
      histAdd(trip1.torqueHist, 10, st.torque, 0, 40.0f);
      histAdd(trip2.consHist, 10, st.consL100, 0, 2.0f);
      histAdd(trip2.pedalHist, 8, st.throttle, 0, 12.5f);
      histAdd(trip2.rpmHist, 16, st.rpm, 0, 500.0f);
      histAdd(trip2.torqueHist, 10, st.torque, 0, 40.0f);
    }

    // Oil level sensor: slowly moves around, calculation becomes valid after 50 km.
    st.oilLevelMm = 42.0f + noisef(simT_ * 0.08f, 11) * 2.5f;
    if (!oilCalcValid && odometerKm - oilCalcOdo > 50.0f) oilCalcValid = true;

    // PDC simulation.
    if (st.pdcActive) {
      if (st.speed < 10) {
        float base = 35.0f + (sinf(simT_ * 0.4f) + 1.0f) * 30.0f;
        for (uint8_t i = 0; i < 4; i++) {
          st.pdcFront[i] = (uint8_t)clampf(base + i * 12 + noisef(simT_ + i, 3) * 8, 12, 180);
          st.pdcRear[i] = (uint8_t)clampf(base + 40 + i * 10 + noisef(simT_ + i, 5) * 8, 12, 180);
        }
      } else {
        for (uint8_t i = 0; i < 4; i++) st.pdcFront[i] = st.pdcRear[i] = 200;
      }
    }

    // Suspension animation.
    if (st.suspensionChanging) {
      suspT_ += dt;
      if (suspT_ > 2.5f) {
        st.suspensionChanging = false;
        st.suspensionCompressor = false;
      } else {
        st.suspensionCompressor = true;
      }
    }

    // Navigation.
    if (st.naviActive) {
      naviDistF_ -= st.speed * dt / 3.6f;
      if (naviDistF_ < 20) {
        naviDistF_ += 300 + (simT_ * 37);
        st.naviTurn = (st.naviTurn + 1) % 4;
        static const char *streets[] = {"Karl-Liebknecht-Str.", "Unter den Linden",
                                        "Friedrichstr.", "Potsdamer Platz",
                                        "Leipziger Str.", "Alexanderplatz"};
        snprintf(st.naviStreet, sizeof(st.naviStreet), "%s",
                 streets[(int)(simT_ / 7) % 6]);
      }
      st.naviDistM = (uint16_t)clampf(naviDistF_, 0, 9999);
      st.naviRemainM = (uint16_t)clampf(naviDistF_ + 1200 + 600 * sinf(simT_ * 0.01f), 0, 9999);
      st.naviEtaMin = (uint8_t)clampf(st.naviRemainM / 450.0f + 2, 1, 99);
    }

    // Cruise indicator.
    if (st.cruiseActive) st.cruiseEngaged = fabsf(st.speed - st.cruiseSetSpeed) < 3;

    // Tire pressure / temperature.
    for (uint8_t i = 0; i < 4; i++) {
      st.tirePressure[i] += (2.45f + (i % 2 ? 0.0f : 0.05f) - st.tirePressure[i]) * dt * 0.02f;
      st.tireTemp[i] = st.ambient + 8.0f + st.speed * 0.05f;
    }

    // Extra miniCAN values.
    st.ext.boostDes = st.boost + 0.08f;
    st.ext.wastegate = clampf(30 + st.throttle * 0.6f + noisef(simT_, 2) * 3, 0, 100);
    st.ext.egt = 280 + st.throttle * 4.5f + st.rpm * 0.06f;
    st.ext.egtModel = st.ext.egt - 12;
    st.ext.afr = st.throttle > 60 ? 12.3f : 14.6f + noisef(simT_, 3) * 0.1f;
    st.ext.afrDes = st.throttle > 60 ? 12.0f : 14.7f;
    st.ext.maf = 2.5f + st.throttle * 0.9f;
    st.ext.retard = clampf(st.boost * 3 + noisef(simT_, 4), 0, 12);
    st.ext.ignition = 8 + st.rpm / 500.0f;
    st.ext.powerKw = st.torque * st.rpm / 9549.0f;
  } else {
    st.speed = approach(st.speed, 0, 25, dt);
    st.rpm = 0;
    st.engineOn = false;
    st.throttle = 0;
    st.boost = approach(st.boost, -0.5f, 1.5f, dt);
    st.battery = 12.2f + noisef(simT_, 7) * 0.03f;
    st.coolant = approach(st.coolant, st.ambient, 0.05f, dt);
    st.oilTemp = approach(st.oilTemp, st.ambient, 0.03f, dt);
    st.consL100 = 0;
    st.fuelFlowLph = 0;
    st.rangeKm = st.consL100 > 1 ? st.fuelL / st.consL100 * 100.0f : 0;
    // Automatic Trip1 reset after one hour parked with ignition off.
    if (offStartMs_ && nowMs - offStartMs_ > 3600000UL) {
      resetTrip(0);
      offStartMs_ = 0;
    }
  }
}
