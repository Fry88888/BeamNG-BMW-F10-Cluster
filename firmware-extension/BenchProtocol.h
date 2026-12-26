// CarCluster local extension - CarCluster Extension (CCE) telemetry packets.
//
// Protocol source of truth: docs/CCE-protocol.md. The parser is deliberately
// strict: a packet that does not match a known revision is dropped instead of
// being partially applied, so a stale or foreign datagram can never move a
// needle or light a lamp.
//
// Byte order is little-endian for every multi-byte field (ESP32 and BeamNG both
// run little-endian; the layout is defined here for documentation purposes).
//
// Layouts (offsets in bytes):
//   CCE1 (12):
//     0 magic "CCE1" | 4 flags:u16 | 6 openings:u8 | 7 gear:u8
//     8 cruiseKmh:u16 | 10 gearNumber:u8 | 11 reserved:u8 (must be 0)
//   CCE2 (14):
//     0 magic "CCE2" | 4 flags:u16 | 6 openings:u8 | 7 gear:u8
//     8 cruiseKmh:u16 | 10 gearNumber:u8 | 11 ignition:u8 | 12 engineRunning:u8
//     13 tyres:u8
//   CCE3 (20):
//     0 magic "CCE3" | 4 flags:u16 | 6 openings:u8 | 7 gear:u8
//     8 cruiseKmh:u16 | 10 gearNumber:u8 | 11 ignition:u8 | 12 engineRunning:u8
//     13 tyres:u8 | 14 valid:u16 | 16 damage:u8 | 17 outsideTempRaw:u8
//     18 seq:u16
//
// In CCE1/CCE2 every field is implicitly valid (that is how those revisions were
// already deployed). CCE3 adds an explicit `valid` bitmask so "the game says the
// value is false" and "the game cannot report this value" stay distinguishable.
//
// Bits 13..15 of `flags` carry the BMW drive mode code that 0x3A7 needs. They
// were unused in CCE1..CCE3, so this stays a 20-byte CCE3 packet: an old mod
// simply leaves them at 0, and an old firmware ignores them because it only
// tests the individual light bits.

#pragma once

#include <cmath>
#include <cstddef>
#include <cstring>
#include <cstdint>

