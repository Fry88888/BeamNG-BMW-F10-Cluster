"""Run production C++ and the packaged BeamNG module with synthetic telemetry."""
from argparse import ArgumentParser
from pathlib import Path
import shlex
import subprocess
import tempfile
from zipfile import ZipFile

from lupa.luajit21 import LuaRuntime


ROOT = Path(__file__).resolve().parents[1]
LUA_ENTRY = "lua/vehicle/protocols/carcluster_9291408.lua"


def load_lua_mod(staging, cce4=False):
    helper = "lua/vehicle/carcluster_openings.lua"
    suffix = "-cce4" if cce4 else ""
    with ZipFile(ROOT / f"beamng-mod/carcluster_9291408{suffix}.zip") as package:
        assert package.namelist() == [LUA_ENTRY, helper]
        for entry in package.namelist():
            data = package.read(entry)
            expected = (ROOT / "beamng-mod" / entry).read_bytes()
            if cce4 and entry == LUA_ENTRY:
                expected = expected.replace(b"local useCCE4 = false", b"local useCCE4 = true")
            assert data == expected
            installed = staging / entry
            installed.parent.mkdir(parents=True, exist_ok=True)
            installed.write_bytes(data)
    lua = LuaRuntime(encoding=None)
    lua.globals().package.path = (staging / "lua/vehicle/?.lua").as_posix().encode() + b";" + lua.globals().package.path
    lua.execute(b"function log() end")
    require = lua.globals().require
    module = require(b"protocols/carcluster_9291408")
    assert module[b"openings"][b"start"] is not None
    return lua, module


def lua_vector(staging):
    lua, module = load_lua_mod(staging)
    fixture = lua.execute(b"""
        electrics = {values = {lowbeam=1, gear="D3", cruiseControlTarget=20, cruiseControlActive=true,
            ignitionLevel=2, engineRunning=true, ambientTemperature=266.15,
            door_FL_coupler_notAttached=1, door_FR_coupler_notAttached=0,
            door_RL_coupler_notAttached=1, door_RR_coupler_notAttached=0,
            hoodLatchCoupler_notAttached=0, trunkCoupler_notAttached=1}}
        wheels = {wheels = {{name="FL", isTireDeflated=true}, {name="FR", isTireDeflated=false},
                            {name="RL", isTireDeflated=true}, {name="RR", isTireDeflated=false}}}
        return function(module)
            local ffi = require("ffi")
            ffi.cdef("typedef struct {" .. module.getStructDefinition() .. "} AuditPacket;")
            local packet = ffi.new("AuditPacket")
            assert(ffi.sizeof(packet) == 20)
            module.fillStruct(packet)
            local vector = ffi.string(packet, 20)
            electrics.values.door_FL_coupler_notAttached = 0
            electrics.values.door_FR_coupler_notAttached = 1
            electrics.values.door_RL_coupler_notAttached = 0
            electrics.values.hoodLatchCoupler_notAttached = 1
            electrics.values.trunkCoupler_notAttached = 0
            module.fillStruct(packet)
            assert(packet.openings == 18)
            assert(math.floor(packet.valid / 2) % 2 == 1)
            assert(math.floor(packet.valid / 512) % 4 == 3)
            electrics.values.gear = "unknown"
            wheels.wheels[4].isTireDeflated = nil
            module.fillStruct(packet)
            assert(packet.gear == 0 and math.floor(packet.valid / 4) % 2 == 0)
            assert(math.floor(packet.valid / 64) % 2 == 0)
            local function openings(values, mask, doors, hood, trunk)
                electrics.values = values
                module.fillStruct(packet)
                assert(packet.openings == mask)
                assert(math.floor(packet.valid / 2) % 2 == doors)
                assert(math.floor(packet.valid / 512) % 2 == hood)
                assert(math.floor(packet.valid / 1024) % 2 == trunk)
            end

            -- Coupe, rear doors missing after switching away from a four-door.
            openings({door_RL_coupler_notAttached=1, door_RR_coupler_notAttached=1}, 12, 1, 0, 0)
            openings({door_L_coupler_notAttached=true, door_R_coupler_notAttached=1,
                      hoodLatchCoupler_notAttached=true, trunkCoupler_notAttached=1}, 51, 1, 1, 1)
            openings({door_L_coupler_notAttached=false, door_R_coupler_notAttached=0}, 0, 1, 0, 0)

            -- One reported door, a malformed value, and a fallback alias.
            openings({door_FL_coupler_notAttached="unknown", door_L_coupler_notAttached=true}, 1, 1, 0, 0)
            openings({door_FL_coupler_notAttached=0/0, door_FR_coupler_notAttached=1}, 2, 1, 0, 0)
            openings({door_FL_coupler_notAttached=0, door_L_coupler_notAttached=1}, 0, 1, 0, 0)
            openings({doorRLLatchCoupler_notAttached=true, doorRRLockCoupler_notAttached=1}, 4, 1, 0, 0)

            -- Hatchback/pickup, split hoods, split rear lids, and barn doors.
            openings({tailgateCoupler_notAttached=1}, 32, 0, 0, 1)
            openings({hoodLatchCouplerL_notAttached=0, hoodLatchCouplerR_notAttached=1,
                      trunkCouplerL_notAttached=0, trunkCouplerR_notAttached=1}, 48, 0, 1, 1)
            openings({barndoor_L_coupler_notAttached=true, barndoor_R_coupler_notAttached=false}, 32, 0, 0, 1)
            openings({hoodLatchCoupler_notAttached=0, hoodCatchCoupler_notAttached=1,
                      tailgateLatchCoupler_notAttached=0, tailgateCatchCoupler_notAttached=1}, 0, 0, 1, 1)
            openings({hoodCatchCoupler_notAttached=1, tailgateCatchCoupler_notAttached=1}, 48, 0, 1, 1)
            openings({cargoDoorRLCoupler_notAttached=1, hoodCatchCoupler_notAttached=math.huge}, 0, 0, 0, 0)
            openings({}, 0, 0, 0, 0)

            electrics = nil
            module.fillStruct(packet)
            assert(packet.magic[0] == 0)
            return vector
        end
    """)
    return fixture(module)


