"""Static and integration tests for the CarCluster BMW F extension.

Nothing here needs the instrument or the ESP32: the suite checks the sources,
the protocol layout, the generated web page, and it runs prepare.py against a
throwaway copy of the pinned upstream sketch.

Run:  python tools/bench_tests.py
Exit: 0 when every check passes, 1 otherwise.
"""

from __future__ import annotations

import importlib.util
import json
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
EXT = ROOT / "firmware-extension"
CORE = ROOT / ".toolchain/data/packages/esp32/hardware/esp32/3.3.4/tools/partitions"

sys.path.insert(0, str(ROOT / "tools"))
import cce_vectors  # noqa: E402

results: list[tuple[bool, str, str]] = []


def check(name: str, condition: bool, detail: str = "") -> None:
    results.append((bool(condition), name, detail))


def read(path: Path) -> str:
    return path.read_text(encoding="utf-8")


def section(title: str) -> None:
    print(f"\n== {title} ==")


# ---------------------------------------------------------------------------
# 1. Partition scheme and image budget
# ---------------------------------------------------------------------------
def parse_csv(path: Path) -> dict[str, dict]:
    rows = {}
    for line in read(path).splitlines():
        if not line.strip() or line.lstrip().startswith("#"):
            continue
        name, kind, subtype, offset, size = [part.strip() for part in line.split(",")[:5]]
        rows[name] = {"offset": int(offset, 16), "size": int(size, 16)}
    return rows


def test_partition() -> None:
    section("分区方案")
    script = read(ROOT / "Arduino-Local.ps1")
    check("构建脚本使用 min_spiffs", "PartitionScheme=$partitionScheme" in script and
          "'min_spiffs'" in script)
    current = parse_csv(CORE / "min_spiffs.csv")
    legacy = parse_csv(CORE / "default.csv")
    check("应用分区 0x1E0000", current["app0"]["size"] == 0x1E0000,
          f"{current['app0']['size']} B")
    check("NVS 分区偏移与大小未变",
          current["nvs"] == legacy["nvs"], f"{current['nvs']} vs {legacy['nvs']}")
    check("otadata 位置未变", current["otadata"] == legacy["otadata"])
    check("保留双 OTA 应用分区", "app1" in current and current["app1"]["size"] == current["app0"]["size"])


def test_budget() -> None:
    section("固件容量")
    slot = parse_csv(CORE / "min_spiffs.csv")["app0"]["size"]
    for variant in ("firmware-daily", "firmware-diagnostic", "firmware"):
        image = ROOT / variant / "CarCluster.ino.bin"
        if not image.exists():
            check(f"{variant} 镜像存在", False, "尚未构建")
            continue
        size = image.stat().st_size
        usage = size / slot
        check(f"{variant} ≤ 80% 应用分区", usage <= 0.80,
              f"{size} B / {slot} B = {usage * 100:.2f}%")


def parse_bin_table(data: bytes) -> list[dict]:
    """Reads the 32-byte partition entries that will actually be flashed.
    Entries stop at the first non-0x50AA word: gen_esp32part pads the rest with
    0xFF or 0xEB, so anything else means the table ended."""
    rows = []
    for index in range(0, len(data) - 31, 32):
        magic = int.from_bytes(data[index:index + 2], "little")
        if magic != 0x50AA:
            break
        rows.append({
            "label": data[index + 12:index + 28].split(b"\0")[0].decode("ascii"),
            "offset": int.from_bytes(data[index + 4:index + 8], "little"),
            "size": int.from_bytes(data[index + 8:index + 12], "little"),
        })
    return rows


def test_partition_binary() -> None:
    section("分区表镜像")
    expected = [{"label": name, "offset": row["offset"], "size": row["size"]}
                for name, row in parse_csv(CORE / "min_spiffs.csv").items()]
    for variant in ("firmware-daily", "firmware-diagnostic", "firmware"):
        image = ROOT / variant / "CarCluster.ino.partitions.bin"
        if not image.exists():
            check(f"{variant} 分区表镜像存在", False)
            continue
        actual = parse_bin_table(image.read_bytes())
        check(f"{variant} 分区表与 min_spiffs 一致", actual == expected, json.dumps(actual))


