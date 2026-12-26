"""Canonical CarCluster Extension (CCE) test vectors.

The same bytes are used by tools/bench_tests.py and quoted in
docs/CCE-protocol.md, so the document cannot drift away from the tests.

Run `python tools/cce_vectors.py` to print them.
"""

import struct

CCE1 = "<4sHBBHBB"        # magic, flags, openings, gear, cruiseKmh, gearNumber, reserved
CCE2 = "<4sHBBHBBBB"      # + ignitionLevel, engineRunning, tyres
CCE3 = "<4sHBBHBBBBHBBH"  # + valid, damage, outsideTempRaw, seq

CCE4 = CCE3 + "IIHH8B"  # session, profile, redline, flagsKnown, capability/mask bytes


def cce1(flags=0x0C80, openings=0x05, gear="D", cruise=0, gear_number=0, reserved=0):
    return struct.pack(CCE1, b"CCE1", flags, openings, ord(gear), cruise, gear_number, reserved)


def cce2(flags=0x0C80, openings=0x05, gear="D", cruise=120, gear_number=3,
         ignition=2, engine=1, tyres=0):
    return struct.pack(CCE2, b"CCE2", flags, openings, ord(gear), cruise, gear_number,
                       ignition, engine, tyres)


def cce3(flags=0x0C8A, openings=0x21, gear="S", cruise=130, gear_number=4,
         ignition=3, engine=1, tyres=0x05, valid=0x07FF, damage=0x01,
         temp_raw=0x6E, seq=1234):
    return struct.pack(CCE3, b"CCE3", flags, openings, ord(gear), cruise, gear_number,
                       ignition, engine, tyres, valid, damage, temp_raw, seq)


def cce4(session=0x12345678, profile=0xDEAD1234, redline=6900, flags_known=0x1FFF,
         powertrain=1, transmission=1, openings_known=0x33, tyres_known=0x05,
         faults_known=0x0F, faults=9, stability_known=1, stability=0, **fields):
    defaults = dict(valid=0x063F, flags=0x80A1, damage=0, temp_raw=0xFF)
    body = cce3(**{**defaults, **fields})
    return b"CCE4" + body[4:] + struct.pack("<IIHH8B", session, profile, redline, flags_known,
                                            powertrain, transmission, openings_known, tyres_known,
                                            faults_known, faults, stability_known, stability)


def encode_temp(celsius: int) -> int:
    """raw = celsius * 2 + 80, clamped to the 0..254 range used on the wire."""
    return max(0, min(254, celsius * 2 + 80))


VECTORS = {
    "cce4_partial": cce4(),
    "cce1_minimal": cce1(),
    "cce2_doors_and_tyres": cce2(openings=0x09, tyres=0x02),
    "cce3_full": cce3(),
    "cce3_doors_only": cce3(openings=0x03, valid=0x0002 | 0x0004 | 0x0001, temp_raw=0xFF),
    # Drive mode lives in flags bits 13..15: Sport (4) here, and the code the
    # cluster cannot render (3) to prove it is read as "not reported".
    "cce3_sport_mode": cce3(flags=0x0C80 | (4 << 13), openings=0x00, gear="D", cruise=0,
                            gear_number=0, ignition=0xFF, engine=0xFF, tyres=0,
                            valid=0x0001, damage=0, temp_raw=0x6E, seq=7),
    "cce3_reserved_mode": cce3(flags=0x0C80 | (3 << 13), openings=0x00, gear="D", cruise=0,
                               gear_number=0, ignition=0xFF, engine=0xFF, tyres=0,
                               valid=0x0001, damage=0, temp_raw=0x6E, seq=8),
}


def drive_mode(payload: bytes) -> int:
    """Mirrors cce::readDriveMode: flags bits 13..15, invalid codes read as 0."""
    if payload[:4] not in (b"CCE3", b"CCE4"):
        return 0
    flags = payload[4] | payload[5] << 8
    mode = (flags >> 13) & 0x7
    return mode if mode in (0, 1, 2, 4, 5, 6, 7) else 0



def hexify(data: bytes) -> str:
    return " ".join(f"{byte:02X}" for byte in data)


if __name__ == "__main__":
    for name, payload in VECTORS.items():
        print(f"{name:24s} len={len(payload):2d}  {hexify(payload)}")
