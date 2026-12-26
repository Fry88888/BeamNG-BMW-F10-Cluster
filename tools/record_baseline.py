"""Write a byte-accurate manifest for a firmware backup directory.

Usage: python tools/record_baseline.py <backup-dir>

The manifest records real file sizes, SHA-256 digests and the application
partition占用率 computed from the partition table that was active when the
images were built. No number is copied from an earlier report.
"""

import hashlib
import json
import sys
from pathlib import Path

# Values come from tools/partitions/*.csv shipped with the ESP32 core 3.3.4.
SCHEMES = {
    "default": {"app": 0x140000, "app_offset": 0x10000, "spiffs": 0x160000, "nvs": 0x5000},
    "min_spiffs": {"app": 0x1E0000, "app_offset": 0x10000, "spiffs": 0x20000, "nvs": 0x5000},
}


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for block in iter(lambda: handle.read(1 << 20), b""):
            digest.update(block)
    return digest.hexdigest()


def write_manifest(root: Path) -> Path:
    lines = [
        "# 固件基线清单",
        "",
        "由 `tools/record_baseline.py` 生成。所有容量数字来自实际文件字节数与分区表定义，"
        "不使用约数。",
        "",
        "| 变体 | 文件 | 字节数 | SHA-256 |",
        "|---|---|---|---|",
    ]
    total = 0
    for variant in ("firmware", "firmware-daily", "firmware-diagnostic"):
        for image in sorted((root / variant).glob("*.bin")):
            size = image.stat().st_size
            total += size
            lines.append(f"| {variant} | {image.name} | {size} | `{sha256(image)}` |")

    lines += ["", "## 应用分区占用（按构建时分区表计算）", ""]
    rows = []
    for variant, scheme in (("firmware", "default"), ("firmware-daily", "default"),
                            ("firmware-diagnostic", "default")):
        image = root / variant / "CarCluster.ino.bin"
        if not image.exists():
            continue
        size = image.stat().st_size
        slot = SCHEMES[scheme]["app"]
        rows.append((variant, scheme, size, slot, size / slot))
        lines.append(
            f"- `{variant}`：{size} B / {slot} B = {size / slot * 100:.2f}%，"
            f"剩余 {slot - size} B"
        )
    lines += ["", "## 恢复方式", "",
              "1. 串口烧录：`.\\Flash-Firmware.ps1 -Port COMx -Variant Original`（可在旧分区表下工作）。",
              "2. 或使用本目录 `firmware/` 内的 `merged.bin` 全片恢复（会擦除 NVS，仅作最后手段）。",
              ""]

    path = root / "MANIFEST.md"
    path.write_text("\n".join(lines), encoding="utf-8", newline="\n")
    (root / "manifest.json").write_text(
        json.dumps({"totalBytes": total,
                    "images": [{"variant": v, "scheme": s, "bytes": b, "slot": slot,
                                "usage": round(u, 6)} for v, s, b, slot, u in rows]},
                   ensure_ascii=False, indent=2),
        encoding="utf-8", newline="\n")
    return path


if __name__ == "__main__":
    print(write_manifest(Path(sys.argv[1])))
