#include "BenchLogic.h"
#include "BenchProtocol.h"
#include "CRC8.h"

#include <cassert>
#include <fstream>
#include <iterator>
#include <limits>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace {
class Preferences {
 public:
  std::map<std::string, std::vector<uint8_t>> records;

  template <class T>
  void save(const char* key, const T& value, size_t size = sizeof(T)) {
    const auto* bytes = reinterpret_cast<const uint8_t*>(&value);
    records[key].assign(bytes, bytes + size);
  }

  size_t getBytesLength(const char* key) {
    const auto it = records.find(key);
    return it == records.end() ? 0 : it->second.size();
  }

  size_t getBytes(const char* key, void* out, size_t capacity) {
    const auto size = getBytesLength(key);
    if (!size || size > capacity) return 0;
    std::memcpy(out, records.at(key).data(), size);
    return size;
  }
};

uint64_t requestedWarnings = 0, warningOverrides = 0, automaticWarnings = 0;
uint64_t pendingWarnings = 0, sentWarningStates = 0;
size_t warningCursor = 0;
unsigned long lastWarningFrame = 0;
bool nackNext = false;
std::vector<std::pair<uint8_t, bool>> sent;

bool sendCheckControl(uint8_t code, bool on) {
  if (nackNext) {
    nackNext = false;
    return false;
  }
  sent.emplace_back(code, on);
  return true;
}

#include "BenchAudited.inc"

void testConfig() {
  Preferences prefs;
  const LegacySettingsV2 v2{255, 8000, 165, 91, 107, -2, 6, 88, 3500, 94, 21, 1, 0};
  prefs.save("settings-v1", v2, offsetof(LegacySettingsV2, metric));
  loadSettings(prefs);
  assert(settings.speedMax == 255 && settings.rpmGain == 107 && settings.metric == 1);
  assert(settings.bootSequence == 1 && settings.rpmEncoding == 0 && settings.fuelFull == 88);
  prefs.save("settings-v2", v2);
  loadSettings(prefs);
  assert(settings.metric == 0 && settings.oilOffset == -2);
  auto v3 = settings;
  v3.rpmEncoding = 1;
  v3.gaugePeriod = 25;
  prefs.save("settings-v3", v3, offsetof(Settings, speedSmoothing));
  loadSettings(prefs);
  assert(settings.rpmEncoding == 0 && settings.gaugePeriod == 25 && settings.rpmGain == 107);
  auto v4 = settings;
  v4.rpmEncoding = 2;
  v4.speedSmoothing = 2;
  v4.tyreIndividual = 1;
  prefs.save("settings-v4", v4);
  loadSettings(prefs);
  assert(settings.rpmEncoding == 2 && settings.speedSmoothing == 2 && settings.tyreIndividual == 1);
}

void testWarnings() {
  size_t hood = 0, trunk = 0;
  for (size_t i = 0; i < warningLampCount; ++i) {
    if (warningLamps[i].checkControlId == 18) hood = i;
    if (warningLamps[i].checkControlId == 19) trunk = i;
  }
  const auto hoodBit = bench::bit64(hood);
  const auto trunkBit = bench::bit64(trunk);
  nackNext = true;
  updateWarningLamps(20, hoodBit | trunkBit);
  assert(sentWarningStates == 0 && pendingWarnings == (hoodBit | trunkBit));
  updateWarningLamps(40, hoodBit | trunkBit);
  assert(sent.back().first == 19 && sent.back().second);
  updateWarningLamps(60, hoodBit | trunkBit);
  assert(sent.back().first == 18 && sent.back().second);
  warningOverrides = hoodBit;
  updateWarningLamps(80, hoodBit | trunkBit);
  assert(sent.back().first == 18 && !sent.back().second);
  updateWarningLamps(100, 0);
  assert(sent.back().first == 19 && !sent.back().second && sentWarningStates == 0);
}
}  // namespace

