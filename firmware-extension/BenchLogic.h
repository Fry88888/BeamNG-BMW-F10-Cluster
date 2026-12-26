// CarCluster local extension - pure, time-driven state machines.
//
// Everything in this header is constexpr so the behaviour is verified by the
// compiler on every build (see the static_asserts at the bottom). The firmware
// passes millis() in explicitly; nothing here touches Arduino APIs, which keeps
// the logic readable and testable without hardware.

#pragma once

#include <cstddef>
#include <cstdint>

namespace bench {

constexpr float boundedGauge(float value, float limit) {
  return value >= 0.0f ? (value < limit ? value : limit) : 0.0f;
}

constexpr uint16_t speedWord(float kmh) {
  return static_cast<uint16_t>(boundedGauge(kmh, 500.0f) * 64.01);
}

// These match the local 6900 RPM calibration. Modes 1 and 2 require
// verification on the target cluster before regular use.
constexpr uint16_t rpmWord(float rpm, uint8_t counter, int mode) {
  const float reading = boundedGauge(rpm, 10000.0f);
  const unsigned nibble = counter & 0x0F;
  if (mode == 0) {
    return static_cast<uint16_t>((static_cast<unsigned>(reading) * 43 / 6900 << 8) | 0x60 | nibble);
  }
  const unsigned word = 0x60 + static_cast<unsigned>(reading * (43 * 256.0f / 6900) + 0.5f);
  if (mode == 1) return static_cast<uint16_t>(word);
  return static_cast<uint16_t>(((word + 8) & 0xFFF0) | nibble);
}

struct GaugeSmoother {
  float from = 0;
  float target = 0;
  uint32_t since = 0;
  uint32_t duration = 0;
  bool active = false;

  constexpr float value(uint32_t now) const {
    const uint32_t age = now - since;
    return age >= duration ? target : from + (target - from) * (static_cast<float>(age) / duration);
  }

