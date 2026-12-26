"""Apply the local BMW F features to an exported, pinned CarCluster sketch."""

import base64
import gzip
import re
import shutil
import sys
from pathlib import Path


def replace_once(path: Path, old: str, new: str) -> None:
    text = path.read_text(encoding="utf-8")
    if text.count(old) != 1:
        raise SystemExit(f"Unexpected upstream layout: {path}: {old!r}")
    path.write_text(text.replace(old, new, 1), encoding="utf-8", newline="\n")


def packed_rows(data: bytes) -> str:
    return "\n".join("  " + ", ".join(str(byte) for byte in data[i:i + 16]) + ","
                     for i in range(0, len(data), 16))


def render_bench_page(web: Path) -> str:
    """Compose the offline console from the explicit, ordered manifest only."""
    template = (web / "index.html").read_text(encoding="utf-8")
    if template.count("{{REAR}}") != 1:
        raise ValueError("Missing or duplicate car image")
    template = template.replace("{{REAR}}", base64.b64encode((web / "m5-rear.webp").read_bytes()).decode("ascii"))
    scripts = ("controls", "lamps", "live", "score", "music", "actions")
    script = "\n".join((web / f"{name}.js").read_text(encoding="utf-8") for name in scripts)
    style = (web / "bench.css").read_text(encoding="utf-8")
    if template.count("{{STYLE}}") != 1 or template.count("{{SCRIPT}}") != 1:
        raise ValueError("Missing or duplicate /bench asset slot")
    if "</script" in script.lower() or "</style" in style.lower():
        raise ValueError("Invalid inline asset terminator")
    return template.replace("{{STYLE}}", style).replace("{{SCRIPT}}", script)


def add_bench_assets(path: Path, bench_source: Path) -> None:
    text = path.read_text(encoding="utf-8")
    page = re.search(r"static const unsigned char v1\[\] = \{\n(.*?)\n\};", text, re.S)
    if page is None or '{"/web_root/index.html.gz", v1,' not in text:
        raise SystemExit("Unexpected format of the packed dashboard HTML")
    byte_lines = (line.split("//", 1)[0] for line in page[1].splitlines())
    packed = bytes(map(int, re.findall(r"\d+", " ".join(byte_lines))))
    html = gzip.decompress(packed[:-1])
    if packed[-1] != 0 or html.count(b"<body>") != 1:
        raise SystemExit("Could not find the dashboard link insertion point")
    link = (
        '<a href="/bench" lang="zh-CN" style="position:fixed;top:12px;right:12px;'
        'z-index:2147483647;padding:8px 12px;background:#174765;color:white;'
        'border-radius:6px;text-decoration:underline">扩展控制台</a>'
    ).encode("utf-8")
    packed = gzip.compress(html.replace(b"<body>", b"<body>" + link, 1), mtime=0) + b"\x00"
    text = text[:page.start(1)] + packed_rows(packed) + text[page.end(1):]

    table = "const struct mg_mem_file mg_packed_files[] = {\n"
    if text.count(table) != 1:
        raise SystemExit("Unexpected format of the bench page or packed file table")
    bench_html = render_bench_page(bench_source).encode("utf-8")
    assets = {"bench_html": bench_html, "bench_gzip": gzip.compress(bench_html, mtime=0)}
    declarations = "\n".join(
        f"static const unsigned char {symbol}[] = {{\n{packed_rows(data + bytes(1))}\n}};"
        for symbol, data in assets.items()
    )
    text = text.replace(
        table,
        declarations + "\n\n" + table +
        '  {"/web_root/bench.html", bench_html, sizeof(bench_html) - 1, 0},\n'
        '  {"/web_root/bench.html.gz", bench_gzip, sizeof(bench_gzip) - 1, 0},\n', 1,
    )
    path.write_text(text, encoding="utf-8", newline="\n")


