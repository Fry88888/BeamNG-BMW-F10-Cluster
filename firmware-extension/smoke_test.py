"""Check the installed bench firmware. Run while the physical instrument is unpowered."""

import argparse
import gzip
import json
import socket
import struct
import threading
import time
from pathlib import Path
import urllib.error
import urllib.parse
import urllib.request


def wait_for(read, predicate, description, seconds=6):
    deadline = time.monotonic() + seconds
    last_timeout = None
    while time.monotonic() < deadline:
        try:
            value = read()
            if predicate(value):
                return value
        except TimeoutError as error:
            last_timeout = error
        except urllib.error.URLError as error:
            if not isinstance(error.reason, TimeoutError):
                raise
            last_timeout = error
        time.sleep(0.25)
    raise AssertionError(f"Timed out waiting for {description}") from last_timeout


def test(host, simulate, snapshots=None):
    opener = urllib.request.build_opener(urllib.request.ProxyHandler({}))
    base = f"http://{host}"

    def request(path, data=None, as_json=False):
        body = None if data is None else (
            json.dumps(data).encode() if as_json else urllib.parse.urlencode(data).encode())
        headers = {"X-CarCluster-Bench": "1"} if body is not None else {"Accept-Encoding": "gzip"}
        if as_json:
            headers["Content-Type"] = "application/json"
        with opener.open(urllib.request.Request(base + path, body, headers), timeout=9) as response:
            payload = response.read()
            return gzip.decompress(payload) if response.headers.get("Content-Encoding") == "gzip" else payload

    def status():
        return json.loads(request("/api/bench/status"))

    def action(name):
        request("/api/bench/action", {"action": name})

    def settings(data):
        request("/api/bench/settings", data)

    page = request("/bench").decode()
    assert "仪表控制台" in page and "逐项灯光测试" in page and "油表标定" in page and "油表诊断" not in page
    assert "M Performance" in page and 'href="/">原版界面' in page
    home = request("/").decode()
    assert 'href="/bench"' in home and "扩展控制台" in home and "M Performance" not in home
    assert "speed" in json.loads(request("/api/state"))
    initial = status()
    def record(name, state):
        if snapshots:
            with snapshots.open("a", encoding="utf8") as output:
                print(json.dumps({"stage": name, "status": state}, ensure_ascii=False), file=output)

    record("initial", initial)
    before = initial["settings"]
    old_lamps = {
        "targets": [source["target"] for source in initial["lampSources"]],
        "rules": [{key: rule[key] for key in ("rpm", "value", "target", "blink", "periodMs")} for rule in initial["thresholds"]],
    }
    old_curve = initial["fuelCalibration"]
    saved = dict(before, speedMax=220, rpmMax=7000, oilMax=160, shift=2500,
                 speedGain=100, rpmGain=100, oilOffset=0, fuelEmpty=0, fuelFull=100)

    saved.update(bootSequence=0, speedSmoothing=0, rpmSmoothing=0, edMode=0, autoHoldMode=0,
                 openingsGame=0, tyreIndividual=0, tyreGlobal=0, keepAlive=0, rpmEncoding=0, gaugePeriod=40)
    if initial["mode"] != "idle" or initial["manual"] or initial["lampTest"] >= 0 or 0 <= initial["age"] < 2000:
        raise RuntimeError("End demos, release manual control and stop game telemetry before the USB test")
    try:
        action("stop")
        action("live")
        settings(saved)
        assert status()["settings"] == saved
        assert status()["options"] == initial["options"]
        try:
            settings(dict(saved, oilMax=300))
        except urllib.error.HTTPError as error:
            assert error.code == 400
        else:
            raise AssertionError("The firmware accepted an out-of-range oil temperature limit")
        assert status()["settings"] == saved
        print("Settings: valid values accepted, invalid values rejected")

        def get_lamp(name):
            return next(lamp for lamp in status()["lamps"] if lamp["name"] == name)

        def get_lamp_state(state, lamp_id):
            return next(lamp["on"] for lamp in state["lamps"] if lamp["id"] == lamp_id)

        high_beam = get_lamp("远光")["id"]
        lamp_setup = {
            # Isolate the fixture from the user's custom remaps (including ABS).
            "targets": [0, 1, 2, 3, 4, 5, 6, 7, 8, 13, 14, -1, -1, 9, 28, 49, -1],
            "rules": [{"rpm": 0, "value": 38, "target": high_beam},
                      {"rpm": 1, "value": 2400, "target": high_beam}],
        }
        request("/api/bench/lamp-config", lamp_setup, as_json=True)
        curve = {"empty": 9400, "half": 4400, "full": 1040}
        request("/api/bench/fuel-calibration", curve)
        manual = {"speed": 38, "rpm": 2400, "oil": 104, "fuel": 61, "gear": 4}
        request("/api/bench/manual", manual)
        result = wait_for(status, lambda s: s["manualLocked"] and s["rpm"] == 2400 and s["oil"] == 104, "manual RPM and oil temperature")
        assert result["gear"] == result["manualValues"]["gear"] == 4
        assert result["lamps"][high_beam]["on"] and all(rule["active"] for rule in result["thresholds"])
        def expected_raw(percent):
            if percent <= 50:
                return curve["empty"] - ((curve["empty"] - curve["half"]) * percent // 50)
            return curve["half"] - ((curve["half"] - curve["full"]) * (percent - 50) // 50)

        raw = expected_raw(result["fuel"])
        fuel_frame = [raw & 0xFF, raw >> 8] * 2 + [0]
        wait_for(status, lambda s: s["fuelOutput"]["bytes"] == fuel_frame, "manual fuel frame")
        request("/api/bench/manual", dict(manual, speed=34, rpm=2200, gear=0))
        wait_for(status, lambda s: not s["lamps"][high_beam]["on"] and s["gear"] == 0,
                 "thresholds clear and gear hidden")
        cruise_lamp = get_lamp("定速巡航灯")["id"]
        lamp_setup["rules"].append({"rpm": 0, "value": 30, "target": cruise_lamp, "blink": True, "periodMs": 1200})
        request("/api/bench/lamp-config", lamp_setup, as_json=True)
        assert status()["thresholds"][2]["periodMs"] == 1200
        for on in (True, False, True):
            wait_for(status, lambda s: s["thresholds"][2]["active"] and get_lamp_state(s, cruise_lamp) == on,
                     f"cruise blink phase {on}")
        steering = result["steeringCommands"]
        action("steering")
        wait_for(status, lambda s: s["steeringCommands"] > steering, "queued BC button delivery")
        action("live")
        assert not status()["manualLocked"]
        print("Manual controls: fuel, gear, steady and blinking threshold lamps, BC event and live release passed")

        for name in ("远光", "机油压力"):
            lamp = get_lamp(name)
            request("/api/bench/lamp", {"id": lamp["id"], "on": 1})
            wait_for(status, lambda s: get_lamp_state(s, lamp["id"]), "lamp on")
            request("/api/bench/lamp", {"id": lamp["id"], "on": 0})
            wait_for(status, lambda s: not get_lamp_state(s, lamp["id"]), "lamp off")
        action("lamp-reset")
        assert not get_lamp("远光")["override"]
        print("Individual lamp controls: production lamp override, candidate warning, and reset passed")

        def lamp_test(lamp_id):
            request("/api/bench/lamp-test", {"id": lamp_id})

        distant = get_lamp("车距警告（CC 69）")
        assert distant["checkControlId"] == 69
        request("/api/bench/lamp", {"id": distant["id"], "on": 1})
        wait_for(status, lambda s: get_lamp_state(s, distant["id"]), "warning on")
        lamp_test(distant["id"])
        observed = wait_for(status, lambda s: s["lampTest"] == distant["id"], "extended warning")
        assert observed["lamps"][distant["id"]]["on"]
        high_beam = get_lamp("远光")["id"]
        lamp_test(high_beam)
        observed = wait_for(status, lambda s: s["lampTest"] == high_beam, "isolated high beam")
        assert observed["lamps"][high_beam]["on"] and not observed["lamps"][distant["id"]]["on"]
        action("stop")
        assert status()["lampTest"] == -1 and not get_lamp("远光")["override"]
        assert get_lamp(distant["name"])["override"]
        action("lamp-reset")
        start_stop = observed["startStopLampId"]
        lamp_test(start_stop)
        wait_for(status, lambda s: s["lampTest"] == start_stop, "automatic start/stop candidate")
        time.sleep(12)
        wait_for(status, lambda s: s["lampTest"] == -1, "lamp test auto stop")
        print("Lamp test: warning, isolated switching, stop and 12-second timeout passed")

        action("calibrate")
        wait_for(status, lambda s: s["mode"] == "calibrate" and s["speed"] == 40, "first calibration point")
        wait_for(status, lambda s: s["speed"] == 80, "second calibration point")
        wait_for(status, lambda s: s["speed"] == 120, "third calibration point")
        print("Calibration: three points reached")

        action("stop")
        action("sweep")
        wait_for(status, lambda s: s["mode"] == "sweep" and s["rpm"] > 0, "moving sweep")
        wait_for(status, lambda s: s["mode"] == "idle", "sweep auto stop")
        action("tree")
        wait_for(status, lambda s: s["mode"] == "tree" and int(s["gameWarnings"], 16).bit_count() >= 3 and
                 s["speed"] > 20 and s["rpm"] > 500 and s["oil"] > 65 and s["fuel"] != 50,
                 "light show warnings and moving needles")
        time.sleep(15)
        wait_for(status, lambda s: s["mode"] == "idle" and not int(s["gameWarnings"], 16), "light show auto stop")
        action("drive")
        wait_for(status, lambda s: s["mode"] == "drive" and s["speed"] > 0, "demo moving")
        action("stop")
        wait_for(status, lambda s: s["mode"] == "idle", "manual stop")
        print("Demo controls: sweep, light show, demo drive, and stop passed")

        request("/api/bench/music", {"left": 70, "right": 45})
        wait_for(status, lambda s: s["mode"] == "music" and s["speed"] > 0 and s["rpm"] > 0,
                 "stereo music needle output")
        wait_for(status, lambda s: s["mode"] == "idle", "music watchdog")
        print("Music: stereo targets and timeout passed")

        if simulate:
            packet = bytearray(96)
            packet[4:8] = b"beam"
            packet[10] = 3
            for offset, value in [(12, 20), (16, 2700), (24, 88), (28, 0.42), (36, 96)]:
                struct.pack_into("<f", packet, offset, value)
            struct.pack_into("<I", packet, 44, 0x720)

            def send_packet_burst():
                with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sender:
                    for _ in range(16):
                        sender.sendto(packet, (host, 1102))
                        time.sleep(0.035)

            lamp_test(get_lamp("远光")["id"])
            send_packet_burst()
            wait_for(status, lambda s: s["lampTest"] == -1, "lamp test cancelled by live telemetry")
            try:
                lamp_test(get_lamp("远光")["id"])
            except urllib.error.HTTPError as error:
                assert error.code == 400
            else:
                raise AssertionError("The firmware accepted a lamp test while live telemetry was active")

            request("/api/bench/manual", manual)
            send_packet_burst()
            state = wait_for(status, lambda s: 0 <= s["age"] < 2000, "game data during manual hold")
            assert state["manualLocked"] and state["rpm"] == 2400 and state["oil"] == 104
            action("live")
            send_packet_burst()

            def matches_telemetry(result):
                return result["fuel"] == 42 and result["oil"] == 96 and result["rpm"] == 2700

            actual = wait_for(status, matches_telemetry, "synthetic fuel, oil and RPM", 3)
            assert actual["speed"] == 72 and actual["shiftCue"]
            wait_for(status, lambda s: s["fuelOutput"]["raw"] == expected_raw(42), "game fuel frame")
            assert "制动稳定系统／ABS" not in actual["gameWarningNames"]
            assert json.loads(request("/api/state"))["left_indicator"]
            lamp_setup["targets"][12] = high_beam
            lamp_setup["rules"] = []
            request("/api/bench/lamp-config", lamp_setup, as_json=True)
            extended = struct.pack("<4sHBBHBB", b"CCE1", 0x188B, 6, ord("S"), 88, 4, 0)
            def matches_extension(result):
                return (result["extraOnline"] and result["openings"] & 15 == 6
                        and not result["hood"] and not result["trunk"] and result["gearCode"] == ord("S")
                        and result["gear"] == 15 and result["displayGearNumber"] == 4
                        and result["cruiseCue"] and result["cruiseKmh"] == 88
                        and "发动机故障" in result["gameWarningNames"]
                        and result["lamps"][0]["on"] and result["lamps"][2]["on"]
                        and result["lamps"][high_beam]["on"])
            stop_stream = threading.Event()

            def stream_extension():
                with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sender:
                    while not stop_stream.is_set():
                        sender.sendto(packet, (host, 1102))
                        if extended:
                            sender.sendto(extended, (host, 1102))
                        stop_stream.wait(0.05)

            stream = threading.Thread(target=stream_extension)
            stream.start()
            try:
                wait_for(status, matches_extension, "extended fog, low beam, gear, cruise and check engine", 12)
                extended = struct.pack("<4sHBBHBBBB", b"CCE2", 0x198B, 6, ord("D"), 88, 5, 2, 1, 9)
                wait_for(status, lambda s: s["gear"] == 14 and s["displayGearNumber"] == 5 and
                         s["ignitionLevel"] == 2 and s["engineRunning"] == 1 and s["tyres"] == 9 and
                         s["extraFlags"] & 0x100 and s["extraFlags"] & 0x1000,
                         "linked D5, ignition, engine, tyres and intervention data", 12)

                def cce3(seq, mode, valid=0x637, running=1):
                    return struct.pack("<4sHBBHBBBBHBBH", b"CCE3", mode << 13, 0x36,
                                       ord("D"), 0, 4, 2, running, 0, valid, 0, 255, seq)

                extended = cce3(100, 4, running=0)
                sport = wait_for(status, lambda s: s["extraKind"] == "CCE3" and s["driveMode"] == 4
                                 and s["hood"] and s["trunk"] and (s["openings"] & 15) == 6
                                 and s["rpm"] == 0 and not s["shiftCue"], "Sport and coasting engine")
                record("sport", sport)
                extended = cce3(99, 7)
                time.sleep(0.12)
                extended = b""
                assert status()["extraSeq"] == 100
                wait_for(status, lambda s: not s["extraOnline"] and s["driveMode"] == 2 and
                         s["speed"] == 72 and s["rpm"] == 2700, "replayed packet cannot refresh CCE")
                extended = cce3(101, 4, valid=0)
                wait_for(status, lambda s: s["extraSeq"] == 101 and not s["extraValid"] and
                         s["driveMode"] == 2 and s["gear"] != 14, "invalid groups ignored")
                extended = cce3(102, 5)
                wait_for(status, lambda s: s["driveMode"] == 5, "fresh CCE3 recovery")

                def cce4(session, mode):
                    base = b"CCE4" + cce3(1, mode, valid=0x35)[4:6] + bytes([0]) + cce3(1, mode, valid=0x35)[7:]
                    return base + struct.pack("<IIHH8B", session, 123, 6000, 0, 1, 1, 0, 0, 0, 0, 0, 0)

                session = int(time.monotonic_ns() & 0x7fffffff) or 1
                extended = cce4(session, 4)
                wait_for(status, lambda s: s["session"] == session and s["driveMode"] == 4, "CCE4 Sport")
                extended = cce4(session + 1, 0)
                state = wait_for(status, lambda s: s["session"] == session + 1 and s["driveMode"] == 2,
                                 "same model reload without mode")
                record("reload", state)
                extended = b""
            finally:
                stop_stream.set()
                stream.join()
            wait_for(status, lambda s: not s["extraOnline"], "extension timeout", 4)
            print("Extended UDP: CCE1/CCE2/CCE3/CCE4, gear, vehicle states, tyres, cruise and fallback passed")
            action("replay")
            wait_for(status, lambda r: r["mode"] == "replay", "captured telemetry replay")
            action("stop")
            wait_for(status, lambda r: r["age"] >= 2000 and r["rpm"] == 0 and r["speed"] == 0 and
                     not r["gameWarningNames"], "watchdog reset and alert clearing", 5)
            print("OutGauge: gauges, left indicator, ABS/oil/battery warnings, replay and timeout passed")
    finally:
        # Try every restore even if one endpoint fails.
        failures = []
        for endpoint, payload in [
            ("action", {"action": "stop"}), ("action", {"action": "live"}),
            ("settings", before), ("lamp-config", old_lamps), ("fuel-calibration", old_curve),
        ]:
            try:
                request("/api/bench/" + endpoint, payload, as_json=endpoint == "lamp-config")
            except (OSError, urllib.error.URLError) as error:
                failures.append(f"{endpoint}: {error}")
        if failures:
            raise AssertionError("Incomplete restore: " + ", ".join(failures))
        restored = status()
        record("restored", restored)
        for key in ("settings", "options", "lampSources", "fuelCalibration", "quietTurn", "language"):
            assert restored[key] == initial[key], f"Failed to restore {key}"
        assert [{k: rule[k] for k in ("rpm", "value", "target", "blink", "periodMs")}
                for rule in restored["thresholds"]] == old_lamps["rules"]


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("host")
    parser.add_argument("--simulate", action="store_true", help="Inject a known OutGauge packet; close BeamNG first.")
    parser.add_argument("--snapshots", type=Path, help="Append initial, test and restored status JSONL")
    args = parser.parse_args()
    test(args.host, args.simulate, args.snapshots)