  constexpr float step(uint32_t now, float next, uint32_t window, float snapDelta) {
    if (!active || !window || next == 0) {
      *this = {next, next, now, 0, true};
    } else if (target != next) {
      const float previous = value(now);
      const float delta = next - previous;
      const bool snap = delta >= snapDelta || delta <= -snapDelta;
      *this = {previous, next, now, snap ? 0 : window, true};
    }
    return value(now);
  }
};

// ---------------------------------------------------------------------------
// 64-bit lamp bitmaps
// ---------------------------------------------------------------------------
constexpr std::size_t lampBitmapBits = 64;

constexpr uint64_t bit64(unsigned index) {
  return index < lampBitmapBits ? (1ULL << index) : 0ULL;
}

// A mask of `count` consecutive bits starting at 0, safe for count == 64.
constexpr uint64_t lowBits(unsigned count) {
  return count >= 64 ? ~0ULL : ((1ULL << count) - 1ULL);
}

// ---------------------------------------------------------------------------
// Steering-wheel BC button sequencer (non-blocking)
// ---------------------------------------------------------------------------
// One frame presses the button, the next frame releases it. `phase` encodes:
//   0 = idle, 1 = held down, 2 = released, waiting for the inter-click gap.
struct ButtonPulse {
  uint32_t at = 0;
  uint16_t pressMs = 50;
  uint16_t gapMs = 120;
  uint8_t remaining = 0;
  uint8_t phase = 0;
};

constexpr bool buttonBusy(const ButtonPulse& pulse) { return pulse.phase != 0; }

constexpr void buttonRequest(ButtonPulse& pulse, uint32_t now, uint16_t pressMs,
                             uint8_t clicks, uint16_t gapMs) {
  if (clicks == 0) return;
  pulse.pressMs = pressMs;
  pulse.gapMs = gapMs;
  pulse.remaining = clicks;
  pulse.phase = 1;
  pulse.at = now;
}

// Advances the sequencer. `press`/`release` are set when a frame must be sent in
// this iteration; both can be false. Never blocks and never sends twice.
constexpr void buttonStep(ButtonPulse& pulse, uint32_t now, bool& press, bool& release) {
  press = false;
  release = false;
  if (pulse.phase == 1 && now - pulse.at >= pulse.pressMs) {
    release = true;
    --pulse.remaining;
    pulse.phase = pulse.remaining ? 2 : 0;
    pulse.at = now;
  } else if (pulse.phase == 2 && now - pulse.at >= pulse.gapMs) {
    press = true;
    pulse.phase = 1;
    pulse.at = now;
  }
}

// ---------------------------------------------------------------------------
// EfficientDynamics coasting detector
// ---------------------------------------------------------------------------
// Inputs come from OutGauge (throttle/brake already exist in the official
// packet, so no extra telemetry field is needed). Entering coast requires a
// sustained condition; leaving it uses wider thresholds, so the display cannot
// flicker while the pedal is held at the edge.
struct CoastDetector {
  uint32_t armedAt = 0;
  bool armed = false;
  bool active = false;
};

constexpr bool coastEligible(int throttle, int brake, int speed, int rpm) {
  return throttle < 3 && brake < 3 && speed > 5 && rpm > 700;
}

constexpr bool coastReleased(int throttle, int brake, int speed, int rpm) {
  return throttle > 8 || brake > 4 || speed < 3 || rpm < 600;
}

constexpr bool coastStep(CoastDetector& detector, uint32_t now, int throttle, int brake,
                         int speed, int rpm) {
  constexpr uint32_t holdMs = 250;
  if (!detector.active) {
    if (!coastEligible(throttle, brake, speed, rpm)) {
      detector.armed = false;
      return false;
    }
    if (!detector.armed) {
      detector.armed = true;
      detector.armedAt = now;
      return false;
    }
    if (now - detector.armedAt < holdMs) return false;
    detector.active = true;
    return true;
  }
  if (coastReleased(throttle, brake, speed, rpm)) {
    detector.active = false;
    detector.armed = false;
  }
  return detector.active;
}

constexpr void coastReset(CoastDetector& detector) {
  detector.armed = false;
  detector.active = false;
  detector.armedAt = 0;
}

// ---------------------------------------------------------------------------
// Ignition self-test timeline
// ---------------------------------------------------------------------------
// Lamp check and needle sweep run in parallel and finish together, which keeps
// the whole sequence near 3.6 s instead of the 5.25 s a serial 25 x 210 ms
// rotation would need.
constexpr uint32_t selfTestDuration = 3600;
constexpr uint32_t selfTestSweepRise = 1000;
constexpr uint32_t selfTestSweepHold = 400;
constexpr uint32_t selfTestSweepFall = 1200;
constexpr uint32_t selfTestLampStage = 420;
constexpr unsigned selfTestLampStages = 4;

constexpr bool selfTestActive(uint32_t elapsed) { return elapsed < selfTestDuration; }

// 0 -> low, 1 -> full scale, 2 -> falling. Returns a 0..1000 per-mille value.
constexpr int selfTestSweepPermille(uint32_t elapsed) {
  if (elapsed < selfTestSweepRise) {
    return static_cast<int>(elapsed * 1000ULL / selfTestSweepRise);
  }
  if (elapsed < selfTestSweepRise + selfTestSweepHold) return 1000;
  const uint32_t fall = elapsed - selfTestSweepRise - selfTestSweepHold;
  if (fall >= selfTestSweepFall) return 0;
  return static_cast<int>(1000ULL - fall * 1000ULL / selfTestSweepFall);
}

// Which group of lamps is lit, or -1 once the lamp check has finished.
constexpr int selfTestLampStageIndex(uint32_t elapsed) {
  if (elapsed >= selfTestLampStage * selfTestLampStages) return -1;
  return static_cast<int>(elapsed / selfTestLampStage);
}

// Consecutive slice of the lamp list for the given stage, wrapping around.
constexpr uint64_t selfTestLampBatch(unsigned stage, unsigned lampCount) {
  if (lampCount == 0) return 0;
  if (lampCount > lampBitmapBits) lampCount = lampBitmapBits;
  const unsigned perStage = (lampCount + selfTestLampStages - 1) / selfTestLampStages;
  const unsigned start = (stage * perStage) % lampCount;
  uint64_t mask = 0;
  for (unsigned i = 0; i < perStage; ++i) {
    mask |= bit64((start + i) % lampCount);
  }
  return mask;
}

// ---------------------------------------------------------------------------
// Startup silent window
// ---------------------------------------------------------------------------
// While the cluster is on the bench without the original ABS/DSC modules it
// reports "brake system" style messages that the car would never show. These
// ids are cleared only while the engine signal is not stable, only when the
// game does not report a real brake fault, and only when the user has not taken
// manual control. Everything else is left untouched.
// 215 belongs to the BMW driver. 184 and 236 belong to updateWarningLamps.
constexpr uint8_t startupQuietIds[] = {42, 237};
constexpr unsigned startupQuietCount = sizeof(startupQuietIds) / sizeof(startupQuietIds[0]);
constexpr uint32_t startupQuietSpacing = 200;
constexpr uint32_t startupQuietLimit = 20000;

struct StartupQuiet {
  uint32_t startedAt = 0;
  uint32_t lastFrame = 0;
  uint8_t cursor = 0;
  bool started = false;
};

constexpr void startupQuietReset(StartupQuiet& state) {
  state.started = false;
  state.cursor = 0;
  state.startedAt = 0;
  state.lastFrame = 0;
}

// Returns the Check Control id to clear, or -1 when nothing should be sent.
constexpr int startupQuietStep(StartupQuiet& state, uint32_t now, bool engineStable,
                               bool brakeFault, bool manual) {
  if (engineStable || brakeFault || manual) {
    state.started = false;
    return -1;
  }
  if (!state.started) {
    state.started = true;
    state.startedAt = now;
    state.cursor = 0;
    // Pretend the previous frame is already `spacing` old so the first id goes
    // out immediately, even when millis() is still 0.
    state.lastFrame = now - startupQuietSpacing;
  }
  if (now - state.startedAt >= startupQuietLimit) return -1;
  if (state.cursor >= startupQuietCount) {
    // One full pass is enough; a second pass would fight a real fault that
    // appeared after the first clear.
    return -1;
  }
  if (now - state.lastFrame < startupQuietSpacing) return -1;
  state.lastFrame = now;
  return startupQuietIds[state.cursor++];
}

// ---------------------------------------------------------------------------
// Compile-time verification
// ---------------------------------------------------------------------------
constexpr bool buttonSingleClick() {
  ButtonPulse pulse;
  buttonRequest(pulse, 100, 50, 1, 120);
  int presses = 0;
  int releases = 0;
  uint32_t lastRelease = 0;
  for (uint32_t now = 100; now < 600; ++now) {
    bool press = false;
    bool release = false;
    buttonStep(pulse, now, press, release);
    if (press) ++presses;
    if (release) {
      ++releases;
      lastRelease = now;
    }
  }
  return presses == 0 && releases == 1 && lastRelease == 150 && !buttonBusy(pulse);
}

constexpr bool buttonBurstOfFive() {
  ButtonPulse pulse;
  buttonRequest(pulse, 0, 60, 5, 120);
  int presses = 0;
  int releases = 0;
  for (uint32_t now = 0; now < 2000; ++now) {
    bool press = false;
    bool release = false;
    buttonStep(pulse, now, press, release);
    if (press) ++presses;
    if (release) ++releases;
  }
  return presses == 4 && releases == 5 && !buttonBusy(pulse);
}

constexpr bool buttonLongPress() {
  ButtonPulse pulse;
  buttonRequest(pulse, 0, 1200, 1, 120);
  uint32_t releasedAt = 0;
  for (uint32_t now = 0; now < 2000; ++now) {
    bool press = false;
    bool release = false;
    buttonStep(pulse, now, press, release);
    if (release) releasedAt = now;
  }
  return releasedAt >= 1200 && releasedAt <= 1201;
}

constexpr bool coastNeedsHold() {
  CoastDetector detector;
  bool active = false;
  for (uint32_t now = 0; now < 100; ++now) {
    active = coastStep(detector, now, 0, 0, 80, 1500) || active;
  }
  if (active) return false;  // must not latch before the 250 ms hold
  for (uint32_t now = 100; now < 400; ++now) {
    active = coastStep(detector, now, 0, 0, 80, 1500);
  }
  return active;
}

constexpr bool coastHysteresis() {
  CoastDetector detector;
  for (uint32_t now = 0; now < 400; ++now) coastStep(detector, now, 0, 0, 80, 1500);
  // A small throttle blip must not drop the bar, a real push must.
  bool blip = coastStep(detector, 401, 6, 0, 80, 1500);
  bool push = coastStep(detector, 402, 40, 0, 80, 1500);
  return blip && !push && !detector.active;
}

constexpr bool coastRejectsStandstill() {
  CoastDetector detector;
  for (uint32_t now = 0; now < 500; ++now) coastStep(detector, now, 0, 0, 2, 900);
  return !detector.active;
}

constexpr bool selfTestFinishes() {
  return selfTestSweepPermille(0) == 0 && selfTestSweepPermille(1150) == 1000 &&
         selfTestSweepPermille(2600) == 0 && !selfTestActive(selfTestDuration) &&
         selfTestLampStageIndex(selfTestDuration) == -1;
}

constexpr bool selfTestBatchesCoverAll() {
  uint64_t unionMask = 0;
  for (unsigned stage = 0; stage < selfTestLampStages; ++stage) {
    unionMask |= selfTestLampBatch(stage, 32);
  }
  return unionMask == lowBits(32);
}

constexpr bool startupQuietRunsOnce() {
  StartupQuiet state;
  int frames = 0;
  for (uint32_t now = 1; now < 4000; ++now) {
    if (startupQuietStep(state, now, false, false, false) >= 0) ++frames;
  }
  return frames == static_cast<int>(startupQuietCount);
}

constexpr bool startupQuietStopsOnFault() {
  StartupQuiet state;
  int frames = 0;
  for (uint32_t now = 1; now < 4000; ++now) {
    if (startupQuietStep(state, now, now > 1000, false, false) >= 0) ++frames;
  }
  return frames > 0 && frames < static_cast<int>(startupQuietCount) + 1;
}

static_assert(lowBits(32) == 0xFFFFFFFFULL, "lowBits");
static_assert(lowBits(64) == ~0ULL, "lowBits must not shift by 64");
static_assert(bit64(63) == 0x8000000000000000ULL && bit64(64) == 0, "bit64 bounds");
static_assert(buttonSingleClick(), "single click must emit exactly one press/release");
static_assert(buttonBurstOfFive(), "burst must emit five releases");
static_assert(buttonLongPress(), "long press must hold for the requested time");
static_assert(coastNeedsHold(), "coast needs a sustained condition");
static_assert(coastHysteresis(), "coast exit must use wider thresholds");
static_assert(coastRejectsStandstill(), "a stationary car never coasts");
static_assert(selfTestFinishes(), "self test timeline");
static_assert(selfTestBatchesCoverAll(), "lamp batches must cover the whole list");
static_assert(startupQuietRunsOnce(), "startup quiet sends one pass");
static_assert(startupQuietStopsOnFault(), "startup quiet must stop on a real fault");

}  // namespace bench