# ---------------------------------------------------------------------------
# 2. CCE protocol layout
# ---------------------------------------------------------------------------
LUA_TYPE = re.compile(r"^\s*(char|uint8_t|uint16_t|uint32_t|int8_t)\s+(\w+)(?:\[(\d+)\])?;")


def lua_struct_offsets(source: str, cce4: bool = False) -> tuple[dict[str, int], int]:
    body = re.search(r"getStructDefinition\(\)\s*\n\s*return \[\[(.*?)\]\]", source, re.S)
    assert body, "struct definition not found"
    offsets: dict[str, int] = {}
    cursor = 0
    fields = body.group(1)
    if cce4:
        tail = re.search(r"useCCE4 and \[\[(.*?)\]\]", source, re.S)
        assert tail, "CCE4 tail not found"
        fields += tail.group(1)
    for line in fields.splitlines():
        match = LUA_TYPE.match(line)
        if not match:
            continue
        kind, name, count = match.groups()
        align, size = (1, 1) if kind in ("char", "uint8_t", "int8_t") else (2, 2)
        if kind == "uint32_t":
            align = size = 4
        if count:
            size *= int(count)
        cursor += (-cursor) % align
        offsets[name] = cursor
        cursor += size
    return offsets, cursor


def cpp_offsets(source: str) -> dict[str, int]:
    return {name: int(value) for name, value in
            re.findall(r"static_assert\(offsetof\(WireCce3, (\w+)\) == (\d+)", source)}


def cpp_valid_bits(source: str) -> dict[str, int]:
    return {name: int(shift) for name, shift in
            re.findall(r"Valid(\w+) = 1u << (\d+)", source)}


def lua_valid_bits(source: str) -> dict[str, int]:
    bits = {name.lower(): int(value) for name, value in
            re.findall(r"local VALID_(\w+) = (\d+)", source)}
    return {name: (value.bit_length() - 1 if value else 0) for name, value in bits.items()}


def test_cce_layout() -> None:
    section("CCE3 布局")
    protocol = read(EXT / "BenchProtocol.h")
    lua = read(ROOT / "beamng-mod/lua/vehicle/protocols/carcluster_9291408.lua")
    offsets, total = lua_struct_offsets(lua)
    check("Lua 结构总长 20 字节", total == 20, f"{total} B")
    expected = {"magic": 0, "flags": 4, "openings": 6, "gear": 7, "cruiseKmh": 8, "gearNumber": 10,
                "ignitionLevel": 11, "engineRunning": 12, "tyres": 13, "valid": 14,
                "damage": 16, "outsideTempRaw": 17, "seq": 18}
    check("Lua 字段偏移与协议一致", offsets == expected, json.dumps(offsets))
    cce4, size = lua_struct_offsets(lua, cce4=True)
    tail = dict(session=20, profile=24, redline=28, flagsKnown=30, powertrain=32, transmission=33,
                openingsKnown=34, tyresKnown=35, faultsKnown=36, faults=37, stabilityKnown=38, stability=39)
    check("CCE4 完整布局和大小", cce4 == {**expected, **tail} and size == 40, json.dumps(cce4))
    cpp_tail = {name: int(offset) for name, offset in
                re.findall(r"static_assert\(offsetof\(WireCce4, (\w+)\) == (\d+)", protocol)}
    check("CCE4 static_assert 与 Lua 一致", cpp_tail == tail, json.dumps(cpp_tail))
    cpp = cpp_offsets(protocol)
    check("C++ static_assert 覆盖同样的偏移", cpp == {k: v for k, v in expected.items() if k != "magic"},
          json.dumps(cpp))
    cpp_bits = {name.lower(): shift for name, shift in cpp_valid_bits(protocol).items()}
    check("valid 位定义两侧一致", cpp_bits == lua_valid_bits(lua),
          f"{cpp_bits} vs {lua_valid_bits(lua)}")
    check("CCE1/CCE2 尺寸冻结", "cce1Size == 12" in protocol and "cce2Size == 14" in protocol)
    shift = re.search(r"driveModeShift = (\d+)", protocol)
    weight = re.search(r"driveModeWeight = (\d+)", lua)
    check("驾驶模式位移与 Lua 权重一致",
          bool(shift and weight) and 2 ** int(shift.group(1)) == int(weight.group(1)),
          f"{shift and shift.group(1)} vs {weight and weight.group(1)}")
    check("驾驶模式位不占用已定义灯位", bool(shift) and int(shift.group(1)) >= 13)