def patch_common(sketch: Path) -> None:
    driver = sketch / "src/Clusters/BMW_F/BMWFSeriesCluster.cpp"
    replace_once(driver, "  }\n}\n\nint BMWFSeriesCluster::mapSpeed",
                 "  }\n  return 0;\n}\n\nint BMWFSeriesCluster::mapSpeed")
    replace_once(driver, "mpg2WithoutCRC[2], mpg2WithoutCRC[3], mpg2WithoutCRC[4]",
                 "mpg2WithoutCRC[2], mpg2WithoutCRC[3]")
    replace_once(driver, "  distanceTravelledCounter += speed*2.9;",
                 "  const auto distanceStep = static_cast<uint32_t>((speed > 0 ? speed : 0) * 2.9);\n"
                 "  distanceTravelledCounter = static_cast<uint16_t>(distanceTravelledCounter + distanceStep);")
    web = sketch / "src/Other/WebDashboard.cpp"
    replace_once(web, '  }\n}\n\nGearState WebDashboard::mapLocalGearToGenericGear',
                 '  }\n  return "";\n}\n\nGearState WebDashboard::mapLocalGearToGenericGear')
    replace_once(web, '  }\n}\n\nuint8_t WebDashboard::mapLocalDriveModeToGenericDriveMode',
                 '  }\n  return "Comfort";\n}\n\nuint8_t WebDashboard::mapLocalDriveModeToGenericDriveMode')
    old_frame = "      uint8_t frame[8] = {" + ", ".join(f"data.byte{i}" for i in range(8)) + "};"
    new_frame = "      uint8_t frame[8] = {" + ", ".join(f"static_cast<uint8_t>(data.byte{i})" for i in range(8)) + "};"
    replace_once(web, old_frame, new_frame)
    replace_once(web, "    if (millis() - data.delay >= lastDebugUpdateInterval) {",
                 "    if (data.address < 0 || data.address > 0x7FF) return;\n"
                 "    if (millis() - lastDebugUpdateInterval >= static_cast<unsigned long>(data.delay > 0 ? data.delay : 0)) {")
    ino = sketch / "CarCluster.ino"
    for rate in ("100", "125", "500"):
        replace_once(ino, f"    INT8U can2Speed = CAN_{rate}KBPS;",
                     f"    [[maybe_unused]] INT8U can2Speed = CAN_{rate}KBPS;")


