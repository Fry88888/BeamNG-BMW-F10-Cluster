// Decode actual LuaJIT FFI wire bytes, then replay changed, late and invalid frames.
#include "BenchProtocol.h"
#include <cassert>
#include <cstdio>

int main(int argc, char** argv) {
  using namespace cce;
  assert(argc == 2);
  std::FILE* input = std::fopen(argv[1], "rb");
  assert(input);
  uint8_t bytes[cce4Size + 1]{};
  assert(std::fread(bytes, 1, sizeof(bytes), input) == cce4Size);
  std::fclose(input);
  auto p = parse(bytes, cce4Size);
  assert(p.kind == Kind::Cce4 && p.seq == 1 && p.driveMode == 5);
  assert(p.profile && p.session && p.powertrain == 1 && p.transmission == 1 && p.redline == 6800);
  assert(p.flagsKnown == 265 && p.stabilityKnown == 1 && !p.stability);
  assert(p.openings == 18 && p.openingsKnown == 19 && p.tyres == 1 && p.tyresKnown == 9);
  assert(p.faultsKnown == 9 && p.faults == 0);
  assert(parse(bytes, cce4Size - 1).kind == Kind::None);
  assert(parse(bytes, cce4Size + 1).kind == Kind::None);
  auto invalid = [&](unsigned pos, uint8_t value) {
    const auto saved = bytes[pos];
    bytes[pos] = value;
    assert(parse(bytes, cce4Size).kind == Kind::None);
    bytes[pos] = saved;
  };
  invalid(3, '3'); invalid(15, 0x08); invalid(16, 0x10);
  invalid(29, 0xFF); invalid(31, 0x80); invalid(30, 0);
  invalid(32, 5); invalid(33, 3); invalid(34, 2); invalid(35, 8);
  invalid(36, 128); invalid(37, 2); invalid(38, 2); invalid(39, 2);

  StreamGuard guard;
  auto old = parse(cce3Sample, cce3Size);
  assert(guard.accept(old, 0xFFFFFFE0));
  assert(!guard.accept(old, 0xFFFFFFE1));
  p.seq = 65535;
  assert(guard.accept(p, 0xFFFFFFF0));
  p.seq = 0;
  assert(guard.accept(p, 1));
  assert(!guard.accept(p, 2));
  assert(guard.generation == 2);
  p.seq = 65535;
  assert(!guard.accept(p, 3));
  auto wrongProfile = p;
  ++wrongProfile.profile;
  wrongProfile.seq = 1;
  assert(!guard.accept(wrongProfile, 4));
  const auto first = p;
  for (unsigned i = 1; i <= 12; ++i) {
    const auto prior = p;
    ++p.session;
    if (!p.session) ++p.session;
    p.seq = 1;
    assert(guard.accept(p, 10 + i));
    assert(!guard.accept(prior, 10 + i));
    assert(!guard.accept(first, 10 + i));
    assert(!guard.accept(old, 10 + i));
  }
  assert(guard.generation == 14);
  assert(!guard.accept(p, 1021));
  assert(!guard.accept(p, 1022));
  ++p.seq;
  assert(guard.accept(p, 1022));
  assert(guard.generation == 15);
  assert(guard.accept(old, 2022));
  assert(!guard.accept(p, 2023));
  assert(!guard.accept(Packet{}, 2024));
  assert(!guard.accept(old, 3021));
  assert(guard.accept(old, 3022));  // legacy CCE3 reset allowed after one second
  StreamGuard longGap;
  assert(longGap.accept(p, 0));
  p.seq = 50000;
  assert(!longGap.accept(p, 1091999));
  assert(longGap.accept(p, 1092000));
}