int main(int argc, char** argv) {
  testConfig();
  testWarnings();
  const int rpmValues[] = {0, 800, 1000, 2000, 3000, 6000, 6900, 8000};
  const uint16_t original[] = {0x0067, 0x0467, 0x0667, 0x0C67, 0x1267, 0x2567, 0x2B67, 0x3167};
  const uint16_t whole[] = {0x0060, 0x055C, 0x069B, 0x0CD7, 0x1312, 0x25C4, 0x2B60, 0x323B};
  const uint16_t split[] = {0x0067, 0x0567, 0x06A7, 0x0CD7, 0x1317, 0x25C7, 0x2B67, 0x3247};
  for (unsigned i = 0; i < 8; ++i) {
    assert(bench::rpmWord(rpmValues[i], 7, 0) == original[i]);
    assert(bench::rpmWord(rpmValues[i], 7, 1) == whole[i]);
    assert(bench::rpmWord(rpmValues[i], 7, 2) == split[i]);
    for (uint8_t counter = 0; counter < 14; ++counter) {
      assert((bench::rpmWord(rpmValues[i], counter, 2) & 0x0F) == counter);
      assert((bench::rpmWord(rpmValues[i], counter, 2) & 0xFFF0) == (split[i] & 0xFFF0));
    }
  }
  assert(bench::rpmWord(-1, 0, 0) == 0x60);
  assert(bench::rpmWord(std::numeric_limits<float>::quiet_NaN(), 0, 2) == 0x60);
  assert(bench::rpmWord(1e30f, 0, 2) == bench::rpmWord(10000, 0, 2));

  uint8_t sample[96] = {0, 0, 0, 0, 'b', 'e', 'a', 'm'};
  auto setFloat = [&](unsigned offset, float value) { std::memcpy(sample + offset, &value, 4); };
  setFloat(12, 23.5f);
  setFloat(16, 1394.125f);
  float kmh = 0, rpm = 0;
  assert(outgauge::readGauges(sample, 92, kmh, rpm));
  assert(bench::speedWord(kmh) == 5415 && rpm == 1394.125f);
  assert(outgauge::readGauges(sample, 96, kmh, rpm));
  assert(!outgauge::readGauges(sample, 91, kmh, rpm));
  assert(!outgauge::readGauges(sample, 93, kmh, rpm));
  setFloat(12, -0.25f);
  assert(outgauge::readGauges(sample, 96, kmh, rpm) && bench::speedWord(kmh) == 0);
  setFloat(16, std::numeric_limits<float>::infinity());
  assert(!outgauge::readGauges(sample, 96, kmh, rpm));
  sample[4] = 0;
  setFloat(16, 100);
  assert(!outgauge::readGauges(sample, 96, kmh, rpm));

  bench::GaugeSmoother smooth;
  assert(smooth.step(0xFFFFFFF0, 40, 40, 8) == 40);
  assert(smooth.step(0xFFFFFFFC, 44, 40, 8) == 40);
  assert(smooth.step(16, 44, 40, 8) == 42);
  assert(smooth.step(36, 44, 40, 8) == 44);
  assert(smooth.step(37, 20, 40, 8) == 20);
  assert(smooth.step(38, 0, 40, 8) == 0);
  assert(smooth.step(39, 1.5f, 0, 8) == 1.5f);
  smooth.active = false;
  assert(smooth.step(40, 2.5f, 40, 8) == 2.5f);

  CRC8 crc;
  crc.begin();
  const uint8_t revData[] = {0x67, 0x2B, 0xC0, 0xF0, 0, 0xFF, 0xFF};
  const uint8_t speedData[] = {0xC7, 0, 0x19, 0x91};
  const uint8_t distData[] = {0xF0, 0, 0, 0xF2};
  assert(crc.get_crc8(revData, sizeof(revData), 0x7A) == 0xAF);
  assert(crc.get_crc8(speedData, sizeof(speedData), 0xA9) == 0x0E);
  assert(crc.get_crc8(distData, sizeof(distData), 0xDE) == 0xF3);

  bench::ButtonPulse pulse;
  bench::buttonRequest(pulse, 0xFFFFFFF0, 50, 2, 120);
  bool press = false, release = false;
  bench::buttonStep(pulse, 33, press, release);
  assert(!press && !release);
  bench::buttonStep(pulse, 34, press, release);
  assert(!press && release);
  bench::buttonStep(pulse, 154, press, release);
  assert(press && !release);
  bench::buttonStep(pulse, 204, press, release);
  assert(!press && release && !bench::buttonBusy(pulse));

  assert(cce::newerSequence(0, 65535));
  assert(cce::newerSequence(105, 100));
  assert(!cce::newerSequence(99, 100));
  assert(!cce::newerSequence(100, 100));
  assert(!cce::newerSequence(32868, 100));
  const uint8_t cce1[] = {'C','C','E','1',0,0,0,'N',0,0,0,0};
  const uint8_t cce2[] = {'C','C','E','2',0,0,1,'D',0,0,2,2,1,0};
  assert(cce::parse(cce1, sizeof(cce1)).kind == cce::Kind::Cce1);
  assert(cce::parse(cce2, sizeof(cce2)).kind == cce::Kind::Cce2);
  assert(cce::parse(cce2, sizeof(cce2) - 1).kind == cce::Kind::None);

  if (argc == 2) {
    std::ifstream file(argv[1], std::ios::binary);
    const std::vector<uint8_t> data((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    const auto packet = cce::parse(data.data(), data.size());
    assert(packet.kind == cce::Kind::Cce3);
    assert(packet.seq == 1 && packet.openings == 0x25 && packet.tyres == 5);
    assert(packet.gear == 'D' && packet.gearNumber == 3 && packet.cruiseKmh == 72);
    assert(packet.ignitionLevel == 2 && packet.engineRunning == 1);
    assert(packet.has(cce::ValidFlags) && packet.has(cce::ValidDoors) && packet.has(cce::ValidTyres));
    assert(packet.has(cce::ValidOutsideTemp) && cce::decodeOutsideTemp(packet.outsideTempRaw) == -7);
    assert(!packet.has(cce::ValidDamage));
    assert(cce::parse(data.data(), data.size() - 1).kind == cce::Kind::None);
  }
}

