#include "BenchFeatures.h"
#include "BenchLogic.h"
#include "BenchProtocol.h"
#include "BenchDriving.h"
#include "BenchShow.h"
#include <cerrno>
#include "../Libs/ArduinoJson/ArduinoJson.h"
#include "mongoose/mongoose_glue.h"
#include <Preferences.h>
#include <ArduinoOTA.h>
#include <esp_app_desc.h>
#include <esp_ota_ops.h>
#include <esp_rom_sys.h>

// Runs before normal C++ constructors and before the Arduino rollback check.
// ROM console only: no heap, NVS, Serial or peripheral initialization here.
__attribute__((constructor(101))) static void traceBootEntry() {
  esp_rom_printf("CC early init\n");
}

#include <mdns.h>
#include <WiFi.h>
#include <atomic>
#include <cstdio>
#include <esp_system.h>
#include <esp_task_wdt.h>
#include "../Libs/WiFiManager/WiFiManager.h"
#include <cmath>
#include <cstdlib>
#include <cstring>

extern "C" void mongoose_add_custom_handler(const char*, mg_event_handler_t, int, int);

namespace {
constexpr unsigned long telemetryTimeout = 2000;
constexpr unsigned long extraTimeout = 1000;
constexpr unsigned long fadeDuration = 2500;
constexpr unsigned long sampleInterval = 100;
constexpr size_t sampleCapacity = 100;

// ---------------------------------------------------------------------------
// Lamp catalogue
// ---------------------------------------------------------------------------
struct DisplayLamp {
  const char* name;
  bool GameState::*member;
};

constexpr DisplayLamp displayLamps[] = {
  {"小灯", &GameState::mainLights}, {"远光", &GameState::highBeam},
  {"前雾灯", &GameState::frontFogLight}, {"后雾灯", &GameState::rearFogLight},
  {"左转向", &GameState::leftTurningIndicator}, {"右转向", &GameState::rightTurningIndicator},
  {"手刹", &GameState::handbrake}, {"DSC", &GameState::offroadLight},
  {"开门提示", &GameState::doorOpen},
};

// `verified` marks entries that were individually confirmed on 9291408-01.
// Candidates must stay behind an explicit switch.
struct WarningLamp {
  const char* name;
  uint8_t checkControlId;
  const char* observed;
  const char* note;
  bool verified;
};

constexpr WarningLamp warningLamps[] = {
  {"发动机故障", 34, "独立指示灯亮", nullptr, true},
  {"制动稳定系统／ABS", 236, "指示灯和液晶都响应", nullptr, true},
  {"综合制动／ABS", 207, "没反应", nullptr, false},
  {"制动液警告", 74, "指示灯和液晶都响应", nullptr, true},
  {"机油压力", 212, "只有液晶提示", nullptr, true},
  {"电瓶充电", 213, "只有液晶提示", nullptr, true},
  {"水温警告", 39, "只有液晶提示", nullptr, true},
  {"胎压", 63, "只有液晶提示", nullptr, true},
  {"安全带", 46, "没反应", nullptr, false},
  {"气囊／约束系统", 97, "指示灯和液晶都响应", nullptr, true},
  {"驾驶员气囊", 108, "指示灯和液晶都响应", nullptr, true},
  {"DSC OFF", 36, "指示灯和液晶都响应", nullptr, true},
  {"巡航警告", 26, "没反应", nullptr, false},
  {"预热", 25, "只有液晶提示", nullptr, true},
  {"制动警告（CC 24）", 24, "指示灯和液晶都响应", nullptr, true},
  {"发动机警告（CC 30）", 30, "没反应", nullptr, false},
  {"DSC 故障（CC 35）", 35, "指示灯和液晶都响应", "液晶显示 DSC 故障，DSC 介入指示灯亮", true},
  {"红色驻车（CC 48）", 48, "指示灯和液晶都响应", nullptr, true},
  {"Auto Hold 警告（CC 53）", 53, "只有液晶提示", nullptr, true},
  {"Auto Hold（CC 57）", 57, "独立指示灯亮", nullptr, true},
  {"Auto Hold／绿色驻车（CC 58）", 58, "独立指示灯亮", nullptr, true},
  {"车距警告（CC 69）", 69, "只有液晶提示", nullptr, true},
  {"转向系统（CC 70）", 70, "指示灯和液晶都响应", nullptr, true},
  {"制动片（CC 72）", 72, "没反应", nullptr, false},
  {"ACC 关闭（CC 85）", 85, "只有液晶提示", nullptr, true},
  {"系安全带（CC 91）", 91, "只有液晶提示", nullptr, true},
  {"胎压紧急警告（CC 139）", 139, "只有液晶提示", nullptr, true},
  {"ACC 故障（CC 176）", 176, "只有液晶提示", nullptr, true},
  {"牵引力控制（CC 184）", 184, "只有液晶提示", nullptr, true},
  {"驻车制动故障（CC 210）", 210, "指示灯和液晶都响应", nullptr, true},
  // Candidates from the F3x 6WA frame map. Exposed as lamp-test entries and as
  // manual switches only; nothing drives them automatically until the target
  // cluster is confirmed to render a hood/boot graphic.
  {"引擎盖（CC 18）", 18, "未验证", "未在 9291408-01 上逐项验证", false},
  {"后备箱（CC 19）", 19, "未验证", "未在 9291408-01 上逐项验证", false},
  {"右前门（CC 14）", 14, "未验证", "待台架确认", false},
  {"左后门（CC 16）", 16, "未验证", "待台架确认", false},
  {"右后门（CC 17）", 17, "未验证", "待台架确认", false},
  {"右前轮（CC 143）", 143, "未验证", "待台架确认", false},
  {"左后轮（CC 141）", 141, "未验证", "待台架确认", false},
  {"右后轮（CC 140）", 140, "未验证", "待台架确认", false},
  {"全局胎压（CC 142）", 142, "未验证", "待台架确认", false},
};

constexpr size_t displayLampCount = sizeof(displayLamps) / sizeof(displayLamps[0]);
constexpr size_t bootWarningLampCount = 30;
constexpr size_t warningLampCount = sizeof(warningLamps) / sizeof(warningLamps[0]);
constexpr int lampCount = displayLampCount + warningLampCount;
constexpr int autoStartStopTest = lampCount;
constexpr int cruiseLampId = autoStartStopTest + 1;
constexpr unsigned long lampTestDuration = 12000;
constexpr unsigned long treeStep = 210;
// Performance groups exclude LCD-only, unknown and unresponsive entries.
constexpr uint8_t treeWarnings[] = {34, 236, 74, 97, 108, 36, 24, 35, 48, 57, 58, 70, 210};
constexpr size_t treeWarningCount = sizeof(treeWarnings) / sizeof(treeWarnings[0]);
constexpr unsigned long treeDuration = 14000;
constexpr uint8_t gearboxWarningIds[] = {170, 171, 172, 173, 179};
constexpr unsigned int gearboxClearFrames = sizeof(gearboxWarningIds) * 2;
static_assert(warningLampCount <= bench::lampBitmapBits,
              "the 64-bit lamp bitmaps hold at most 64 warning lamps");
static_assert(displayLampCount + warningLampCount < 63, "lamp ids must leave room for cruise/start-stop");

// Check Control ids that the bench clears once during the startup silent window.
constexpr uint8_t quietBrakeIds[] = {184, 215, 236, 237, 42};

// ---------------------------------------------------------------------------
// Persisted settings
// ---------------------------------------------------------------------------
struct Settings {
  int speedMax = 260;
  int rpmMax = 7900;
  int oilMax = 170;
  int speedGain = 99;
  int rpmGain = 96;
  int oilOffset = 0;
  int fuelEmpty = 0;
  int fuelFull = 98;
  int shift = 0;
  int day = 100;
  int night = 28;
  int metric = 1;
  int bootSequence = 1;   // 0 off, 1 sweep only, 2 lamp check + sweep
  int dup2c4 = 0;         // 0 MPG frame only, 1 coolant frame only, 2 both (diagnostic)
  int btnPulse = 50;      // BC button press width, ms
  int gaugePeriod = 20;   // 0x1A1 / 0x0F3 / 0x3FD refresh period, ms
  int rpmEncoding = 2;    // 0 upstream, 1 experimental word, 2 experimental 12-bit + counter
  int edMode = 0;         // 0 off, 1 force (test), 2 follow OutGauge pedals
  int openingsGame = 0;   // bit0 hood, bit1 boot: allow the game to drive CC 18/19
  int tyreGlobal = 0;     // 1 = raise CC 142 when any tyre is deflated
  int autoHoldMode = 0;   // 0 off, 1 CC 57, 2 CC 58, 3 simulated from standstill
  // Retired clock/temperature fields occupy their original NVS positions.
  int retiredClockAndTemperature[5] = {};
  int startupQuiet = 0;   // clear bench-only brake messages until the engine settles
  int keepAlive = 0;      // bitmask of optional keep-alive frames
  int speedSmoothing = 0;
  int rpmSmoothing = 0;
  int tyreIndividual = 0;
};

// Previous layout, kept only for the one-time NVS migration.
struct LegacySettingsV2 {
  int speedMax, rpmMax, oilMax, speedGain, rpmGain, oilOffset;
  int fuelEmpty, fuelFull, shift, day, night, bootSweep, metric;
};
static_assert(sizeof(LegacySettingsV2) == sizeof(int) * 13, "legacy layout must stay 13 ints");

struct SettingField {
  const char* name;
  int Settings::*member;
  int minimum;
  int maximum;
};

constexpr SettingField fields[] = {
  {"speedMax", &Settings::speedMax, 40, 300}, {"rpmMax", &Settings::rpmMax, 1000, 10000},
  {"oilMax", &Settings::oilMax, 80, 200}, {"speedGain", &Settings::speedGain, 70, 130},
  {"rpmGain", &Settings::rpmGain, 70, 130}, {"oilOffset", &Settings::oilOffset, -30, 30},
  {"fuelEmpty", &Settings::fuelEmpty, 0, 30}, {"fuelFull", &Settings::fuelFull, 70, 100},
  {"shift", &Settings::shift, 0, 10000}, {"day", &Settings::day, 1, 100},
  {"night", &Settings::night, 1, 100}, {"metric", &Settings::metric, 0, 1},
  {"bootSequence", &Settings::bootSequence, 0, 2}, {"dup2c4", &Settings::dup2c4, 0, 2},
  {"btnPulse", &Settings::btnPulse, 30, 200}, {"gaugePeriod", &Settings::gaugePeriod, 10, 50},
  {"rpmEncoding", &Settings::rpmEncoding, 0, 2}, {"edMode", &Settings::edMode, 0, 2},
  {"openingsGame", &Settings::openingsGame, 0, 7}, {"tyreGlobal", &Settings::tyreGlobal, 0, 1},
  {"autoHoldMode", &Settings::autoHoldMode, 0, 3},
  {"startupQuiet", &Settings::startupQuiet, 0, 1}, {"keepAlive", &Settings::keepAlive, 0, 63},
  {"speedSmoothing", &Settings::speedSmoothing, 0, 2}, {"rpmSmoothing", &Settings::rpmSmoothing, 0, 2},
  {"tyreIndividual", &Settings::tyreIndividual, 0, 1},
};

// ---------------------------------------------------------------------------
// Telemetry snapshots
// ---------------------------------------------------------------------------
struct Telemetry {
  float speedExact = 0;   // km/h, unrounded: the needle must not be fed integers
  float rpmExact = 0;
  int speed = 0;
  int rpm = 0;
  int coolant = 100;
  int oil = 80;
  int fuel = 100;
  int throttle = 0;       // 0..100, official OutGauge pedal fields
  int brake = 0;
  int clutch = 0;
  GearState gear = GearState_Auto_P;
  uint32_t lights = 0;
};

using ExtendedTelemetry = cce::Packet;
cce::StreamGuard streamGuard;
bench::Options options;
bench::Lighting lighting;
bench::DriveMode drive;
bench::Wake wake;
Telemetry shownGame;
unsigned long shownExtraStamp = 0, lastTxAt = 0;
int lastTxResult = -1, shiftTarget = 0;
uint8_t shownDriveMode = 2, shownBrightness = 100;
const char* owner = "idle";
const char* driveSource = "default";
const char* ignitionState = "idle";
bool originalManual = false;
struct ManualValues {
  int speed = 0, rpm = 0, oil = 80, fuel = 100;
  GearState gear = GearState_Auto_P;
  uint8_t gearNumber = 0, driveMode = 2;
  void capture(const GameState& game) {
    *this = {game.speed, game.rpm, game.oilTemperature, game.fuelQuantity,
             game.gear, game.gearNumber, game.driveMode};
  }
} lastManual;
// Partial overrides are RAM-only. Keep the input snapshot and game lamps intact.
enum MixField : uint8_t { MixSpeed=1, MixRpm=2, MixOil=4, MixFuel=8, MixGear=16, MixDrive=32 };
uint8_t mixMask = 0, appliedMix = 0;
bool shownAbs = false, shownIgnition = true;

bool has(const ExtendedTelemetry& data, cce::Valid bit) { return (data.valid & bit) != 0; }

enum class Mode { Idle, Sweep, Tree, Calibrate, Replay, Drive, Music, SelfTest, Show };
benchshow::Session show;
benchshow::Sweep sweep;
uint8_t showAccent = 0;

Settings settings;
GameState* current = nullptr;
MCP_CAN* controller = nullptr;

portMUX_TYPE telemetryLock = portMUX_INITIALIZER_UNLOCKED;
Telemetry latest;
ExtendedTelemetry latestExtra;
ExtendedTelemetry shownExtra;
cce::Kind lastKind = cce::Kind::None;
unsigned long lastExtraPacket = 0;
bool extraOnline = false;

uint32_t blockedFrames = 0;

int musicLeft = 0;
int musicRight = 0;
unsigned long lastPacket = 0;
uint32_t packetGeneration = 0;
uint32_t consumedGeneration = 0;
unsigned long previousPacket = 0;
bool everReceived = false;
bool manualOverride = false;
bool manualLocked = false;
bool refreshLiveState = false;
bool staleResetDone = false;
// The bench page's ignition self test is an explicit demo, so it survives an
// idling engine and manual control; only motion stops it. The boot sequence
// keeps the stricter guard.
bool selfTestManual = false;
const char* actionError = nullptr;
Telemetry history[sampleCapacity];
size_t head = 0;
size_t count = 0;
size_t replayStart = 0;
size_t replayCount = 0;
unsigned long lastSample = 0;
unsigned long lastCanSample = 0;
unsigned long started = 0;
unsigned long lastMetricFrame = 0;
unsigned int metricFramesRemaining = 0;
bool metricSent = false;
bool quietTurn = false;
uint8_t turnTrial = 0;
unsigned long turnTrialStarted = 0;
uint8_t shownTurnRequest = 0;
uint8_t shownTurnOutput = 0;
constexpr unsigned long turnTrialDuration = 8000;
constexpr uint8_t metricUnit = 89;
uint8_t unitsTrial = metricUnit;
constexpr uint8_t chineseLanguage = 11;
uint8_t savedLanguage = chineseLanguage;
uint8_t unitsLanguage = chineseLanguage;
unsigned long cruiseTestAt = 0;
bool bootSequenceActive = false;
bool bootSequenceDone = false;
unsigned long canReadySince = 0;
unsigned long lastCanAck = 0;
unsigned int drivetrainClears = 0;
unsigned long lastDrivetrainClear = 0;
bool gearboxWakeHandled = false;
bool nightActive = false;
unsigned int treeOffset = 0;
unsigned int treeStride = 1;
unsigned int treeWarningStage = UINT_MAX;
uint64_t treeWarningPattern = 0;
Mode mode = Mode::Idle;
int peakSpeed = 0;
int peakRpm = 0;
int peakOil = 0;
int txErrors = 0;
int rxErrors = 0;
int errorFlags = 0;
int shownSpeed = 0;
int shownRpm = 0;
int shownOil = 0;
int shownFuel = 100;
GearState shownGear = GearState_Auto_P;
uint8_t shownGearNumber = 0;
uint8_t fuelFrame[6] = {};
size_t fuelFrameLength = 0;
bool fuelFrameSent = false;
uint16_t fuelRawSent = 0;
uint16_t fuelRightSent = 0;
uint8_t kombiFuel[3] = {};
unsigned long kombiFuelStamp = 0;
bool shiftCue = false;
uint32_t steeringCommands = 0;
uint64_t lampOverrides = 0;
uint64_t lampStates = 0;
uint64_t shownLampStates = 0;
uint64_t requestedWarnings = 0;
uint64_t warningOverrides = 0;
uint64_t automaticWarnings = 0;
uint64_t pendingWarnings = bench::lowBits(bootWarningLampCount);
uint64_t sentWarningStates = 0;
size_t warningCursor = 0;
unsigned long lastWarningFrame = 0;
int activeLampTest = -1;
unsigned long lampTestStarted = 0;
unsigned long lastStartStopFrame = 0;
unsigned int startStopClearAttempts = 0;

bench::ButtonPulse buttonPulse;
bench::CoastDetector coastDetector;
bench::StartupQuiet startupQuiet;

bool edActive = false;
bool edAuto = false;
unsigned long edProbeUntil = 0;
float fineSpeed = 0;
float fineRpm = 0;
bool fineValid = false;
bool engineStable = false;
unsigned long engineStableSince = 0;
unsigned long lastKeepAliveFrame[8] = {};
uint8_t autoHoldAction = 0;

constexpr uint64_t warningMask(uint8_t code) {
  for (size_t i = 0; i < warningLampCount; ++i) {
    if (warningLamps[i].checkControlId == code) return bench::bit64(i);
  }
  return 0;
}

struct LampSource {
  const char* name;
  int8_t target;
};

constexpr int warningTarget(uint8_t code) {
  for (size_t i = 0; i < warningLampCount; ++i) {
    if (warningLamps[i].checkControlId == code) return displayLampCount + i;
  }
  return -1;
}

constexpr LampSource lampSources[] = {
  {"游戏小灯", 0}, {"游戏远光", 1}, {"游戏前雾灯", 2}, {"游戏后雾灯", 3},
  {"游戏左转", 4}, {"游戏右转", 5}, {"游戏手刹", 6}, {"游戏 DSC／牵引力控制", 7},
  {"驾驶员车门", 8}, {"机油压力", warningTarget(212)}, {"电瓶", warningTarget(213)},
  {"ABS 仪表信号（OutGauge）", -1}, {"ABS 制动介入（扩展模组）", -1},
  {"发动机故障", warningTarget(34)}, {"Auto Hold", warningTarget(57)}, {"巡航启用", cruiseLampId},
  {"换挡提示", -1},
};
constexpr size_t sourceCount = sizeof(lampSources) / sizeof(lampSources[0]);
constexpr size_t dscSource = 7;
constexpr uint8_t dscOffMode = 6;
constexpr unsigned long dscBlinkHalfPeriod = 300;
constexpr unsigned long dscInterventionGap = 180;
constexpr size_t thresholdLimit = 12;
constexpr uint8_t thresholdRpm = 1;
constexpr uint8_t thresholdBlink = 2;
constexpr int defaultBlinkPeriod = 1500;
constexpr int minBlinkPeriod = 500;
constexpr int maxBlinkPeriod = 5000;
constexpr int blinkPeriodStep = 100;

struct Threshold {
  uint16_t value;
  int8_t target;
  uint8_t flags;
};

struct LampConfig {
  int8_t targets[sourceCount];
  uint8_t count = 0;
  Threshold rules[thresholdLimit] = {};
};

LampConfig lampConfig;
bool thresholdActive[thresholdLimit] = {};
unsigned long thresholdStarted[thresholdLimit] = {};
bool cruiseCue = false;
bool cruiseOverridden = false;
bool manualCruise = false;
bool shownCruiseLamp = false;
bool shownEd = false;

struct FuelCalibration {
  uint16_t empty = 9500;
  uint16_t half = 4500;
  uint16_t full = 1500;
};

FuelCalibration fuelCalibration;
FuelCalibration rightFuelCalibration;
uint8_t normalFuelFormat = 1;
constexpr int maxFuelRaw = 12000;
bool otaStarted = false;
bool otaConfigChecked = false;
WiFiManager wifiManager;
std::atomic<unsigned> wifiDisconnectReason{0};
IPAddress lastWifiAddress;
bool wifiMdnsStarted = false;
unsigned long lastMdnsAttempt = 0;
constexpr unsigned long mdnsRetryInterval = 5000;
constexpr unsigned long mdnsInitialDelay = 1000;
unsigned long lastWifiRetry = 0;
unsigned wifiRetries = 0;
bool wifiCredentialsSaved = false;
bool watchdogEnabled = false;
struct WifiAddressProfile {
  char ssid[33];
  uint32_t address;
  uint32_t gateway;
  uint32_t subnet;
};
WifiAddressProfile wifiAddressProfile{};

bool validFuel(const FuelCalibration& curve) {
  return curve.empty <= maxFuelRaw && curve.half <= maxFuelRaw && curve.full <= maxFuelRaw &&
      ((curve.empty > curve.half && curve.half > curve.full) ||
       (curve.empty < curve.half && curve.half < curve.full));
}

unsigned int blinkPeriod(const Threshold& rule) {
  const unsigned int stored = rule.flags >> 2;
  return stored ? stored * blinkPeriodStep : defaultBlinkPeriod;
}

bool validLamps(const LampConfig& config) {
  if (config.count > thresholdLimit) return false;
  for (int target : config.targets) {
    if (target < -1 || target == autoStartStopTest || target > cruiseLampId) return false;
  }
  for (size_t i = 0; i < config.count; ++i) {
    const auto& rule = config.rules[i];
    if (blinkPeriod(rule) < minBlinkPeriod || blinkPeriod(rule) > maxBlinkPeriod || rule.value < 1 ||
        rule.value > ((rule.flags & thresholdRpm) ? 10000 : 300) ||
        rule.target < 0 || rule.target == autoStartStopTest || rule.target > cruiseLampId) return false;
  }
  return true;
}

bool saveBenchValue(const char* key, const void* value, size_t bytes) {
  Preferences prefs;
  if (!prefs.begin("cc-bench", false)) return false;
  const bool saved = prefs.putBytes(key, value, bytes) == bytes;
  prefs.end();
  return saved;
}

bool validOtaHash(const char* hash) {
  return hash && std::strlen(hash) == 64 && std::strspn(hash, "0123456789abcdef") == 64;
}

// Every frame the extension originates goes through here. An 11-bit frame whose
// id does not fit is refused instead of being silently truncated by the MCP2515
// driver (0xB68 would otherwise reach the bus as 0x368).
byte sendFrame(unsigned long id, bool extended, uint8_t length, const uint8_t* data) {
  if (controller == nullptr) return CAN_FAIL;
  if (data == nullptr || length > 8 || id > (extended ? 0x1FFFFFFF : 0x7FF)) {
    ++blockedFrames;
    return CAN_FAIL;
  }
  return controller->sendMsgBuf(id, extended ? 1 : 0, length, const_cast<uint8_t*>(data));
}

bool sendCheckControl(uint8_t id, bool on) {
  uint8_t frame[] = {0x40, id, 0, static_cast<uint8_t>(on ? 0x29 : 0x28), 0xFF, 0xFF, 0xFF, 0xFF};
  return sendFrame(0x5C0, false, sizeof(frame), frame) == CAN_OK;
}

void lightTarget(GameState& output, uint64_t& warnings, int target) {
  if (target < 0) return;
  if (target == cruiseLampId) output.cruiseCandidate = true;
  else if (target < static_cast<int>(displayLampCount)) output.*(displayLamps[target].member) = true;
  else warnings |= bench::bit64(target - displayLampCount);
}

void applyExtended(GameState& output, const ExtendedTelemetry& data) {
  if (has(data, cce::ValidFlags)) {
    output.mainLights = output.highBeam || (data.flags & cce::FlagLowBeam);
    output.frontFogLight = data.flags & cce::FlagFrontFog;
    output.rearFogLight = data.flags & cce::FlagRearFog;
    // OutGauge DL_TC combines active and disabled. Fresh extension flags
    // describe intervention only. Never OR a steady dashboard lamp into them.
    output.offroadLight = (data.flags & (cce::FlagStability | cce::FlagTraction)) != 0;
    if (data.flags & cce::FlagStalkAvailable) {
      output.leftTurningIndicator = data.flags & (cce::FlagLeftStalk | cce::FlagHazards);
      output.rightTurningIndicator = data.flags & (cce::FlagRightStalk | cce::FlagHazards);
    } else if (data.flags & cce::FlagHazards) {
      output.leftTurningIndicator = output.rightTurningIndicator = true;
    }
  }
  if (has(data, cce::ValidDoors)) output.doorOpen = data.openings & cce::openingDoorFrontLeft;
  output.gearNumber = 0;
  if (has(data, cce::ValidGear)) {
    switch (data.gear) {
      case 'P': output.gear = GearState_Auto_P; break;
      case 'R': output.gear = GearState_Auto_R; break;
      case 'N': output.gear = GearState_Auto_N; break;
      case 'D': output.gear = GearState_Auto_D; break;
      case 'S': output.gear = GearState_Auto_S; break;
      case 'M':
        output.gear = data.gearNumber >= 1 && data.gearNumber <= 9
                    ? static_cast<GearState>(data.gearNumber) : GearState_Blank;
        break;
      default: break;
    }
  }
  if (has(data, cce::ValidGear) && ((output.gear == GearState_Auto_D && data.gear == 'D') ||
      (output.gear == GearState_Auto_S && data.gear == 'S'))) output.gearNumber = data.gearNumber;
}

void updateWarningLamps(unsigned long now, uint64_t automatic, bool demo = false) {
  static uint64_t previous = 0;
  automaticWarnings = automatic;
  const uint64_t effective = demo ? automatic : (automatic & ~warningOverrides) | requestedWarnings;
  pendingWarnings |= previous ^ effective;
  previous = effective;
  const uint64_t changed = sentWarningStates ^ effective;
  if (!(effective | pendingWarnings | changed) || now - lastWarningFrame < (changed ? 20 : 50)) return;
  lastWarningFrame = now;
  const uint64_t clearing = sentWarningStates & ~effective;
  const uint64_t candidates = clearing ? clearing : changed ? changed : pendingWarnings ? pendingWarnings : effective;
  for (size_t offset = 0; offset < warningLampCount; ++offset) {
    const size_t index = (warningCursor + offset) % warningLampCount;
    const uint64_t bit = bench::bit64(index);
    if (!(candidates & bit)) continue;
    const bool delivered = sendCheckControl(warningLamps[index].checkControlId, (effective & bit) != 0);
    if (delivered) {
      pendingWarnings &= ~bit;
      sentWarningStates = (sentWarningStates & ~bit) | (effective & bit);
    }
    warningCursor = (index + 1) % warningLampCount;
    return;
  }
}

// Keep explicitly set lamps outside the temporary, isolated single-light test.
struct LampOverrideSnapshot {
  uint64_t mask = 0, states = 0, warnings = 0, requests = 0;
  bool cruiseOverride = false, cruise = false;
} beforeLampTest;

void restoreLamps() {
  if (activeLampTest == autoStartStopTest) startStopClearAttempts = 5;
  activeLampTest = -1;
  lampOverrides = lampStates = 0;
  cruiseOverridden = manualCruise = false;
  pendingWarnings |= requestedWarnings;
  pendingWarnings |= warningOverrides & automaticWarnings;
  requestedWarnings = 0;
  warningOverrides = 0;
}

void endLampTest() {
  if (activeLampTest < 0) return;
  restoreLamps();
  lampOverrides = beforeLampTest.mask;
  lampStates = beforeLampTest.states;
  warningOverrides = beforeLampTest.warnings;
  requestedWarnings = beforeLampTest.requests;
  cruiseOverridden = beforeLampTest.cruiseOverride;
  manualCruise = beforeLampTest.cruise;
}

bool valid(const Settings& candidate) {
  if (candidate.gaugePeriod != 10 && candidate.gaugePeriod != 20 && candidate.gaugePeriod != 25 &&
      candidate.gaugePeriod != 33 && candidate.gaugePeriod != 40) return false;
  for (const auto& field : fields) {
    const int value = candidate.*(field.member);
    if (value < field.minimum || value > field.maximum) return false;
  }
  return candidate.shift <= candidate.rpmMax;
}

void applyLimits(GameState& game) {
  game.configuration.maximumSpeedValue = settings.speedMax;
  game.configuration.maximumRPMValue = settings.rpmMax;
  game.configuration.speedCorrectionFactor = settings.speedGain / 100.0f;
  game.configuration.rpmCorrectionFactor = settings.rpmGain / 100.0f;
}

void clearSignals(GameState& game);

void applyTelemetry(GameState& game, const Telemetry& data) {
  clearSignals(game);
  game.cruiseCandidate = false;
  game.speed = data.speed;
  game.rpm = data.rpm;
  game.coolantTemperature = data.coolant;
  game.oilTemperature = data.oil;
  game.fuelQuantity = data.fuel;
  game.gear = data.gear;
  game.gearNumber = 0;
  game.leftTurningIndicator = (data.lights & 0x20) != 0;
  game.rightTurningIndicator = (data.lights & 0x40) != 0;
  game.highBeam = (data.lights & 0x02) != 0;
  game.mainLights = game.highBeam;
  game.handbrake = (data.lights & 0x04) != 0;
  game.offroadLight = (data.lights & 0x10) != 0;
  game.batteryLight = (data.lights & 0x200) != 0;
  game.absLight = (data.lights & 0x400) != 0;
  game.ignition = true;
}

void clearSignals(GameState& game) {
  game.highBeam = game.mainLights = game.leftTurningIndicator = game.rightTurningIndicator = false;
  game.frontFogLight = game.rearFogLight = game.handbrake = game.doorOpen = false;
  game.offroadLight = game.absLight = game.batteryLight = false;
}

void start(Mode next, unsigned long now) {
  // Mode::SelfTest is set before this call when the bench button started it, so
  // only a move to another mode clears the manual flag.
  if (next != Mode::Show) show.end();
  if (next != Mode::Idle) edProbeUntil = 0;
  if (next != Mode::SelfTest) selfTestManual = false;
  mode = next;
  started = now;
  bootSequenceActive = false;
  if (mode == Mode::Replay) {
    replayCount = count;
    replayStart = (head + sampleCapacity - count) % sampleCapacity;
  } else if (mode == Mode::Tree) {
    treeOffset = static_cast<unsigned int>(random(8));
    treeStride = static_cast<unsigned int>(1 + 2 * random(4));
    treeWarningStage = UINT_MAX;
  }
}

const char* modeName() {
  switch (mode) {
    case Mode::Show: return "show";
    case Mode::Sweep: return "sweep";
    case Mode::Tree: return "tree";
    case Mode::Calibrate: return "calibrate";
    case Mode::Replay: return "replay";
    case Mode::Drive: return "drive";
    case Mode::Music: return "music";
    case Mode::SelfTest: return "selftest";
    default: return "idle";
  }
}

void renderDemo(GameState& output, unsigned long elapsed) {
  output.ignition = true;
  output.backlightBrightness = settings.day;
  clearSignals(output);
  output.speed = output.rpm = 0;
  output.gear = GearState_Auto_P;
  output.gearNumber = 0;
  output.oilTemperature = 80;
  output.cruiseCandidate = false;
  if (mode == Mode::Show) {
    showAccent = show.render(output, settings, started + elapsed);
  } else if (mode == Mode::Music) {
    output.speed = settings.speedMax * 85 * musicLeft / 10000;
    output.rpm = settings.rpmMax * 85 * musicRight / 10000;
  } else if (mode == Mode::Sweep) {
    sweep.render(output, settings, elapsed);
  } else if (mode == Mode::SelfTest) {
    // Lamp check and needle sweep share one timeline, so the whole sequence is
    // ~3.6 s instead of the 5.25 s a serial 25 x 210 ms rotation would need.
    const int permille = bench::selfTestSweepPermille(elapsed);
    output.speed = settings.speedMax * 9 * permille / 10000;
    output.rpm = settings.rpmMax * 9 * permille / 10000;
    output.oilTemperature = 60 + (settings.oilMax - 60) * 8 * permille / 10000;
    if (settings.bootSequence >= 2 || selfTestManual) {
      for (size_t i = 0; i < displayLampCount; ++i) output.*(displayLamps[i].member) = true;
    }
  } else if (mode == Mode::Tree) {
    const bool finale = elapsed >= treeDuration - 1200 && (elapsed / 90) % 2 == 0;
    const unsigned int stage = (treeOffset + (elapsed / 105) * treeStride) % 8;
    output.leftTurningIndicator = finale || stage == 0 || stage == 4;
    output.rightTurningIndicator = finale || stage == 1 || stage == 5;
    output.highBeam = finale || stage == 2 || stage == 5;
    output.mainLights = finale || stage == 1 || stage == 4;
    output.handbrake = finale || stage == 3 || stage == 6;
    output.rearFogLight = finale || stage == 2 || stage == 7;
    output.frontFogLight = finale || stage == 1 || stage == 6;
    output.offroadLight = finale || stage == 3 || stage == 5;
    output.doorOpen = false;  // CC 15 only changes the LCD.
    output.cruiseCandidate = options.cruiseLink && (finale || stage == 2 || stage == 6);
    output.backlightBrightness = (stage % 3 == 0 && !finale) ? settings.night : settings.day;
    const float envelope = min(1.0f, min(elapsed, treeDuration - elapsed) / 850.0f);
    const float beat = elapsed / 1000.0f;
    const auto wave = [](float phase) { return (1.0f - cosf(phase)) * 0.5f; };
    output.speed = static_cast<int>(settings.speedMax * 0.87f * envelope * wave(3.4f * beat));
    output.rpm = static_cast<int>(settings.rpmMax * 0.9f * envelope * wave(5.1f * beat + 1.1f));
    output.oilTemperature = 60 + static_cast<int>((settings.oilMax - 60) * envelope * wave(2.5f * beat + 2.1f));
    output.fuelQuantity = 50 + static_cast<int>(43 * envelope * sinf(2.9f * beat));
  } else if (mode == Mode::Calibrate) {
    const int point = static_cast<int>(elapsed / 4000) + 1;
    output.speed = min(40 * point, settings.speedMax);
    output.rpm = min(1500 * point, settings.rpmMax);
    output.oilTemperature = 60 + (settings.oilMax - 60) * point / 3;
    output.fuelQuantity = point * 25;
  } else if (mode == Mode::Replay) {
    applyTelemetry(output, history[(replayStart + elapsed / sampleInterval) % sampleCapacity]);
  } else if (mode == Mode::Drive) {
    const int t = static_cast<int>(elapsed);
    output.oilTemperature = 88;
    if (t < 1600) {
      output.rpm = min(t / 2, 800);
    } else if (t < 8000) {
      const int driveTime = t - 1600;
      output.speed = driveTime * 70 / 6400;
      output.rpm = 1300 + (driveTime % 2200) * 3100 / 2200;
      output.gear = static_cast<GearState>(1 + driveTime / 2200);
      output.leftTurningIndicator = driveTime < 2200 && (t / 350) % 2 == 0;
    } else {
      output.speed = 70 * (11200 - min(t, 11200)) / 3200;
      output.rpm = 800 + output.speed * 24;
      output.gear = output.speed ? GearState_Manual_2 : GearState_Auto_P;
      output.rightTurningIndicator = output.speed != 0 && (t / 350) % 2 == 0;
      output.handbrake = output.speed == 0;
    }
    if (t >= 12400) benchshow::shutdown(output, settings, elapsed);
  }
}

unsigned long duration() {
  switch (mode) {
    case Mode::Sweep: return sweep.duration;
    case Mode::Tree: return treeDuration;
    case Mode::Calibrate: return 12000;
    case Mode::Replay: return replayCount * sampleInterval;
    case Mode::Drive: return 14000;
    case Mode::Music: return 1600;
    case Mode::SelfTest: return bench::selfTestDuration;
    default: return 0;
  }
}

bool readInteger(const struct mg_str& body, const char* name, int minimum, int maximum, int& output) {
  char value[16];
  const int length = mg_http_get_var(&body, name, value, sizeof(value));
  if (length <= 0 || length >= static_cast<int>(sizeof(value))) return false;
  char* end = nullptr;
  errno = 0;
  const long number = std::strtol(value, &end, 10);
  if (errno == ERANGE || end != value + length || number < minimum || number > maximum) return false;
  output = static_cast<int>(number);
  return true;
}

bool saveOptions(const struct mg_str& body) {
  int follow, ignition, shift, cruise, faults, legacy;
  if (!readInteger(body, "followLights", 0, 1, follow) ||
      !readInteger(body, "ignitionLink", 0, 1, ignition) ||
      !readInteger(body, "autoShift", 0, 1, shift) ||
      !readInteger(body, "cruiseLink", 0, 1, cruise) ||
      !readInteger(body, "legacyWarnings", 0, 1, legacy) ||
      !readInteger(body, "faultMask", 0, 127, faults)) return false;
  const bench::Options candidate{uint8_t(follow), uint8_t(ignition), uint8_t(shift),
                                 uint8_t(cruise), uint8_t(faults), uint8_t(legacy)};
  if (!std::memcmp(&options, &candidate, sizeof(options))) return true;
  if (!saveBenchValue("options-v1", &candidate, sizeof(candidate))) return false;
  options = candidate;
  return true;
}

void addHex(JsonObject object, const char* name, uint64_t value) {
  char buffer[19];
  std::snprintf(buffer, sizeof(buffer), "0x%016llx", static_cast<unsigned long long>(value));
  object[name] = buffer;
}

void replyStatus(mg_connection* connection) {
  JsonDocument status;
  char appSha[65];
  esp_app_get_elf_sha256(appSha, sizeof(appSha));
  status["appSha"] = String(appSha);
  if (const auto* partition = esp_ota_get_running_partition()) {
    status["appSlot"] = partition->label;
#ifdef ESP_PLATFORM
    esp_ota_img_states_t state;
    if (esp_ota_get_state_partition(partition, &state) == ESP_OK) status["otaState"] = int(state);
    status["resetReason"] = int(esp_reset_reason());
#endif
  }
  const IPAddress address = WiFi.localIP();
  if (address) status["ip"] = address.toString();
  status["age"] = everReceived ? static_cast<int>(min(millis() - previousPacket, 2147483647UL)) : -1;
  status["tec"] = txErrors;
  status["rec"] = rxErrors;
  status["flags"] = errorFlags;
  status["busOff"] = (errorFlags & MCP_EFLG_TXBO) != 0;
  status["speed"] = shownSpeed;
  status["rpm"] = shownRpm;
  status["oil"] = shownOil;
  status["fuel"] = shownFuel;
  status["gear"] = static_cast<int>(shownGear);
  status["displayGearNumber"] = shownGearNumber;
  status["quietTurn"] = quietTurn;
  status["turnRequest"] = shownTurnRequest;
  status["turnOutput"] = shownTurnOutput;
  status["turnTrial"] = turnTrial;
  JsonObject fuelDiagnostic = status["fuelOutput"].to<JsonObject>();
  fuelDiagnostic["raw"] = fuelRawSent;
  fuelDiagnostic["rightRaw"] = fuelRightSent;
  fuelDiagnostic["canOK"] = fuelFrameSent;
  JsonArray fuelBytes = fuelDiagnostic["bytes"].to<JsonArray>();
  for (size_t i = 0; i < fuelFrameLength; ++i) fuelBytes.add(fuelFrame[i]);
  fuelDiagnostic["rxAge"] = kombiFuelStamp ? static_cast<int>(min(millis() - kombiFuelStamp, 2147483647UL)) : -1;
  JsonArray receivedFuel = fuelDiagnostic["rx"].to<JsonArray>();
  if (kombiFuelStamp) {
    for (uint8_t value : kombiFuel) receivedFuel.add(value);
  }
  status["mode"] = modeName();
  status["bootSweepWaiting"] = settings.bootSequence > 0 && !bootSequenceDone && mode == Mode::Idle;
  status["metric"] = metricSent ? "sent" : "pending";
  status["language"] = savedLanguage;
  status["peakSpeed"] = peakSpeed;
  status["peakRpm"] = peakRpm;
  status["peakOil"] = peakOil;
  status["shiftCue"] = shiftCue;
  status["cruiseCue"] = cruiseCue;
  status["manual"] = manualOverride;
  status["manualLocked"] = manualLocked;
  status["mixMask"] = mixMask;
  status["appliedMix"] = appliedMix;
  status["absSignal"] = shownAbs;
  status["owner"] = owner;
  status["brightness"] = shownBrightness;
  status["ignitionState"] = ignitionState;
  status["ignitionTarget"] = shownIgnition;
  status["driveModeSource"] = driveSource;
  status["shiftTarget"] = shiftTarget;
  status["extraAge"] = lastKind != cce::Kind::None ? static_cast<int>(min(millis() - shownExtraStamp, 2147483647UL)) : -1;
  status["extraValid"] = shownExtra.valid;
  status["canTxResult"] = lastTxResult;
  status["canTxAge"] = lastTxResult < 0 ? -1 : static_cast<int>(min(millis() - lastTxAt, 2147483647UL));
  status["heap"] = ESP.getFreeHeap();
  status["showSession"] = show.id();
  status["showPosition"] = show.position();
  JsonObject opt = status["options"].to<JsonObject>();
  opt["followLights"] = options.followLights;
  opt["ignitionLink"] = options.ignitionLink;
  opt["autoShift"] = options.autoShift;
  opt["cruiseLink"] = options.cruiseLink;
  opt["faultMask"] = options.faultMask;
  opt["legacyWarnings"] = options.legacyWarnings;
  JsonObject raw = status["gameValues"].to<JsonObject>();
  raw["speed"] = shownGame.speedExact;
  raw["rpm"] = shownGame.rpmExact;
  raw["gear"] = static_cast<int>(shownGame.gear);
  raw["oil"] = shownGame.oil;
  raw["fuel"] = shownGame.fuel;
  raw["driveMode"] = shownExtra.driveMode;
  status["steeringCommands"] = steeringCommands;
  status["buttonBusy"] = bench::buttonBusy(buttonPulse);
  status["lampTest"] = activeLampTest;
  status["startStopLampId"] = autoStartStopTest;
  status["extraOnline"] = extraOnline;
  status["extraFlags"] = shownExtra.flags;
  status["openings"] = shownExtra.openings;
  status["openingsKnown"] = shownExtra.openingsKnown;
  status["tyresKnown"] = shownExtra.tyresKnown;
  status["flagsKnown"] = shownExtra.flagsKnown;
  status["faultsKnown"] = shownExtra.faultsKnown;
  status["faults"] = shownExtra.faults;
  status["stabilityKnown"] = shownExtra.stabilityKnown;
  status["stability"] = shownExtra.stability;
  status["session"] = shownExtra.session;
  status["profile"] = shownExtra.profile;
  status["powertrain"] = shownExtra.powertrain;
  status["transmission"] = shownExtra.transmission;
  status["redline"] = shownExtra.redline;
  status["hood"] = (shownExtra.openings & cce::openingHood) != 0;
  status["trunk"] = (shownExtra.openings & cce::openingTrunk) != 0;
  status["gearCode"] = shownExtra.gear;
  status["gearNumber"] = shownExtra.gearNumber;
  status["ignitionLevel"] = shownExtra.ignitionLevel;
  status["engineRunning"] = shownExtra.engineRunning;
  status["tyres"] = shownExtra.tyres;
  status["damage"] = shownExtra.damage;
  status["extraKind"] = lastKind == cce::Kind::Cce4 ? "CCE4" :
                        lastKind == cce::Kind::Cce3 ? "CCE3" :
                        lastKind == cce::Kind::Cce2 ? "CCE2" :
                        lastKind == cce::Kind::Cce1 ? "CCE1" : "无";
  status["extraSeq"] = shownExtra.seq;
  status["gearboxClearPending"] = drivetrainClears;
  status["cruiseKmh"] = shownExtra.cruiseKmh;
  status["driveMode"] = shownDriveMode;
  status["driveModeGame"] = shownExtra.driveMode;
  status["driveModeManual"] = manualOverride || (appliedMix & MixDrive);
  JsonObject root = status.as<JsonObject>();
  addHex(root, "gameWarnings", automaticWarnings);
  addHex(root, "pendingWarnings", pendingWarnings);
  addHex(root, "sentWarnings", sentWarningStates);
  addHex(root, "requestedWarnings", requestedWarnings);
  status["edActive"] = shownEd;
  status["edAuto"] = edAuto;
  status["throttle"] = shownGame.throttle;
  status["brake"] = shownGame.brake;
  status["clutch"] = shownGame.clutch;
  status["engineStable"] = engineStable;
  status["autoHold"] = autoHoldAction;
  status["blockedFrames"] = blockedFrames;
  status["fineSpeed"] = fineSpeed;
  status["fineRpm"] = fineRpm;
  JsonArray gameWarningNames = status["gameWarningNames"].to<JsonArray>();
  if (mode == Mode::Idle && activeLampTest < 0) {
    for (size_t i = 0; i < warningLampCount; ++i) {
      if (automaticWarnings & bench::bit64(i)) gameWarningNames.add(warningLamps[i].name);
    }
  }
  JsonObject manual = status["manualValues"].to<JsonObject>();
  manual["speed"] = lastManual.speed;
  manual["rpm"] = lastManual.rpm;
  manual["oil"] = lastManual.oil;
  manual["fuel"] = lastManual.fuel;
  manual["gear"] = static_cast<int>(lastManual.gear);
  manual["gearNumber"] = lastManual.gearNumber;
  manual["driveMode"] = lastManual.driveMode;
  JsonArray lamps = status["lamps"].to<JsonArray>();
  for (size_t i = 0; i < displayLampCount; ++i) {
    const uint64_t bit = bench::bit64(i);
    JsonObject entry = lamps.add<JsonObject>();
    entry["id"] = i;
    entry["name"] = displayLamps[i].name;
    entry["candidate"] = false;
    entry["verified"] = true;
    entry["observed"] = i == 8 ? "只有液晶提示" : "独立指示灯亮";
    entry["on"] = (shownLampStates & bit) != 0;
    entry["override"] = (lampOverrides & bit) != 0;
  }
  for (size_t i = 0; i < warningLampCount; ++i) {
    const uint64_t bit = bench::bit64(i);
    JsonObject entry = lamps.add<JsonObject>();
    entry["id"] = displayLampCount + i;
    entry["name"] = warningLamps[i].name;
    entry["candidate"] = true;
    entry["checkControlId"] = warningLamps[i].checkControlId;
    entry["verified"] = warningLamps[i].verified;
    if (warningLamps[i].observed) entry["observed"] = warningLamps[i].observed;
    if (warningLamps[i].note) entry["observationNote"] = warningLamps[i].note;
    const uint64_t effective = mode == Mode::Idle
        ? (automaticWarnings & ~warningOverrides) | requestedWarnings : automaticWarnings;
    entry["on"] = (effective & bit) != 0;
    entry["override"] = (warningOverrides & bit) != 0;
    entry["pending"] = (pendingWarnings & bit) != 0;
  }
  JsonObject cruiseLamp = lamps.add<JsonObject>();
  cruiseLamp["id"] = cruiseLampId;
  cruiseLamp["name"] = "定速巡航灯";
  cruiseLamp["observed"] = "未验证";
  cruiseLamp["verified"] = false;
  cruiseLamp["candidate"] = true;
  cruiseLamp["on"] = shownCruiseLamp;
  cruiseLamp["override"] = cruiseOverridden;
  JsonObject config = status["settings"].to<JsonObject>();
  for (const auto& field : fields) config[field.name] = settings.*(field.member);
  JsonObject curve = status["fuelCalibration"].to<JsonObject>();
  curve["empty"] = fuelCalibration.empty;
  curve["half"] = fuelCalibration.half;
  curve["full"] = fuelCalibration.full;
  curve["rightEmpty"] = rightFuelCalibration.empty;
  curve["rightHalf"] = rightFuelCalibration.half;
  curve["rightFull"] = rightFuelCalibration.full;
  curve["format"] = normalFuelFormat;
  JsonArray sources = status["lampSources"].to<JsonArray>();
  for (size_t i = 0; i < sourceCount; ++i) {
    JsonObject entry = sources.add<JsonObject>();
    entry["name"] = lampSources[i].name;
    entry["target"] = lampConfig.targets[i];
  }
  JsonArray rules = status["thresholds"].to<JsonArray>();
  for (size_t i = 0; i < lampConfig.count; ++i) {
    JsonObject entry = rules.add<JsonObject>();
    entry["rpm"] = (lampConfig.rules[i].flags & thresholdRpm) ? 1 : 0;
    entry["blink"] = (lampConfig.rules[i].flags & thresholdBlink) != 0;
    entry["periodMs"] = blinkPeriod(lampConfig.rules[i]);
    entry["value"] = lampConfig.rules[i].value;
    entry["target"] = lampConfig.rules[i].target;
    entry["active"] = thresholdActive[i];
  }
  String payload;
  serializeJson(status, payload);
  mg_http_reply(connection, 200, "Content-Type: application/json\r\nCache-Control: no-store\r\n", "%s", payload.c_str());
}

bool saveSettings(const struct mg_str& body) {
  Settings candidate = settings;
  for (const auto& field : fields) {
    if (!readInteger(body, field.name, field.minimum, field.maximum, candidate.*(field.member))) return false;
  }
  if (!valid(candidate)) return false;
  if (std::memcmp(&candidate, &settings, sizeof(settings)) != 0) {
    if (!saveBenchValue("settings-v4", &candidate, sizeof(candidate))) return false;
  }
  if (candidate.metric != settings.metric) {
    unitsTrial = metricUnit;
    unitsLanguage = savedLanguage;
    metricSent = false;
    metricFramesRemaining = candidate.metric ? 12 : 0;
  }
  settings = candidate;
  applyLimits(*current);
  current->backlightBrightness = nightActive ? settings.night : settings.day;
  return true;
}

bool setManual(const struct mg_str& body, bool mixed = false) {
  int mask = 0;
  if (mixed && !readInteger(body, "mask", 0, 63, mask)) return false;
  int speed, rpm, oil, fuel, gear = current->gear;
  int gearNumber = 0;
  if (!readInteger(body, "speed", 0, settings.speedMax, speed) ||
      !readInteger(body, "rpm", 0, settings.rpmMax, rpm) ||
      !readInteger(body, "oil", -40, settings.oilMax, oil) ||
      !readInteger(body, "fuel", 0, 100, fuel)) return false;
  char gearField[8];
  if (mg_http_get_var(&body, "gear", gearField, sizeof(gearField)) != -4 &&
      (!readInteger(body, "gear", 0, GearState_Auto_S, gear) || gear == GearState_Manual_10)) return false;
  if (mg_http_var(body, mg_str("gearNumber")).buf && !readInteger(body, "gearNumber", 0, 9, gearNumber)) return false;
  if (mixed && (!mg_http_var(body, mg_str("gear")).buf ||
                !mg_http_var(body, mg_str("driveMode")).buf)) return false;
  int driveMode = current->driveMode;
  if (mg_http_var(body, mg_str("driveMode")).buf &&
      (!readInteger(body, "driveMode", 0, 7, driveMode) ||
       !cce::driveModeValid(static_cast<uint8_t>(driveMode)))) return false;
  endLampTest();
  turnTrial = 0;
  cruiseTestAt = 0;
  if (mixed) {
    lastManual = {speed, rpm, oil, fuel, static_cast<GearState>(gear),
                  static_cast<uint8_t>(gear == GearState_Auto_D || gear == GearState_Auto_S ? gearNumber : 0),
                  static_cast<uint8_t>(driveMode)};
    mixMask = mask;
    if (manualOverride) {
      clearSignals(*current);
      current->speed = current->rpm = 0;
      current->gear = GearState_Auto_P;
      current->gearNumber = 0;
      refreshLiveState = true;
      staleResetDone = false;
    }
    originalManual = manualOverride = manualLocked = false;
    return true;
  }
  mixMask = 0;
  if (!manualOverride) clearSignals(*current);
  start(Mode::Idle, millis());
  originalManual = false;
  manualOverride = manualLocked = true;
  current->speed = speed;
  current->rpm = rpm;
  current->oilTemperature = oil;
  current->fuelQuantity = fuel;
  current->gear = static_cast<GearState>(gear);
  current->gearNumber = (gear == GearState_Auto_D || gear == GearState_Auto_S) ? gearNumber : 0;
  current->driveMode = static_cast<uint8_t>(driveMode);
  current->ignition = true;
  return true;
}

bool setFuelCalibration(const struct mg_str& body) {
  int empty, half, full;
  if (!readInteger(body, "empty", 0, maxFuelRaw, empty) || !readInteger(body, "half", 0, maxFuelRaw, half) ||
      !readInteger(body, "full", 0, maxFuelRaw, full)) return false;
  const FuelCalibration candidate{uint16_t(empty), uint16_t(half), uint16_t(full)};
  int rightEmpty = empty, rightHalf = half, rightFull = full, format = 1;
  const bool separate = mg_http_var(body, mg_str("rightEmpty")).buf ||
      mg_http_var(body, mg_str("rightHalf")).buf || mg_http_var(body, mg_str("rightFull")).buf ||
      mg_http_var(body, mg_str("format")).buf;
  if (separate &&
      (!readInteger(body, "rightEmpty", 0, maxFuelRaw, rightEmpty) ||
       !readInteger(body, "rightHalf", 0, maxFuelRaw, rightHalf) ||
       !readInteger(body, "rightFull", 0, maxFuelRaw, rightFull) ||
       !readInteger(body, "format", 1, 2, format))) return false;
  const FuelCalibration right{uint16_t(rightEmpty), uint16_t(rightHalf), uint16_t(rightFull)};
  if (!validFuel(candidate) || !validFuel(right)) {
    actionError = "左右油表的空、半、满读数须各自严格递增或递减";
    return false;
  }
  const uint16_t profile[] = {candidate.empty, candidate.half, candidate.full,
                              right.empty, right.half, right.full, uint16_t(format)};
  if (!saveBenchValue("fuel-profile", profile, sizeof(profile))) return false;
  fuelCalibration = candidate;
  rightFuelCalibration = right;
  normalFuelFormat = format;
  return true;
}

bool setLanguage(const struct mg_str& body) {
  int language, save;
  if (!readInteger(body, "language", 0, 255, language) || !readInteger(body, "save", 0, 1, save)) return false;
  const uint8_t selected = language;
  if (save && !saveBenchValue("language-byte", &selected, sizeof(selected))) return false;
  if (save) savedLanguage = selected;
  unitsLanguage = selected;
  unitsTrial = metricUnit;
  metricSent = false;
  metricFramesRemaining = 12;
  return true;
}

bool setLampConfig(const struct mg_str& body) {
  JsonDocument json;
  if (deserializeJson(json, body.buf, body.len, DeserializationOption::NestingLimit(4))) return false;
  const JsonArrayConst targets = json["targets"].as<JsonArrayConst>();
  const JsonArrayConst rules = json["rules"].as<JsonArrayConst>();
  if (targets.size() != sourceCount || rules.isNull() || rules.size() > thresholdLimit) return false;
  LampConfig candidate{};
  size_t index = 0;
  for (JsonVariantConst target : targets) {
    if (!target.is<int8_t>()) return false;
    candidate.targets[index++] = target.as<int8_t>();
  }
  for (JsonObjectConst rule : rules) {
    if (!rule["value"].is<uint16_t>() || !rule["target"].is<int8_t>() || !rule["rpm"].is<uint8_t>() ||
        rule["rpm"].as<uint8_t>() > 1 || (!rule["blink"].isNull() && !rule["blink"].is<bool>())) return false;
    uint8_t flags = rule["rpm"].as<uint8_t>() ? thresholdRpm : 0;
    if (rule["blink"].as<bool>()) {
      const int period = rule["periodMs"] | defaultBlinkPeriod;
      if (period < minBlinkPeriod || period > maxBlinkPeriod || period % blinkPeriodStep ||
          (!rule["periodMs"].isNull() && !rule["periodMs"].is<int>())) return false;
      flags |= thresholdBlink | ((period / blinkPeriodStep) << 2);
    }
    candidate.rules[candidate.count++] = {rule["value"].as<uint16_t>(), rule["target"].as<int8_t>(), flags};
  }
  if (candidate.count != rules.size() || !validLamps(candidate) ||
      !saveBenchValue("lamp-config-v3", &candidate, sizeof(candidate))) return false;
  lampConfig = candidate;
  std::memset(thresholdActive, 0, sizeof(thresholdActive));
  return true;
}

bool requestButton(unsigned long now, uint16_t pressMs, uint8_t clicks) {
  if (bench::buttonBusy(buttonPulse)) return false;
  uint8_t press[] = {0x4C, 0xFF};
  if (sendFrame(0x1EE, false, sizeof(press), press) != CAN_OK) return false;
  bench::buttonRequest(buttonPulse, now, pressMs, clicks, 120);
  return true;
}

bool liveInput(float* speed = nullptr) {
  portENTER_CRITICAL(&telemetryLock);
  const bool active = (packetGeneration != consumedGeneration || everReceived) &&
                      millis() - lastPacket < telemetryTimeout;
  if (speed) *speed = latest.speedExact;
  portEXIT_CRITICAL(&telemetryLock);
  return active;
}

bool canPerform(bool music = false) {
  if (liveInput()) actionError = "请先退出驾驶或停用 OutGauge";
  else if (manualOverride || manualLocked) actionError = "请先恢复游戏联动，解除手动锁定";
  else if (activeLampTest >= 0 || turnTrial || cruiseTestAt) actionError = "请先停止灯光测试";
  else if (mode != Mode::Idle && !(music && mode == Mode::Music)) actionError = "请先停止当前演示";
  else return true;
  return false;
}

#include "BenchShowRoutes.h"

bool runAction(const struct mg_str& body) {
  char action[24];
  if (mg_http_get_var(&body, "action", action, sizeof(action)) <= 0) return false;
  const unsigned long now = millis();
  const bool demo = !std::strcmp(action, "sweep") || !std::strcmp(action, "selftest") ||
                    !std::strcmp(action, "calibrate") || !std::strcmp(action, "drive") ||
                    !std::strcmp(action, "replay") || !std::strcmp(action, "tree");
  if (demo && (mode != Mode::Idle || activeLampTest >= 0 || turnTrial || cruiseTestAt)) {
    actionError = "请先停止当前演示或单灯测试";
    return false;
  }
  if (std::strcmp(action, "stop") == 0) {
    start(Mode::Idle, now);
    turnTrial = 0;
    cruiseTestAt = edProbeUntil = 0;
    endLampTest();
    if (bench::buttonBusy(buttonPulse)) {
      if (buttonPulse.phase == 1) {
        buttonPulse.remaining = 1;
        buttonPulse.pressMs = 0;
      } else {
        buttonPulse.phase = 0;
      }
    }
  }
  else if (std::strcmp(action, "lamp-reset") == 0) restoreLamps();
  else if (std::strcmp(action, "drivetrain-clear") == 0) {
    if (liveInput()) return false;
    drivetrainClears = gearboxClearFrames;
  }
  else if (std::strcmp(action, "live") == 0) {
    start(Mode::Idle, now);
    turnTrial = 0;
    restoreLamps();
    cruiseTestAt = edProbeUntil = 0;
    mixMask = 0;
    if (manualOverride) lastManual.capture(*current);
    originalManual = manualOverride = manualLocked = false;
    clearSignals(*current);
    current->driveMode = 2;
    current->ignition = true;
    current->backlightBrightness = nightActive ? settings.night : settings.day;
    refreshLiveState = true;
    staleResetDone = false;
    current->speed = current->rpm = 0;
    current->mainLights = current->offroadLight = false;
    current->gear = GearState_Auto_P;
    current->gearNumber = 0;
  } else if (std::strcmp(action, "steering") == 0) {
    return requestButton(now, settings.btnPulse, 1);
  } else if (std::strcmp(action, "steering-long") == 0) {
    return requestButton(now, 1200, 1);
  } else if (std::strcmp(action, "steering-burst") == 0) {
    return requestButton(now, settings.btnPulse, 5);
  } else if (std::strcmp(action, "sweep") == 0) {
    if (!prepareSweep(body)) return false;
    start(Mode::Sweep, now);
  }
  else if (std::strcmp(action, "selftest") == 0) {
    float liveSpeed;
    if (liveInput(&liveSpeed) && liveSpeed > 0.5f) {
      actionError = "车辆正在移动，请先停车再做点火自检";
      return false;
    }
    // The button is a demo: run the lamp check even when the boot sequence is
    // set to sweep only, and do not let an idling engine cancel it.
    selfTestManual = true;
    start(Mode::SelfTest, now);
  }
  else if (std::strcmp(action, "tree") == 0) {
    if (!canPerform()) return false;
    start(Mode::Tree, now);
  }
  else if (std::strcmp(action, "calibrate") == 0) start(Mode::Calibrate, now);
  else if (std::strcmp(action, "drive") == 0) start(Mode::Drive, now);
  else if (std::strcmp(action, "replay") == 0 && count != 0) start(Mode::Replay, now);
  else if (std::strcmp(action, "clear-peaks") == 0) peakSpeed = peakRpm = peakOil = 0;
  else if (std::strcmp(action, "day") == 0 || std::strcmp(action, "night") == 0) {
    nightActive = std::strcmp(action, "night") == 0;
    current->backlightBrightness = nightActive ? settings.night : settings.day;
  } else if (std::strcmp(action, "metric-test") == 0) {
    unitsTrial = 1;
    unitsLanguage = savedLanguage;
    metricSent = false;
    metricFramesRemaining = 5;
  } else if (std::strcmp(action, "metric-f3x") == 0) {
    unitsTrial = metricUnit;
    unitsLanguage = savedLanguage;
    metricSent = false;
    metricFramesRemaining = 12;
  } else if (std::strcmp(action, "imperial-test") == 0) {
    unitsTrial = 147;
    unitsLanguage = savedLanguage;
    metricSent = false;
    metricFramesRemaining = 12;
  } else if (std::strcmp(action, "cruise-test") == 0) {
    if (liveInput() || mode != Mode::Idle || activeLampTest >= 0 || turnTrial) return false;
    cruiseTestAt = now;
  } else if (std::strcmp(action, "ed-test") == 0) {
    if (mode != Mode::Idle || activeLampTest >= 0) return false;
    edProbeUntil = now + 10000;
  } else if (std::strcmp(action, "turn-mute") == 0 || std::strcmp(action, "turn-restore") == 0) {
    const bool mute = std::strcmp(action, "turn-mute") == 0;
    if (quietTurn != mute) {
      Preferences prefs;
      if (!prefs.begin("cc-bench", false)) return false;
      const bool saved = prefs.putBool("quiet-turn", mute) == 1;
      prefs.end();
      if (!saved) return false;
      quietTurn = mute;
    }
    turnTrial = 0;
  } else if (std::strcmp(action, "turn-trial-a") == 0 || std::strcmp(action, "turn-trial-b") == 0) {
    if (liveInput() || cruiseTestAt || mode != Mode::Idle ||
        activeLampTest >= 0) return false;
    if (quietTurn) {
      actionError = "请先解除转向静音再进行独立试验";
      return false;
    }
    turnTrial = std::strcmp(action, "turn-trial-a") == 0 ? 1 : 2;
    turnTrialStarted = now;
  } else return false;
  return true;
}

void applyLamp(int id, bool on) {
  if (id == cruiseLampId) {
    cruiseOverridden = true;
    manualCruise = on;
  } else if (static_cast<size_t>(id) < displayLampCount) {
    const uint64_t bit = bench::bit64(id);
    lampOverrides |= bit;
    if (on) lampStates |= bit;
    else lampStates &= ~bit;
  } else {
    const uint64_t bit = bench::bit64(id - displayLampCount);
    warningOverrides |= bit;
    if (on) requestedWarnings |= bit;
    else requestedWarnings &= ~bit;
    pendingWarnings |= bit;
  }
}

bool setLamp(const struct mg_str& body) {
  if (mode != Mode::Idle) {
    actionError = "请先停止当前演示";
    return false;
  }
  int id, on;
  if (!readInteger(body, "id", 0, cruiseLampId, id) || id == autoStartStopTest ||
      !readInteger(body, "on", 0, 1, on)) return false;
  endLampTest();
  applyLamp(id, on != 0);
  return true;
}

bool updateMusic(const struct mg_str& body) {
  int left, right;
  if (!readInteger(body, "left", 0, 100, left) || !readInteger(body, "right", 0, 100, right)) return false;
  const unsigned long now = millis();
  if (!canPerform(true)) return false;
  musicLeft = left;
  musicRight = right;
  start(Mode::Music, now);
  return true;
}

bool startLampTest(const struct mg_str& body) {
  int id;
  if (!readInteger(body, "id", -1, cruiseLampId, id)) return false;
  if (id < 0) {
    endLampTest();
    return true;
  }
  const unsigned long now = millis();
  if (liveInput() || mode != Mode::Idle || turnTrial || cruiseTestAt) return false;
  if (activeLampTest < 0)
    beforeLampTest = {lampOverrides, lampStates, warningOverrides, requestedWarnings,
                      cruiseOverridden, manualCruise};
  restoreLamps();
  start(Mode::Idle, now);
  activeLampTest = id;
  lampTestStarted = now;
  lampOverrides = bench::lowBits(displayLampCount);
  if (id != autoStartStopTest) applyLamp(id, true);
  return true;
}

// --- outbound frame services ------------------------------------------------
void serviceButton(unsigned long now) {
  static unsigned long lastAttempt = 0;
  if (now - lastAttempt < 10) return;
  auto next = buttonPulse;
  bool press = false;
  bool release = false;
  bench::buttonStep(next, now, press, release);
  if (!press && !release) return;
  lastAttempt = now;
  uint8_t frame[] = {static_cast<uint8_t>(press ? 0x4C : 0x00), 0xFF};
  if (sendFrame(0x1EE, false, sizeof(frame), frame) != CAN_OK) return;
  buttonPulse = next;
  if (release) ++steeringCommands;
}

// One optional gateway/ECU keep-alive per bit. All of them are off by default
// because their payload semantics are not confirmed for 9291408-01.
struct KeepAliveSpec {
  const char* name;
  unsigned long id;
  bool implemented;
  const char* note;
};

constexpr KeepAliveSpec keepAliveSpecs[] = {
  {"0x381 网关握手", 0x381, true, "两字节 79 20，语义未确认"},
  {"0x130 ICM", 0x130, true, "0xF0|计数器 + 00 00 80 00 00 00 00，语义未确认"},
  {"0x0C4 转向角", 0x0C4, true, "全零载荷，语义未确认"},
  {"0x0AA 轮速", 0x0AA, true, "10 10 10 10，语义未确认"},
  {"0x3D0 电池", 0x3D0, true, "0xF0|计数器 + 7 x 0x64，语义未确认"},
  {"0x368 TPMS（F3x）", 0x368, true, "F3x 6WA 的 TPMS 保活，与 0x369 并存待验证"},
  {"0xB68 车身控制器", 0xB68, false, "2904 > 0x7FF，11 位帧无法承载；29 位地址未知，未实现"},
  {"0xB6E 车身控制器", 0xB6E, false, "2926 > 0x7FF，11 位帧会被截断为 0x36E，未实现"},
};
constexpr size_t keepAliveCount = sizeof(keepAliveSpecs) / sizeof(keepAliveSpecs[0]);
static_assert(keepAliveCount <= 32, "keepAlive is a 32-bit form field");

void serviceKeepAlive(unsigned long now) {
  if (settings.keepAlive == 0) return;
  static unsigned long lastAttempt = 0;
  static uint8_t counters[keepAliveCount] = {};
  if (now - lastAttempt < 10) return;
  for (size_t i = 0; i < keepAliveCount; ++i) {
    if (!keepAliveSpecs[i].implemented) continue;
    const uint32_t bit = 1u << i;
    if (!(settings.keepAlive & bit)) continue;
    if (now - lastKeepAliveFrame[i] < 1000) continue;
    lastKeepAliveFrame[i] = now;
    lastAttempt = now;
    const uint8_t counterNibble = counters[i];
    uint8_t frame[8] = {};
    uint8_t length = 8;
    switch (i) {
      case 0: frame[0] = 0x79; frame[1] = 0x20; length = 2; break;
      case 1: frame[0] = 0xF0 | counterNibble; frame[3] = 0x80; break;
      case 2: frame[0] = 0xF0 | counterNibble; break;
      case 3: frame[0] = 0xF0 | counterNibble; frame[1] = frame[2] = frame[3] = frame[4] = 0x10; break;
      case 4: frame[0] = 0xF0 | counterNibble;
              for (size_t b = 1; b < 8; ++b) frame[b] = 0x64;
              break;
      case 5: frame[0] = 0xF0 | counterNibble; frame[1] = 0xA2; frame[2] = 0xA0;
              frame[3] = 0xA0; frame[4] = 0xA0; length = 5;
              break;
      default: continue;
    }
    if (sendFrame(keepAliveSpecs[i].id, false, length, frame) == CAN_OK)
      counters[i] = (counters[i] + 1) % 14;
    return;
  }
}

void route(mg_connection* connection, int event, void* context) {
  if (event != MG_EV_HTTP_MSG) return;
  auto* message = static_cast<mg_http_message*>(context);
  const struct mg_str uri = message->uri;
  const struct mg_str method = message->method;
  if (mg_strcmp(uri, mg_str("/bench")) == 0 &&
      (mg_strcmp(method, mg_str("GET")) == 0 || mg_strcmp(method, mg_str("HEAD")) == 0)) {
    mg_http_serve_opts options{};
    options.fs = &mg_fs_packed;
    options.extra_headers = "Cache-Control: no-store\r\nVary: Accept-Encoding\r\n";
    mg_http_serve_file(connection, message, "/web_root/bench.html", &options);
    return;
  }
  connection->is_draining = 1;
  if (current == nullptr) {
    mg_http_reply(connection, 503, "", "CAN is starting\n");
    return;
  }
  // Fixed-size live readings avoid constructing the full diagnostics document.
  if (mg_strcmp(uri, mg_str("/api/bench/gauges")) == 0 && mg_strcmp(method, mg_str("GET")) == 0) {
    mg_http_reply(connection, 200, "Content-Type: application/json\r\nCache-Control: no-store\r\n",
                  "[%d,%d,%d,%d,%d,%d]", shownSpeed, shownRpm, shownOil, shownFuel,
                  static_cast<int>(shownGear), static_cast<int>(shownGearNumber));
    return;
  }
  if (mg_strcmp(uri, mg_str("/api/bench/status")) == 0 && mg_strcmp(method, mg_str("GET")) == 0) {
    replyStatus(connection);
    return;
  }
  const struct mg_str* header = mg_http_get_header(message, "X-CarCluster-Bench");
  if (mg_strcmp(method, mg_str("POST")) != 0 || !header || mg_strcmp(*header, mg_str("1")) != 0) {
    mg_http_reply(connection, 405, "", "Use the local bench page\n");
    return;
  }
  actionError = nullptr;
  if (mg_strcmp(uri, mg_str("/api/bench/show")) == 0) {
    serveShow(connection, message->body);
    return;
  }
  bool ok = false;
  if (message->body.len <= 128 && mg_strcmp(uri, mg_str("/api/bench/options")) == 0) ok = saveOptions(message->body);
  if (message->body.len <= 1024 && mg_strcmp(uri, mg_str("/api/bench/settings")) == 0) ok = saveSettings(message->body);
  if (message->body.len <= 128 && mg_strcmp(uri, mg_str("/api/bench/action")) == 0) ok = runAction(message->body);
  if (message->body.len <= 256 && mg_strcmp(uri, mg_str("/api/bench/mix")) == 0) ok = setManual(message->body, true);
  else if (message->body.len <= 256 && mg_strcmp(uri, mg_str("/api/bench/manual")) == 0) ok = setManual(message->body);
  if (message->body.len <= 128 && mg_strcmp(uri, mg_str("/api/bench/fuel-calibration")) == 0) ok = setFuelCalibration(message->body);
  if (message->body.len <= 48 && mg_strcmp(uri, mg_str("/api/bench/language")) == 0) ok = setLanguage(message->body);
  if (message->body.len <= 1024 && mg_strcmp(uri, mg_str("/api/bench/lamp-config")) == 0) ok = setLampConfig(message->body);
  if (message->body.len <= 64 && mg_strcmp(uri, mg_str("/api/bench/lamp")) == 0) ok = setLamp(message->body);
  if (message->body.len <= 32 && mg_strcmp(uri, mg_str("/api/bench/music")) == 0) ok = updateMusic(message->body);
  if (message->body.len <= 32 && mg_strcmp(uri, mg_str("/api/bench/lamp-test")) == 0) {
    ok = startLampTest(message->body);
    mg_http_reply(connection, ok ? 200 : 400, "Content-Type: text/plain; charset=utf-8\r\n",
                  "%s", ok ? "OK" : "请先退出驾驶或停用 OutGauge，再开始灯光测试");
    return;
  }
  mg_http_reply(connection, ok ? 200 : 400, "Content-Type: text/plain; charset=utf-8\r\n", "%s",
                ok ? "OK" : (actionError ? actionError : "设置超出范围，或暂时没有回放数据"));
  actionError = nullptr;
}
}  // namespace