namespace cce {

constexpr std::size_t cce1Size = 12;
constexpr std::size_t cce2Size = 14;
constexpr std::size_t cce3Size = 20;
constexpr std::size_t cce4Size = 40;
constexpr std::size_t maxSize = cce4Size;

enum class Kind : uint8_t { None, Cce1, Cce2, Cce3, Cce4 };

// Bit positions of CCE2/CCE3 `flags`. Bits 13..15 carry the drive mode code and
// are decoded by readDriveMode() instead of being read as individual lights.
enum Flag : uint16_t {
  FlagLowBeam = 1u << 0,
  FlagFrontFog = 1u << 1,
  FlagRearFog = 1u << 2,
  FlagCheckEngine = 1u << 3,
  FlagLeftStalk = 1u << 4,
  FlagRightStalk = 1u << 5,
  FlagHazards = 1u << 6,
  FlagCruise = 1u << 7,
  FlagStability = 1u << 8,
  FlagTraction = 1u << 9,
  FlagAutoHold = 1u << 10,
  FlagStalkAvailable = 1u << 11,
  FlagAbsIntervention = 1u << 12,
};

// Drive mode codes accepted by the 9291408 cluster (0x3A7 byte 3). The sender
// packs one of them into `flags` bits 13..15; 0 means "no mode reported", and
// 3 is not a value any F-series cluster renders, so it also means "unknown".
constexpr uint16_t driveModeShift = 13;
constexpr uint16_t driveModeMask = 0x7u << driveModeShift;

constexpr bool driveModeValid(uint8_t mode) {
  return mode == 0 || mode == 1 || mode == 2 || mode == 4 || mode == 5 ||
         mode == 6 || mode == 7;
}

constexpr uint8_t readDriveMode(uint16_t flags) {
  const auto mode = static_cast<uint8_t>((flags & driveModeMask) >> driveModeShift);
  return driveModeValid(mode) ? mode : 0;
}

// CCE3 `valid`: which of the following fields the sender actually measured.
// Doors, hood and boot have separate bits: a car that exposes doors but no hood
// key must not make the cluster clear a hood message it never reported.
enum Valid : uint16_t {
  ValidFlags = 1u << 0,
  ValidDoors = 1u << 1,
  ValidGear = 1u << 2,
  ValidCruise = 1u << 3,
  ValidIgnition = 1u << 4,
  ValidEngine = 1u << 5,
  ValidTyres = 1u << 6,
  ValidDamage = 1u << 7,
  ValidOutsideTemp = 1u << 8,
  ValidHood = 1u << 9,
  ValidTrunk = 1u << 10,
};
constexpr uint16_t validMask = 0x07FF;

constexpr bool newerSequence(uint16_t incoming, uint16_t previous) {
  const auto delta = static_cast<uint16_t>(incoming - previous);
  return delta != 0 && delta < 0x8000;
}

// CCE3 `damage` bits. Only bits observed to be meaningful in BeamNG are used;
// the firmware never maps a damage bit to a lamp unless the user enables it.
enum Damage : uint8_t {
  DamageEngineOverheat = 1u << 0,
  DamageTransmission = 1u << 1,
  DamageFuelSystem = 1u << 2,
  DamageBattery = 1u << 3,
};

// `outsideTempRaw` encoding: raw = celsius * 2 + 80, 0xFF = not available.
constexpr uint8_t outsideTempUnavailable = 0xFF;
constexpr int outsideTempMin = -40;
constexpr int outsideTempMax = 87;

constexpr uint8_t encodeOutsideTemp(int celsius) {
  return (celsius < outsideTempMin || celsius > outsideTempMax)
             ? outsideTempUnavailable
             : static_cast<uint8_t>(celsius * 2 + 80);
}

constexpr int decodeOutsideTemp(uint8_t raw) {
  return raw == outsideTempUnavailable ? 0 : (static_cast<int>(raw) - 80) / 2;
}

struct Packet {
  Kind kind = Kind::None;
  uint16_t flags = 0;
  uint8_t openings = 0;
  uint8_t gear = 0;
  uint16_t cruiseKmh = 0;
  uint8_t gearNumber = 0;
  uint8_t ignitionLevel = 0xFF;
  uint8_t engineRunning = 0xFF;
  uint8_t tyres = 0;
  uint16_t valid = 0;
  uint8_t damage = 0;
  uint8_t outsideTempRaw = outsideTempUnavailable;
  uint16_t seq = 0;
  uint8_t driveMode = 0;
  uint32_t session = 0, profile = 0;
  uint16_t redline = 0, flagsKnown = 0;
  uint8_t powertrain = 0, transmission = 0;
  uint8_t openingsKnown = 0, tyresKnown = 0;
  uint8_t faultsKnown = 0, faults = 0;
  uint8_t stabilityKnown = 0, stability = 0;

