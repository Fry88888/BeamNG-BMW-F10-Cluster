// Offline tests of production show routes, animation and session state.
#include <cassert>
#include <cerrno>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>
#include "BenchShow.h"

struct Output {
  int speed = 0, rpm = 0, oilTemperature = 60, fuelQuantity = 0, backlightBrightness = 0;
  bool ignition = true, handbrake = false, offroadLight = false;
  bool mainLights = false, highBeam = false, frontFogLight = false, rearFogLight = false;
  bool leftTurningIndicator = false, rightTurningIndicator = false;
};
struct Limits { int speedMax = 260, rpmMax = 8000, oilMax = 170, day = 80; };
static Limits settings;
static benchshow::Session show;
static benchshow::Sweep sweep;

enum class Mode { Idle, Tree, Show, Music };
const char* actionError = nullptr;
struct { float speedExact; } latest{};
static Mode mode = Mode::Idle;
static void start(Mode next, unsigned long) {
  if (next != Mode::Show) show.end();
  mode = next;
}
static uint32_t nowMs = 0;
static unsigned long millis() { return nowMs; }
static long random(long) { return 41; }
static unsigned packetGeneration = 0, consumedGeneration = 0, lastPacket = 0, cruiseTestAt = 0;
constexpr unsigned telemetryTimeout = 2000;
static bool everReceived = false, manualLocked = false, manualOverride = false, turnTrial = false;
static int activeLampTest = -1;
#define portENTER_CRITICAL(x)
#define portEXIT_CRITICAL(x)

// The show API accepts unescaped ASCII only. Use string views over the raw
// form and the real BenchFeatures readInteger for its decimal range checks.
struct mg_str { const char* buf; size_t len; };
static mg_str str(const char* buf) { return {buf, std::strlen(buf)}; }
#define mg_str(buf) str(buf)
static mg_str mg_http_var(mg_str body, mg_str name) {
  std::string_view rest(body.buf, body.len);
  while (!rest.empty()) {
    const auto sep = rest.find('&');
    const auto pair = rest.substr(0, sep);
    const auto eq = pair.find('=');
    if (eq != pair.npos && pair.substr(0, eq) == std::string_view(name.buf, name.len))
      return {pair.data() + eq + 1, pair.size() - eq - 1};
    if (sep == rest.npos) break;
    rest.remove_prefix(sep + 1);
  }
  return {};
}
static int mg_http_get_var(const mg_str* body, const char* name, char* dest, size_t size) {
  const auto v = mg_http_var(*body, str(name));
  if (!v.buf || v.len >= size) return -1;
  std::memcpy(dest, v.buf, v.len);
  dest[v.len] = 0;
  return static_cast<int>(v.len);
}
struct mg_connection { int status; char text[256]; };
static void mg_http_reply(mg_connection* c, int code, const char*, const char* format, ...) {
  c->status = code;
  va_list args;
  va_start(args, format);
  std::vsnprintf(c->text, sizeof(c->text), format, args);
  va_end(args);
}
#include "ShowInteger.inc"
#include "BenchShowRoutes.h"

static void request(const std::string& body, int expected, const char* reply = nullptr) {
  mg_connection c{};
  serveShow(&c, {body.data(), body.size()});
  assert(c.status == expected);
  if (reply) assert(std::strcmp(c.text, reply) == 0);
}

static void routes() {
  nowMs = 100;
  request("action=start&extra=1", 400);
  request("action=st%00art", 400);
  request(std::string(193, 'a'), 400);
  activeLampTest = 0;
  request("action=start", 409);
  activeLampTest = -1;
  manualLocked = true;
  request("action=start", 409);
  manualLocked = false;
  turnTrial = true;
  request("action=start", 409);
  turnTrial = false;
  mode = Mode::Tree;
  request("action=start", 409);
  assert(mode == Mode::Tree && !show.id());
  mode = Mode::Idle;
  packetGeneration = 1;
  request("action=start", 409);
  nowMs = 2000;
  request("action=start", 200, "{\"session\":42}");
  request("action=start", 409);
  const std::string frame = "action=frame&session=42&seq=1&ms=0&speed=50&rpm=100&fuel=80&oil=55&light=75&group=2&accent=";
  request(frame + "3", 400);
  request(frame + "1&seq=2", 400);
  request(frame + "1", 200, "OK");
  request(frame + "1", 409);
  request("action=stop&session=43", 409);
  assert(show.id() == 42);
  Output out;
  assert(show.render(out, settings, nowMs + 40) == 58);
  assert(out.rpm == 4000 && out.speed == 65 && out.rightTurningIndicator && out.highBeam);
  assert(!out.leftTurningIndicator && !out.mainLights && out.fuelQuantity == 8);
  assert(show.render(out, settings, nowMs + 400) == 58);
  assert(out.backlightBrightness == 60 && out.rpm == 8000 && out.speed == 130);
  nowMs += 1599;
  request(frame + "1", 409);
  assert(show.id() == 42);
  ++nowMs;
  request(frame + "1", 409);
  assert(mode == Mode::Idle && !show.id());
  request("action=start", 200, "{\"session\":43}");
  request(frame + "1", 409);
  request("action=stop&session=42", 409);
  request("action=stop&session=43", 200);
  request("action=start", 200);
  lastPacket = nowMs;
  request("action=frame&session=44" + frame.substr(frame.find("&seq=")) + "2", 409);
  assert(mode == Mode::Idle && !show.id());
  nowMs += telemetryTimeout;
  for (int i = 45; i < 55; ++i) {
    request("action=start", 200);
    request("action=frame&session=" + std::to_string(i) + frame.substr(frame.find("&seq=")) + "2", 200);
    request("action=stop&session=" + std::to_string(i), 200);
    request("action=frame&session=" + std::to_string(i) + frame.substr(frame.find("&seq=")) + "2", 409);
    assert(!show.id() && mode == Mode::Idle);
  }
}