void benchReceiveOutGauge(const uint8_t* packet, size_t length) {
  const cce::Packet parsed = cce::parse(packet, length);
  if (parsed.kind != cce::Kind::None) {
    portENTER_CRITICAL(&telemetryLock);
    const unsigned long now = millis();
    if (streamGuard.accept(parsed, now)) {
      latestExtra = parsed;
      lastExtraPacket = now;
    }
    portEXIT_CRITICAL(&telemetryLock);
    return;
  }
  Telemetry data;
  if (!outgauge::readGauges(packet, length, data.speedExact, data.rpmExact)) return;
  const float coolant = outgauge::readFloat(packet, 24);
  const float fuel = outgauge::readFloat(packet, 28);
  const float oil = outgauge::readFloat(packet, 36);
  // Official OutGauge pedal fields: throttle @48, brake @52, clutch @56.
  const float throttle = outgauge::readFloat(packet, 48);
  const float brake = outgauge::readFloat(packet, 52);
  const float clutch = outgauge::readFloat(packet, 56);
  if (!std::isfinite(coolant) || !std::isfinite(fuel) || !std::isfinite(oil) || !std::isfinite(throttle) ||
      !std::isfinite(brake) || !std::isfinite(clutch)) return;
  data.speed = static_cast<int>(data.speedExact);
  data.rpm = static_cast<int>(data.rpmExact);
  data.coolant = static_cast<int>(constrain(coolant, -50.0f, 200.0f));
  data.oil = static_cast<int>(constrain(oil, -50.0f, 220.0f));
  data.fuel = static_cast<int>(lroundf(constrain(fuel, 0.0f, 1.0f) * 100.0f));
  data.throttle = static_cast<int>(lroundf(constrain(throttle, 0.0f, 1.0f) * 100.0f));
  data.brake = static_cast<int>(lroundf(constrain(brake, 0.0f, 1.0f) * 100.0f));
  data.clutch = static_cast<int>(lroundf(constrain(clutch, 0.0f, 1.0f) * 100.0f));
  const uint8_t gear = packet[10];
  data.gear = gear == 0 ? GearState_Auto_R : gear == 1 ? GearState_Auto_N :
              gear > 10 ? GearState_Auto_D : static_cast<GearState>(gear - 1);
  std::memcpy(&data.lights, packet + 44, sizeof(data.lights));
  const unsigned long now = millis();
  portENTER_CRITICAL(&telemetryLock);
  latest = data;
  lastPacket = now;
  ++packetGeneration;
  portEXIT_CRITICAL(&telemetryLock);
}

