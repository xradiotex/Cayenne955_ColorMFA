// Mock CAN/vehicle data source for Cayenne955_ColorMFA (ver 1.0.0).
// The real CAN driver (500 kbit/s, GPIO17/18) will replace update() later.
#pragma once

#include <stdint.h>
#include <stddef.h>
#include "../app/settings.h"

struct DoorState {
  bool fl, fr, rl, rr, hood, trunk;
  bool any() const { return fl || fr || rl || rr || hood || trunk; }
  bool anyDoor() const { return fl || fr || rl || rr; }
  uint8_t mask() const {
    return (uint8_t)((fl ? 1 : 0) | (fr ? 2 : 0) | (rl ? 4 : 0) | (rr ? 8 : 0) |
                     (hood ? 16 : 0) | (trunk ? 32 : 0));
  }
};

struct ExtEngine {
  float boostDes, wastegate, egt, egtModel, afr, afrDes, maf, retard, powerKw, ignition;
};

struct VehicleState {
  bool ignition, engineOn;
  float rpm;              // rpm
  float speed;            // km/h (true vehicle speed)
  float coolant;          // C
  float oilTemp;          // C
  float intake;           // C
  float ambient;          // C
  float boost;            // bar (relative)
  float battery;          // V raw
  float throttle;         // %
  float torque;           // Nm
  float steering;         // deg
  float lateralG, longG;
  float oilLevelMm;       // raw oil sensor, mm
  float fuelL;
  float fuelCapacity;
  float fuelFlowLph;      // raw L/h
  float consL100;         // raw L/100km (0 if stationary)
  float rangeKm;
  bool clutch, brake, handbrake;
  bool gearboxAuto;
  uint8_t autoLever;      // 0 P, 1 R, 2 N, 3 D, 4 S
  uint8_t actualGear;     // 0 N, 1..6
  bool lowRange, lowRangeFault;
  bool cruiseActive, cruiseEngaged;
  uint8_t cruiseSetSpeed; // true km/h
  DoorState doors;
  bool seatbelt;
  bool pdcActive;
  uint8_t pdcFront[4], pdcRear[4];  // cm
  bool suspensionChanging, suspensionCompressor;
  uint8_t suspensionLevel; // 0 LOW2,1 LOW1,2 NORMAL,3 HIGH1,4 HIGH2
  uint8_t suspensionAxle;  // 0 front, 1 rear
  bool naviActive;
  char naviStreet[48];
  uint16_t naviDistM;
  uint16_t naviRemainM;
  uint8_t naviEtaMin;
  uint8_t naviTurn;       // 0 straight, 1 left, 2 right, 3 u-turn
  bool tpmsEnabled;
  float tirePressure[4];  // bar
  float tireTemp[4];      // C
  // Extra PQ broadcast signals (VW PQ / Touareg 7L / Cayenne 955 DBC).
  bool heatedFrontWindow, heatedRearWindow, auxHeaterRequest, acOn;
  uint8_t blowerPct;
  bool allradFault, allradWarn, allradLocked;
  float allradClutchPct;
  bool autoHold, epb;
  float steeringAssistPct, steeringAssistTemp;
  uint8_t targetGear;
  bool launchControl;
  ExtEngine ext;
  bool radioOn;
  char radioLeft[12];
  char radioRight[16];
  uint32_t clockSec;
  uint32_t uptimeMs;
};

struct TripData {
  double distanceKm;
  double fuelL, fuelMovingL, fuelIdleL;
  uint32_t timeTotalS, timeMovingS, timeIdleS;
  uint32_t engineSec;
  float timeTotalF, timeMovingF, timeIdleF, engineF;
  float maxSpeed, maxRpm, maxCoolant, maxCoolantDash, maxIntake, maxOil, maxBoost, maxTorque;
  uint16_t consHist[10];   // 0..20 L/100 step 2
  uint16_t pedalHist[8];   // 0..100 step 12.5
  uint16_t rpmHist[16];    // 0..8000 step 500
  uint16_t torqueHist[10]; // 0..400 step 40
  float avgSpeed() const { return timeMovingS ? (float)(distanceKm / (timeMovingS / 3600.0)) : 0; }
  float avgCons() const { return distanceKm > 0.2 ? (float)(fuelL / distanceKm * 100.0) : 0; }
};