# ---------------------------------------------------------------------------
# 3. CCE parser behaviour (reference implementation of the documented rules)
# ---------------------------------------------------------------------------
VALID_MASK = 0x07FF
GEAR_OK = {0, ord("P"), ord("R"), ord("N"), ord("D"), ord("S"), ord("M")}


def reference_parse(data: bytes) -> str:
    """Returns the revision name or 'reject'; mirrors BenchProtocol.h::parse."""
    if len(data) < 12:
        return "reject"
    magic = data[:4]
    if magic == b"CCE4" and len(data) == 40:
        kind = "CCE4"
    elif magic == b"CCE3" and len(data) == 20:
        kind = "CCE3"
    elif magic == b"CCE2" and len(data) == 14:
        kind = "CCE2"
    elif magic == b"CCE1" and len(data) == 12:
        kind = "CCE1"
    else:
        return "reject"
    output, gear, cruise, number = data[6], data[7], data[8] | data[9] << 8, data[10]
    if kind == "CCE1":
        if data[11] != 0:
            return "reject"
    else:
        ignition, engine, tyres = data[11], data[12], data[13]
        if ignition > 3 and ignition != 0xFF:
            return "reject"
        if engine > 1 and engine != 0xFF:
            return "reject"
        if tyres & 0xF0:
            return "reject"
    if output & ~0x3F or gear not in GEAR_OK or cruise > 300 or number > 9:
        return "reject"
    if kind in ("CCE3", "CCE4"):
        valid = data[14] | data[15] << 8
        damage, temp = data[16], data[17]
        if valid & ~VALID_MASK or damage & 0xF0 or (valid & 0x100 and temp == 0xFF):
            return "reject"
    if kind == "CCE4":
        flags = int.from_bytes(data[4:6], "little")
        limit = int.from_bytes(data[28:30], "little")
        signals = int.from_bytes(data[30:32], "little")
        power, trans, doors, wheels, known, faults, dsc_known, dsc = data[32:]
        if (not any(data[20:24]) or power > 4 or trans > 2 or (limit and not 500 <= limit <= 20000)
                or signals > 8191 or flags & 0x1FFF & ~signals or (not valid & 1 and (flags or signals))
                or known > 127 or faults & ~known or dsc_known > 1 or dsc & ~dsc_known
                or doors > 63 or output & ~doors or wheels > 15 or tyres & ~wheels
                or bool(valid & 2) != bool(doors & 15) or bool(valid & 512) != bool(doors & 16)
                or bool(valid & 1024) != bool(doors & 32) or bool(valid & 64) != (wheels == 15)):
            return "reject"
    return kind