static void timing() {
  benchshow::Session s;
  const uint32_t t = UINT32_MAX - 55;
  const int id = s.begin(t, benchshow::maxId - 1);
  assert(id == benchshow::maxId);
  assert(!s.begin(t, 0));
  benchshow::Frame frame{100,100,70,60,90,4,1};
  assert(s.accept(t, id, 1, 1200, frame));
  assert(!s.accept(t + 10, id, 2, 1000, frame));
  assert(!s.accept(t + 10, id, 2, 86400001, frame));
  assert(s.position() == 1200);
  frame.speed = 101;
  assert(!s.accept(t + 20, id, 2, 1250, frame));
  frame.speed = 0;
  frame.accent = 2;
  assert(s.accept(t + 40, id, 2, 1250, frame));
  assert(s.sample(t + 40).speed == 50 && s.sample(t + 80).speed == 25);
  assert(s.sample(t + 120).speed == 0 && s.sample(t + 120).accent == 1);
  assert(s.accept(t + 800, id, 3, 2000, frame));
  assert(s.sample(t + 800).accent == 2);
  frame.accent = 0;
  assert(s.accept(t + 840, id, 4, 2050, frame));
  assert(s.sample(t + 840).accent == 0);
  assert(!s.expired(t + 2439));
  assert(s.expired(t + 2440));
  assert(!s.accept(t + 2440, id, 5, 3550, frame));
  assert(!s.sample(t + 2440).group);
  s.end();
  assert(s.begin(t + 2450, 123) == 1);
  for (int group = 0; group <= 4; ++group) {
    frame.group = group;
    assert(s.accept(t + 2500 + group * 100, 1, 1 + group, 100 * group, frame));
    Output out;
    s.render(out, settings, t + 2500 + group * 100);
    assert(out.leftTurningIndicator == out.frontFogLight && out.frontFogLight == out.mainLights);
    assert(out.rightTurningIndicator == out.rearFogLight && out.rearFogLight == out.highBeam);
    assert((out.mainLights || out.highBeam) == (group != 0));
    assert(out.handbrake == (group == 4));
  }
}

static void presets() {
  assert(prepareSweep(str("action=sweep&curve=2&duration=2400&amplitude=70")));
  assert(!prepareSweep(str("action=sweep&curve=1")));
  assert(!prepareSweep(str("action=sweep&curve=2&duration=2400&amplitude=110")));
  assert(sweep.curve == 2 && sweep.duration == 2400 && sweep.amplitude == 70);
  assert(prepareSweep(str("action=sweep")));
  Output out;
  sweep.render(out, settings, 1500);
  assert(out.speed == 234 && out.rpm == 7200 && out.oilTemperature == 148);
  for (int curve = 0; curve < 3; ++curve) {
    sweep.curve = curve;
    for (int t = 0; t <= 3600; ++t) {
      sweep.render(out, settings, t);
      assert(out.speed >= 0 && out.speed <= 234 && out.rpm >= 0 && out.rpm <= 7200);
      assert(out.oilTemperature >= 60 && out.oilTemperature <= 159);
      if (curve == 1) assert(sweep.phase(t, 0) == sweep.phase(t, 2));
      if (curve == 2 && t == 350) assert(out.speed && !out.rpm);
    }
    assert(out.speed == 0 && out.rpm == 0 && out.oilTemperature == 60);
  }
  benchshow::shutdown(out, settings, 12400);
  assert(out.rpm == 800 && out.ignition && out.backlightBrightness == 80);
  benchshow::shutdown(out, settings, 12700);
  assert(out.rpm == 400);
  benchshow::shutdown(out, settings, 13000);
  assert(!out.rpm && !out.ignition && !out.handbrake);
  benchshow::shutdown(out, settings, 14000);
  assert(!out.backlightBrightness);
}

int main() {
  routes();
  timing();
  presets();
  puts("PASS: show routing, conflicts, 10 sessions, expiry, replay rejection, wrap, gauges, lamps, sweep and shutdown");
}
