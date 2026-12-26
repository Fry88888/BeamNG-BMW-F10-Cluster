"""Export and import portable BMW 9291408-01 Daily bench settings."""

import argparse
from http.client import HTTPConnection, HTTPException
import json
from pathlib import Path
from urllib.parse import urlencode, urlsplit


FORMAT = "carcluster-9291408-01-v1"
SETTINGS = {
    "speedMax": (40, 300), "rpmMax": (1000, 10000), "oilMax": (80, 200),
    "speedGain": (70, 130), "rpmGain": (70, 130), "oilOffset": (-30, 30),
    "fuelEmpty": (0, 30), "fuelFull": (70, 100), "shift": (0, 10000),
    "day": (1, 100), "night": (1, 100), "metric": (0, 1), "bootSequence": (0, 2),
    "dup2c4": (0, 2), "btnPulse": (30, 200), "gaugePeriod": (10, 40),
    "rpmEncoding": (0, 2), "edMode": (0, 2), "openingsGame": (0, 7),
    "tyreGlobal": (0, 1), "autoHoldMode": (0, 3), "startupQuiet": (0, 1),
    "keepAlive": (0, 63), "speedSmoothing": (0, 2), "rpmSmoothing": (0, 2),
    "tyreIndividual": (0, 1),
}
FUEL = {
    "empty": (0, 12000), "half": (0, 12000), "full": (0, 12000),
    "rightEmpty": (0, 12000), "rightHalf": (0, 12000), "rightFull": (0, 12000),
    "format": (1, 2),
}
OPTIONS = {
    "followLights": (0, 1), "ignitionLink": (0, 1), "autoShift": (0, 1),
    "legacyWarnings": (0, 1), "cruiseLink": (0, 1), "faultMask": (0, 127),
}
SOURCE_COUNT = 17
START_STOP_ID = 48
CRUISE_ID = 49


def integer(value, name, low, high):
    if type(value) is not int or not low <= value <= high:
        raise ValueError(f"{name} must be an integer in {low}..{high}")
    return value


def boolean(value, name):
    if type(value) is not bool:
        raise ValueError(f"{name} must be true or false")
    return value


def fields(obj, ranges):
    return {name: integer(obj[name], name, *limits) for name, limits in ranges.items()}


def target(value, minimum):
    result = integer(value, "lamp target", minimum, CRUISE_ID)
    if result == START_STOP_ID:
        raise ValueError("the start/stop test is not a configurable lamp target")
    return result


def normalize(profile):
    if profile["format"] != FORMAT:
        raise ValueError(f"expected profile format {FORMAT}")
    settings = fields(profile["settings"], SETTINGS)
    if settings["shift"] > settings["rpmMax"] or settings["gaugePeriod"] not in (10, 20, 25, 33, 40):
        raise ValueError("invalid shift point or gauge refresh period")
    targets = [target(value, -1) for value in profile["lampConfig"]["targets"]]
    if len(targets) != SOURCE_COUNT or len(profile["lampConfig"]["rules"]) > 12:
        raise ValueError("expected 17 lamp targets and at most 12 rules")
    rules = []
    for rule in profile["lampConfig"]["rules"]:
        rpm = integer(rule["rpm"], "rpm", 0, 1)
        blink = boolean(rule["blink"], "blink")
        period = integer(rule["periodMs"], "periodMs", 500, 5000) if blink else 1500
        if period % 100:
            raise ValueError("blink period must be a multiple of 100 ms")
        rules.append({
            "rpm": rpm, "value": integer(rule["value"], "threshold", 1, 10000 if rpm else 300),
            "target": target(rule["target"], 0), "blink": blink, "periodMs": period,
        })
    fuel = fields(profile["fuelCalibration"], FUEL)
    for keys in (("empty", "half", "full"), ("rightEmpty", "rightHalf", "rightFull")):
        empty, half, full = (fuel[key] for key in keys)
        if not (empty > half > full or empty < half < full):
            raise ValueError(f"{keys} must be strictly monotonic")
    return {
        **({"options": fields(profile["options"], OPTIONS)} if "options" in profile else {}),
        "format": FORMAT, "settings": settings,
        "lampConfig": {"targets": targets, "rules": rules},
        "fuelCalibration": fuel,
        "language": integer(profile["language"], "language", 0, 255),
        "quietTurn": boolean(profile["quietTurn"], "quietTurn"),
    }