void benchBegin(GameState& game, MCP_CAN& can) {
  current = &game;
  controller = &can;
  Preferences prefs;
  for (size_t i = 0; i < sourceCount; ++i) lampConfig.targets[i] = lampSources[i].target;
  if (prefs.begin("cc-bench", true)) {
    Settings saved;
    constexpr auto v3Size = offsetof(Settings, speedSmoothing);
    static_assert(v3Size == sizeof(int) * 28, "settings-v3 layout");
    if (prefs.getBytes("settings-v4", &saved, sizeof(saved)) == sizeof(saved) && valid(saved)) {
      settings = saved;
    } else if (prefs.getBytesLength("settings-v3") == v3Size &&
               prefs.getBytes("settings-v3", &saved, v3Size) == v3Size && valid(saved)) {
      // v3 enabled the unverified full-word encoding by default.
      saved.rpmEncoding = 0;
      settings = saved;
    } else {
      // One-time migration from the previous layouts. The old boot-sweep
      // checkbox becomes bootSequence so an explicit "off" choice survives.
      LegacySettingsV2 legacy{};
      bool migrated = false;
      if (prefs.getBytes("settings-v2", &legacy, sizeof(legacy)) == sizeof(legacy)) {
        migrated = true;
      } else if (prefs.getBytesLength("settings-v1") == offsetof(LegacySettingsV2, metric) &&
                 prefs.getBytes("settings-v1", &legacy, offsetof(LegacySettingsV2, metric)) ==
                     offsetof(LegacySettingsV2, metric)) {
        migrated = true;
        legacy.metric = 1;
      }
      if (migrated && legacy.speedMax >= 40 && legacy.speedMax <= 300 && legacy.rpmMax >= 1000 &&
          legacy.rpmMax <= 10000 && legacy.bootSweep >= 0 && legacy.bootSweep <= 1) {
        settings.speedMax = legacy.speedMax;
        settings.rpmMax = legacy.rpmMax;
        settings.oilMax = legacy.oilMax;
        settings.speedGain = legacy.speedGain;
        settings.rpmGain = legacy.rpmGain;
        settings.oilOffset = legacy.oilOffset;
        settings.fuelEmpty = legacy.fuelEmpty;
        settings.fuelFull = legacy.fuelFull;
        settings.shift = legacy.shift;
        settings.day = legacy.day;
        settings.night = legacy.night;
        settings.metric = legacy.metric;
        settings.bootSequence = legacy.bootSweep ? 1 : 0;
        if (!valid(settings)) settings = Settings{};
      }
    }
    LampConfig savedLamps;
    if (prefs.getBytes("lamp-config-v3", &savedLamps, sizeof(savedLamps)) == sizeof(savedLamps) &&
        validLamps(savedLamps)) {
      lampConfig = savedLamps;
    } else {
      const bool haveV2 = prefs.getBytes("lamp-config-v2", &savedLamps, sizeof(savedLamps)) == sizeof(savedLamps);
      if (haveV2 || prefs.getBytes("lamp-config", &savedLamps, sizeof(savedLamps)) == sizeof(savedLamps)) {
        constexpr int legacyCruise = displayLampCount + 32 + 1;
        for (auto& target : savedLamps.targets) {
          if (target == legacyCruise) target = cruiseLampId;
        }
        for (auto& rule : savedLamps.rules) {
          if (rule.target == legacyCruise) rule.target = cruiseLampId;
        }
        if (!haveV2 && savedLamps.targets[15] == -1) savedLamps.targets[15] = cruiseLampId;
        if (validLamps(savedLamps)) lampConfig = savedLamps;
      }
    }
    FuelCalibration savedCurve;
    if (prefs.getBytes("fuel-curve", &savedCurve, sizeof(savedCurve)) == sizeof(savedCurve) &&
        validFuel(savedCurve)) fuelCalibration = rightFuelCalibration = savedCurve;
    uint16_t profile[7];
    if (prefs.getBytes("fuel-profile", profile, sizeof(profile)) == sizeof(profile)) {
      const FuelCalibration left{profile[0], profile[1], profile[2]}, right{profile[3], profile[4], profile[5]};
      if (validFuel(left) && validFuel(right) && profile[6] >= 1 && profile[6] <= 2) {
        fuelCalibration = left;
        rightFuelCalibration = right;
        normalFuelFormat = profile[6];
      }
    }
    bench::Options stored;
    if (prefs.getBytes("options-v1", &stored, sizeof(stored)) == sizeof(stored) && stored.valid())
      options = stored;
    quietTurn = prefs.getBool("quiet-turn", false);
    if (prefs.getBytes("language-byte", &savedLanguage, sizeof(savedLanguage)) == sizeof(savedLanguage)) {
      unitsLanguage = savedLanguage;
    }
    prefs.end();
  }
  applyLimits(game);
  game.backlightBrightness = settings.day;
  if (settings.metric) metricFramesRemaining = 12;
  // Mark the running firmware valid so the ESP32 bootloader does not roll back
  // to the previous slot on the next restart. Harmless when not OTA-booted.
#ifdef ESP_PLATFORM
  const auto* running = esp_ota_get_running_partition();
  esp_ota_img_states_t state = ESP_OTA_IMG_UNDEFINED;
  esp_err_t result = running ? esp_ota_get_state_partition(running, &state) : ESP_FAIL;
  if (result == ESP_OK && state == ESP_OTA_IMG_PENDING_VERIFY) {
    result = esp_ota_mark_app_valid_cancel_rollback();
    if (result == ESP_OK) result = esp_ota_get_state_partition(running, &state);
  }
  Serial.printf("CC slot=%s state=%d result=%d\n", running ? running->label : "?", int(state), int(result));
#endif
}

