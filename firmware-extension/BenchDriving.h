#pragma once
#include "BenchProtocol.h"
#include "BenchLogic.h"

namespace bench {
// Kept outside settings-v4. No telemetry or transient light state is persisted.
struct Options {
  uint8_t followLights = 0;
  uint8_t ignitionLink = 0;
  uint8_t autoShift = 0;
  uint8_t cruiseLink = 0;
  uint8_t faultMask = 0;
  uint8_t legacyWarnings = 0;
  bool valid() const {
    return followLights <= 1 && ignitionLink <= 1 && autoShift <= 1 &&
           cruiseLink <= 1 && faultMask <= 127 && legacyWarnings <= 1;
  }
};
static_assert(sizeof(Options) == 6, "options-v1 layout");

struct Lighting {
  bool requested = false, stable = false;
  uint32_t changed = 0;
  GaugeSmoother dimmer;

  int step(uint32_t now, bool known, bool beam, int manual, int day, int night) {
    if (!known) {
      requested = stable = false;
      changed = now;
    } else if (requested != beam) {
      requested = beam;
      changed = now;
    } else if (now - changed >= 300) {
      stable = requested;
    }
    const int target = known && now - changed >= 300 ? (stable ? night : day) :
                       known && dimmer.active ? static_cast<int>(dimmer.target) : manual;
    return static_cast<int>(0.5f + dimmer.step(now, target, 600, 101));
  }
};

struct DriveMode {
  uint8_t last = 0;
  uint32_t stamp = 0;
  const char* source = "default";
  uint8_t step(uint32_t now, uint32_t received, const cce::Packet& p) {
    if (p.driveMode && p.has(cce::ValidFlags)) {
      stamp = received;
      last = p.driveMode;
      source = "game";
      return last;
    }
    // A missing field can only be bridged within an identified live session.
    // Never extend a DSC OFF request when its source vanishes.
    if (p.session && last && last != 6 && now - stamp < 1000) {
      source = "held";
      return last;
    }
    last = 0;
    source = "default";
    return 2;
  }
};

struct Ignition {
  bool powered, stopped;
  const char* state;
};
inline Ignition ignition(const cce::Packet& p, float speed, float rpm) {
  const bool level = p.has(cce::ValidIgnition) && p.ignitionLevel <= 3;
  if (level && p.ignitionLevel < 2)
    return {false, true, p.ignitionLevel ? "accessory" : "off"};
  const bool measured = p.has(cce::ValidEngine) && p.engineRunning <= 1;
  const bool stopped = measured && !p.engineRunning;
  return {true, stopped, stopped ? (speed > 0.5f ? "coast" : "ready") :
          (measured || rpm >= 400 ? "running" : level ? "ready" : "unknown")};
}

// Once per sustained ignition cycle. Unknown and short OFF pulses do not rearm.
struct Wake {
  uint32_t since = 0;
  bool low = false, armed = false;
  bool step(uint32_t now, const cce::Packet& p) {
    if (!p.has(cce::ValidIgnition) || p.ignitionLevel > 3) {
      low = armed = false;
      return false;
    }
    if (p.ignitionLevel < 2) {
      if (!low) since = now;
      low = true;
      if (now - since >= 600) armed = true;
      return false;
    }
    const bool wake = armed;
    low = armed = false;
    return wake;
  }
};

inline int shiftThreshold(const cce::Packet& p, bool automatic, int limit, int fallback) {
  const int point = p.redline * 95 / 100;
  if (automatic && (p.powertrain == 1 || p.powertrain == 2) &&
      p.redline >= 1000 && point <= limit) return point;
  return fallback;
}
}  // namespace bench