  constexpr bool has(Valid bit) const { return (valid & bit) != 0; }
  constexpr bool hasDriveMode() const { return driveMode != 0; }
};

constexpr uint8_t openingDoorFrontLeft = 1u << 0;
constexpr uint8_t openingDoorFrontRight = 1u << 1;
constexpr uint8_t openingDoorRearLeft = 1u << 2;
constexpr uint8_t openingDoorRearRight = 1u << 3;
constexpr uint8_t openingHood = 1u << 4;
constexpr uint8_t openingTrunk = 1u << 5;
constexpr uint8_t openingAllDoors = 0x0F;
constexpr uint8_t openingKnown = 0x3F;

constexpr bool gearLetterValid(uint8_t gear) {
  return gear == 0 || gear == 'P' || gear == 'R' || gear == 'N' || gear == 'D' ||
         gear == 'S' || gear == 'M';
}

constexpr uint16_t read16(const uint8_t* data, std::size_t offset) {
  return static_cast<uint16_t>(data[offset] | (data[offset + 1] << 8));
}

constexpr uint32_t read32(const uint8_t* data, std::size_t offset) {
  return read16(data, offset) | (uint32_t(read16(data, offset + 2)) << 16);
}

// Classification + validation in one pass. Returns Kind::None for anything that
// is not a well-formed CCE datagram of a known revision.
constexpr Packet parse(const uint8_t* data, std::size_t length) {
  Packet packet;
  if (data == nullptr || length < cce1Size) return packet;
  const bool magic3 = data[0] == 'C' && data[1] == 'C' && data[2] == 'E' && data[3] == '3';
  const bool magic2 = data[0] == 'C' && data[1] == 'C' && data[2] == 'E' && data[3] == '2';
  const bool magic1 = data[0] == 'C' && data[1] == 'C' && data[2] == 'E' && data[3] == '1';
  if (data[0] == 'C' && data[1] == 'C' && data[2] == 'E' &&
      data[3] == '4' && length == cce4Size) packet.kind = Kind::Cce4;
  else if (magic3 && length == cce3Size) packet.kind = Kind::Cce3;
  else if (magic2 && length == cce2Size) packet.kind = Kind::Cce2;
  else if (magic1 && length == cce1Size) packet.kind = Kind::Cce1;
  else return packet;

  packet.flags = read16(data, 4);
  packet.driveMode = readDriveMode(packet.flags);
  packet.openings = data[6];
  packet.gear = data[7];
  packet.cruiseKmh = read16(data, 8);
  packet.gearNumber = data[10];
  if (packet.kind != Kind::Cce1) {
    packet.ignitionLevel = data[11];
    packet.engineRunning = data[12];
    packet.tyres = data[13];
  } else if (data[11] != 0) {
    return Packet{};
  }
  if (packet.kind == Kind::Cce3 || packet.kind == Kind::Cce4) {
    packet.valid = read16(data, 14);
    packet.damage = data[16];
    packet.outsideTempRaw = data[17];
    packet.seq = read16(data, 18);
  } else {
    // CCE1/CCE2 carry no validity mask: treat every field as measured, except
    // hood/trunk which those revisions never had.
    packet.valid = ValidFlags | ValidGear | ValidCruise;
    packet.openings = data[6] & openingAllDoors;
    if (packet.kind == Kind::Cce2) packet.valid |= ValidIgnition | ValidEngine | ValidTyres;
    packet.valid |= ValidDoors;
  }

  if ((packet.openings & ~openingKnown) != 0) return Packet{};
  if (!gearLetterValid(packet.gear)) return Packet{};
  if (packet.cruiseKmh > 300) return Packet{};
  if (packet.gearNumber > 9) return Packet{};
  if (packet.ignitionLevel > 3 && packet.ignitionLevel != 0xFF) return Packet{};
  if (packet.engineRunning > 1 && packet.engineRunning != 0xFF) return Packet{};
  if ((packet.tyres & 0xF0) != 0) return Packet{};
  if (packet.kind == Kind::Cce3 || packet.kind == Kind::Cce4) {
    if ((packet.valid & ~validMask) != 0) return Packet{};
    if ((packet.damage & 0xF0) != 0) return Packet{};
    if (packet.has(ValidOutsideTemp) && packet.outsideTempRaw == outsideTempUnavailable) return Packet{};
  }
  if (!packet.has(ValidFlags)) packet.driveMode = 0;
  if (packet.kind == Kind::Cce4) {
    packet.session = read32(data, 20);
    packet.profile = read32(data, 24);
    packet.redline = read16(data, 28);
    packet.flagsKnown = read16(data, 30);
    packet.powertrain = data[32];
    packet.transmission = data[33];
    packet.openingsKnown = data[34];
    packet.tyresKnown = data[35];
    packet.faultsKnown = data[36];
    packet.faults = data[37];
    packet.stabilityKnown = data[38];
    packet.stability = data[39];
    if (!packet.session || packet.powertrain > 4 || packet.transmission > 2 ||
        (packet.redline && (packet.redline < 500 || packet.redline > 20000)) ||
        (packet.openingsKnown & ~openingKnown) || (packet.openings & ~packet.openingsKnown) ||
        (packet.tyresKnown & ~0x0F) || (packet.tyres & ~packet.tyresKnown) ||
        (packet.flagsKnown & ~0x1FFF) || (packet.flags & ~driveModeMask & ~packet.flagsKnown) ||
        (packet.faultsKnown & ~0x7F) || (packet.faults & ~packet.faultsKnown) ||
        (packet.stabilityKnown & ~1) || (packet.stability & ~packet.stabilityKnown) ||
        (!packet.has(ValidFlags) && (packet.flagsKnown || packet.flags)) ||
        packet.has(ValidDoors) != ((packet.openingsKnown & openingAllDoors) != 0) ||
        packet.has(ValidHood) != ((packet.openingsKnown & openingHood) != 0) ||
        packet.has(ValidTrunk) != ((packet.openingsKnown & openingTrunk) != 0) ||
        packet.has(ValidTyres) != (packet.tyresKnown == 0x0F)) return Packet{};
  } else {
    // A zero in a legacy group cannot prove that a particular door exists.
    if (packet.has(ValidDoors)) packet.openingsKnown = packet.openings & openingAllDoors;
    if (packet.has(ValidHood)) packet.openingsKnown |= openingHood;
    if (packet.has(ValidTrunk)) packet.openingsKnown |= openingTrunk;
    if (packet.has(ValidTyres)) packet.tyresKnown = 0x0F;
    if (packet.has(ValidFlags)) packet.flagsKnown = 0x1FFF;
  }
  return packet;
}

// One selected extension protocol at a time. Call under the telemetry lock.
// Rejected frames never update freshness, sequence, or the adopted session.
struct StreamGuard {
  uint32_t generation = 0;