def prepare(sketch: Path) -> None:
    patch_common(sketch)
    source = sketch / "src"
    other = source / "Other"
    extension = Path(__file__).parent
    for name in ("BenchFeatures.h", "BenchFeatures.cpp", "BenchLogic.h", "BenchProtocol.h",
                 "BenchDriving.h", "BenchShow.h", "BenchShowRoutes.h"):
        shutil.copyfile(extension / name, other / name)
    add_bench_assets(other / "mongoose/mongoose_fs.c", extension / "web")

    simulation = source / "Games/GameSimulation.h"
    replace_once(
        simulation,
        "  bool ignition = true;",
        "  int oilTemperature = 80;                           // Engine oil temperature in Celsius\n"
        "  uint8_t gearNumber = 0;\n"
        "  bool suppressDistanceCounting = false;\n"
        "  bool cruiseCandidate = false;\n"
        "  uint8_t turnVariant = 0;\n"
        "  bool ignition = true;",
    )
    replace_once(simulation, "  bool mainLights = true;", "  bool mainLights = false;")
    # 3 has no rendering on a 9291408 (the cluster only knows 1/2/4/5/6/7), so an
    # untouched drive mode used to leave the display blank. Comfort is the safe
    # default until the game or the bench page reports something better.
    replace_once(simulation, "  uint8_t driveMode = 3;", "  uint8_t driveMode = 2;")
    replace_once(simulation, "enum GearState {", "enum GearState {\n  GearState_Blank = 0,")
    # GearState_Blank is only produced by the BMW F driver, but every cluster that
    # ships in the same sketch switches on the shared enum. Without a case for it
    # -Wswitch/-Werror=return-type turns those unused drivers into build errors.
    blank_cases = {
        "Clusters/BMW_E/BMWESeriesCluster.cpp": ("case GearState_Auto_S: return 0x78; break;", "0x00"),
        "Clusters/MERCEDES_W204/MercedesW204Cluster.cpp": ("case GearState_Auto_S: return 0x44; break;", "0x00"),
        "Clusters/MERCEDES_W221/MercedesW221Cluster.cpp": ("case GearState_Auto_S: return 0x44; break;", "0x00"),
        "Clusters/VW_MQB/VWMQBCluster.cpp": ("case GearState_Auto_S: return 13; break;", "0"),
        "Clusters/VW_PQ25/VWPQ25Cluster.cpp": ("case GearState_Auto_S: return 10; break;", "0"),
        "Clusters/VW_PQ46/VWPQ46Cluster.cpp": ("case GearState_Auto_S: return 10; break;", "0"),
    }
    for relative, (anchor, blank) in blank_cases.items():
        replace_once(source / relative,
                     f"    {anchor}\n  }}\n}}",
                     f"    {anchor}\n    case GearState_Blank: return {blank};\n  }}\n  return 0;\n}}")
    beamng = source / "Games/BeamNGGame.cpp"
    old = beamng.read_text(encoding="utf-8")
    original = old.index("void BeamNGGame::begin() {")
    beamng.write_text(
        old[:original]
        + '#include "../Other/BenchFeatures.h"\n\n'
        + "void BeamNGGame::begin() {\n"
        + "  if (beamUdp.listen(port)) {\n"
        + "    beamUdp.onPacket([](AsyncUDPPacket packet) {\n"
        + "      benchReceiveOutGauge(packet.data(), packet.length());\n"
        + "    });\n"
        + "  }\n"
        + "}\n",
        encoding="utf-8",
        newline="\n",
    )

    ino = sketch / "CarCluster.ino"
    replace_once(ino, "// Serial JSON parsing", '#include "src/Other/BenchFeatures.h"\n\n// Serial JSON parsing')
    replace_once(
        ino,
        "void setup() {",
        "static void pollNetwork() {\n"
        "  #if WIFI_ENABLED == 1\n"
        "    if (!benchPollWifi()) return;\n"
        "    static bool servicesStarted = false;\n"
        "    if (!servicesStarted) {\n"
        "      mongoose_init();\n"
        "      mg_log_set(MG_LL_ERROR);\n"
        '      mongoose_set_http_handlers("state", webDashboardGetState, webDashBoardSetState);\n'
        '      mongoose_set_http_handlers("debug", webDashboardGetDebug, webDashboardSetDebug);\n'
        '      mongoose_set_http_handlers("steering_button_pressed", webDashboardCheckSteeringButtonPressed, webDashboardSetSteeringButtonPressed);\n'
        "      benchRegisterRoutes();\n"
        "      forzaHorizonGame.begin();\n"
        "      beamNGGame.begin();\n"
        "      servicesStarted = true;\n"
        "    }\n"
        "    mongoose_poll();\n"
        "  #endif\n"
        "}\n\n"
        "void setup() {\n"
        '  esp_rom_printf("CC setup entry\\n");',
    )
    replace_once(
        ino,
        "    wifiFunctions.begin(WIFI_CONFIG_PORTAL_ACCESS_POINT_NAME, WIFI_CONFIG_PORTAL_ACCESS_POINT_PASSWORD, WIFI_CONFIG_PORTAL_TIMEOUT);\n"
        "    mongoose_init();\n"
        "    mg_log_set(MG_LL_ERROR);\n"
        '    mongoose_set_http_handlers("state", webDashboardGetState, webDashBoardSetState);\n'
        '    mongoose_set_http_handlers("debug", webDashboardGetDebug, webDashboardSetDebug);\n'
        '    mongoose_set_http_handlers("steering_button_pressed", webDashboardCheckSteeringButtonPressed, webDashboardSetSteeringButtonPressed);\n'
        "    forzaHorizonGame.begin();\n"
        "    beamNGGame.begin();",
        "    benchBeginWifi(WIFI_CONFIG_PORTAL_ACCESS_POINT_NAME, WIFI_CONFIG_PORTAL_ACCESS_POINT_PASSWORD, WIFI_CONFIG_PORTAL_TIMEOUT);\n"
        "    pollNetwork();",
    )
    replace_once(
        ino,
        "  CAN.setMode(MCP_NORMAL);",
        "  CAN.setMode(MCP_NORMAL);\n  benchBegin(game, CAN);\n"
        '  Serial.println("CarCluster bench extension active: /bench");',
    )
    replace_once(ino, "    goto START_INIT;", "    readSerialJson();\n    pollNetwork();\n    goto START_INIT;")
    replace_once(ino, "    mongoose_poll();\n  #endif\n}\n\nvoid readSerialJson()",
                 "    pollNetwork();\n    delay(1);\n  #endif\n}\n\nvoid readSerialJson()")
    replace_once(ino, '      uint8_t action = doc["action"];',
                 '      if (doc["benchOtaHash"].is<const char*>()) {\n'
                 '        benchSetOtaHash(doc["benchOtaHash"].as<const char*>());\n'
                 "        message_pos = 0;\n"
                 "        return;\n"
                 "      }\n"
                 '      if (doc["benchWifiAddress"].is<const char*>()) {\n'
                 '        benchSetWifiAddress(doc["benchWifiAddress"].as<const char*>());\n'
                 "        message_pos = 0;\n"
                 "        return;\n"
                 "      }\n"
                 '      uint8_t action = doc["action"];')
    replace_once(
        ino,
        "  cluster.updateWithGame(game);",
        "  GameState display = benchUpdate(game);\n"
        "  cluster.updateWithGame(display);\n"
        "  game.buttonEventToProcess = display.buttonEventToProcess;",
    )
    replace_once(ino, "    CAN.readMsgBuf(&canRxId, &canRxLen, canRxBuf);",
                 "    if (CAN.readMsgBuf(&canRxId, &canRxLen, canRxBuf) == CAN_OK) {\n"
                 "      benchObserveCan(canRxId, canRxLen, canRxBuf);\n"
                 "      canPending = drained == 0 && CAN.checkReceive() == CAN_MSGAVAIL;\n"
                 "    } else { return;\n"
                 "    }")
    replace_once(ino, "  if (!digitalRead(CAN_INT)) {",
                 "  static unsigned long lastCanPoll = 0;\n"
                 "  const unsigned long now = millis();\n"
                 "  bool canPending = !digitalRead(CAN_INT);\n"
                 "  if (!canPending && now - lastCanPoll >= 10) {\n"
                 "    lastCanPoll = now;\n"
                 "    canPending = CAN.checkReceive() == CAN_MSGAVAIL;\n"
                 "  }\n"
                 "  for (unsigned drained = 0; canPending && drained < 2; ++drained) {")

    web = other / "WebDashboard.cpp"
    replace_once(web, '#include "WebDashboard.h"', '#include "WebDashboard.h"\n#include "BenchFeatures.h"')
    replace_once(web, "void WebDashboard::setState(struct state *data) {", "void WebDashboard::setState(struct state *data) {\n  benchManualOverride();")
    replace_once(web, '    case GearState_Manual_1: return "1"; break;',
                 '    case GearState_Blank: return "";\n    case GearState_Manual_1: return "1"; break;')

    mcp = source / "Libs/MCP_CAN/mcp_can.cpp"
    replace_once(mcp, "    m_nDlc &= MCP_DLC_MASK;",
                 "    m_nDlc &= MCP_DLC_MASK;\n"
                 "    if (m_nDlc > MAX_CHAR_IN_MESSAGE) m_nDlc = MAX_CHAR_IN_MESSAGE;")

    send_signature = "INT8U MCP_CAN::sendMsgBuf(INT32U id, INT8U ext, INT8U len, INT8U *buf)\n{"
    # Observe the result of every driver and extension TX, including failed attempts.
    tx = mcp.read_text(encoding="utf-8")
    start = tx.index(send_signature)
    end = tx.index("\n}", start)
    block = tx[start:end]
    if block.count("return res;") != 1:
        raise SystemExit("Unexpected MCP_CAN transmit path")
    replace_once(mcp, block, block.replace("return res;", "extern void benchRecordTx(uint8_t);\n    benchRecordTx(res);\n    return res;"))
    replace_once(mcp, send_signature, send_signature +
                 "\n    if (ext > 1 || len > MAX_CHAR_IN_MESSAGE || (len && !buf) || "
                 "id > (ext ? 0x1FFFFFFF : 0x7FF)) return CAN_FAIL;")

    header = source / "Clusters/BMW_F/BMWFSeriesCluster.h"
    replace_once(header, "  void sendBlinkers(bool leftTurningIndicator, bool rightTurningIndicator);",
                 "  void sendBlinkers(bool leftTurningIndicator, bool rightTurningIndicator, uint8_t variant);")
    replace_once(header, "  void sendBasicDriveInfo(int engineTemperature);",
                 "  void sendBasicDriveInfo(int engineTemperature, int oilTemperature, bool cruiseCandidate);")
    replace_once(header, "  void sendAutomaticTransmission(int gear);",
                 "  void sendAutomaticTransmission(int gear, uint8_t gearNumber);")
    replace_once(
        header,
        "  uint8_t counter4Bit = 0;",
        "  unsigned long lastBlinkSent = 0;\n"
        "  unsigned long lastLightingSent = 0;\n"
        "  unsigned long lastGaugeSent = 0;\n"
        "  unsigned long lastVehicleStatus = 0;\n"
        "  unsigned long lastDriveModeSent = 0;\n"
        "  uint8_t gaugeCounter = 0;\n"
        "  uint8_t lastDriveModeSentValue = 0xFF;\n"
        "  uint8_t lastBlinkState = 0xFF;\n"
        "  uint8_t lastLightState = 0xFF;\n"
        "  uint8_t lastBrightness = 0xFF;\n\n"
        "  uint8_t counter4Bit = 0;",
    )
    driver = source / "Clusters/BMW_F/BMWFSeriesCluster.cpp"
    replace_once(driver, "::sendBlinkers(bool leftTurningIndicator, bool rightTurningIndicator) {",
                 "::sendBlinkers(bool leftTurningIndicator, bool rightTurningIndicator, uint8_t variant) {")
    replace_once(driver, "  unsigned char blinkersWithoutCRC[] = { blinkerStatus, 0xF0 };",
                 "  // Short bench trial: clear the separate hold bit; keep direction bits.\n"
                 "  if (variant) blinkerStatus &= ~0x01;\n"
                 "  unsigned char blinkersWithoutCRC[] = { blinkerStatus, static_cast<uint8_t>(variant == 2 ? 0xF1 : 0xF0) };")
    replace_once(driver, '#include "BMWFSeriesCluster.h"',
                 '#include "BMWFSeriesCluster.h"\n#include "../../Other/BenchFeatures.h"')
    replace_once(driver, "void BMWFSeriesCluster::updateWithGame(GameState& game) {",
                 "void BMWFSeriesCluster::updateWithGame(GameState& game) {\n"
                 "  const unsigned long now = millis();\n"
                 "  if (now - lastGaugeSent >= benchGaugePeriodMs()) {\n"
                 "    lastGaugeSent = now;\n"
                 "    const auto gear = mapGenericGearToLocalGear(game.gear);\n"
                 "    sendAutomaticTransmission(gear, game.gearNumber);\n"
                 "    sendSpeed(mapSpeed(game));\n"
                 "    sendRPM(mapRPM(game), gear);\n"
                 "    if (++gaugeCounter >= 14) gaugeCounter = 0;\n"
                 "  }\n"
                 "  if (now - lastVehicleStatus >= 500) {\n"
                 "    lastVehicleStatus = now;\n"
                 "    uint8_t status[8] = {0xFF, 0xFF, 0xC0, 0xFF, 0xFF, 0xFF, 0xF0, 0xFC};\n"
                 "    CAN.sendMsgBuf(0x3A0, 0, sizeof(status), status);\n"
                 "  }")
    replace_once(driver, "    sendSpeed(mapSpeed(game));\n    sendRPM(mapRPM(game), mapGenericGearToLocalGear(game.gear));\n", "")
    replace_once(driver, "    sendAutomaticTransmission(mapGenericGearToLocalGear(game.gear));\n", "")
    # Preserve fractional speed and keep alternative RPM encodings selectable.
    replace_once(
        driver,
        "  uint16_t calculatedSpeed = (double)speed * 64.01;\n"
        "  unsigned char speedWithoutCRC[] = { 0xC0|counter4Bit, lo8(calculatedSpeed), hi8(calculatedSpeed), (speed == 0 ? 0x81 : 0x91) };",
        "  const float fineSpeed = benchSpeedFine(speed);\n"
        "  uint16_t calculatedSpeed = benchSpeedWord(fineSpeed);\n"
        "  unsigned char speedWithoutCRC[] = { static_cast<uint8_t>(0xC0 | gaugeCounter), lo8(calculatedSpeed), hi8(calculatedSpeed), static_cast<uint8_t>(calculatedSpeed == 0 ? 0x81 : 0x91) };",
    )
    replace_once(
        driver,
        "  int rpmValue =  map(rpm, 0, 6900, 0x00, 0x2B);\n"
        "  unsigned char rpmWithoutCRC[] = { 0x60|counter4Bit, rpmValue, 0xC0, 0xF0, calculatedGear, 0xFF, 0xFF };",
        "  // Bench extension: byte 4 carries the EfficientDynamics bit (0xF6 while\n"
        "  // coasting), and bytes 1-2 are built by the selected revolution encoding.\n"
        "  const auto rpmWord = benchRpmWord(rpm, gaugeCounter);\n"
        "  unsigned char rpmWithoutCRC[] = { lo8(rpmWord), hi8(rpmWord), 0xC0,\n"
        "                                    static_cast<uint8_t>(benchEfficientDynamicsActive() ? 0xF6 : 0xF0),\n"
        "                                    static_cast<uint8_t>(calculatedGear), 0xFF, 0xFF };",
    )
    # 0x2C4 duplication: the coolant copy and the MPG copy share one id. The
    # variant is selectable so the cluster can be checked without a reflash.
    replace_once(
        driver,
        "  // Engine temperature\n"
        "  // range: 0 - 200\n"
        "  // CRC calculation for this one is weird... there is no counter present but scans show something like CRC\n"
        "  unsigned char engineTempWithoutCRC[] = { 0x3e, engineTemperature, 0x64, 0x64, 0x64, 0x01, 0xF1 };\n"
        "  unsigned char engineTempWithCRC[] = { crc8Calculator.get_crc8(engineTempWithoutCRC, 7, 0xB2), engineTempWithoutCRC[0], engineTempWithoutCRC[1], engineTempWithoutCRC[2], engineTempWithoutCRC[3], engineTempWithoutCRC[4], engineTempWithoutCRC[5], engineTempWithoutCRC[6] };\n"
        "  CAN.sendMsgBuf(0x2C4, 0, 8, engineTempWithCRC);",
        "  // Engine temperature. 0x2C4 is also emitted by sendDistanceTravelled(), so\n"
        "  // sending both in the same 100 ms slot means the cluster sees whichever\n"
        "  // copy arrived last. benchDup2c4Mode() picks the variant (0 = MPG only,\n"
        "  // 1 = coolant only, 2 = both, for bench diagnosis).\n"
        "  if (benchDup2c4Mode() == 1 || (benchDup2c4Mode() == 2 && (count & 1))) {\n"
        "    unsigned char engineTempWithoutCRC[] = { 0x3e, engineTemperature, 0x64, 0x64, 0x64, 0x01, 0xF1 };\n"
        "    unsigned char engineTempWithCRC[] = { crc8Calculator.get_crc8(engineTempWithoutCRC, 7, 0xB2), engineTempWithoutCRC[0], engineTempWithoutCRC[1], engineTempWithoutCRC[2], engineTempWithoutCRC[3], engineTempWithoutCRC[4], engineTempWithoutCRC[5], engineTempWithoutCRC[6] };\n"
        "    CAN.sendMsgBuf(0x2C4, 0, 8, engineTempWithCRC);\n"
        "  }",
    )
    replace_once(
        driver,
        "  // MPG bar\n"
        "  unsigned char mpgWithoutCRC[] = { count, 0xFF, 0x64, 0x64, 0x64, 0x01, 0xF1 };\n"
        "  unsigned char mpgWithCRC[] = { crc8Calculator.get_crc8(mpgWithoutCRC, 7, 0xC6), mpgWithoutCRC[0], mpgWithoutCRC[1], mpgWithoutCRC[2], mpgWithoutCRC[3], mpgWithoutCRC[4], mpgWithoutCRC[5], mpgWithoutCRC[6] };\n"
        "  CAN.sendMsgBuf(0x2C4, 0, 8, mpgWithCRC);",
        "  // MPG bar\n"
        "  if (benchDup2c4Mode() == 0 || (benchDup2c4Mode() == 2 && !(count & 1))) {\n"
        "    unsigned char mpgWithoutCRC[] = { count, 0xFF, 0x64, 0x64, 0x64, 0x01, 0xF1 };\n"
        "    unsigned char mpgWithCRC[] = { crc8Calculator.get_crc8(mpgWithoutCRC, 7, 0xC6), mpgWithoutCRC[0], mpgWithoutCRC[1], mpgWithoutCRC[2], mpgWithoutCRC[3], mpgWithoutCRC[4], mpgWithoutCRC[5], mpgWithoutCRC[6] };\n"
        "    CAN.sendMsgBuf(0x2C4, 0, 8, mpgWithCRC);\n"
        "  }",
    )
    # The extension owns 0x1EE so a long press cannot be cut short by the driver's
    # once-per-second release frame.
    replace_once(
        driver,
        "    sendSteeringWheelButton(game.buttonEventToProcess);\n"
        "    if (game.buttonEventToProcess != 0) {\n"
        "      game.buttonEventToProcess = 0;\n"
        "    }",
        "    if (!benchOwnsSteeringButton()) {\n"
        "      sendSteeringWheelButton(game.buttonEventToProcess);\n"
        "      if (game.buttonEventToProcess != 0) {\n"
        "        game.buttonEventToProcess = 0;\n"
        "      }\n"
        "    }",
    )
    replace_once(driver, "    sendFuel(game.fuelQuantity, inFuelRange, outFuelRange, isCarMini);",
                 "    if (isCarMini) {\n"
                 "      sendFuel(game.fuelQuantity, inFuelRange, outFuelRange, isCarMini);\n"
                 "    } else {\n"
                 "      benchSendBmwFuel(CAN, game.fuelQuantity);\n"
                 "    }")
    replace_once(driver, "int scaledRPM = game.rpm * game.configuration.speedCorrectionFactor;", "int scaledRPM = game.rpm * game.configuration.rpmCorrectionFactor;")
    replace_once(driver, "sendBasicDriveInfo(mapCoolantTemperature(game));",
                 "sendBasicDriveInfo(mapCoolantTemperature(game), game.oilTemperature, game.cruiseCandidate);")
    replace_once(driver, "::sendBasicDriveInfo(int engineTemperature) {",
                 "::sendBasicDriveInfo(int engineTemperature, int oilTemperature, bool cruiseCandidate) {")
    # F3x example controls the cruise icon with a fixed value, not the target speed.
    replace_once(driver, "  unsigned char cruiseWithCRC[]",
                 "  if (cruiseCandidate) {\n"
                 "    const uint8_t active[] = {static_cast<uint8_t>(0xF0 | counter4Bit), 0x00, 0xE0, 0xE1, 0x96, 0x14, 0x00};\n"
                 "    memcpy(cruiseWithoutCRC, active, sizeof(active));\n"
                 "  }\n"
                 "  unsigned char cruiseWithCRC[]")
    # Clamp both RPM and transmission frames without changing web telemetry.
    replace_once(driver, "case GearState_Manual_9: return 9;", "case GearState_Manual_9: return 8;")
    replace_once(driver, "case GearState_Manual_10: return 13;", "case GearState_Manual_10: return 8;")
    replace_once(driver, "case GearState_Auto_S: return 13; break;",
                 "case GearState_Auto_S: return 14;\n    case GearState_Blank: return 0;")
    replace_once(driver, "case 13: selectedGear = 0x80; break; // D",
                 "case 13: selectedGear = 0x80; break; // D\n"
                 "    case 14: selectedGear = 0x81; break; // DS")
    replace_once(driver, "::sendAutomaticTransmission(int gear) {",
                 "::sendAutomaticTransmission(int gear, uint8_t gearNumber) {")
    replace_once(driver, "case 1 ... 9: selectedGear = 0x81; break; // DS",
                 "case 1 ... 9: selectedGear = 0x82; break; // M")
    replace_once(driver, "  unsigned char transmissionWithoutCRC[] = { counter4Bit, selectedGear, 0xFC, 0xFF };",
                 "  const uint8_t index = gear >= 1 && gear <= 8 ? gear : (gear >= 13 ? (gearNumber > 8 ? 8 : gearNumber) : 0);\n"
                 "  const uint8_t gearAndCounter = static_cast<uint8_t>((index << 4) | gaugeCounter);\n"
                 "  unsigned char transmissionWithoutCRC[] = { gearAndCounter, selectedGear, 0xFC, 0xFF };")
    replace_once(driver, "0x4E, 0x7E, engineTemperature + 50,", "0x4E, 0x7E, static_cast<uint8_t>(constrain(oilTemperature + 50, 0, 250)),")
    replace_once(driver, "sendDistanceTravelled(mapSpeed(game));",
                 "sendDistanceTravelled(game.suppressDistanceCounting ? 0 : mapSpeed(game));")
    replace_once(
        driver,
        "  if (millis() - lastDashboardUpdateTime1000ms >= dashboardUpdateTime1000) {\n"
        "    sendLights(game.mainLights, game.highBeam, game.rearFogLight, game.frontFogLight);\n"
        "    sendBlinkers(game.leftTurningIndicator, game.rightTurningIndicator);\n"
        "    sendBacklightBrightness(game.backlightBrightness);\n",
        "  const uint8_t blinkState = game.leftTurningIndicator | (game.rightTurningIndicator << 1) | (game.turnVariant << 2);\n"
        "  if (blinkState != lastBlinkState || now - lastBlinkSent >= 100) {\n"
        "    sendBlinkers(game.leftTurningIndicator, game.rightTurningIndicator, game.turnVariant);\n"
        "    lastBlinkState = blinkState;\n"
        "    lastBlinkSent = now;\n"
        "  }\n"
        "  const uint8_t lightState = game.mainLights | (game.highBeam << 1) |\n"
        "                             (game.rearFogLight << 2) | (game.frontFogLight << 3);\n"
        "  const auto lightingAge = now - lastLightingSent;\n"
        "  if (lightState != lastLightState || lightingAge >= 500 ||\n"
        "      (game.backlightBrightness != lastBrightness && lightingAge >= 100)) {\n"
        "    sendLights(game.mainLights, game.highBeam, game.rearFogLight, game.frontFogLight);\n"
        "    sendBacklightBrightness(game.backlightBrightness);\n"
        "    lastLightState = lightState;\n"
        "    lastBrightness = game.backlightBrightness;\n"
        "    lastLightingSent = now;\n"
        "  }\n"
        "  if (now - lastDashboardUpdateTime1000ms >= dashboardUpdateTime1000) {\n",
    )
    # Drive mode: send on change so a switch shows up immediately, then keep
    # repeating it because the cluster drops the text when 0x3A7 stops.
    replace_once(
        driver,
        "  if (now - lastDashboardUpdateTime1000ms >= dashboardUpdateTime1000) {\n"
        "    sendDriveMode(game.driveMode);\n"
        "\n"
        "    if (!benchOwnsSteeringButton()) {",
        "  if (now - lastDashboardUpdateTime1000ms >= dashboardUpdateTime1000) {\n"
        "    if (!benchOwnsSteeringButton()) {",
    )
    replace_once(
        driver,
        "  if (now - lastDashboardUpdateTime1000ms >= dashboardUpdateTime1000) {",
        "  if (game.driveMode != lastDriveModeSentValue || now - lastDriveModeSent >= 500) {\n"
        "    lastDriveModeSentValue = game.driveMode;\n"
        "    lastDriveModeSent = now;\n"
        "    sendDriveMode(game.driveMode);\n"
        "  }\n"
        "  if (now - lastDashboardUpdateTime1000ms >= dashboardUpdateTime1000) {",
    )