def request(address, endpoint, data=None, *, as_json=False):
    headers = {}
    body = None
    if data is not None:
        headers["X-CarCluster-Bench"] = "1"
        headers["Content-Type"] = "application/json" if as_json else "application/x-www-form-urlencoded"
        body = json.dumps(data, separators=(",", ":")) if as_json else urlencode(data)
    connection = HTTPConnection(address.hostname, address.port, timeout=8)
    try:
        connection.request("POST" if body is not None else "GET", f"/api/bench/{endpoint}", body, headers)
        response = connection.getresponse()
        if response.status != 200:
            raise ValueError(f"{endpoint} returned HTTP {response.status}")
        payload = response.read(65537)
        if len(payload) > 65536:
            raise ValueError(f"{endpoint} response exceeds 64 KiB")
        return payload
    finally:
        connection.close()


def read_profile(address):
    status = json.loads(request(address, "status"))
    if integer(status["startStopLampId"], "startStopLampId", 0, 255) != START_STOP_ID:
        raise ValueError("the connected firmware uses different lamp IDs")
    return normalize({
        "format": FORMAT,
        **({"options": status["options"]} if "options" in status else {}),
        "settings": status["settings"],
        "lampConfig": {
            "targets": [source["target"] for source in status["lampSources"]],
            "rules": status["thresholds"],
        },
        "fuelCalibration": status["fuelCalibration"],
        "language": status["language"],
        "quietTurn": status["quietTurn"],
    })


def apply_profile(address, desired):
    current = read_profile(address)
    sections = (
        ("settings", "settings", desired["settings"], False),
        ("lampConfig", "lamp-config", desired["lampConfig"], True),
        ("fuelCalibration", "fuel-calibration", desired["fuelCalibration"], False),
        ("language", "language", {"language": desired["language"], "save": 1}, False),
        ("quietTurn", "action", {"action": "turn-mute" if desired["quietTurn"] else "turn-restore"}, False),
    )
    if "options" in current:
        # An old import must not reset a newer device's independent options.
        desired = {"options": current["options"], **desired}
        sections += (("options", "options", desired["options"], False),)
    elif "options" in desired:
        desired = {k: v for k, v in desired.items() if k != "options"}
        print("Older firmware: skipping unsupported driving options")
    changed = [key for key, _, _, _ in sections if current[key] != desired[key]]
    try:
        for key, endpoint, data, as_json in sections:
            if key in changed:
                request(address, endpoint, data, as_json=as_json)
                print(f"Applied {key}", flush=True)
        if read_profile(address) != desired:
            raise ValueError("the saved settings differ on readback")
    except (OSError, HTTPException, ValueError, KeyError, TypeError) as error:
        raise ValueError(f"{error}. Some sections may already be saved. Rerun import to finish.") from error


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("command", choices=("export", "import", "check"))
    parser.add_argument("profile", type=Path)
    parser.add_argument("--host", help="the instrument IPv4 address or carcluster.local")
    args = parser.parse_args()
    try:
        if args.command != "check":
            if not args.host:
                parser.error("--host is required for export and import")
            address = urlsplit("http://" + args.host)
            if not address.hostname or address.path or address.query or address.fragment or address.username:
                parser.error("--host must be an instrument address without a URL scheme or path")
        if args.command == "export":
            args.profile.write_text(json.dumps(read_profile(address), indent=2) + "\n", encoding="utf-8")
        else:
            profile = normalize(json.loads(args.profile.read_text(encoding="utf-8-sig")))
            if args.command == "import":
                apply_profile(address, profile)
        print(f"{args.command} OK: {args.profile}")
    except (OSError, HTTPException, ValueError, KeyError, TypeError) as error:
        parser.exit(1, f"{args.command} failed: {error}\n")


if __name__ == "__main__":
    main()