def test_cce_parser() -> None:
    section("CCE 解析")
    vectors = cce_vectors.VECTORS
    check("CCE1 向量", reference_parse(vectors["cce1_minimal"]) == "CCE1")
    check("CCE2 向量", reference_parse(vectors["cce2_doors_and_tyres"]) == "CCE2")
    check("CCE3 向量", reference_parse(vectors["cce3_full"]) == "CCE3")
    four = vectors["cce4_partial"]
    check("CCE4 逐位有效掩码和驾驶模式", reference_parse(four) == "CCE4" and cce_vectors.drive_mode(four) == 4)
    for name, invalid in {
        "短包": four[:-1], "长包": four + b"0", "无会话": cce_vectors.cce4(session=0),
        "无效动力": cce_vectors.cce4(powertrain=5), "无效红线": cce_vectors.cce4(redline=1),
        "未知故障": cce_vectors.cce4(faults=16), "未知开口": cce_vectors.cce4(openings_known=1),
        "未知轮位": cce_vectors.cce4(tyres_known=0), "无效稳定状态": cce_vectors.cce4(stability=2),
        "缺失信号": cce_vectors.cce4(flags_known=0), "组冲突": cce_vectors.cce4(tyres_known=15),
    }.items():
        check(f"CCE4 拒绝{name}", reference_parse(invalid) == "reject")
    full = vectors["cce3_full"]
    check("CCE3 截断被拒", reference_parse(full[:-1]) == "reject")
    check("CCE3 长度错配被拒", reference_parse(full[:14]) == "reject")
    check("错误 magic 被拒", reference_parse(b"XXXX" + full[4:]) == "reject")
    check("未知开门位被拒", reference_parse(full[:6] + bytes([0x40]) + full[7:]) == "reject")
    check("非法挡位被拒", reference_parse(full[:7] + b"\x99" + full[8:]) == "reject")
    check("巡航超限被拒", reference_parse(full[:8] + (400).to_bytes(2, "little") + full[10:]) == "reject")
    check("保留 valid 位被拒",
          reference_parse(full[:14] + (0x0800).to_bytes(2, "little") + full[16:]) == "reject")
    check("温度 0xFF 且置有效位时拒绝",
          reference_parse(full[:17] + b"\xFF" + full[18:]) == "reject")
    check("温度 0xFF 且清有效位可用", reference_parse(vectors["cce3_doors_only"]) == "CCE3")
    check("CCE1 保留字节非零被拒",
          reference_parse(vectors["cce1_minimal"][:11] + b"\x01") == "reject")
    check("驾驶模式 Sport 解析为 4", cce_vectors.drive_mode(vectors["cce3_sport_mode"]) == 4)
    check("无法显示的模式码 3 视为未上报",
          reference_parse(vectors["cce3_reserved_mode"]) == "CCE3" and
          cce_vectors.drive_mode(vectors["cce3_reserved_mode"]) == 0)
    check("旧向量不含驾驶模式位", cce_vectors.drive_mode(vectors["cce3_full"]) == 0)
    check("温度编解码往返", [cce_vectors.encode_temp(t) for t in (-40, -7, 0, 20, 87)] == [0, 66, 80, 120, 254])


# ---------------------------------------------------------------------------
# 4. Lamp catalogue and 64-bit bitmaps
# ---------------------------------------------------------------------------
def test_lamps() -> None:
    section("警告灯位图")
    source = read(EXT / "BenchFeatures.cpp")
    block = re.search(r"constexpr WarningLamp warningLamps\[\] = \{(.*?)\n\};", source, re.S)
    assert block, "warningLamps not found"
    entries = re.findall(r'\{"([^"]+)",\s*(\d+),', block.group(1))
    ids = [int(code) for _, code in entries]
    check("警告灯数量 ≤ 64", len(entries) <= 64, f"{len(entries)} 项")
    check("CC-ID 不重复", len(ids) == len(set(ids)), f"{len(set(ids))} 个唯一 ID")
    check("包含引擎盖 CC 18", 18 in ids)
    check("包含后备箱 CC 19", 19 in ids)
    check("未使用 1UL << 左移", "1UL <<" not in source and "1UL<<" not in source)
    check("位图使用 64 位类型", re.search(r"uint64_t pendingWarnings", source) is not None)
    observations = json.loads(read(ROOT / "logs/BMW-9291408-01-lamp-tests.json"))["tests"]
    lines = [line for line in block.group(1).splitlines() if line.lstrip().startswith('{"')]
    check("灯位顺序和历史响应一致", all(
        observations[i]["key"] == str(i) and
        (observations[i]["name"] in lines[i - 9] or i == 25 and "CC 35" in lines[i - 9]) and
        f'"{observations[i]["result"]}"' in lines[i - 9] for i in range(9, 39)))
    allowed = {int(code) for i, (_, code) in enumerate(entries[:30])
               if observations[i+9]["result"] in ("独立指示灯亮", "指示灯和液晶都响应")}
    show = re.search(r"treeWarnings\[\] = \{([^}]+)", source)
    check("经典灯组只使用实测有独立灯的 CC", set(map(int, show[1].split(","))) == allowed)
    check("静态检查位图容量", "warningLampCount <= bench::lampBitmapBits" in source)