def finalize_bmw_payloads(sketch: Path) -> None:
    driver = sketch / "src/Clusters/BMW_F/BMWFSeriesCluster.cpp"
    text = driver.read_text(encoding="utf-8")
    # These fields are bounded by the protocol or by the corresponding mapping.
    text = re.sub(r"(?<=\{ )(0x[0-9A-Fa-f]+\|(?:counter4Bit|accCounter)),",
                  r"static_cast<uint8_t>(\1),", text)
    text = text.replace("(speed == 0 ? 0x81 : 0x91) };", "static_cast<uint8_t>(speed == 0 ? 0x81 : 0x91) };")
    text = text.replace("rpmValue, 0xC0, 0xF0, calculatedGear,",
                        "static_cast<uint8_t>(rpmValue), 0xC0, 0xF0, static_cast<uint8_t>(calculatedGear),")
    text = text.replace("handbrakeActive ? 0x15 : 0x14 };", "static_cast<uint8_t>(handbrakeActive ? 0x15 : 0x14) };")
    text = text.replace("{ 0x3e, engineTemperature,", "{ 0x3e, static_cast<uint8_t>(constrain(engineTemperature, 0, 200)),")
    text = text.replace("0x4E, 0x7E, engineTemperature + 50,", "0x4E, 0x7E, static_cast<uint8_t>(constrain(engineTemperature + 50, 0, 250)),")
    text = text.replace("(isCarMini ? 0 : lo8(fuelQuantityLiters)),", "static_cast<uint8_t>(isCarMini ? 0 : lo8(fuelQuantityLiters)),")
    driver.write_text(text, encoding="utf-8", newline="\n")


if __name__ == "__main__":
    sketch = Path(sys.argv[1])
    (patch_common if "--common-only" in sys.argv[2:] else prepare)(sketch)
    finalize_bmw_payloads(sketch)