enum Scenario : uint8_t {
  SC_CITY = 0,
  SC_STANDSTILL,
  SC_LAUNCH,
  SC_ACCEL,
  SC_TORQUE,
  SC_COUNT
};

struct Fault {
  uint8_t ecu;
  char code[12];
  char desc[112];
};

struct GroupField {
  char label[36];
  char unit[12];
  float value;
  bool numeric;
  char text[20];
};

struct EcuInfo {
  const char *name;
  const char *part;
  const char *sw;
  const char *hw;
  const char *coding;
  const char *wsc;
  const char *protocol;
};

class Vehicle {
 public:
  VehicleState st;
  TripData trip1, trip2;
  float odometerKm;
  bool oilCalcValid;
  float oilCalcOdo;

  void begin();
  void update(uint32_t nowMs);
  void resetTrip(uint8_t which);
  void saveTrips();

  // Scenario / debug controls
  Scenario scenario() const { return sc_; }
  void setScenario(Scenario s);
  void setIgnition(bool on);
  void toggleIgnition() { setIgnition(!st.ignition); }
  void setDoor(uint8_t idx, bool open);
  void toggleDoor(uint8_t idx);
  void closeAllDoors();
  void setPdc(bool on);
  void suspensionCycle();
  void setNavi(bool on);
  void setCruise(bool on, bool engaged, uint8_t speedKmh);
  void setAutoGearbox(bool autoGb);
  void toggleLowRange();
  void setTpms(bool on);

  // Diagnostics
  static uint8_t ecuCount();
  static const char *ecuName(uint8_t ecu);
  static const EcuInfo &ecuInfo(uint8_t ecu);
  static uint8_t groupList(uint8_t ecu, uint8_t *out, uint8_t maxOut);
  bool getGroupField(uint8_t ecu, uint8_t group, uint8_t field, GroupField &out) const;
  bool getObdValue(const ObdParamCfg &cfg, float &value, char *unit, size_t unitN) const;
  static const char *obdTextName(uint8_t idx);
  static uint8_t obdTextCount();
  static const char *obdIconName(uint8_t idx);
  static uint8_t obdIconCount();

  uint8_t faultCount() const { return faultCount_; }
  const Fault *faultAt(uint8_t i) const { return i < faultCount_ ? &faults_[i] : nullptr; }
  uint8_t countFaultsForEcu(uint8_t ecu) const;
  void clearFaultsForEcu(uint8_t ecu);

  float lastDistDelta() const { return lastDistKm_; }
  float lastHoursDelta() const { return lastHours_; }

  // Last five completed trips (used by the БК2 statistics pages).
  float lastTripsCons[5];
  uint8_t lastTripsCount;

 private:
  void resetTripData(TripData &t);
  void updateTrip(TripData &t, float dt, bool moving, float fuelFlow, bool countMax);
  void updateCan(float dt, uint32_t nowMs);
  void runCity(float dt);
  void runLaunch(float dt);
  void runAccel(float dt);
  void runTorque(float dt);
  void finishScript();
  void applyDerived(float dt, bool fuelCut);
  void setEngineLoad(float rpm, float throttle, float boostTarget, float speed);

  uint32_t lastMs_ = 0;
  uint32_t clockMs_ = 0;
  uint32_t offStartMs_ = 0;
  float simT_ = 0;
  float scenT_ = 0;
  Scenario sc_ = SC_CITY;
  float suspT_ = 0;
  bool suspGoingUp_ = true;
  float speedPrev_ = 0;
  float mafSmooth_ = 0;
  float fuelFlow_ = 0;
  float cityPhaseOffset_ = 0;
  float naviDistF_ = 400;
  Fault faults_[16];
  uint8_t faultCount_ = 0;
  float lastDistKm_ = 0;
  float lastHours_ = 0;
  void addDefaultFaults();
};

extern Vehicle g_veh;