# ---------------------------------------------------------------------------
# 4b. Ignition self test from the bench page
# ---------------------------------------------------------------------------
def test_self_test() -> None:
    section("点火自检")
    source = read(EXT / "BenchFeatures.cpp")
    check("手动自检绕过开机设置", source.count("if (settings.bootSequence >= 2 || selfTestManual)") == 2)
    check("按键启动时标记为手动演示", "selfTestManual = true;" in source)
    check("移动时拒绝自检并给出原因", "车辆正在移动" in source and "actionError = nullptr" in source)
    check("离开自检时清除手动标记", "if (next != Mode::SelfTest) selfTestManual = false;" in source)
    check("自检时长 3.6 秒", "selfTestDuration = 3600" in read(EXT / "BenchLogic.h"))


# ---------------------------------------------------------------------------
# 5. CAN identifiers and blocking calls
# ---------------------------------------------------------------------------
def test_can_ids() -> None:
    section("CAN 报文")
    source = read(EXT / "BenchFeatures.cpp")
    standard = re.findall(r"sendFrame\(\s*(0x[0-9A-Fa-f]+|\d+)\s*,\s*false", source)
    over = [value for value in standard if int(value, 0) > 0x7FF]
    check("标准帧 ID 均在 11 位内", not over, f"越界: {over}")
    check("越界发送有防护", "blockedFrames" in source and "id > (extended ? 0x1FFFFFFF : 0x7FF)" in source)
    check("未发送 0xB68", "sendFrame(0xB68" not in source and "sendFrame(0xB6E" not in source)
    check("保活表标注未实现项", "2904 > 0x7FF" in source and "未实现" in source)
    check("无阻塞 delay", not re.search(r"\bdelay\s*\(", source))
    check("方向盘按键非阻塞", "bench::buttonStep" in source)
    prepare = read(EXT / "prepare.py")
    check("驱动释放帧已停用", "if (!benchOwnsSteeringButton())" in prepare)