void benchRegisterRoutes() {
  mg_mem_files = mg_packed_files;
  mongoose_add_custom_handler("/bench", route, 0, 0);
  mongoose_add_custom_handler("/api/bench/#", route, 0, 0);
}

static void stopOta() {
  if (otaStarted) ArduinoOTA.end();
  otaStarted = otaConfigChecked = false;
}

static void pollOta() {
  if (!otaConfigChecked) {
    otaConfigChecked = true;
    Preferences prefs;
    if (!prefs.begin("cc-bench", true)) return;
    const String hash = prefs.getString("ota-sha256", "");
    prefs.end();
    if (!validOtaHash(hash.c_str())) return;
    ArduinoOTA.setMdnsEnabled(false).setPasswordHash(hash.c_str());
    ArduinoOTA.setTimeout(8000);
    ArduinoOTA.onProgress([](unsigned int, unsigned int) {
      if (watchdogEnabled) feedLoopWDT();
    });
    ArduinoOTA.begin();
    otaStarted = true;
  }
  if (otaStarted) ArduinoOTA.handle();
}

static bool startMdns() {
  if (mdns_init() != ESP_OK) return false;
  if (mdns_hostname_set("carcluster") != ESP_OK ||
      mdns_service_add(nullptr, "_http", "_tcp", 80, nullptr, 0) != ESP_OK) {
    mdns_free();
    return false;
  }
  Serial.println("CarCluster: http://carcluster.local/bench");
  return true;
}

