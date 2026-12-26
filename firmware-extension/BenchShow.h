// Bench-only animations. Callers supply the clock and commit the resulting
// targets through the normal limits, turn mute and Check Control scheduler.
#pragma once
#include <cstdint>

namespace benchshow {
constexpr uint32_t timeout = 1600;
constexpr int maxId = 1000000000;

// Transient settings per sweep. The classic curve keeps the 1.4/0.5/1.7 s
// timing and the slightly smaller oil movement of the original preset.
struct Sweep {
  int curve = 0;
  int duration = 3600;
  int amplitude = 90;

  constexpr bool valid() const {
    return curve >= 0 && curve <= 2 && duration >= 2000 && duration <= 8000 &&
           amplitude >= 30 && amplitude <= 100;
  }

  float phase(uint32_t elapsed, int needle) const {
    if (elapsed >= static_cast<uint32_t>(duration)) return 0;
    const float t = static_cast<float>(elapsed) / duration;
    if (curve == 0) {
      return t < 14.f / 36 ? t * (36.f / 14) : t < 19.f / 36 ? 1 : (1 - t) * (36.f / 17);
    }
    // Leave room for the last needle to return fully to zero.
    const float p = curve == 2 ? (t - 0.10f * needle) / 0.80f : t;
    if (p <= 0 || p >= 1) return 0;
    const float v = p < 0.45f ? p / 0.45f : p > 0.55f ? (1 - p) / 0.45f : 1;
    return v * v * (3 - 2 * v);
  }

  template<class Output, class Limits>
  void render(Output& out, const Limits& limits, uint32_t elapsed) const {
    const float amplitudeScale = amplitude / 100.f;
    out.speed = static_cast<int>(limits.speedMax * amplitudeScale * phase(elapsed, 0));
    out.rpm = static_cast<int>(limits.rpmMax * amplitudeScale * phase(elapsed, 1));
    out.oilTemperature = 60 + static_cast<int>((limits.oilMax - 60) * amplitudeScale *
        (curve == 0 ? 8.f / 9 : 1.f) * phase(elapsed, 2));
  }
};

template<class Output, class Limits>
void shutdown(Output& out, const Limits& limits, uint32_t elapsed) {
  if (elapsed < 12400) return;
  out.rpm = elapsed < 13000 ? 800 * (13000 - elapsed) / 600 : 0;
  out.ignition = elapsed < 13000;
  out.handbrake = out.ignition;
  out.backlightBrightness = elapsed < 14000 ? limits.day * (14000 - elapsed) / 1600 : 0;
}

struct Frame {
  int speed = 0, rpm = 0, fuel = 0, oil = 0, light = 0;
  int group = 0, accent = 0;

  constexpr bool valid() const {
    return speed >= 0 && speed <= 100 && rpm >= 0 && rpm <= 100 &&
           fuel >= 0 && fuel <= 100 && oil >= 0 && oil <= 100 &&
           light >= 0 && light <= 100 && group >= 0 && group <= 4 &&
           accent >= 0 && accent <= 2;
  }
};

class Session {
  int serial = 0;
  bool active = false;
  int seq = 0, ms = 0;
  uint32_t last = 0, accentSince = 0;
  Frame from, target;

  static int mix(int a, int b, uint32_t age, int duration) {
    return age >= static_cast<uint32_t>(duration) ? b :
           (a * (duration - static_cast<int>(age)) + b * static_cast<int>(age) + duration / 2) / duration;
  }

 public:
  int id() const { return active ? serial : 0; }
  int position() const { return active ? ms : 0; }
  bool expired(uint32_t now) const { return !active || now - last >= timeout; }

  // Seed once at boot, then advance even across explicit stops. No frame
  // can create or revive a session. Invalid packets never renew the timeout.
  int begin(uint32_t now, uint32_t seed) {
    if (active) return 0;
    serial = serial ? serial % maxId + 1 : static_cast<int>(seed % maxId) + 1;
    active = true;
    seq = ms = 0;
    last = now;
    accentSince = now - 800;
    from = target = Frame{};
    return serial;
  }

  void end() { active = false; }

  Frame sample(uint32_t now) const {
    if (expired(now)) return {};
    const uint32_t age = now - last;
    return {mix(from.speed, target.speed, age, 80), mix(from.rpm, target.rpm, age, 80),
            mix(from.fuel, target.fuel, age, 400), mix(from.oil, target.oil, age, 400),
            mix(from.light, target.light, age, 80), target.group, target.accent};
  }

  bool accept(uint32_t now, int session, int nextSeq, int nextMs, Frame frame) {
    if (expired(now) || session != serial || nextSeq <= seq || nextSeq > maxId ||
        nextMs < ms || nextMs > 86400000 || !frame.valid()) return false;
    from = sample(now);
    if (frame.accent != target.accent) {
      // A release is never delayed. Repeated accents cannot churn the CC queue.
      if (frame.accent && now - accentSince < 800) frame.accent = target.accent;
      else if (frame.accent) accentSince = now;
    }
    target = frame;
    seq = nextSeq;
    ms = nextMs;
    last = now;
    return true;
  }

  template<class Output, class Limits>
  uint8_t render(Output& out, const Limits& limits, uint32_t now) const {
    const Frame f = sample(now);
    out.speed = limits.speedMax * f.speed / 100;
    out.rpm = limits.rpmMax * f.rpm / 100;
    out.oilTemperature = 60 + (limits.oilMax - 60) * f.oil / 100;
    out.fuelQuantity = f.fuel;
    out.backlightBrightness = limits.day * f.light / 100;
    // Groups retain visible non-turn lamps even when quiet-turn is enabled.
    // Only lamps with an independent light in the 9291408-01 observation log.
    const bool left = f.group == 1 || f.group >= 3;
    const bool right = f.group == 2 || f.group >= 3;
    out.leftTurningIndicator = out.frontFogLight = out.mainLights = left;
    out.rightTurningIndicator = out.rearFogLight = out.highBeam = right;
    out.handbrake = out.offroadLight = f.group == 4;
    return f.accent == 1 ? 58 : f.accent == 2 ? 34 : 0;
  }
};
}  // namespace benchshow