# ---------------------------------------------------------------------------
# 6. prepare.py integration against a pristine upstream copy
# ---------------------------------------------------------------------------
def load_prepare():
    spec = importlib.util.spec_from_file_location("bench_prepare", EXT / "prepare.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def test_prepare(temp: Path) -> None:
    section("构建期补丁")
    sketch = temp / "CarCluster"
    shutil.copytree(ROOT / "CarCluster/CarCluster", sketch)
    module = load_prepare()
    try:
        module.prepare(sketch)
        patched = True
    except SystemExit as error:  # anchors drifted from upstream
        check("prepare.py 可在上游源码上执行", False, str(error))
        return
    check("prepare.py 可在上游源码上执行", patched)
    driver = read(sketch / "src/Clusters/BMW_F/BMWFSeriesCluster.cpp")
    check("指针使用未取整速度", "benchSpeedFine(speed)" in driver)
    check("转速字由扩展生成", "benchRpmWord(rpm, gaugeCounter)" in driver)
    check("ED 位已注入 0x0F3", "benchEfficientDynamicsActive() ? 0xF6 : 0xF0" in driver)
    check("0x2C4 两处均受开关控制",
          driver.count("sendMsgBuf(0x2C4") == 2 and driver.count("if (benchDup2c4Mode()") == 2)
    check("100 ms 重复车速帧已移除",
          "sendRPM(mapRPM(game), mapGenericGearToLocalGear(game.gear));" not in driver)
    check("按键发送已交给扩展", "benchOwnsSteeringButton()" in driver)
    check("仪表刷新周期可控", "benchGaugePeriodMs()" in driver)
    check("驾驶模式变化立即发送", "lastDriveModeSentValue" in driver and
          driver.count("sendDriveMode(game.driveMode)") == 1)
    simulation = read(sketch / "src/Games/GameSimulation.h")
    check("驾驶模式默认值可显示", "uint8_t driveMode = 2;" in simulation)
    ino = read(sketch / "CarCluster.ino")
    check("网络服务移出 setup 阻塞", "pollNetwork()" in ino and "benchBegin(game, CAN)" in ino)
    mcp = read(sketch / "src/Libs/MCP_CAN/mcp_can.cpp")
    check("发送与接收路径带边界保护", "if (m_nDlc > MAX_CHAR_IN_MESSAGE)" in mcp and
          "ext > 1 || len > MAX_CHAR_IN_MESSAGE" in mcp and "0x1FFFFFFF : 0x7FF" in mcp)


# ---------------------------------------------------------------------------
# 7. Lua module structure
# ---------------------------------------------------------------------------
def lua_block_depth(source: str) -> int:
    """Structural balance check (not a full parser): counts block openers/enders,
    ignoring `do` that belongs to a for/while header."""
    code = re.sub(r"--[^\n]*|\[\[.*?\]\]|\"[^\"]*\"|'[^']*'", "", source, flags=re.S)
    tokens = re.findall(r"\b(function|if|for|while|do|repeat|end|until)\b", code)
    depth = 0
    for index, token in enumerate(tokens):
        if token in ("function", "if", "repeat"):
            depth += 1
        elif token in ("for", "while"):
            depth += 1
        elif token == "do":
            previous = tokens[index - 1] if index else ""
            if previous not in ("for", "while"):
                depth += 1
        else:
            depth -= 1
            if depth < 0:
                return depth
    return depth


def test_lua() -> None:
    section("BeamNG 模组")
    source = read(ROOT / "beamng-mod/lua/vehicle/protocols/carcluster_9291408.lua")
    check("返回模块表", source.rstrip().endswith("return M"))
    check("声明 CCE3 magic", "69, 51 -- CCE3" in source)
    check("序号计数器存在", "seq = (seq + 1) % 65536" in source)
    check("驾驶模式写入 flags", "driveModeWeight" in source and "classifyDriveMode" in source)
    check("驾驶模式读取使用安全接口",
          'getControllerSafe("driveModes")' in source and "getCurrentDriveModeKey" in source)
    check("未使用未定义的位运算", "bit.band" not in source and "&" not in source)
    check("Lua 块结构平衡", lua_block_depth(source) == 0, f"depth={lua_block_depth(source)}")
    check("无分号结尾的 C 风格语句", not re.search(r"^\s*\w+\([^)]*\);$", source, re.M))


# ---------------------------------------------------------------------------
# 8. Web console
# ---------------------------------------------------------------------------
def extract_page() -> str:
    return load_prepare().render_bench_page(EXT / "web")


def check_packed_page(fs: Path, page: str) -> None:
    import gzip
    packed = read(fs)
    for name in ("bench_html", "bench_gzip"):
        match = re.search(rf"unsigned char {name}\[\] = \{{(.*?)\}};", packed, re.S)
        data = bytes(map(int, re.findall(r"\d+", match[1]))) if match else b""
        plain = gzip.decompress(data[:-1]) if data and name == "bench_gzip" else data[:-1]
        check(f"{name} 打包内容与网页一致", data.endswith(b"\0") and plain == page.encode("utf-8"))


def test_web(temp: Path) -> None:
    section("网页控制台")
    page = extract_page()
    fs = temp / "CarCluster/src/Other/mongoose/mongoose_fs.c"
    if fs.exists():
        check_packed_page(fs, page)
    script = re.search(r"<script>(.*)</script>", page, re.S)
    check("页面含脚本块", script is not None)
    if script:
        js = temp / "bench.js"
        js.write_text(script.group(1), encoding="utf-8")
        node = shutil.which("node")
        if node:
            proc = subprocess.run([node, "--check", str(js)], capture_output=True, text=True)
            check("JavaScript 语法通过 node --check", proc.returncode == 0,
                  proc.stderr.strip().splitlines()[-1] if proc.stderr.strip() else "")
        else:
            check("JavaScript 语法通过 node --check", False, "node 不可用")
    actions = set(re.findall(r'data-action="([^"]+)"', page))
    handled = set(re.findall(r'strcmp\(action, "([^"]+)"\)', read(EXT / "BenchFeatures.cpp")))
    check("每个按钮都有处理函数", actions <= handled, f"缺少: {sorted(actions - handled)}")
    paths = set(re.findall(r"'(/api/bench/[a-z-]+)'", page))
    backend = set(re.findall(r'mg_strcmp\(uri, mg_str\("(/api/bench/[a-z-]+)"\)\)', read(EXT / "BenchFeatures.cpp")))
    check("每个接口都有后端路由", paths <= backend, f"缺少: {sorted(paths - backend)}")
    lamp_buttons = set(re.findall(r'data-lamp="([^"]+)"', page))
    backend_lamps = set(re.findall(r'\{"([^"]+)", \d+,', read(EXT / "BenchFeatures.cpp")))
    check("手动灯按钮的灯名存在", lamp_buttons <= backend_lamps, f"未知: {sorted(lamp_buttons - backend_lamps)}")
    modes = re.findall(r'<select name="driveMode">(.*?)</select>', page, re.S)
    values = set(re.findall(r'value="(\d+)"', modes[0])) if modes else set()
    check("手动驾驶模式覆盖全部可显示代码", values == {"0", "1", "2", "4", "5", "6", "7"},
          f"{sorted(values)}")
    check("模式状态回读渲染", "driveModeNames" in page and "drive-mode" in page)


def test_settings_fields() -> None:
    section("设置项一致性")
    source = read(EXT / "BenchFeatures.cpp")
    struct = re.search(r"struct Settings \{(.*?)\n\};", source, re.S).group(1)
    members = set(re.findall(r"^\s*int (\w+)\s*=", struct, re.M))
    pairs = re.findall(r'\{"(\w+)", &Settings::(\w+)', source)
    fields = {name for name, _ in pairs}
    check("fields[] 名称与成员名一致", all(name == member for name, member in pairs),
          f"不一致: {[pair for pair in pairs if pair[0] != pair[1]]}")
    check("fields[] 覆盖全部成员", members == fields, f"差异: {sorted(members ^ fields)}")
    page = extract_page()
    missing = [name for name in fields if f'name="{name}"' not in page]
    check("网页包含全部设置输入", not missing, f"缺少: {missing}")


# ---------------------------------------------------------------------------
# 9. Documentation
# ---------------------------------------------------------------------------
def test_docs() -> None:
    section("文档")
    doc = ROOT / "docs" / "CCE-protocol.md"
    check("协议文档存在", doc.exists())
    if doc.exists():
        text = read(doc)
        for magic in ("CCE1", "CCE2", "CCE3", "CCE4"):
            check(f"文档描述 {magic}", magic in text)
        check("文档含测试向量", "43 43 45 33" in text)
        check("文档描述驾驶模式位", "bit13" in text or "13–15" in text or "13..15" in text)


def main() -> int:
    with tempfile.TemporaryDirectory(prefix="cc-bench-") as tmp:
        temp = Path(tmp)
        test_partition()
        test_budget()
        test_partition_binary()
        test_cce_layout()
        test_cce_parser()
        test_lamps()
        test_self_test()
        test_can_ids()
        test_prepare(temp)
        test_lua()
        test_web(temp)
        test_settings_fields()
        test_docs()

    print("\n== 汇总 ==")
    failed = [item for item in results if not item[0]]
    for ok, name, detail in results:
        print(f"{'PASS' if ok else 'FAIL'}  {name}" + (f"  [{detail}]" if detail and not ok else ""))
    print(f"\n{len(results) - len(failed)}/{len(results)} 通过")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