def stage_firmware_logic(staging):
    """Compile the original host-safe functions with NVS and CAN test doubles."""
    source = (ROOT / "firmware-extension/BenchFeatures.cpp").read_text(encoding="utf-8")

    def block(start, stop):
        first = source.index(start)
        return source[first:source.index(stop, first)]

    (staging / "BenchAudited.inc").write_text(
        block("struct Settings {", "// Telemetry snapshots")
        + "\n" + block("bool valid(const Settings&", "void applyLimits(")
        + "\nSettings settings;\nvoid loadSettings(Preferences& prefs) {\n"
        + block("    Settings saved;", "    LampConfig savedLamps;") + "}\n"
        + block("struct WarningLamp {", "constexpr size_t displayLampCount")
        + "\nconstexpr size_t warningLampCount = sizeof(warningLamps) / sizeof(warningLamps[0]);\n"
        + block("void updateWarningLamps(", "void restoreLamps()"),
        encoding="utf-8",
    )



def main():
    cli = ArgumentParser(description=__doc__)
    cli.add_argument("--compiler", default="c++", help='C++ compiler command, e.g. "zig c++"')
    args = cli.parse_args()
    driver = ROOT / "CarCluster/CarCluster/src/Clusters/BMW_F"
    with tempfile.TemporaryDirectory(prefix="cc-audit-") as tmp:
        staging = Path(tmp)
        # CRC8 itself only uses Arduino.h for uint8_t.
        (staging / "Arduino.h").write_text("#include <stdint.h>\n", encoding="ascii")
        stage_firmware_logic(staging)
        packet = staging / "cce3.bin"
        packet.write_bytes(lua_vector(staging))
        lua, module = load_lua_mod(staging)
        diagnostic_tests = (ROOT / "tools/beamng_opening_tests.lua").read_bytes()
        lua.execute(diagnostic_tests)(module)
        protocol_tests = (ROOT / "tools/beamng_protocol_tests.lua").read_bytes()
        for version in (3, 4):
            lua, module = load_lua_mod(staging, version == 4)
            vector = lua.execute(protocol_tests)(module, version)
            if version == 4:
                packet4 = staging / "cce4.bin"
                packet4.write_bytes(vector)
                lua, module = load_lua_mod(staging, True)
                lua.execute(diagnostic_tests)(module)
        test4 = staging / "cce4_tests.exe"
        subprocess.run([
            *shlex.split(args.compiler), "-std=c++17", "-Wall", "-Wextra", "-Werror",
            "-I", str(ROOT / "firmware-extension"), str(ROOT / "tools/cce4_tests.cpp"),
            "-o", str(test4),
        ], check=True)
        subprocess.run([str(test4), str(packet4)], check=True)
        print("PASS: both verified ZIPs, CCE3/4 LuaJIT scenarios, 40-byte C++ parsing and session rejection")
        executable = staging / "audit_tests.exe"
        subprocess.run([
            *shlex.split(args.compiler), "-std=c++17", "-Wall", "-Wextra", "-Werror",
            "-I", str(staging), "-I", str(ROOT / "firmware-extension"), "-I", str(driver),
            str(ROOT / "tools/host_audit_tests.cpp"), str(driver / "CRC8.cpp"), "-o", str(executable),
        ], check=True)
        subprocess.run([str(executable), str(packet)], check=True)
    print("PASS: production OutGauge, gauge encodings, timing, CRC, CCE/LuaJIT, fuzzy openings, diagnostics and profile isolation, warning retry and NVS layout compatibility")


if __name__ == "__main__":
    main()