  bool accept(const Packet& p, uint32_t now) {
    if (p.kind == Kind::None) return false;
    const bool fresh = kind != Kind::None && uint32_t(now - last) < 1000;
    if (fresh && p.kind < kind) return false;
    const bool changed = kind != p.kind || session != p.session;
    if (p.kind == Kind::Cce4) {
      for (uint32_t id : retired) if (p.session == id) return false;
      if (!changed && p.profile != profile) return false;
    }
    // Only legacy CCE3 can restart its counter without changing session.
    // At 30 Hz it takes >18 minutes to cross half the 16-bit sequence space.
    const bool ordered = fresh || (p.kind == Kind::Cce4 && uint32_t(now - last) < 1092000);
    if (!changed && ordered && p.kind >= Kind::Cce3 && !newerSequence(p.seq, seq)) return false;
    if (changed || !fresh) ++generation;
    if (changed && kind == Kind::Cce4) {
      retired[next] = session;
      next = (next + 1) % 16;
    }
    last = now;
    kind = p.kind;
    session = p.session;
    profile = p.profile;
    seq = p.seq;
    return true;
  }

 private:
  Kind kind = Kind::None;
  uint32_t last = 0, session = 0, profile = 0;
  uint32_t retired[16]{};
  uint16_t seq = 0;
  uint8_t next = 0;
};

// --- compile-time contract ---------------------------------------------------
// Wire images. They are never used to read a packet (the parser works on raw
// bytes so unaligned datagrams are safe), but the compiler checks that the
// documented offsets match the declared layout.
#pragma pack(push, 1)
struct WireCce1 {
  char magic[4];
  uint16_t flags;
  uint8_t openings;
  uint8_t gear;
  uint16_t cruiseKmh;
  uint8_t gearNumber;
  uint8_t reserved;
};
struct WireCce2 {
  char magic[4];
  uint16_t flags;
  uint8_t openings;
  uint8_t gear;
  uint16_t cruiseKmh;
  uint8_t gearNumber;
  uint8_t ignitionLevel;
  uint8_t engineRunning;
  uint8_t tyres;
};
struct WireCce3 {
  char magic[4];
  uint16_t flags;
  uint8_t openings;
  uint8_t gear;
  uint16_t cruiseKmh;
  uint8_t gearNumber;
  uint8_t ignitionLevel;
  uint8_t engineRunning;
  uint8_t tyres;
  uint16_t valid;
  uint8_t damage;
  uint8_t outsideTempRaw;
  uint16_t seq;
};
struct WireCce4 {
  WireCce3 common;
  uint32_t session;
  uint32_t profile;
  uint16_t redline;
  uint16_t flagsKnown;
  uint8_t powertrain;
  uint8_t transmission;
  uint8_t openingsKnown;
  uint8_t tyresKnown;
  uint8_t faultsKnown;
  uint8_t faults;
  uint8_t stabilityKnown;
  uint8_t stability;
};
#pragma pack(pop)

static_assert(sizeof(WireCce4) == cce4Size, "CCE4 wire size");
static_assert(offsetof(WireCce4, session) == 20, "CCE4 session offset");
static_assert(offsetof(WireCce4, profile) == 24, "CCE4 profile offset");
static_assert(offsetof(WireCce4, redline) == 28, "CCE4 redline offset");
static_assert(offsetof(WireCce4, flagsKnown) == 30, "CCE4 flagsKnown offset");
static_assert(offsetof(WireCce4, powertrain) == 32, "CCE4 powertrain offset");
static_assert(offsetof(WireCce4, transmission) == 33, "CCE4 transmission offset");
static_assert(offsetof(WireCce4, openingsKnown) == 34, "CCE4 openingsKnown offset");
static_assert(offsetof(WireCce4, tyresKnown) == 35, "CCE4 tyresKnown offset");
static_assert(offsetof(WireCce4, faultsKnown) == 36, "CCE4 faultsKnown offset");
static_assert(offsetof(WireCce4, faults) == 37, "CCE4 faults offset");
static_assert(offsetof(WireCce4, stabilityKnown) == 38, "CCE4 stabilityKnown offset");
static_assert(offsetof(WireCce4, stability) == 39, "CCE4 stability offset");


static_assert(sizeof(WireCce1) == cce1Size, "CCE1 wire size");
static_assert(sizeof(WireCce2) == cce2Size, "CCE2 wire size");
static_assert(sizeof(WireCce3) == cce3Size, "CCE3 wire size");
static_assert(offsetof(WireCce3, flags) == 4, "CCE3 flags offset");
static_assert(offsetof(WireCce3, openings) == 6, "CCE3 openings offset");
static_assert(offsetof(WireCce3, gear) == 7, "CCE3 gear offset");
static_assert(offsetof(WireCce3, cruiseKmh) == 8, "CCE3 cruise offset");
static_assert(offsetof(WireCce3, gearNumber) == 10, "CCE3 gearNumber offset");
static_assert(offsetof(WireCce3, ignitionLevel) == 11, "CCE3 ignition offset");
static_assert(offsetof(WireCce3, engineRunning) == 12, "CCE3 engine offset");
static_assert(offsetof(WireCce3, tyres) == 13, "CCE3 tyres offset");
static_assert(offsetof(WireCce3, valid) == 14, "CCE3 valid offset");
static_assert(offsetof(WireCce3, damage) == 16, "CCE3 damage offset");
static_assert(offsetof(WireCce3, outsideTempRaw) == 17, "CCE3 temperature offset");
static_assert(offsetof(WireCce3, seq) == 18, "CCE3 sequence offset");

inline constexpr uint8_t cce3Sample[cce3Size] = {
    'C', 'C', 'E', '3', 0x80, 0x0C, 0x21, 'D', 0x64, 0x00,
    0x04, 0x02, 0x01, 0x05, 0xFF, 0x01, 0x00, 0x6E, 0x10, 0x00};

static_assert(cce3Size == 20, "CCE3 must stay 20 bytes");
static_assert(cce1Size == 12 && cce2Size == 14, "CCE1/CCE2 sizes are frozen");
static_assert(sizeof(Packet) >= 18, "Packet must hold every CCE3 field");

// Sun roof is not modelled; the parser must reject a frame that sets it.
inline constexpr uint8_t cce3UnknownOpening[cce3Size] = {
    'C', 'C', 'E', '3', 0, 0, 0x40, 0, 0, 0, 0, 0xFF, 0xFF, 0, 0, 0, 0, 0xFF, 0, 0};
static_assert(parse(cce3Sample, cce3Size).kind == Kind::Cce3, "CCE3 must parse");
static_assert(parse(cce3Sample, cce3Size).openings == 0x21, "openings must survive");
static_assert(parse(cce3Sample, cce3Size).gear == 'D', "gear letter must survive");
static_assert(parse(cce3Sample, cce3Size).seq == 16, "sequence must be little-endian");
static_assert(parse(cce3Sample, cce3Size).outsideTempRaw == 0x6E, "temperature offset");
static_assert(parse(cce3UnknownOpening, cce3Size).kind == Kind::None, "unknown opening bits rejected");
static_assert(parse(cce3Sample, cce3Size - 1).kind == Kind::None, "truncated CCE3 rejected");
static_assert(parse(cce3Sample, cce2Size).kind == Kind::None, "length must match the magic");
static_assert(encodeOutsideTemp(-40) == 0 && encodeOutsideTemp(0) == 80, "temperature encoding");
static_assert(decodeOutsideTemp(encodeOutsideTemp(-7)) == -7, "temperature round trip");
static_assert(encodeOutsideTemp(88) == outsideTempUnavailable, "range clamp");

// Drive mode rides in flags bits 13..15. Comfort (2) and Sport (4) must survive
// the round trip, and 3 must read as "not reported" without losing the packet.
inline constexpr uint8_t cce3ComfortMode[cce3Size] = {
    'C', 'C', 'E', '3', 0x00, 0x40, 0x00, 'P', 0, 0, 0, 0xFF, 0xFF, 0, ValidFlags, 0, 0, 0xFF, 0, 0};
inline constexpr uint8_t cce3SportMode[cce3Size] = {
    'C', 'C', 'E', '3', 0x00, 0x80, 0x00, 'P', 0, 0, 0, 0xFF, 0xFF, 0, ValidFlags, 0, 0, 0xFF, 0, 0};
inline constexpr uint8_t cce3ReservedMode[cce3Size] = {
    'C', 'C', 'E', '3', 0x00, 0x60, 0x00, 'P', 0, 0, 0, 0xFF, 0xFF, 0, ValidFlags, 0, 0, 0xFF, 0, 0};

static_assert(parse(cce3ComfortMode, cce3Size).driveMode == 2, "comfort mode survives");
static_assert(parse(cce3SportMode, cce3Size).driveMode == 4, "sport mode survives");
static_assert(parse(cce3ReservedMode, cce3Size).kind == Kind::Cce3, "code 3 must not drop the packet");
static_assert(parse(cce3ReservedMode, cce3Size).driveMode == 0, "code 3 reads as not reported");
static_assert(readDriveMode(cce3Sample[4] | (cce3Sample[5] << 8)) == 0, "no mode in the legacy sample");
static_assert(!driveModeValid(3) && driveModeValid(7), "mode table");

}  // namespace cce


// BeamNG OutGauge, with the optional trailing 32-bit protocol ID.
namespace outgauge {
inline float readFloat(const uint8_t* data, std::size_t offset) {
  float value;
  std::memcpy(&value, data + offset, sizeof(value));
  return value;
}

inline bool readGauges(const uint8_t* data, std::size_t size, float& kmh, float& rpm) {
  if (!data || (size != 92 && size != 96) || std::memcmp(data + 4, "beam", 4) != 0) return false;
  const float metresPerSecond = readFloat(data, 12);
  const float revolutions = readFloat(data, 16);
  if (!std::isfinite(metresPerSecond) || !std::isfinite(revolutions)) return false;
  kmh = (metresPerSecond < 0 ? 0 : metresPerSecond > 500.0f / 3.6f ? 500.0f / 3.6f : metresPerSecond) * 3.6f;
  rpm = revolutions < 0 ? 0 : revolutions > 20000 ? 20000 : revolutions;
  return true;
}
}  // namespace outgauge