void benchBeginWifi(const char* apName, const char* apPassword, int portalTimeout) {
  Serial.printf("ESP32 reset reason: %d\n", static_cast<int>(esp_reset_reason()));
  // Allow the bounded Wi-Fi configuration and OTA waits, while monitoring the main loop.
  esp_task_wdt_config_t watchdog = {};
  watchdog.timeout_ms = 45000;
  watchdog.trigger_panic = true;
  #if CONFIG_ESP_TASK_WDT_CHECK_IDLE_TASK_CPU0
    watchdog.idle_core_mask |= 1U;
  #endif
  #if CONFIG_ESP_TASK_WDT_CHECK_IDLE_TASK_CPU1
    watchdog.idle_core_mask |= 2U;
  #endif
  watchdogEnabled = esp_task_wdt_reconfigure(&watchdog) == ESP_OK;
  if (watchdogEnabled) enableLoopWDT();
  else Serial.println("ESP32 loop watchdog configuration failed");

  WiFi.onEvent([](arduino_event_id_t, arduino_event_info_t info) {
    wifiDisconnectReason.store(info.wifi_sta_disconnected.reason, std::memory_order_relaxed);
  }, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  Preferences preferences;
  if (preferences.begin("cc-bench", true)) {
    preferences.getBytes("wifi-address", &wifiAddressProfile, sizeof(wifiAddressProfile));
    wifiAddressProfile.ssid[sizeof(wifiAddressProfile.ssid) - 1] = '\0';
    preferences.end();
  }
  wifiManager.setConnectTimeout(8);
  wifiManager.setSaveConnectTimeout(8);
  wifiManager.setConfigPortalTimeout(portalTimeout);
  wifiManager.setConfigPortalBlocking(false);
  wifiManager.autoConnect(apName, apPassword);
  wifiCredentialsSaved = wifiManager.getWiFiIsSaved();
  WiFi.setAutoReconnect(true);
  lastWifiRetry = millis();
}

bool benchPollWifi() {
  if (watchdogEnabled) feedLoopWDT();
  if (wifiManager.getConfigPortalActive()) {
    wifiManager.process();
    if (wifiManager.getConfigPortalActive()) return false;
    wifiCredentialsSaved = wifiManager.getWiFiIsSaved();
    WiFi.setAutoReconnect(true);
    WiFi.setSleep(false);
  }

  IPAddress address = WiFi.status() == WL_CONNECTED ? WiFi.localIP() : IPAddress();
  if (address && address != lastWifiAddress && wifiAddressProfile.address &&
      address != IPAddress(wifiAddressProfile.address) && WiFi.SSID() == wifiAddressProfile.ssid &&
      WiFi.gatewayIP() == IPAddress(wifiAddressProfile.gateway) &&
      WiFi.subnetMask() == IPAddress(wifiAddressProfile.subnet)) {
    const IPAddress gateway(wifiAddressProfile.gateway);
    if (WiFi.config(IPAddress(wifiAddressProfile.address), gateway, IPAddress(wifiAddressProfile.subnet), gateway)) {
      address = WiFi.localIP();
    } else {
      Serial.println("Wi-Fi fixed address configuration failed");
    }
  }
  const auto now = millis();
  if (address != lastWifiAddress) {
    stopOta();
    if (wifiMdnsStarted) mdns_free();
    wifiMdnsStarted = false;
    lastMdnsAttempt = now - mdnsRetryInterval + mdnsInitialDelay;
    lastWifiAddress = address;
    lastWifiRetry = now;
    wifiRetries = 0;
    if (address) {
      WiFi.setSleep(false);
      Serial.printf("Wi-Fi connected: %s, RSSI %ld dBm\n", address.toString().c_str(), static_cast<long>(WiFi.RSSI()));
    } else {
      Serial.printf("Wi-Fi disconnected, reason %u\n", wifiDisconnectReason.load(std::memory_order_relaxed));
    }
  }

  if (address) {
    if (!wifiMdnsStarted && now - lastMdnsAttempt >= mdnsRetryInterval) {
      lastMdnsAttempt = now;
      wifiMdnsStarted = startMdns();
    }
    pollOta();
  } else if (wifiCredentialsSaved && now - lastWifiRetry >= 15000) {
    lastWifiRetry = now;
    ++wifiRetries;
    Serial.printf("Wi-Fi retry %u, status %d, last reason %u\n", wifiRetries, WiFi.status(),
                  wifiDisconnectReason.load(std::memory_order_relaxed));
    if (wifiRetries % 4 == 0 || !WiFi.reconnect()) {
      WiFi.disconnect(false, false);
      WiFi.begin();
    }
  }
  return true;
}

void benchSetWifiAddress(const char* value) {
  WifiAddressProfile profile{};
  if (*value) {
    IPAddress address;
    const auto local = static_cast<uint32_t>(WiFi.localIP());
    const auto gateway = static_cast<uint32_t>(WiFi.gatewayIP());
    const auto subnet = static_cast<uint32_t>(WiFi.subnetMask());
    if (!local || !gateway || !subnet || !address.fromString(value) || address.type() != IPv4) {
      Serial.println("WIFI ADDRESS ERROR");
      return;
    }
    const auto requested = static_cast<uint32_t>(address);
    if ((requested & subnet) != (local & subnet) || requested == gateway ||
        !(requested & ~subnet) || (requested & ~subnet) == ~subnet) {
      Serial.println("WIFI ADDRESS ERROR");
      return;
    }
    strlcpy(profile.ssid, WiFi.SSID().c_str(), sizeof(profile.ssid));
    profile.address = requested;
    profile.gateway = gateway;
    profile.subnet = subnet;
  }
  Preferences preferences;
  const bool saved = preferences.begin("cc-bench", false) &&
                     preferences.putBytes("wifi-address", &profile, sizeof(profile)) == sizeof(profile);
  preferences.end();
  Serial.println(saved ? "WIFI ADDRESS SAVED; RESTART TO APPLY" : "WIFI ADDRESS ERROR");
}

void benchSetOtaHash(const char* hash) {
  Preferences prefs;
  if (!validOtaHash(hash) || !prefs.begin("cc-bench", false)) {
    Serial.println("OTA CONFIG ERROR");
    return;
  }
  const bool saved = prefs.putString("ota-sha256", hash) == 64;
  prefs.end();
  if (saved) stopOta();
  Serial.println(saved ? "OTA CONFIG OK" : "OTA CONFIG ERROR");
}

void benchManualOverride() {
  endLampTest();
  turnTrial = 0;
  cruiseTestAt = 0;
  mixMask = 0;
  originalManual = true;
  current->gearNumber = 0;
  manualLocked = true;
  manualOverride = true;
  start(Mode::Idle, millis());
}

void benchRecordTx(uint8_t result) {
  lastTxResult = result;
  lastTxAt = millis();
}

void benchSendBmwFuel(MCP_CAN& can, int percent) {
  static unsigned long lastFuelFrame = 0;
  const unsigned long now = millis();
  if (now - lastFuelFrame < 200) return;
  lastFuelFrame = now;
  const int level = constrain(percent, 0, 100);
  const auto sender = [level](const FuelCalibration& curve) {
    return level <= 50 ? map(level, 0, 50, curve.empty, curve.half)
                       : map(level, 50, 100, curve.half, curve.full);
  };
  fuelRawSent = sender(fuelCalibration);
  fuelRightSent = sender(rightFuelCalibration);
  const uint8_t low = fuelRawSent & 0xFF;
  const uint8_t high = fuelRawSent >> 8;
  const bool sixBytes = normalFuelFormat == 2;
  // Five-byte F20 layout and six-byte 6WA bench layout both carry little-endian words.
  uint8_t frame[] = {low, high, static_cast<uint8_t>(fuelRightSent), static_cast<uint8_t>(fuelRightSent >> 8),
                     static_cast<uint8_t>(sixBytes ? low : 0), high};
  fuelFrameLength = sixBytes ? 6 : 5;
  std::memcpy(fuelFrame, frame, fuelFrameLength);
  fuelFrameSent = can.sendMsgBuf(0x349, 0, fuelFrameLength, frame) == CAN_OK;
  if (fuelFrameSent) {
    if (!canReadySince || now - lastCanAck > 1000) canReadySince = now;
    lastCanAck = now;
  }
}

void benchObserveCan(unsigned long id, unsigned char length, const uint8_t* payload) {
  if (length != 8) return;
  if (id == 0x330) {
    std::memcpy(kombiFuel, payload + 3, sizeof(kombiFuel));
    kombiFuelStamp = millis();
  }
}

// ---------------------------------------------------------------------------
// Hooks used by prepare.py
// ---------------------------------------------------------------------------
bool benchOwnsSteeringButton() { return true; }

bool benchEfficientDynamicsActive() { return edActive; }

uint8_t benchDup2c4Mode() { return static_cast<uint8_t>(settings.dup2c4); }

unsigned long benchGaugePeriodMs() { return static_cast<unsigned long>(settings.gaugePeriod); }

// The needle is driven from the unrounded measurement. Rounding to whole km/h
// quantised 0x1A1 in steps of 64 counts, which is visible on the dial.
float benchSpeedFine(int fallback) {
  if (!fineValid) return static_cast<float>(fallback);
  return constrain(fineSpeed, 0.0f, static_cast<float>(settings.speedMax));
}

uint16_t benchRpmWord(int fallback, uint8_t counter) {
  return bench::rpmWord(fineValid ? fineRpm : static_cast<float>(fallback), counter, settings.rpmEncoding);
}

uint16_t benchSpeedWord(float kmh) { return bench::speedWord(kmh); }

GameState benchUpdate(GameState& game) {
  unsigned long stamp, extraStamp;
  uint32_t generation, vehicleGeneration;
  Telemetry snapshot;
  ExtendedTelemetry extra;
  portENTER_CRITICAL(&telemetryLock);
  stamp = lastPacket;
  generation = packetGeneration;
  snapshot = latest;
  extraStamp = lastExtraPacket;
  extra = latestExtra;
  vehicleGeneration = streamGuard.generation;
  portEXIT_CRITICAL(&telemetryLock);
  const unsigned long now = millis();
  const bool interrupted = everReceived && now - previousPacket >= telemetryTimeout;
  if (generation != consumedGeneration) {
    consumedGeneration = generation;
    previousPacket = stamp;
    everReceived = true;
    if (!manualLocked) manualOverride = false;
    staleResetDone = false;
    if (!manualOverride) applyTelemetry(game, snapshot);
    peakSpeed = max(peakSpeed, snapshot.speed);
    peakRpm = max(peakRpm, snapshot.rpm);
    peakOil = max(peakOil, snapshot.oil);
  }
  const bool fresh = everReceived && now - previousPacket < telemetryTimeout;
  if (turnTrial && (fresh || mode != Mode::Idle || activeLampTest >= 0 ||
                    now - turnTrialStarted >= turnTrialDuration)) turnTrial = 0;
  const bool extraFresh = extra.kind != cce::Kind::None && now - extraStamp < extraTimeout;
  static uint32_t previousVehicle = 0;
  static bool previousLive = false;
  const bool changed = vehicleGeneration != previousVehicle || (extraOnline && !extraFresh) ||
                       (previousLive && interrupted);
  previousVehicle = vehicleGeneration;
  previousLive = fresh;
  if (changed) {
    drive = {};
    wake = {};
    if (vehicleGeneration != 0 && extraFresh) lighting = {};
    if (!manualOverride) {
      game.gearNumber = 0;
      game.doorOpen = false;
      game.cruiseCandidate = false;
    }
    engineStableSince = 0;
    engineStable = false;
    bench::coastReset(coastDetector);
    bench::startupQuietReset(startupQuiet);
    std::memset(thresholdActive, 0, sizeof(thresholdActive));
    // sentWarningStates survives until each obsolete CC has actually cleared.
  }
  shownGame = snapshot;
  shownExtraStamp = extraStamp;
  lastKind = extra.kind;
  extraOnline = fresh && extraFresh;
  shownExtra = extraFresh ? extra : ExtendedTelemetry{};
  // Received diagnostics remain observable without a base stream. Never
  // apply them or retain an old mode until both inputs are present.
  const ExtendedTelemetry adopted = extraOnline ? extra : ExtendedTelemetry{};
  const uint8_t liveMode = drive.step(now, extraStamp, adopted);
  const auto power = bench::ignition(adopted, snapshot.speedExact, snapshot.rpmExact);
  if (fresh && (mode == Mode::Music || mode == Mode::Tree || mode == Mode::Show))
    start(Mode::Idle, now);
  if (cruiseTestAt && (fresh || now - cruiseTestAt >= 8000)) cruiseTestAt = 0;
  if (!options.ignitionLink) wake = {};
  if (options.ignitionLink && wake.step(now, adopted) && !manualOverride && mode == Mode::Idle)
    bootSequenceDone = false;
  if (refreshLiveState && fresh && !manualOverride) applyTelemetry(game, snapshot);
  refreshLiveState = false;
  if (!manualOverride) game.driveMode = liveMode;
  if (everReceived && !fresh && !manualOverride && !staleResetDone) {
    game.speed = game.rpm = 0;
    game.gear = GearState_Auto_P;
    game.gearNumber = 0;
    clearSignals(game);
    staleResetDone = true;
    // Damage and opening states belong to the car that was being driven; drop
    // them together with the other latched values.
    bench::coastReset(coastDetector);
    edActive = edAuto = false;
  }
  if (lastCanAck && now - lastCanAck > 1500) {
    canReadySince = 0;
    bootSequenceDone = false;
    gearboxWakeHandled = false;
    if (bootSequenceActive) start(Mode::Idle, now);
  }
  const bool selfTestUnsafe = fresh && (snapshot.speedExact > 0.5f || snapshot.rpmExact >= 400 ||
      (extraOnline && ((has(extra, cce::ValidEngine) && extra.engineRunning == 1) ||
                       (has(extra, cce::ValidIgnition) && extra.ignitionLevel < 2))));
  if (selfTestUnsafe) {
    bootSequenceDone = true;
    if (bootSequenceActive) start(Mode::Idle, now);
  }
  // A boot-time self test must never run while the car is rolling, while the
  // user has taken manual control, or while a single-lamp test is in progress.
  // The bench button is an explicit demo, so only motion and a lamp test stop it.
  const bool selfTestMoving = fresh && snapshot.speedExact > 0.5f;
  if (manualOverride || activeLampTest >= 0 || selfTestManual || (mode != Mode::Idle && !bootSequenceActive))
    bootSequenceDone = true;
  if (mode == Mode::SelfTest &&
      (selfTestMoving || activeLampTest >= 0 ||
       (!selfTestManual && (selfTestUnsafe || manualOverride)))) {
    start(Mode::Idle, now);
  }
  if (settings.bootSequence > 0 && !bootSequenceDone && canReadySince && now - canReadySince >= 4000 && now - lastCanAck < 600 &&
      mode == Mode::Idle && !manualOverride && activeLampTest < 0 &&
      !selfTestUnsafe) {
    start(Mode::SelfTest, now);
    bootSequenceActive = bootSequenceDone = true;
  }
  if (mode == Mode::Show ? show.expired(now) : mode != Mode::Idle && now - started >= duration())
    start(Mode::Idle, now);
  if (fresh && mode != Mode::Replay && now - lastSample >= sampleInterval) {
    history[head] = snapshot;
    head = (head + 1) % sampleCapacity;
    count = min(count + 1, sampleCapacity);
    lastSample = now;
  }
  if (now - lastCanSample >= 500) {
    lastCanSample = now;
    txErrors = controller->errorCountTX();
    rxErrors = controller->errorCountRX();
    errorFlags = controller->getError();
  }
  if (!gearboxWakeHandled && canReadySince && now - canReadySince >= 1200) {
    gearboxWakeHandled = true;
    if (!fresh) drivetrainClears = gearboxClearFrames;
  }
  if (fresh) drivetrainClears = 0;
  if (drivetrainClears && now - lastDrivetrainClear >= 120) {
    const auto id = gearboxWarningIds[(gearboxClearFrames - drivetrainClears) % sizeof(gearboxWarningIds)];
    if (sendCheckControl(id, false)) --drivetrainClears;
    lastDrivetrainClear = now;
  }
  if (metricFramesRemaining && now - lastMetricFrame >= 750) {
    uint8_t metric[] = {unitsLanguage, 18, unitsTrial, 0, 0, 0, 0, 0};
    metricSent = controller->sendMsgBuf(0x291, 0, sizeof(metric), metric) == CAN_OK || metricSent;
    --metricFramesRemaining;
    lastMetricFrame = now;
  }
  if (activeLampTest >= 0 && (fresh || mode != Mode::Idle || now - lampTestStarted >= lampTestDuration)) {
    endLampTest();
  }
  if ((activeLampTest == autoStartStopTest || startStopClearAttempts) && now - lastStartStopFrame >= 200) {
    // BMW_6WA_Controller_ESP32, send30b(). Candidate for the basic F10 cluster.
    uint8_t payload[8] = {0, 0, 0, static_cast<uint8_t>(activeLampTest == autoStartStopTest ? 4 : 2)};
    const byte result = controller->sendMsgBuf(0x30B, 0, sizeof(payload), payload);
    if (activeLampTest != autoStartStopTest) {
      if (result == CAN_OK) startStopClearAttempts = 0;
      else --startStopClearAttempts;
    }
    lastStartStopFrame = now;
  }

  GameState output = game;
  const bool liveValues = mode == Mode::Idle && !manualOverride && fresh;
  const bool standby = options.ignitionLink && liveValues && !power.powered;
  owner = mode != Mode::Idle ? modeName() : activeLampTest >= 0 ? "lamp" :
          manualOverride ? (originalManual ? "original" : "manual") :
          fresh ? "game" : everReceived ? "timeout" : "idle";
  ignitionState = mode != Mode::Idle ? "demo" : manualOverride ? "manual" :
                  fresh ? power.state : everReceived ? "timeout" : "idle";
  driveSource = mode != Mode::Idle ? "demo" : manualOverride ? "manual" : drive.source;
  if (!manualOverride) output.driveMode = liveMode;
  if (liveValues) {
    // Read raw low beam before applying lamp mappings, overrides or stage lighting.
    const bool known = options.followLights && (output.highBeam || (shownExtra.flagsKnown & cce::FlagLowBeam));
    const int manual = nightActive ? settings.night : settings.day;
    output.backlightBrightness = lighting.step(now, known, output.highBeam || (shownExtra.flags & cce::FlagLowBeam),
                                               manual, settings.day, settings.night);
    output.ignition = power.powered;
  } else {
    lighting = {};
  }
  const bool applyExtra = extraOnline && liveValues && !standby;
  static int lastLiveBrightness = 100;
  if (liveValues) lastLiveBrightness = standby ? 0 : output.backlightBrightness;
  if (mode != Mode::Idle) {
    renderDemo(output, now - started);
  } else if (everReceived && !fresh && !manualOverride) {
    const unsigned long fading = min(now - previousPacket - telemetryTimeout, fadeDuration);
    output.speed = output.rpm = 0;
    output.gear = GearState_Auto_P;
    output.gearNumber = 0;
    clearSignals(output);
    output.backlightBrightness = lastLiveBrightness * (fadeDuration - fading) / fadeDuration;
    output.ignition = lastLiveBrightness && fading < fadeDuration;
  }
  if (applyExtra) applyExtended(output, extra);
  // Mix after CCE gear/mode resolution, before gain and threshold processing.
  // Ignition standby, lost telemetry, demos and lamp tests take priority.
  appliedMix = liveValues && !standby && activeLampTest < 0 ? mixMask : 0;
  if (appliedMix & MixDrive) {
    output.driveMode = lastManual.driveMode;
    driveSource = "manual";
  }
  if (appliedMix & MixGear) {
    output.gear = lastManual.gear;
    output.gearNumber = lastManual.gearNumber;
  }
  if (appliedMix & MixOil) output.oilTemperature = lastManual.oil;
  if (appliedMix & MixFuel) output.fuelQuantity = lastManual.fuel;
  if (activeLampTest >= 0) {
    output.ignition = true;
    output.backlightBrightness = game.backlightBrightness;
    clearSignals(output);
    output.cruiseCandidate = false;
  }
  if (standby) {
    clearSignals(output);
    output.gear = GearState_Blank;
    output.gearNumber = 0;
    output.backlightBrightness = 0;
  }

  // Fine-grained values for the 0x1A1 / 0x0F3 frames. Demo and manual modes keep
  // the integer values they already render, so their behaviour is unchanged.
  const float speedFactor = game.configuration.speedCorrectionFactor;
  const float rpmFactor = game.configuration.rpmCorrectionFactor;
  fineSpeed = bench::boundedGauge((liveValues ? snapshot.speedExact : output.speed) * speedFactor, settings.speedMax);
  fineRpm = bench::boundedGauge((liveValues ? snapshot.rpmExact : output.rpm) * rpmFactor, settings.rpmMax);
  static bench::GaugeSmoother speedSmoother, rpmSmoother;
  static GearState previousGear = GearState_Blank;
  static uint8_t previousGearNumber = 0;
  if (changed || !liveValues || !output.ignition || output.gear != previousGear || output.gearNumber != previousGearNumber) {
    speedSmoother.active = rpmSmoother.active = false;
  }
  previousGear = output.gear;
  previousGearNumber = output.gearNumber;
  if (liveValues && output.ignition) {
    fineSpeed = speedSmoother.step(now, fineSpeed, settings.speedSmoothing * 20, 8);
    fineRpm = rpmSmoother.step(now, fineRpm, settings.rpmSmoothing * 20, 400);
  }
  if (appliedMix & MixSpeed) {
    fineSpeed = bench::boundedGauge(lastManual.speed * speedFactor, settings.speedMax);
    speedSmoother.active = false;
  }
  if (appliedMix & MixRpm) {
    fineRpm = bench::boundedGauge(lastManual.rpm * rpmFactor, settings.rpmMax);
    rpmSmoother.active = false;
  }
  if (standby) fineSpeed = 0;
  if ((liveValues && power.stopped) || (manualOverride && mode == Mode::Idle && !output.ignition)) {
    fineRpm = 0;
    rpmSmoother.active = false;
  }
  static bench::GaugeSmoother fuelSmoother;
  if (!liveValues || changed || (appliedMix & MixFuel)) fuelSmoother.active = false;
  if (liveValues && !(appliedMix & MixFuel))
    output.fuelQuantity = static_cast<int>(0.5f + fuelSmoother.step(now, output.fuelQuantity, 900, 5));
  fineValid = true;

  static bool previouslyAwake = false;
  if (output.ignition && !previouslyAwake && settings.metric && !metricFramesRemaining) {
    unitsTrial = metricUnit;
    unitsLanguage = savedLanguage;
    metricFramesRemaining = 12;
  }
  previouslyAwake = output.ignition;

  shownSpeed = static_cast<int>(fineSpeed);
  shownRpm = static_cast<int>(fineRpm);
  // The driver receives the final frame too. Its gauge hooks preserve sub-unit
  // precision and its distance counter must not apply speedGain a second time.
  output.speed = shownSpeed;
  output.rpm = shownRpm;
  output.configuration.speedCorrectionFactor = 1.0f;
  output.configuration.rpmCorrectionFactor = 1.0f;
  uint64_t warnings = 0;
  if (applyExtra) {
    // Explicit faults only. The stock game uses DL_OILWARN for oil temperature
    // and DL_BATTERY for a stopped engine, neither proves component failure.
    constexpr uint8_t faultCodes[] = {34, 212, 213, 39, 24, 70, 35};
    const uint8_t enabled = extra.faults & extra.faultsKnown & options.faultMask;
    for (unsigned i = 3; i < sizeof(faultCodes); ++i)
      if (enabled & (1u << i)) warnings |= warningMask(faultCodes[i]);
    constexpr uint8_t doorCodes[] = {0, 14, 16, 17};
    constexpr uint8_t tyreCodes[] = {139, 143, 141, 140};
    if ((settings.openingsGame & 4) && has(extra, cce::ValidDoors) && !(lampOverrides & bench::bit64(8))) {
      for (unsigned i = 1; i < 4; ++i) if (extra.openings & (1u << i)) warnings |= warningMask(doorCodes[i]);
    }
    if ((settings.openingsGame & 1) && has(extra, cce::ValidHood) && (extra.openings & cce::openingHood))
      warnings |= warningMask(18);
    if ((settings.openingsGame & 2) && has(extra, cce::ValidTrunk) && (extra.openings & cce::openingTrunk))
      warnings |= warningMask(19);
    if (extra.tyresKnown) {
      if (settings.tyreIndividual) {
        for (unsigned i = 0; i < 4; ++i) if (extra.tyres & (1u << i)) warnings |= warningMask(tyreCodes[i]);
      }
      if (settings.tyreGlobal && extra.tyres) warnings |= warningMask(142);
    }
  }
  const bool extraFlags = applyExtra && has(extra, cce::ValidFlags);
  cruiseCue = extraFlags && (extra.flags & cce::FlagCruise);
  const bool rulesEnabled = !standby && activeLampTest < 0 && mode == Mode::Idle && (fresh || manualOverride);
  const bool dscOff = rulesEnabled && output.ignition &&
      (applyExtra && extra.kind == cce::Kind::Cce4
         ? (extra.stabilityKnown & extra.stability & 1) != 0 : output.driveMode == dscOffMode);
  const bool dscAvailable = rulesEnabled && fresh && !manualOverride && output.ignition && !dscOff;
  const bool dscSignal = dscAvailable && output.offroadLight;
  static bool dscIntervening = false;
  static unsigned long dscStarted = 0;
  static unsigned long dscLastSignal = 0;
  if (changed) dscIntervening = false;
  if (dscSignal) {
    if (!dscIntervening) dscStarted = now;
    dscLastSignal = now;
  }
  // Brief gaps in individual brake or traction pulses must not restart the flash.
  dscIntervening = dscAvailable &&
      (dscSignal || (dscIntervening && now - dscLastSignal < dscInterventionGap));
  if (dscOff) warnings |= warningMask(36);
  shiftTarget = bench::shiftThreshold(shownExtra, applyExtra && options.autoShift, settings.rpmMax, settings.shift);
  shiftCue = rulesEnabled && output.ignition && shiftTarget > 0 && shownRpm >= shiftTarget;

  if (edProbeUntil && static_cast<int32_t>(now - edProbeUntil) >= 0) edProbeUntil = 0;
  // EfficientDynamics: the official OutGauge throttle/brake fields are the data
  // source, so no extra telemetry field is needed (or added).
  if (mode != Mode::Idle || activeLampTest >= 0) {
    edActive = edAuto = false;
    bench::coastReset(coastDetector);
  } else if (settings.edMode == 1) {
    edActive = true;
    edAuto = false;
  } else if (settings.edMode == 2 && liveValues && !power.stopped) {
    edAuto = bench::coastStep(coastDetector, now, snapshot.throttle, snapshot.brake, snapshot.speed,
                              snapshot.rpm);
    edActive = edAuto || edProbeUntil != 0;
  } else {
    edActive = edProbeUntil != 0;
    edAuto = false;
    bench::coastReset(coastDetector);
  }

  if (mode == Mode::SelfTest) {
    if (settings.bootSequence >= 2 || selfTestManual) {
      const int stage = bench::selfTestLampStageIndex(now - started);
      for (int s = 0; s <= stage; ++s) warnings |= bench::selfTestLampBatch(s, bootWarningLampCount);
      for (size_t i = 0; i < bootWarningLampCount; ++i)
        if (!warningLamps[i].verified) warnings &= ~bench::bit64(i);
    }
  } else if (mode == Mode::Show) {
    if (showAccent) warnings |= warningMask(showAccent);
  } else if (activeLampTest < 0 && mode == Mode::Tree) {
    const unsigned int stage = (now - started) / treeStep;
    if (stage != treeWarningStage) {
      treeWarningStage = stage;
      treeWarningPattern = warningMask(treeWarnings[(treeOffset + stage * 7) % treeWarningCount]);
      const int bursts = 3 + random(3);
      for (int i = 0; i < bursts; ++i) treeWarningPattern |= warningMask(treeWarnings[random(treeWarningCount)]);
    }
    warnings = treeWarningPattern;
  } else if (rulesEnabled && fresh && !manualOverride) {
    bool signals[sourceCount] = {};
    for (size_t i = 0; i < displayLampCount; ++i) {
      signals[i] = output.*(displayLamps[i].member);
      output.*(displayLamps[i].member) = false;
    }
    const uint8_t linked = applyExtra ? extra.faultsKnown & extra.faults & options.faultMask : 0;
    signals[9] = (linked & 2) || (options.legacyWarnings && (snapshot.lights & 0x100));
    // Ignition-on charge indicator is a lamp check, never a battery fault.
    const bool chargeCheck = applyExtra && extra.kind == cce::Kind::Cce4 &&
        (options.faultMask & 4) && (extra.powertrain == 1 || extra.powertrain == 2) &&
        has(extra, cce::ValidIgnition) && extra.ignitionLevel == 2 &&
        has(extra, cce::ValidEngine) && extra.engineRunning == 0;
    signals[10] = chargeCheck || (linked & 4) || (options.legacyWarnings && (snapshot.lights & 0x200));
    signals[dscSource] = lampConfig.targets[dscSource] == lampSources[dscSource].target
        ? dscIntervening && (now - dscStarted) / dscBlinkHalfPeriod % 2 == 0
        : dscSignal;
    signals[11] = snapshot.lights & 0x400;
    signals[12] = extraFlags && (extra.flags & cce::FlagAbsIntervention);
    signals[13] = (linked & 1) || (extraFlags && extra.kind != cce::Kind::Cce4 &&
                                   (extra.flags & cce::FlagCheckEngine));
    signals[14] = settings.autoHoldMode == 1 && extraFlags && (extra.flags & cce::FlagAutoHold);
    signals[15] = cruiseCue && (options.cruiseLink || lampConfig.targets[15] != cruiseLampId);
    signals[16] = shiftCue;
    output.cruiseCandidate = false;
    for (size_t i = 0; i < sourceCount; ++i) {
      if (signals[i]) lightTarget(output, warnings, lampConfig.targets[i]);
    }
  } else if (shiftCue) {
    lightTarget(output, warnings, lampConfig.targets[16]);
  }

  // Auto Hold follows the game only when selected. The
  // standstill simulation is opt-in and marked as simulated in the UI.
  autoHoldAction = 0;
  const uint8_t autoHoldCode = settings.autoHoldMode == 2 ? 58 : 57;
  static bool simHoldArmed = false;
  static unsigned long simHoldSince = 0;
  const bool simHoldEligible = settings.autoHoldMode == 3 && rulesEnabled && fresh && !manualOverride &&
                               output.ignition && snapshot.speedExact < 0.1f && snapshot.brake > 0;
  if (changed) simHoldArmed = false;
  if (simHoldEligible && !simHoldArmed) simHoldSince = now;
  simHoldArmed = simHoldEligible;
  bool autoHoldOn = false;
  if (settings.autoHoldMode == 1 || settings.autoHoldMode == 2) {
    autoHoldOn = extraFlags && (extra.flags & cce::FlagAutoHold);
  } else if (settings.autoHoldMode == 3) {
    autoHoldOn = simHoldArmed && now - simHoldSince >= 2000;
  }
  if (autoHoldOn && (settings.autoHoldMode != 1 || lampConfig.targets[14] == warningTarget(57))) {
    if (settings.autoHoldMode != 1) warnings |= warningMask(autoHoldCode);
    autoHoldAction = autoHoldCode;
  }

  for (size_t i = 0; i < lampConfig.count; ++i) {
    const auto& rule = lampConfig.rules[i];
    const int reading = rule.flags & thresholdRpm ? shownRpm : shownSpeed;
    const int hysteresis = rule.flags & thresholdRpm ? 50 : 2;
    const bool wasActive = thresholdActive[i];
    thresholdActive[i] = rulesEnabled &&
        (reading >= rule.value || (thresholdActive[i] && reading > max(0, rule.value - hysteresis)));
    if (!thresholdActive[i]) continue;
    if (!wasActive) thresholdStarted[i] = now;
    if (!(rule.flags & thresholdBlink) || (now - thresholdStarted[i]) % blinkPeriod(rule) < blinkPeriod(rule) / 2)
      lightTarget(output, warnings, rule.target);
  }
  if (mode == Mode::Idle) {
    if (cruiseTestAt && now - cruiseTestAt < 8000 && !fresh) {
      output.cruiseCandidate = true;
      output.ignition = true;
    }
    if (cruiseOverridden) {
      output.cruiseCandidate = manualCruise;
      if (!fresh && manualCruise) output.ignition = true;
    }
  }
  shownCruiseLamp = output.cruiseCandidate;
  shownEd = edActive;
  if (dscOff) output.offroadLight = false;
  if (mode == Mode::Idle && (lampOverrides || requestedWarnings)) {
    if (!fresh && (lampStates || requestedWarnings || activeLampTest >= 0)) {
      output.ignition = true;
      output.backlightBrightness = game.backlightBrightness;
    }
    for (size_t i = 0; i < displayLampCount; ++i) {
      const uint64_t bit = bench::bit64(i);
      if (lampOverrides & bit) output.*(displayLamps[i].member) = (lampStates & bit) != 0;
    }
  }
  shownTurnRequest = output.leftTurningIndicator | (output.rightTurningIndicator << 1);
  if (turnTrial && !quietTurn) {
    output.ignition = true;
    output.leftTurningIndicator = true;
    output.rightTurningIndicator = false;
    output.turnVariant = turnTrial;
  } else if (quietTurn) {
    output.leftTurningIndicator = output.rightTurningIndicator = false;
  }
  shownTurnOutput = output.leftTurningIndicator | (output.rightTurningIndicator << 1);

  // Startup silent window. Only bench artefacts are cleared, and only while the
  // engine signal is not stable, no real brake fault is reported and the user
  // has not taken manual control.
  bool brakeFault = output.absLight;
  for (size_t i = 0; i < sizeof(quietBrakeIds); ++i) {
    brakeFault = brakeFault || (((automaticWarnings & ~warningOverrides) | requestedWarnings) & warningMask(quietBrakeIds[i])) != 0 ||
                 (warnings & warningMask(quietBrakeIds[i])) != 0;
  }
  const bool engineSignal = applyExtra && has(extra, cce::ValidEngine) && extra.engineRunning == 1;
  if (liveValues && !power.stopped && (engineSignal || snapshot.rpm >= 400)) {
    if (!engineStableSince) engineStableSince = now;
    if (now - engineStableSince >= 500) engineStable = true;
  } else {
    engineStableSince = 0;
    engineStable = false;
  }
  if (applyExtra && (extra.faultsKnown & extra.faults & 0x10)) brakeFault = true;
  if (settings.startupQuiet && canReadySince && mode == Mode::Idle && activeLampTest < 0 && !manualOverride) {
    // The pass only starts once the cluster has answered on CAN, otherwise the
    // clear frames would be sent before the instrument is powered.
    const int quietId = bench::startupQuietStep(startupQuiet, now, engineStable, brakeFault, manualOverride);
    if (quietId >= 0 && !sendCheckControl(static_cast<uint8_t>(quietId), false)) --startupQuiet.cursor;
  } else {
    bench::startupQuietReset(startupQuiet);
  }

  updateWarningLamps(now, warnings, mode != Mode::Idle);
  shownLampStates = 0;
  for (size_t i = 0; i < displayLampCount; ++i) {
    if (output.*(displayLamps[i].member)) shownLampStates |= bench::bit64(i);
  }
  output.suppressDistanceCounting = mode != Mode::Idle || manualOverride || (appliedMix & MixSpeed) || activeLampTest >= 0 || standby;
  output.oilTemperature = constrain(output.oilTemperature + settings.oilOffset, -40, settings.oilMax);
  output.fuelQuantity = map(constrain(output.fuelQuantity, 0, 100), 0, 100, settings.fuelEmpty, settings.fuelFull);
  shownOil = output.oilTemperature;
  shownFuel = output.fuelQuantity;
  if (manualOverride) lastManual.capture(game);
  shownDriveMode = output.driveMode;
  shownBrightness = output.backlightBrightness;
  shownAbs = output.absLight;
  shownIgnition = output.ignition;
  shownGear = output.gear;
  shownGearNumber = output.gearNumber;

  serviceButton(now);
  if (game.buttonEventToProcess != 0) {
    if (game.buttonEventToProcess != 1 || requestButton(now, settings.btnPulse, 1)) {
      game.buttonEventToProcess = 0;
    }
    output.buttonEventToProcess = game.buttonEventToProcess;
  }
  serviceKeepAlive(now);
  return output;
}
