"""Read-only verification after a Daily OTA. A transport ACK alone is insufficient."""
import argparse
import hashlib
import json
from pathlib import Path
from urllib.parse import urlsplit

from bench_profile import normalize, read_profile, request

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("host")
    parser.add_argument("--slot", required=True, choices=("app0", "app1"))
    parser.add_argument("--require-valid", action="store_true", help="Require ESP_OTA_IMG_VALID from the new Daily API")
    parser.add_argument("--profile", type=Path, help="Portable profile exported before OTA")
    parser.add_argument("--folder", type=Path, default=ROOT/"firmware-daily")
    args = parser.parse_args()
    addr = urlsplit("http://" + args.host)
    if not addr.hostname or addr.username or addr.query or addr.path or addr.fragment:
        parser.error("Expected a hostname or address")
    image = (args.folder/"CarCluster.ino.bin").read_bytes()
    checksum = hashlib.sha256(image).hexdigest()
    if checksum + "  CarCluster.ino.bin" not in (args.folder/"SHA256SUMS.txt").read_text().splitlines():
        parser.error("Application checksum mismatch")
    elf = hashlib.sha256((args.folder/"CarCluster.ino.elf").read_bytes()).digest()
    if elf != image[176:208]:
        parser.error("Application and ELF mismatch")
    status = json.loads(request(addr, "status"))
    sha = status.get("appSha") or ""
    print("Running:", status.get("appSlot"), sha, "Expected:", args.slot, elf.hex())
    print("TEC", status["tec"], "REC", status["rec"], "BUS_OFF", status["busOff"],
          "0x330 age", status["fuelOutput"]["rxAge"])
    if args.profile:
        expected = normalize(json.loads(args.profile.read_text(encoding="utf-8-sig")))
        actual = read_profile(addr)
        changed = [key for key in expected if expected[key] != actual.get(key)]
        if changed:
            parser.error("Configuration changed: " + ", ".join(changed))
        print("Persisted profile matches")
    if status.get("appSlot") != args.slot or len(sha) < 8 or not elf.hex().startswith(sha.lower()):
        parser.error("The expected image is NOT running")
    print("OTA state", status.get("otaState"), "reset reason", status.get("resetReason"),
          "EFLG", status["flags"], "fuel TX", status["fuelOutput"]["canOK"])
    if args.require_valid and status.get("otaState") != 2:
        parser.error("The running application has not confirmed ESP_OTA_IMG_VALID")
    print("PASS: running slot and application identity")


if __name__ == "__main__":
    main()
